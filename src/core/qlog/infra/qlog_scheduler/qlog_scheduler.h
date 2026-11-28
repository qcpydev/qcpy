#define _GNU_SOURCE
#include <block.h>
#include <pthread.h>
#include <qlog_thread_pool.h>
#include <sched.h>
#include <stdint.h>

#pragma once
#ifndef QLOG_SCHEDULER_H
#define QLOG_SCHEDULER_H

/*
 * qlog scheduler will consider the priority of threads,
 */

typedef struct qlog_sched_policy_s {
  struct sched_param params[IMPORTER_FUNNEL];
  pthread_attr_t attributes[IMPORTER_FUNNEL];
  int policy;
  bool can_modify_scheduler;
} qlog_sched_policy_t;

typedef struct qlog_sched_cpu_affi_s {
  cpu_set_t cpu_set[IMPORTER_FUNNEL];
  int cpu_affi[IMPORTER_FUNNEL];
} qlog_sched_cpu_affi_t;

typedef struct qlog_scheduler_s {
  qlog_sched_cpu_affi_t cpu_affi;
  qlog_sched_policy_t policy;
} qlog_scheduler_t;

extern qlog_scheduler_t qlog_scheduler;

void qlog_scheduler_set_cpu_affis();

void qlog_scheduler_local_worker_setup(pthread_t tid, size_t key,
                                       bool is_background);

#endif /* QLOG_SCHEDULER_H  */
