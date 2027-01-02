#include <dock_py_connect.h>

#include <assert.h>
#include <base.h>
#include <dock.h>
#include <dock_logger.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* replaced by set_error_types with qcpy's own exception classes */
static PyObject *py_connect_out_of_range_error = NULL;
static PyObject *py_connect_invalid_gate_error = NULL;

static bool py_connect_booted = false;
static char *py_connect_boot_args[PY_CONNECT_BOOT_ARGS_MAX + 1];

/* checks (python errors on failure) */

static int py_connect_log_check_init(py_connect_log_t *self) {
  assert(self);

  if (!self->dock_logger.blocks) {
    PyErr_SetString(PyExc_RuntimeError,
                    "qcpy_connect.Log.__init__ was never called");
    return -1;
  }

  return 0;
}

static int py_connect_get_gate(PyObject *obj, gate_t *gate) {
  assert(obj && gate);

  long value = PyLong_AsLong(obj);

  if (value == -1 && PyErr_Occurred()) {
    return -1;
  }

  if (value < 0 || value >= GATE_MAX) {
    PyErr_Format(py_connect_invalid_gate_error, "%ld is not a quantum gate",
                 value);
    return -1;
  }

  *gate = (gate_t)value;
  return 0;
}

static int py_connect_get_qubit(py_connect_log_t *self, PyObject *obj,
                                qubit_t *qubit) {
  assert(self && obj && qubit);

  long long value;

  if (PyLong_CheckExact(obj)) {
    value = PyLong_AsLongLong(obj);
  } else {
    PyObject *index = PyNumber_Index(obj);

    if (!index) {
      return -1;
    }

    value = PyLong_AsLongLong(index);
    Py_DECREF(index);
  }

  if (value == -1 && PyErr_Occurred()) {
    if (!PyErr_ExceptionMatches(PyExc_OverflowError)) {
      return -1;
    }

    PyErr_Clear();
    value = -1;
  }

  if (value < 0 || value >= self->dock_logger.size) {
    PyErr_Format(py_connect_out_of_range_error,
                 "qubit %R out of range for %u qubits", obj,
                 (unsigned)self->dock_logger.size);
    return -1;
  }

  *qubit = (qubit_t)value;
  return 0;
}

static bool py_connect_is_single_qubit(PyObject *obj) {
  assert(obj);

  /* an ndarray has __index__ too, but is a sequence of qubits */
  return PyLong_Check(obj) || (PyIndex_Check(obj) && !PySequence_Check(obj));
}

/* Log */

static int py_connect_log_init(py_connect_log_t *self, PyObject *args,
                               PyObject *kwds) {
  static char *kwlist[] = {"qubits", NULL};
  int qubits;

  if (!PyArg_ParseTupleAndKeywords(args, kwds, "i", kwlist, &qubits)) {
    return -1;
  }

  if (!py_connect_booted) {
    PyErr_SetString(PyExc_RuntimeError,
                    "qcpy_connect.boot must run before a quantum circuit "
                    "is made");
    return -1;
  }

  if (qubits <= 0 || qubits > QUBIT_MAX_SIZE) {
    PyErr_Format(py_connect_out_of_range_error,
                 "qubits must be between 1 and %d, got %d", QUBIT_MAX_SIZE,
                 qubits);
    return -1;
  }

  dock_logger_delete(&self->dock_logger);

  reg_t reg = dock_create_qc((qubit_t)qubits);
  assert(reg != 0);

  dock_logger_init(&self->dock_logger, reg, (qubit_t)qubits);
  return 0;
}

static void py_connect_log_dealloc(py_connect_log_t *self) {
  dock_logger_delete(&self->dock_logger);
  Py_TYPE(self)->tp_free((PyObject *)self);
}

/* buffers (numpy arrays, array.array, memoryview) of integer qubits */

