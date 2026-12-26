#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <dock.h>
#include <dock_logger.h>
#include <stdbool.h>

#pragma once
#ifndef PY_CONNECT_H
#define PY_CONNECT_H

/*
 * py_connect is the CPython extension module qcpy_connect. It replaces the
 * ctypes bridge: python imports qcpy_connect like any other module and calls
 * straight into C, with no ctypes argument conversion per call.
 *
 * Import:
 *   PyInit_qcpy_connect is the one symbol CPython looks up when it imports
 *   the shared library, and it runs once per process (CPython keeps the
 *   module in sys.modules afterwards). It only builds the module object. It
 *   does not open shared memory or start any process; that is boot's job.
 *
 * Module functions:
 *   boot(args)
 *     Boots qcpy_core and quack_core through dock_setup_early_init. args is a
 *     sequence of str laid out as boot_args_e (core exec, quack exec, quack
 *     gpu exec, gpu enabled, ...). The strings are copied and kept for the
 *     life of the process, because dock keeps pointers to them. Only the
 *     first call boots, every later call returns without doing anything, so
 *     the shared memory and child processes exist once per python process.
 *
 *   set_error_types(out_of_range, invalid_gate_insert)
 *     Registers the python exception classes py_connect raises for a bad
 *     qubit and for a bad gate (qcpy's OutOfRangeError and
 *     InvalidGateInsertError). Until it is called IndexError and ValueError
 *     are used.
 *
 * Log type (qcpy_connect.Log):
 *   Log wraps one dock_logger_t. QuantumCircuit subclasses it, so every
 *   quantum circuit carries its own page aligned array of
 *   DOCK_LOGGER_CAPACITY blocks inside the python object itself.
 *
 *   Log(qubits)
 *     Asks qcpy_core for a new quantum circuit with dock_create_qc, and
 *     initializes the logger with the reg it hands back. boot must have run.
 *     Calling __init__ again flushes and frees the old log first.
 *
 *   _add_qubits(gate, qubits_to_apply)
 *     The single qubit gate path (qc.h(0), qc.x([0, 1, 2]), ...). Logs one
 *     block per qubit. qubits_to_apply is an int (or anything with
 *     __index__) or an iterable of them. A 1d buffer of native integers
 *     (numpy array, array.array, memoryview) is read directly, without a
 *     python object per qubit; any other buffer takes the iterable path.
 *     Every qubit is checked before any block is logged, so a bad qubit logs
 *     nothing.
 *
 *   _add_multi(gate, control_count, qubits)
 *     The multi qubit gate path (qc.cx(0, 1), qc.ccx(0, 1, 2), ...). Logs
 *     one block acting on every qubit in qubits. The first control_count
 *     qubits are the controls and the rest are the targets. Qubits must be
 *     distinct.
 *
 *   _flush()
 *     Sends every logged block to qcpy_core (dock_logger_flush).
 *
 *   _state() / _print()
 *     Flush, then request the state or the print of the quantum circuit
 *     (dock_get_qc_state / dock_get_qc_print). The flush comes first so the
 *     request lands on the queue behind every gate logged before it.
 *
 *   reg, log_used, log_capacity
 *     Read only: the circuit's reg, how many blocks are waiting, and how many
 *     fit before the log flushes itself.
 *
 *   Freeing the object flushes whatever is still logged and frees the array.
 *
 * Gate type (qcpy_connect.Gate):
 *   What the @qubit_gate / @multi_qubit_gate decorators return in place of
 *   the gate method. It is a method descriptor with a vectorcall entry, so
 *   qc.h(0) is called as gate(qc, 0) straight from the interpreter: no python
 *   frame, no bound method object, no argument tuple. The gate id, control
 *   count and qubit count are fixed when the class body runs.
 *
 *   Gate(func, gate, control_count, qubit_count, names, defaults)
 *     func           the decorated method. Kept for help() / signature
 *                    (functools.update_wrapper copies its name and doc onto
 *                    the Gate) and to raise the right TypeError on bad args.
 *     gate           the gate id.
 *     control_count  the first control_count qubits are the controls.
 *     qubit_count    0 for a single qubit gate, whose first argument is
 *                    qubits_to_apply (int or iterable, see _add_qubits).
 *                    Otherwise the gate's first qubit_count arguments are its
 *                    qubits (see _add_multi).
 *     names          the method's argument names after self, at most
 *                    PY_CONNECT_GATE_ARGS_MAX.
 *     defaults       defaults of the trailing arguments (func.__defaults__).
 *                    Qubits never have defaults.
 *
 *   A call binds positional and keyword arguments to names itself, filling
 *   the rest from defaults. Arguments past the qubits (theta, ...) are
 *   accepted and not sent yet, as blocks carry no params so far. If the
 *   arguments do not bind (too many, unknown or repeated keyword, missing
 *   qubit) func is called with them, so python raises the TypeError its
 *   signature gives.
 *
 *   qc.h as an attribute, without a call, is an ordinary bound method.
 *
 * Checking:
 *   Anything a user can get wrong (out of range or repeated qubits, a bad
 *   gate, a wrong argument type, using a Log whose __init__ never ran) is
 *   raised as a python exception here, before the dock logger is touched.
 *   The dock logger asserts the rest, and checks every block in DEBUG builds.
 *   Helpers that can raise return 0, or -1 with the python error set, as the
 *   CPython API does; everything else is void.
 *
 * Threading:
 *   Every entry point runs holding the GIL, and never releases it while
 *   logging or enqueuing. That keeps a Log's array from being used by two
 *   threads at once, and keeps block_enqueue (one producer per buffer queue)
 *   from being entered by two threads.
 */

#define PY_CONNECT_BOOT_ARGS_MIN (QCPY_BOOTARG_IS_GPU_ENABLED + 1)
#define PY_CONNECT_BOOT_ARGS_MAX 16

#define PY_CONNECT_GATE_ARGS_MAX 8

typedef struct py_connect_gate_s {
  PyObject_HEAD
  vectorcallfunc vectorcall;
  PyObject *func;     // decorated method: help(), TypeError on bad args
  PyObject *names;    // tuple of argument names after self
  PyObject *defaults; // tuple of defaults for the trailing names
  PyObject *dict;     // name / doc copied by functools.update_wrapper
  gate_t gate;
  qubit_t control_count;
  qubit_t qubit_count; // 0: single qubit gate taking qubits_to_apply
} py_connect_gate_t;

typedef struct py_connect_log_s {
  PyObject_HEAD
  dock_logger_t dock_logger;
} py_connect_log_t;

PyMODINIT_FUNC PyInit_qcpy_connect(void);

#endif // PY_CONNECT_H
