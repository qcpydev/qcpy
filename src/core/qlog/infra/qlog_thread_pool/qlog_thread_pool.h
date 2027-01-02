#include <pthread.h>
#include <qlog_register.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#pragma once
#ifndef QLOG_THREAD_POOL_H
#define QLOG_THREAD_POOL_H

/*
 * qlog thread pool is designed to handle distribution of work by "cleaning" new
 * entries in each new batch of qlog entries. qlog thread pool execution and
 * weighting will be organized by qlog scheduler. Once when the thread has
 * cleaned the new entries, it will then pass this work onto the optimize thread
 * pool, which will then determine if the new batch of work can be well,
 * optimized, to reduce redundant work.
 * */

typedef enum : uint8_t {
  QLOG_PROCESS_EMPTY,
  QLOG_PROCESS_START,
  QLOG_PROCESS_APPENDING,
  QLOG_PROCESS_READY,
  QLOG_PROCESS_DONE,
  QLOG_PROCESS_MAX
} qlog_process_state_e;

typedef struct qlog_worker_s {
  pthread_t thread;
  pthread_cond_t cond;
  pthread_mutex_t lock;
  size_t items_processed;
  qlog_process_state_e state;
} qlog_worker_t;

typedef struct qlog_clean_item_t qlog_clean_item_t;

struct qlog_clean_item_t {
  qlog_clean_item_t *next;
  bool delete;
  qlog_t *qlog;
};

typedef struct qlog_cleaner_queue_s {
  qlog_clean_item_t *items;
  qlog_clean_item_t *last;
  size_t current_items;
} qlog_cleaner_queue_t;

typedef struct qlog_bg_cleaner_s {
  pthread_t thread;
  pthread_cond_t cond;
  pthread_mutex_t lock;
  qlog_cleaner_queue_t queue;
  size_t items_cleaned;
} qlog_bg_cleaner_t;

qlog_clean_item_t *qlog_clean_item_init(qlog_t *qlog);

void qlog_clean_send_async(qlog_t *qlog);

typedef struct qlog_thread_pool_s {
  qlog_worker_t workers[IMPORTER_FUNNEL];
  qlog_bg_cleaner_t cleaner[IMPORTER_FUNNEL];
  pthread_t admin;
} qlog_thread_pool_t;

extern qlog_thread_pool_t qlog_thread_pool;

void qlog_thread_pool_init(uint64_t idx);
void *qlog_thread_pool_worker(void *thread_index);
void qlog_thread_pool_signal_worker(uint64_t key);
void qlog_thread_pool_await();
qlog_t *qlog_thread_pool_get_qlog(reg_t reg);
void qlog_thread_pool_reset_current();
void qlog_thread_join(uint64_t idx);
void qlog_thread_pool_admin_start();

void qlog_thread_pool_cleaners_init();

void qlog_clean_try_send_async(qlog_t *qlog);

void qlog_clean_send_delete_async(qlog_t *qlog);

#endif