/* the buffer's item format as one native integer code, or 0 if it is not */
static char py_connect_buffer_format(const Py_buffer *view) {
  assert(view);

  const char *format = view->format ? view->format : "B";

  if (*format == '@' || *format == '=') {
    ++format;
  }
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  else if (*format == '<') {
    ++format;
  }
#endif

  if (!format[0] || format[1] || !strchr("bBhHiIlLqQnN", format[0])) {
    return 0;
  }

  return format[0];
}

static Py_ssize_t py_connect_buffer_itemsize(char format) {
  switch (format) {
  case 'b':
  case 'B':
    return 1;
  case 'h':
  case 'H':
    return sizeof(short);
  case 'i':
  case 'I':
    return sizeof(int);
  case 'l':
  case 'L':
    return sizeof(long);
  case 'q':
  case 'Q':
    return sizeof(long long);
  default:
    return sizeof(size_t);
  }
}

/* item i as a signed value, items past LLONG_MAX read as -1 (out of range) */
static long long py_connect_buffer_get(const Py_buffer *view, char format,
                                       Py_ssize_t i) {
  assert(view && format);

  const char *item = (const char *)view->buf + i * view->strides[0];

  switch (format) {
  case 'b':
    return *(const signed char *)item;
  case 'B':
    return *(const unsigned char *)item;
  case 'h': {
    short v;
    memcpy(&v, item, sizeof(v));
    return v;
  }
  case 'H': {
    unsigned short v;
    memcpy(&v, item, sizeof(v));
    return v;
  }
  case 'i': {
    int v;
    memcpy(&v, item, sizeof(v));
    return v;
  }
  case 'I': {
    unsigned int v;
    memcpy(&v, item, sizeof(v));
    return v;
  }
  case 'l': {
    long v;
    memcpy(&v, item, sizeof(v));
    return v;
  }
  case 'q': {
    long long v;
    memcpy(&v, item, sizeof(v));
    return v;
  }
  case 'n': {
    Py_ssize_t v;
    memcpy(&v, item, sizeof(v));
    return v;
  }
  case 'L': {
    unsigned long v;
    memcpy(&v, item, sizeof(v));
    return v > LLONG_MAX ? -1 : (long long)v;
  }
  case 'Q': {
    unsigned long long v;
    memcpy(&v, item, sizeof(v));
    return v > LLONG_MAX ? -1 : (long long)v;
  }
  case 'N': {
    size_t v;
    memcpy(&v, item, sizeof(v));
    return v > LLONG_MAX ? -1 : (long long)v;
  }
  default:
    assert(!"unhandled buffer format");
    return -1;
  }
}

/*
 * Logs gate on every qubit in a 1d integer buffer. Returns 1 when obj was
 * handled (logged, or raised with nothing logged: check PyErr_Occurred), and
 * 0 when obj is not such a buffer, so the caller falls back to the sequence
 * path with its usual errors.
 */
static int py_connect_log_append_buffer(py_connect_log_t *self, gate_t gate,
                                        PyObject *obj) {
  assert(self && self->dock_logger.blocks && obj);

  Py_buffer view;

  if (PyObject_GetBuffer(obj, &view, PyBUF_RECORDS_RO) < 0) {
    PyErr_Clear();
    return 0;
  }

  char format = py_connect_buffer_format(&view);

  if (view.ndim != 1 || !format ||
      view.itemsize != py_connect_buffer_itemsize(format)) {
    PyBuffer_Release(&view);
    return 0;
  }

  Py_ssize_t count = view.shape[0];
  qubit_t size = self->dock_logger.size;

  /* every qubit is checked before any is logged */
  for (Py_ssize_t i = 0; i < count; ++i) {
    long long qubit = py_connect_buffer_get(&view, format, i);

    if (qubit < 0 || qubit >= size) {
      /* unsigned items past LLONG_MAX read as -1, name them by index */
      if (qubit < 0 && strchr("BHILQN", format)) {
        PyErr_Format(py_connect_out_of_range_error,
                     "qubit at index %zd out of range for %u qubits", i,
                     (unsigned)size);
      } else {
        PyErr_Format(py_connect_out_of_range_error,
                     "qubit %lld out of range for %u qubits", qubit,
                     (unsigned)size);
      }

      PyBuffer_Release(&view);
      return 1;
    }
  }

  for (Py_ssize_t i = 0; i < count; ++i) {
    qubit_t qubit = (qubit_t)py_connect_buffer_get(&view, format, i);
    dock_logger_append(&self->dock_logger, gate, (bitmask_t)1 << qubit, 0);
  }

  PyBuffer_Release(&view);
  return 1;
}

