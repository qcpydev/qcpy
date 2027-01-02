#define _GNU_SOURCE
#include <block.h>
#include <exporter.h>
#include <port.h>
#include <pthread.h>
#include <qcpy_error.h>
#include <qlog_scheduler.h>
#include <qlog_thread_pool.h>
#include <stdio.h>
#include <stdlib.h>

qlog_thread_pool_t qlog_thread_pool;
bool qlog_thread_pool_open = true;

// TODO: switch to using a named pipe, so that we can inter process communicate
// instead of doing these cond waits, for now its "ok"

static void qlog_thread_pool_worker_dequeue_await(block_t *block,
                                                  uint64_t key) {
  while (block_buffer_dequeue(&block_buffer_global_queues->queues[key],
                              block) == QUEUE_STATUS_EMPTY) {
    pthread_cond_wait(&qlog_thread_pool.workers[key].cond,
                      &qlog_thread_pool.workers[key].lock);
  }
}

void *qlog_thread_pool_worker(void *thread_index) {
  uint64_t key = (uint64_t)thread_index;

  pthread_t tid = pthread_self();

  block_buffer_queue_id_t queue_id =
      block_buffer_queue_assign_tid(block_buffer_global_queues, tid, key);

  block_t block = {0};

  qlog_scheduler_local_worker_setup(tid, key, false);

  pthread_mutex_lock(&qlog_thread_pool.workers[key].lock);

  while (qlog_thread_pool_open) {
    buffer_queue_status_e status =
        block_buffer_dequeue(&block_buffer_global_queues->queues[key], &block);

    if (status == QUEUE_STATUS_EMPTY) {
      qlog_thread_pool_worker_dequeue_await(&block, key);
    }

    qlog_register_handle_input(key, &block);

    ++qlog_thread_pool.workers[key].items_processed;
  }

  pthread_mutex_unlock(&qlog_thread_pool.workers[key].lock);
  return NULL;
}
void qlog_thread_pool_init(uint64_t idx) {
  pthread_cond_init(&qlog_thread_pool.workers[idx].cond, NULL);
  pthread_mutex_init(&qlog_thread_pool.workers[idx].lock, NULL);

  pthread_create(&qlog_thread_pool.workers[idx].thread, NULL,
                 qlog_thread_pool_worker, (void *)(intptr_t)idx);
}

void qlog_thread_join(uint64_t idx) {
  pthread_join(qlog_thread_pool.workers[idx].thread, NULL);
  pthread_join(qlog_thread_pool.cleaner[idx].thread, NULL);
}

qlog_t *qlog_thread_pool_get_qlog(reg_t reg) {
  uint64_t key = reg % IMPORTER_FUNNEL;
  qlog_register_node_t *qlog_reg_buf = qlog_register_pool_find(key, reg);
  assert(qlog_reg_buf);

  return qlog_reg_buf->qlog;
}

static void *qlog_thread_pool_admin() {
  for (;;) {
    for (size_t i = 0; i < BLOCK_QUEUES_TOTAL; ++i) {
      block_buffer_queue_t *block_buffer_queue =
          &block_buffer_global_queues->queues[i];
      size_t head =
          atomic_load_explicit(&block_buffer_queue->head, memory_order_relaxed);

      if (head != atomic_load_explicit(&block_buffer_queue->tail,
                                       memory_order_acquire)) {
        if (pthread_mutex_trylock(&qlog_thread_pool.workers[i].lock) == 0) {
          pthread_cond_signal(&qlog_thread_pool.workers[i].cond);
          pthread_mutex_unlock(&qlog_thread_pool.workers[i].lock);
        }
      }
    }

    usleep(BLOCK_FULL_SLEEP);
  }

  return NULL;
}

void qlog_thread_pool_admin_start() {
  pthread_create(&qlog_thread_pool.admin, NULL, qlog_thread_pool_admin, NULL);
}

static void qlog_thread_pool_cleaner_await_work(size_t key) {
  assert(key < IMPORTER_FUNNEL);

  while (!qlog_thread_pool.cleaner[key].queue.items) {
    pthread_cond_wait(&qlog_thread_pool.cleaner[key].cond,
                      &qlog_thread_pool.cleaner[key].lock);
  }
}

static void qlog_clean_item_delete(qlog_clean_item_t *qlog_clean) {
  assert(qlog_clean && qlog_clean->qlog);
  free(qlog_clean);
}

