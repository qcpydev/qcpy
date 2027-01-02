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

  qlog->qubit_count = qubits;

  qlog->graph = qlog_graph_init(qubits);
  assert(qlog->graph);

  // qlog_print_init(&qlog->printer, qubits);

  qlog->id = reg;

  pthread_mutex_init(&qlog->backlog.lock, NULL);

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

  qlog->qubits_used |= block->qubit_bitmask;

  qlog_add_to_backlog(qlog, block);
}

void qlog_flush_handler(qlog_t *qlog, bitmask_t work_id) {
  assert(qlog);

  pthread_mutex_lock(&qlog->backlog.lock);
  ++qlog->pending_exports;
  pthread_mutex_unlock(&qlog->backlog.lock);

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
  qlog->last_entry_id = to_add->last_entry_id;

  if (qlog->qubit_count < to_add->qubit_count) {
    qlog->qubit_count = to_add->qubit_count;
  }

  return qlog;
}

void qlog_print_handler(qlog_t *qlog) {
  assert(qlog);
  // qlog_printer(&qlog->printer);
}

static qlog_backlog_item_t *qlog_backlog_item_init(block_t *block) {
  qlog_backlog_item_t *backlog_item =
      (qlog_backlog_item_t *)calloc(1, sizeof(qlog_backlog_item_t));

  assert(backlog_item);

  backlog_item->block = *block;
  return backlog_item;
}

void qlog_add_to_backlog(qlog_t *qlog, block_t *block) {
  assert(qlog && block);
  qlog_backlog_item_t *backlog_item = qlog_backlog_item_init(block);
  assert(backlog_item);

  bool not_on_cleaner = false;
  pthread_mutex_lock(&qlog->backlog.lock);

  bool empty = qlog->backlog.count == 0;

  if (empty) {
    assert(!qlog->backlog.items && !qlog->backlog.last);
    qlog->backlog.items = backlog_item;
    qlog->backlog.last = backlog_item;
  } else {
    qlog->backlog.last->next = backlog_item;
    qlog->backlog.last = backlog_item;
  }

  ++qlog->entry_count;
  ++qlog->last_entry_id;
  ++qlog->backlog.count;

  backlog_item->block = *block;
  assert(qlog->backlog.count > 0 && qlog->backlog.items && qlog->backlog.last);

  pthread_mutex_unlock(&qlog->backlog.lock);

  if (qlog->backlog.count >= QUBIT_MAX_SIZE) {
    qlog_clean_send_async(qlog);
  }
}

void qlog_backlog_item_delete(qlog_backlog_item_t *backlog_item) {
  assert(backlog_item);
  free(backlog_item);
}

void qlog_backlog_handler_int(qlog_t *qlog) {
  qlog_backlog_item_t *backlog_item = qlog->backlog.items;
  size_t *items_in_backlog = &qlog->backlog.count;

  if (*items_in_backlog == 0) {
    assert(!qlog->backlog.items && !qlog->backlog.last);
    return;
  }

  qlog_backlog_item_t *temp = NULL;
  qlog_entry_t *qlog_entry = NULL;

  while (*items_in_backlog > 0) {
    block_t *block = &backlog_item->block;

    qlog_graph_append(qlog->graph, block);
    // qlog_print_append(&qlog->printer, block->qubit_bitmask,
    //                 block->target_bitmask, block->gate);

    *items_in_backlog -= 1;

    temp = backlog_item;
    backlog_item = backlog_item->next;

    qlog_backlog_item_delete(temp);
    // printf("qlog: %p, qlog_count: %lu\n", qlog, qlog->entry_count);
  }

  qlog->last_entry_id = qlog->entry_count;

  assert(*items_in_backlog == 0);

  qlog->backlog.items = NULL;
  qlog->backlog.last = NULL;
}

void qlog_backlog_handler(qlog_t *qlog) {
  assert(qlog);

  pthread_mutex_lock(&qlog->backlog.lock);
  qlog_backlog_handler_int(qlog);
  pthread_mutex_unlock(&qlog->backlog.lock);
}

static bool qlog_delete_backlog_handler(qlog_t *qlog) {
  assert(qlog);
  size_t items_deleted = 0;

  qlog_backlog_item_t *qlog_backlog = qlog->backlog.items;
  qlog_backlog_item_t *item_to_remove = NULL;

  while (qlog_backlog && items_deleted < QLOG_DELETE_BATCH) {
    item_to_remove = qlog_backlog;
    qlog_backlog = qlog_backlog->next;
    qlog_backlog_item_delete(item_to_remove);
    --qlog->backlog.count;
    ++items_deleted;
  }

  qlog->backlog.items = qlog_backlog;
  if (!qlog_backlog) {
    qlog->backlog.last = NULL;
  }

  return qlog->backlog.count == 0;
}

static bool qlog_delete_structures(qlog_t *qlog) {
  return qlog_delete_backlog_handler(qlog) &&
         qlog_graph_delete_handler(qlog->graph);
}

void qlog_delete_handler(qlog_t *qlog) {
  assert(qlog);
  bool ok_to_delete = false;

  pthread_mutex_lock(&qlog->backlog.lock);

  if (qlog->pending_exports > 0) {
    // exporter still has this qlog queued, it sends the delete back once done
    qlog->delete_pending = true;
    pthread_mutex_unlock(&qlog->backlog.lock);
    return;
  }

  ok_to_delete = qlog_delete_structures(qlog);
  pthread_mutex_unlock(&qlog->backlog.lock);

  if (ok_to_delete) {
    pthread_mutex_destroy(&qlog->backlog.lock);
    qlog_graph_delete(qlog->graph);
    free(qlog);
    return;
  }

  qlog_clean_send_delete_async(qlog);
}

void qlog_delete_send_async(qlog_t *qlog) {
  assert(qlog);
  qlog_clean_send_delete_async(qlog);
}