/* gate appends, shared by the Log methods and the Gate descriptor */

static PyObject *py_connect_log_append_qubits(py_connect_log_t *self,
                                              gate_t gate, PyObject *obj) {
  assert(self && self->dock_logger.blocks && obj);
  assert(gate < GATE_MAX);

  qubit_t qubit;

  if (py_connect_is_single_qubit(obj)) {
    if (py_connect_get_qubit(self, obj, &qubit) < 0) {
      return NULL;
    }

    dock_logger_append(&self->dock_logger, gate, (bitmask_t)1 << qubit, 0);
    Py_RETURN_NONE;
  }

  if (!PyList_CheckExact(obj) && !PyTuple_CheckExact(obj) &&
      PyObject_CheckBuffer(obj) &&
      py_connect_log_append_buffer(self, gate, obj)) {
    if (PyErr_Occurred()) {
      return NULL;
    }

    Py_RETURN_NONE;
  }

  PyObject *seq = PySequence_Fast(
      obj, "qubits_to_apply must be an int or an iterable of ints");

  if (!seq) {
    return NULL;
  }

  Py_ssize_t count = PySequence_Fast_GET_SIZE(seq);
  PyObject **items = PySequence_Fast_ITEMS(seq);

  /* every qubit is checked before any is logged */
  qubit_t stack_qubits[QUBIT_MAX_SIZE];
  qubit_t *qubits = stack_qubits;

  if (count > QUBIT_MAX_SIZE) {
    qubits = PyMem_Malloc((size_t)count * sizeof(qubit_t));

    if (!qubits) {
      Py_DECREF(seq);
      return PyErr_NoMemory();
    }
  }

  for (Py_ssize_t i = 0; i < count; ++i) {
    if (py_connect_get_qubit(self, items[i], &qubits[i]) < 0) {
      if (qubits != stack_qubits) {
        PyMem_Free(qubits);
      }

      Py_DECREF(seq);
      return NULL;
    }
  }

  for (Py_ssize_t i = 0; i < count; ++i) {
    dock_logger_append(&self->dock_logger, gate, (bitmask_t)1 << qubits[i], 0);
  }

  if (qubits != stack_qubits) {
    PyMem_Free(qubits);
  }

  Py_DECREF(seq);
  Py_RETURN_NONE;
}

static PyObject *py_connect_log_append_multi(py_connect_log_t *self,
                                             gate_t gate,
                                             Py_ssize_t control_count,
                                             PyObject *const *qubits,
                                             Py_ssize_t count) {
  assert(self && self->dock_logger.blocks);
  assert(gate < GATE_MAX);
  assert(qubits || !count);

  if (count == 0 || count > self->dock_logger.size) {
    PyErr_Format(py_connect_invalid_gate_error,
                 "gate needs between 1 and %u qubits, got %zd",
                 (unsigned)self->dock_logger.size, count);
    return NULL;
  }

  if (control_count < 0 || control_count >= count) {
    PyErr_Format(py_connect_invalid_gate_error,
                 "gate with %zd qubits cannot have %zd controls", count,
                 control_count);
    return NULL;
  }

  bitmask_t qubit_bitmask = 0;
  bitmask_t controlled_bitmask = 0;

  for (Py_ssize_t i = 0; i < count; ++i) {
    qubit_t qubit;

    if (py_connect_get_qubit(self, qubits[i], &qubit) < 0) {
      return NULL;
    }

    bitmask_t bit = (bitmask_t)1 << qubit;

    if (qubit_bitmask & bit) {
      PyErr_SetString(py_connect_invalid_gate_error,
                      "gate qubits must be distinct");
      return NULL;
    }

    qubit_bitmask |= bit;

    if (i < control_count) {
      controlled_bitmask |= bit;
    }
  }

  dock_logger_append(&self->dock_logger, gate, qubit_bitmask,
                     controlled_bitmask);
  Py_RETURN_NONE;
}