static void *qlog_thread_pool_cleaner(void *idx) {
  size_t key = (size_t)idx;

  pthread_t tid = pthread_self();

  qlog_scheduler_local_worker_setup(tid, key, true);
  qlog_clean_item_t *qlog_cleaner = NULL;

  while (qlog_thread_pool_open) {
    pthread_mutex_lock(&qlog_thread_pool.cleaner[key].lock);

    if (qlog_thread_pool.cleaner[key].queue.current_items == 0) {
      qlog_thread_pool_cleaner_await_work(key);
    }

    assert(qlog_thread_pool.cleaner[key].queue.current_items != 0);

    qlog_cleaner = qlog_thread_pool.cleaner[key].queue.items;

    qlog_thread_pool.cleaner[key].queue.items =
        qlog_thread_pool.cleaner[key].queue.items->next;

    qlog_thread_pool.cleaner[key].queue.current_items -= 1;

    if (qlog_thread_pool.cleaner[key].queue.current_items == 0) {
      qlog_thread_pool.cleaner[key].queue.items = NULL;
      qlog_thread_pool.cleaner[key].queue.last = NULL;
    }

    pthread_mutex_unlock(&qlog_thread_pool.cleaner[key].lock);

    if (qlog_cleaner->delete) {
      // qlog may be freed here, do not touch it afterwards
      qlog_delete_handler(qlog_cleaner->qlog);
      free(qlog_cleaner);
      qlog_cleaner = NULL;
      continue;
    }

    qlog_backlog_handler(qlog_cleaner->qlog);

    if (qlog_cleaner->qlog->entry_count % QUBIT_MAX_SIZE == 0 &&
        qlog_cleaner->qlog->entry_count != 0) {
      // qlog_flush_handler(qlog_cleaner->qlog, 100);
    }

    free(qlog_cleaner);
    qlog_cleaner = NULL;
  }

  return NULL;
}

void qlog_thread_pool_cleaners_init() {
  for (size_t i = 0; i < BLOCK_QUEUES_TOTAL; ++i) {
    pthread_cond_init(&qlog_thread_pool.cleaner[i].cond, NULL);
    pthread_mutex_init(&qlog_thread_pool.cleaner[i].lock, NULL);

    pthread_create(&qlog_thread_pool.cleaner[i].thread, NULL,
                   qlog_thread_pool_cleaner, (void *)i);
  }
}

qlog_clean_item_t *qlog_clean_item_init(qlog_t *qlog) {
  assert(qlog);

  qlog_clean_item_t *qlog_clean_item =
      (qlog_clean_item_t *)calloc(1, sizeof(qlog_clean_item_t));

  assert(qlog_clean_item);

  qlog_clean_item->qlog = qlog;
  assert(&qlog->backlog);
  return qlog_clean_item;
}

static void qlog_clean_append(qlog_clean_item_t *qlog_clean_item, size_t key,
                              qlog_t *qlog) {
  assert(key < IMPORTER_FUNNEL && qlog);

  assert(qlog_clean_item);

  if (!qlog_thread_pool.cleaner[key].queue.items) {
    assert(!qlog_thread_pool.cleaner[key].queue.last);
    qlog_thread_pool.cleaner[key].queue.items = qlog_clean_item;
    qlog_thread_pool.cleaner[key].queue.last = qlog_clean_item;
  } else {
    assert(qlog_thread_pool.cleaner[key].queue.last);
    qlog_thread_pool.cleaner[key].queue.last->next = qlog_clean_item;
    qlog_thread_pool.cleaner[key].queue.last = qlog_clean_item;
  }

  qlog_thread_pool.cleaner[key].queue.current_items += 1;
}

static void qlog_clean_send_async_int(qlog_t *qlog, bool delete) {
  assert(qlog);

  size_t key = qlog->id % IMPORTER_FUNNEL;
  assert(key < IMPORTER_FUNNEL);

  qlog_clean_item_t *qlog_clean_item = qlog_clean_item_init(qlog);
  qlog_clean_item->delete = delete;

  pthread_mutex_lock(&qlog_thread_pool.cleaner[key].lock);

  qlog_clean_append(qlog_clean_item, key, qlog);
  pthread_cond_signal(&qlog_thread_pool.cleaner[key].cond);

  pthread_mutex_unlock(&qlog_thread_pool.cleaner[key].lock);
}

void qlog_clean_send_async(qlog_t *qlog) {
  assert(qlog);
  qlog_clean_send_async_int(qlog, false);
}

void qlog_clean_send_delete_async(qlog_t *qlog) {
  assert(qlog);
  qlog_clean_send_async_int(qlog, true);
}
