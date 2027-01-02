#include <assert.h>
#include <exporter.h>
#include <exporter_migrate.h>
#include <port.h>
#include <pthread.h>
#include <qlog_infra.h>
#include <qlog_optimize.h>
#include <semaphore.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

exporter_signal_t exporter_signal;

void exporter_flush_init() {
  pthread_mutex_init(&exporter_signal.lock, NULL);
  pthread_cond_init(&exporter_signal.cond, NULL);
}

export_t *exporter_init(int exporter_memfd, int exporter_migrate_memfd) {
  assert(exporter_memfd != -1);

  export_t *exporter = mmap(NULL, sizeof(export_t), PROT_READ | PROT_WRITE,
                            MAP_SHARED, exporter_memfd, 0);

  assert(open != MAP_FAILED);

  exporter_migrate_init(exporter_migrate_memfd);

  assert(!atomic_load_explicit(&exporter->export_ready, memory_order_acquire));
  atomic_store_explicit(&exporter->export_ready, true, memory_order_release);

  return exporter;
}

void exporter_process(qlog_t *qlog) {
  assert(qlog);

  pthread_mutex_lock(&qlog->backlog.lock);

  qlog_backlog_handler_int(qlog);

  // printf("hello from exporter! %p, %lu\n", qlog, qlog->graph->node_count);

  qlog_graph_t *qlog_graph = qlog->graph;
  assert(qlog_graph);

  exporter_migrate->qubits_used = qlog->qubits_used;
  exporter_migrate->last_entry_id = qlog->last_entry_id;
  exporter_migrate->qlog_id = qlog->id;

  qlog_optimize(qlog_graph, true);

  exporter_migrate_fill_queue(qlog_graph->nodes, qlog_graph->size);

  memset(qlog_graph->nodes, 0, sizeof(qlog_node_t *) * qlog_graph->size);
  memset(qlog_graph->nodes_last, 0, sizeof(qlog_node_t *) * qlog_graph->size);
  qlog_graph->node_count = 0;
  qlog->last_entry_id = 0;

  assert(qlog->pending_exports > 0);
  --qlog->pending_exports;
  bool resume_delete = qlog->delete_pending && qlog->pending_exports == 0;

  pthread_mutex_unlock(&qlog->backlog.lock);

  // without a pending delete, qlog could already be freed by the cleaner here
  if (resume_delete) {
    qlog_delete_send_async(qlog);
  }
}

exporter_signal_item_t *exporter_signal_item_init(qlog_t *qlog) {
  assert(qlog);
  exporter_signal_item_t *sig_item;

  sig_item = (exporter_signal_item_t *)malloc(sizeof(exporter_signal_item_t));
  assert(sig_item);

  memset(sig_item, 0, sizeof(exporter_signal_item_t));

  sig_item->qlog = qlog;
  return sig_item;
}

void exporter_signal_item_delete(exporter_signal_item_t *sig_item) {
  assert(sig_item);
  free(sig_item);

  sig_item = NULL;
}

qlog_t *exporter_signal_item_dequeue(bitmask_t *work_id) {
  assert(exporter_signal.items);
  exporter_signal_item_t *sig_item = exporter_signal.items;

  qlog_t *qlog = sig_item->qlog;

  *work_id = sig_item->work_id;
  assert(*work_id != 0);

  exporter_signal.items = exporter_signal.items->next;

  if (!exporter_signal.items) {
    exporter_signal.last = NULL;
  }

  exporter_signal_item_delete(sig_item);

  exporter_signal.count--;
  return qlog;
}

void exporter_signal_item_append(qlog_t *qlog, bitmask_t work_id) {
  assert(qlog);
  exporter_signal_item_t *sig_item = exporter_signal_item_init(qlog);
  sig_item->work_id = work_id;

  assert(sig_item);

  pthread_mutex_lock(&exporter_signal.lock);

  if (!exporter_signal.items) {
    exporter_signal.items = sig_item;
    exporter_signal.last = sig_item;
  } else {
    exporter_signal.last->next = sig_item;
    exporter_signal.last = exporter_signal.last->next;
  }

  exporter_signal.count++;

  pthread_cond_signal(&exporter_signal.cond);
  pthread_mutex_unlock(&exporter_signal.lock);
}