/* Log methods */

static PyObject *py_connect_log_add_qubits(py_connect_log_t *self,
                                           PyObject *const *args,
                                           Py_ssize_t nargs) {
  if (nargs != 2) {
    return PyErr_Format(PyExc_TypeError,
                        "_add_qubits expects 2 arguments, got %zd", nargs);
  }

  if (py_connect_log_check_init(self) < 0) {
    return NULL;
  }

  gate_t gate;

  if (py_connect_get_gate(args[0], &gate) < 0) {
    return NULL;
  }

  return py_connect_log_append_qubits(self, gate, args[1]);
}

static PyObject *py_connect_log_add_multi(py_connect_log_t *self,
                                          PyObject *const *args,
                                          Py_ssize_t nargs) {
  if (nargs != 3) {
    return PyErr_Format(PyExc_TypeError,
                        "_add_multi expects 3 arguments, got %zd", nargs);
  }

  if (py_connect_log_check_init(self) < 0) {
    return NULL;
  }

  gate_t gate;

  if (py_connect_get_gate(args[0], &gate) < 0) {
    return NULL;
  }

  Py_ssize_t control_count = PyLong_AsSsize_t(args[1]);

  if (control_count == -1 && PyErr_Occurred()) {
    return NULL;
  }

  PyObject *seq =
      PySequence_Fast(args[2], "qubits must be an iterable of ints");

  if (!seq) {
    return NULL;
  }

  PyObject *res = py_connect_log_append_multi(self, gate, control_count,
                                              PySequence_Fast_ITEMS(seq),
                                              PySequence_Fast_GET_SIZE(seq));

  Py_DECREF(seq);
  return res;
}

static PyObject *py_connect_log_flush(py_connect_log_t *self,
                                      PyObject *Py_UNUSED(ignored)) {
  if (py_connect_log_check_init(self) < 0) {
    return NULL;
  }

  dock_logger_flush(&self->dock_logger);
  Py_RETURN_NONE;
}

static PyObject *py_connect_log_state(py_connect_log_t *self,
                                      PyObject *Py_UNUSED(ignored)) {
  if (py_connect_log_check_init(self) < 0) {
    return NULL;
  }

  dock_logger_flush(&self->dock_logger);
  dock_get_qc_state(self->dock_logger.reg);
  Py_RETURN_NONE;
}

static PyObject *py_connect_log_delete(py_connect_log_t *self,
                                       PyObject *Py_UNUSED(ignored)) {

  dock_logger_flush(&self->dock_logger);
  dock_delete_qc(self->dock_logger.reg);

  Py_RETURN_NONE;
}

static PyObject *py_connect_log_print(py_connect_log_t *self,
                                      PyObject *Py_UNUSED(ignored)) {
  if (py_connect_log_check_init(self) < 0) {
    return NULL;
  }

  dock_logger_flush(&self->dock_logger);
  dock_get_qc_print(self->dock_logger.reg);
  Py_RETURN_NONE;
}

static PyObject *py_connect_log_get_reg(py_connect_log_t *self,
                                        void *Py_UNUSED(closure)) {
  return PyLong_FromSize_t(self->dock_logger.reg);
}

static PyObject *py_connect_log_get_used(py_connect_log_t *self,
                                         void *Py_UNUSED(closure)) {
  return PyLong_FromSize_t(self->dock_logger.used);
}

