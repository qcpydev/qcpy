#define _GNU_SOURCE
#include <assert.h>
#include <qcpy_error.h>
#include <qlog_scheduler.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

qlog_scheduler_t qlog_scheduler;

#define QLOG_SCHED_WORKER_THREAD -20
#define QLOG_SCHED_BACKGROUND_THREAD -10

void qlog_scheduler_set_cpu_affis() {
  size_t num_cpus = sysconf(_SC_NPROCESSORS_ONLN);
  assert(num_cpus != 0);

  for (size_t i = 0, cpu = 0; i < IMPORTER_FUNNEL; ++i, ++cpu) {
    CPU_ZERO(&qlog_scheduler.cpu_affi.cpu_set[i]);

    qlog_scheduler.cpu_affi.cpu_affi[i] = cpu % num_cpus;

    CPU_SET(qlog_scheduler.cpu_affi.cpu_affi[i],
            &qlog_scheduler.cpu_affi.cpu_set[i]);
  }
}

static void qlog_scheduler_assign_cpu_affi(pthread_t tid, size_t key) {
  assert(tid && key < IMPORTER_FUNNEL);

  int res_assign_affi = pthread_setaffinity_np(
      tid, sizeof(cpu_set_t), &qlog_scheduler.cpu_affi.cpu_set[key]);

  if (res_assign_affi != 0) {
    perror("set up affi failed");
    assert(0);
  }
}

static void qlog_scheduler_set_sched_priority(pthread_t tid, size_t key,
                                              bool is_background) {
  assert(tid && key < IMPORTER_FUNNEL);

  int sched_pri =
      is_background ? QLOG_SCHED_BACKGROUND_THREAD : QLOG_SCHED_WORKER_THREAD;

  int ret_val = setpriority(PRIO_PROCESS, tid, sched_pri);

  assert(ret_val != 0);
  assert(getpriority(PRIO_PROCESS, tid) == -1);
}

void qlog_scheduler_local_worker_setup(pthread_t tid, size_t key,
                                       bool is_background) {
  assert(tid && key < IMPORTER_FUNNEL);
  qlog_scheduler_assign_cpu_affi(tid, key);
  qlog_scheduler_set_sched_priority(tid, key, is_background);
}
