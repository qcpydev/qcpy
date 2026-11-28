#include <exporter.h>
#include <pthread.h>
#include <qcpy_error.h>
#include <qlog.h>
#include <qlog_thread_pool.h>
#include <stdlib.h>
#include <string.h>

qlog_t *qlog_init(qubit_t qubits, reg_t reg) {
  qlog_t *qlog = NULL;

  qlog = (qlog_t *)calloc(1, sizeof(qlog_t));

  QCPY_ASSERT(qlog, QCPY_ERROR_QLOG, qlog, QLOG_NULL);

  memset(qlog, 0, sizeof(qlog_t));

  qlog->qubit_count = qubits;
  qlog->graph = qlog_graph_init(qubits);
  qlog->id = reg;

  pthread_mutex_init(&qlog->backlog.lock, NULL);

  qlog_print_init(&qlog->printer, qubits);

  return qlog;
}

void qlog_delete(qlog_t *qlog) {
  assert(qlog);
  // TODO: clean this up with new data members
  free(qlog);
  qlog = NULL;
  return;
}

void qlog_clear(qlog_t *qlog) {

  assert(qlog);
  // TODO: clean this up with new data members
  qlog->entry_count = 0;

  return;
}

void qlog_append(qlog_t *qlog, block_t *block) {
  assert(qlog);
  assert(block->type == BLOCK_QLOG_ENTRY);

  qlog_entry_t *qlog_entry = qlog_entry_init(qlog->entry_count, block);

  qlog->last_entry = qlog_entry;
  qlog->qubits_used |= block->qubit_bitmask;

  qlog_add_to_backlog(qlog, block);
}

void qlog_flush_handler(qlog_t *qlog, bitmask_t work_id) {
  assert(qlog);

  // qlog_backlog_handler(qlog);
  exporter_signal_item_append(qlog, work_id);
}

void qlog_dump_content(qlog_t *qlog, bool verbose) {
  (void)base_decompress_qubit_bitpack(0, 0);
}

bool qlog_compare(qlog_t *qlog, qlog_t *to_compare) {
  if (!qlog || !to_compare) {
    return false;
  }

  if (!qlog && !to_compare) {
    return true;
  }

  if (qlog->entry_count != to_compare->entry_count) {
    return false;
  }

  return true;
}

qlog_t *qlog_combine(qlog_t *qlog, qlog_t *to_add) {
  if (!qlog && !to_add) {
    return NULL;
  }

  if (!qlog) {
    return to_add;
  }

  if (!to_add || !to_add->entry_count) {
    return qlog;
  }

  qlog->entry_count += to_add->entry_count;
  qlog->last_entry = to_add->last_entry;

  if (qlog->qubit_count < to_add->qubit_count) {
    qlog->qubit_count = to_add->qubit_count;
  }

  return qlog;
}

void qlog_print_handler(qlog_t *qlog) {
  assert(qlog);
  qlog_printer(&qlog->printer);
}

static qlog_backlog_item_t *qlog_backlog_item_init(block_t *block) {
  qlog_backlog_item_t *backlog_item =
      (qlog_backlog_item_t *)malloc(sizeof(qlog_backlog_item_t));

  assert(backlog_item);
  memset(backlog_item, 0, sizeof(qlog_backlog_item_t));

  backlog_item->block = *block;
  return backlog_item;
}

void qlog_add_to_backlog(qlog_t *qlog, block_t *block) {
  assert(qlog && block);
  qlog_backlog_item_t *backlog_item = qlog_backlog_item_init(block);
  assert(backlog_item);

  bool not_on_cleaner = false;

  pthread_mutex_lock(&qlog->backlog.lock);

  not_on_cleaner = !qlog->backlog.items;

  if (not_on_cleaner) {
    qlog->backlog.items = backlog_item;
    qlog->backlog.last = backlog_item;
  } else {
    qlog->backlog.last->next = backlog_item;
    qlog->backlog.last = backlog_item;
  }

  ++(qlog->entry_count);

  pthread_mutex_unlock(&qlog->backlog.lock);

  qlog_clean_try_send_async(qlog);
}

void qlog_backlog_item_delete(qlog_backlog_item_t *backlog_item) {
  assert(backlog_item);
  free(backlog_item);
}

void qlog_backlog_handler(qlog_t *qlog) {
  assert(qlog);

  pthread_mutex_lock(&qlog->backlog.lock);

  qlog_backlog_item_t *backlog_item = qlog->backlog.items;

  while (backlog_item) {
    block_t block = backlog_item->block;
    qlog_entry_t *qlog_entry = qlog_entry_init(qlog->entry_count, &block);

    qlog_graph_append(qlog->graph, qlog_entry);

    qlog_print_append(&qlog->printer, block.qubit_bitmask, block.target_bitmask,
                      block.gate);

    // printf("qlog: qlog->size: %p %lu\n", qlog, qlog->entry_count);

    qlog_backlog_item_t *temp = backlog_item;
    backlog_item = backlog_item->next;

    qlog_backlog_item_delete(temp);
  }

  qlog->backlog.items = NULL;
  qlog->backlog.last = NULL;

  pthread_mutex_unlock(&qlog->backlog.lock);
}