static PyObject *py_connect_log_get_capacity(py_connect_log_t *self,
                                             void *Py_UNUSED(closure)) {
  return PyLong_FromSize_t(self->dock_logger.capacity);
}

static PyMethodDef py_connect_log_methods[] = {
    {"_add_qubits", (PyCFunction)(void (*)(void))py_connect_log_add_qubits,
     METH_FASTCALL, "Logs a single qubit gate on every qubit given."},
    {"_add_multi", (PyCFunction)(void (*)(void))py_connect_log_add_multi,
     METH_FASTCALL, "Logs one gate acting on every qubit given."},
    {"_flush", (PyCFunction)py_connect_log_flush, METH_NOARGS,
     "Sends every logged block to qcpy_core."},
    {"_delete", (PyCFunction)py_connect_log_delete, METH_NOARGS,
     "Sends a delete message to qcpy_core, to delete all metadata that the qc "
     "relies on."},

    {"_state", (PyCFunction)py_connect_log_state, METH_NOARGS,
     "Flushes, then requests the state of the quantum circuit."},
    {"_print", (PyCFunction)py_connect_log_print, METH_NOARGS,
     "Flushes, then requests a print of the quantum circuit."},
    {NULL, NULL, 0, NULL},
};

static PyGetSetDef py_connect_log_getset[] = {
    {"reg", (getter)py_connect_log_get_reg, NULL,
     "reg of the quantum circuit in qcpy_core.", NULL},
    {"log_used", (getter)py_connect_log_get_used, NULL,
     "blocks logged and not yet flushed.", NULL},
    {"log_capacity", (getter)py_connect_log_get_capacity, NULL,
     "blocks that fit before the log flushes itself.", NULL},
    {NULL, NULL, NULL, NULL, NULL},
};

static PyTypeObject py_connect_log_type = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "qcpy_connect.Log",
    .tp_doc = "Page aligned log of the gates of one quantum circuit.",
    .tp_basicsize = sizeof(py_connect_log_t),
    .tp_itemsize = 0,
    .tp_flags = Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    .tp_new = PyType_GenericNew,
    .tp_init = (initproc)py_connect_log_init,
    .tp_dealloc = (destructor)py_connect_log_dealloc,
    .tp_methods = py_connect_log_methods,
    .tp_getset = py_connect_log_getset,
};

/* Gate */

static int py_connect_gate_find_name(py_connect_gate_t *gate, PyObject *name) {
  assert(gate && name);

  Py_ssize_t count = PyTuple_GET_SIZE(gate->names);

  /* names come from the code object and keywords are interned, so the
   * pointer compare almost always hits */
  for (Py_ssize_t i = 0; i < count; ++i) {
    if (PyTuple_GET_ITEM(gate->names, i) == name) {
      return (int)i;
    }
  }

  for (Py_ssize_t i = 0; i < count; ++i) {
    if (PyUnicode_Compare(PyTuple_GET_ITEM(gate->names, i), name) == 0) {
      return (int)i;
    }
  }

  if (PyErr_Occurred()) {
    PyErr_Clear();
  }

  return -1;
}

/* the arguments did not bind: call the decorated function so python raises
 * the TypeError its real signature gives */
static PyObject *py_connect_gate_bind_error(py_connect_gate_t *gate,
                                            PyObject *const *args,
                                            size_t nargsf, PyObject *kwnames) {
  assert(gate);

  PyObject *res = PyObject_Vectorcall(gate->func, args, nargsf, kwnames);

  if (!res) {
    return NULL;
  }

  Py_DECREF(res);
  return PyErr_Format(PyExc_TypeError, "%R got arguments it cannot log",
                      gate->func);
}

static PyObject *py_connect_gate_vectorcall(py_connect_gate_t *gate,
                                            PyObject *const *args,
                                            size_t nargsf, PyObject *kwnames) {
  assert(gate);

  Py_ssize_t nargs = PyVectorcall_NARGS(nargsf);

  if (nargs < 1 || !PyObject_TypeCheck(args[0], &py_connect_log_type)) {
    return PyErr_Format(PyExc_TypeError,
                        "gate must be called on a quantum circuit");
  }

  py_connect_log_t *self = (py_connect_log_t *)args[0];

  if (py_connect_log_check_init(self) < 0) {
    return NULL;
  }

  Py_ssize_t name_count = PyTuple_GET_SIZE(gate->names);
  Py_ssize_t given = nargs - 1;

  assert(name_count <= PY_CONNECT_GATE_ARGS_MAX);

  if (given > name_count) {
    return py_connect_gate_bind_error(gate, args, nargsf, kwnames);
  }

  /* bound[i] is the argument for names[i], borrowed from args or defaults */
  PyObject *bound[PY_CONNECT_GATE_ARGS_MAX];
  Py_ssize_t i = 0;

  for (; i < given; ++i) {
    bound[i] = args[i + 1];
  }

  for (; i < name_count; ++i) {
    bound[i] = NULL;
  }

  if (kwnames) {
    Py_ssize_t kw_count = PyTuple_GET_SIZE(kwnames);

    for (Py_ssize_t k = 0; k < kw_count; ++k) {
      int idx = py_connect_gate_find_name(gate, PyTuple_GET_ITEM(kwnames, k));

      if (idx < 0 || bound[idx]) {
        return py_connect_gate_bind_error(gate, args, nargsf, kwnames);
      }

      bound[idx] = args[nargs + k];
    }
  }

  if (given + (kwnames ? PyTuple_GET_SIZE(kwnames) : 0) < name_count) {
    Py_ssize_t first_default = name_count - PyTuple_GET_SIZE(gate->defaults);

    for (i = 0; i < name_count; ++i) {
      if (bound[i]) {
        continue;
      }

      if (i < first_default) {
        return py_connect_gate_bind_error(gate, args, nargsf, kwnames);
      }

      bound[i] = PyTuple_GET_ITEM(gate->defaults, i - first_default);
    }
  }

  if (!gate->qubit_count) {
    return py_connect_log_append_qubits(self, gate->gate, bound[0]);
  }

  return py_connect_log_append_multi(self, gate->gate, gate->control_count,
                                     bound, gate->qubit_count);
}

static PyObject *py_connect_gate_new(PyTypeObject *type, PyObject *args,
                                     PyObject *kwds) {
  static char *kwlist[] = {"func",        "gate",  "control_count",
                           "qubit_count", "names", "defaults",
                           NULL};
  PyObject *func, *gate_obj, *names, *defaults;
  int control_count, qubit_count;

  if (!PyArg_ParseTupleAndKeywords(
          args, kwds, "OOiiO!O!", kwlist, &func, &gate_obj, &control_count,
          &qubit_count, &PyTuple_Type, &names, &PyTuple_Type, &defaults)) {
    return NULL;
  }

  gate_t gate;

  if (py_connect_get_gate(gate_obj, &gate) < 0) {
    return NULL;
  }

  Py_ssize_t name_count = PyTuple_GET_SIZE(names);

  if (!PyCallable_Check(func)) {
    return PyErr_Format(PyExc_TypeError, "%R is not callable", func);
  }

  if (name_count < 1 || name_count > PY_CONNECT_GATE_ARGS_MAX) {
    return PyErr_Format(PyExc_ValueError,
                        "a gate takes between 1 and %d arguments, got %zd",
                        PY_CONNECT_GATE_ARGS_MAX, name_count);
  }

  for (Py_ssize_t i = 0; i < name_count; ++i) {
    if (!PyUnicode_Check(PyTuple_GET_ITEM(names, i))) {
      return PyErr_Format(PyExc_TypeError, "gate argument names must be str");
    }
  }

  if (PyTuple_GET_SIZE(defaults) > name_count) {
    return PyErr_Format(PyExc_ValueError, "more defaults than arguments");
  }

  if (qubit_count < 0 || qubit_count > name_count ||
      qubit_count > QUBIT_MAX_SIZE) {
    return PyErr_Format(PyExc_ValueError, "bad qubit count %d", qubit_count);
  }

  /* qubits have no defaults, so every gate call names all of them */
  if (name_count - PyTuple_GET_SIZE(defaults) <
      (qubit_count ? qubit_count : 1)) {
    return PyErr_Format(PyExc_ValueError, "gate qubits cannot have defaults");
  }

  if (control_count < 0 ||
      (qubit_count ? control_count >= qubit_count : control_count != 0)) {
    return PyErr_Format(PyExc_ValueError, "bad control count %d for %d qubits",
                        control_count, qubit_count);
  }

  py_connect_gate_t *self = (py_connect_gate_t *)type->tp_alloc(type, 0);

  if (!self) {
    return NULL;
  }

  self->vectorcall = (vectorcallfunc)py_connect_gate_vectorcall;
  self->func = Py_NewRef(func);
  self->names = Py_NewRef(names);
  self->defaults = Py_NewRef(defaults);
  self->dict = NULL;
  self->gate = gate;
  self->control_count = (qubit_t)control_count;
  self->qubit_count = (qubit_t)qubit_count;

  return (PyObject *)self;
}

static int py_connect_gate_traverse(py_connect_gate_t *self, visitproc visit,
                                    void *arg) {
  Py_VISIT(self->func);
  Py_VISIT(self->names);
  Py_VISIT(self->defaults);
  Py_VISIT(self->dict);
  return 0;
}

static int py_connect_gate_clear(py_connect_gate_t *self) {
  Py_CLEAR(self->func);
  Py_CLEAR(self->names);
  Py_CLEAR(self->defaults);
  Py_CLEAR(self->dict);
  return 0;
}

static void py_connect_gate_dealloc(py_connect_gate_t *self) {
  PyObject_GC_UnTrack(self);
  py_connect_gate_clear(self);
  Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *py_connect_gate_get(PyObject *self, PyObject *obj,
                                     PyObject *Py_UNUSED(type)) {
  return obj ? PyMethod_New(self, obj) : Py_NewRef(self);
}

static PyGetSetDef py_connect_gate_getset[] = {
    {"__dict__", PyObject_GenericGetDict, PyObject_GenericSetDict, NULL, NULL},
    {NULL, NULL, NULL, NULL, NULL},
};

static PyTypeObject py_connect_gate_type = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "qcpy_connect.Gate",
    .tp_doc = "Quantum gate method: logs straight into the circuit's Log.",
    .tp_basicsize = sizeof(py_connect_gate_t),
    .tp_itemsize = 0,
    .tp_flags = Py_TPFLAGS_DEFAULT | Py_TPFLAGS_HAVE_GC |
                Py_TPFLAGS_HAVE_VECTORCALL | Py_TPFLAGS_METHOD_DESCRIPTOR,
    .tp_vectorcall_offset = offsetof(py_connect_gate_t, vectorcall),
    .tp_call = PyVectorcall_Call,
    .tp_descr_get = py_connect_gate_get,
    .tp_dictoffset = offsetof(py_connect_gate_t, dict),
    .tp_new = py_connect_gate_new,
    .tp_traverse = (traverseproc)py_connect_gate_traverse,
    .tp_clear = (inquiry)py_connect_gate_clear,
    .tp_dealloc = (destructor)py_connect_gate_dealloc,
    .tp_getset = py_connect_gate_getset,
};

/* module */

static void py_connect_free_boot_args(void) {
  for (size_t i = 0; i < PY_CONNECT_BOOT_ARGS_MAX + 1; ++i) {
    free(py_connect_boot_args[i]);
    py_connect_boot_args[i] = NULL;
  }
}

static PyObject *py_connect_boot(PyObject *Py_UNUSED(module), PyObject *arg) {
  if (py_connect_booted) {
    Py_RETURN_NONE;
  }

  PyObject *seq = PySequence_Fast(arg, "boot args must be a sequence of str");

  if (!seq) {
    return NULL;
  }

  Py_ssize_t count = PySequence_Fast_GET_SIZE(seq);
  PyObject **items = PySequence_Fast_ITEMS(seq);

  if (count < PY_CONNECT_BOOT_ARGS_MIN || count > PY_CONNECT_BOOT_ARGS_MAX) {
    PyErr_Format(PyExc_ValueError, "boot needs between %d and %d args, got %zd",
                 PY_CONNECT_BOOT_ARGS_MIN, PY_CONNECT_BOOT_ARGS_MAX, count);
    Py_DECREF(seq);
    return NULL;
  }

  for (Py_ssize_t i = 0; i < count; ++i) {
    const char *str = PyUnicode_AsUTF8(items[i]);

    if (!str) {
      py_connect_free_boot_args();
      Py_DECREF(seq);
      return NULL;
    }

    py_connect_boot_args[i] = strdup(str);

    if (!py_connect_boot_args[i]) {
      py_connect_free_boot_args();
      Py_DECREF(seq);
      return PyErr_NoMemory();
    }
  }

  Py_DECREF(seq);
  py_connect_boot_args[count] = NULL;

  dock_setup_early_init(py_connect_boot_args);
  py_connect_booted = true;
  Py_RETURN_NONE;
}

static PyObject *py_connect_set_error_types(PyObject *Py_UNUSED(module),
                                            PyObject *const *args,
                                            Py_ssize_t nargs) {
  if (nargs != 2) {
    return PyErr_Format(PyExc_TypeError,
                        "set_error_types expects 2 arguments, got %zd", nargs);
  }

  for (Py_ssize_t i = 0; i < nargs; ++i) {
    if (!PyExceptionClass_Check(args[i])) {
      return PyErr_Format(PyExc_TypeError, "%R is not an exception class",
                          args[i]);
    }
  }

  Py_XSETREF(py_connect_out_of_range_error, Py_NewRef(args[0]));
  Py_XSETREF(py_connect_invalid_gate_error, Py_NewRef(args[1]));
  Py_RETURN_NONE;
}

static PyMethodDef py_connect_module_methods[] = {
    {"boot", (PyCFunction)py_connect_boot, METH_O,
     "Boots qcpy_core and quack_core, once per process."},
    {"set_error_types", (PyCFunction)(void (*)(void))py_connect_set_error_types,
     METH_FASTCALL,
     "Registers the exceptions raised for bad qubits and bad gates."},
    {NULL, NULL, 0, NULL},
};

static struct PyModuleDef py_connect_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "qcpy_connect",
    .m_doc = "qcpy's bridge from python to qcpy_core, see py_connect.h.",
    .m_size = -1,
    .m_methods = py_connect_module_methods,
};

PyMODINIT_FUNC PyInit_qcpy_connect(void) {
  if (PyType_Ready(&py_connect_log_type) < 0 ||
      PyType_Ready(&py_connect_gate_type) < 0) {
    return NULL;
  }

  PyObject *module = PyModule_Create(&py_connect_module);

  if (!module) {
    return NULL;
  }

  if (PyModule_AddObjectRef(module, "Log", (PyObject *)&py_connect_log_type) <
          0 ||
      PyModule_AddObjectRef(module, "Gate", (PyObject *)&py_connect_gate_type) <
          0 ||
      PyModule_AddIntConstant(module, "LOG_CAPACITY", DOCK_LOGGER_CAPACITY) <
          0) {
    Py_DECREF(module);
    return NULL;
  }

  if (!py_connect_out_of_range_error) {
    py_connect_out_of_range_error = Py_NewRef(PyExc_IndexError);
  }

  if (!py_connect_invalid_gate_error) {
    py_connect_invalid_gate_error = Py_NewRef(PyExc_ValueError);
  }

  return module;
}
