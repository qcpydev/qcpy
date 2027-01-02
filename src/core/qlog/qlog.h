#include <assert.h>
#include <base.h>
#include <block.h>
#include <qlog_entry.h>
#include <qlog_graph.h>
#include <qlog_print.h>
#include <stdbool.h>
#include <stdint.h>

#pragma once
#ifndef QLOG_H
#define QLOG_H

/*
 * qlog is designed to keep track of user's inputs for optimization and
 * organization.
 */

#define QLOG_DELETE_BATCH (64)
typedef struct qlog_backlog_item_t qlog_backlog_item_t;
struct qlog_backlog_item_t {
  qlog_backlog_item_t *next;
  block_t block;
};

typedef struct qlog_backlog_s {
  pthread_mutex_t lock;
  size_t count;
  qlog_backlog_item_t *items;
  qlog_backlog_item_t *last;
} qlog_backlog_t;

typedef struct qlog_t {
  qlog_backlog_t backlog;     // for qlog cleaner to handle
  size_t entry_count;         // number of entries in qlog
  bitmask_t qubits_used;      // bitmask of qubits used
  uint64_t last_entry_id;     // last inserted entry
  size_t entries_since_flush; // Number of entries before flush
  qlog_graph_t *graph;        // quantum circuit layout
  reg_t id;                   // id from the qlog_register
  qubit_t qubit_count;        // number of qubits
  bool was_dispatched;        // dispatched to be handled by quack
  size_t pending_exports;     // flushes exporter still holds (backlog.lock)
  bool delete_pending;        // exporter resumes the delete (backlog.lock)
} qlog_t;

typedef enum {
  QLOG_NULL,
  QLOG_BAD_ENTRY,
  QLOG_CORRUPT,
  QLOG_OPTIMIZE_FAILED,
  QLOG_BAD_SIZING,
  QLOG_DELETE_FAILED
} qlog_error_e;

qlog_t *qlog_init(uint8_t qubits, reg_t reg);
void qlog_delete(qlog_t *qlog);
void qlog_append(qlog_t *qlog, block_t *block);
bool qlog_append_entry(qlog_t *qlog, qlog_entry_t *qlog_entry);
void qlog_clear(qlog_t *qlog);
void qlog_dump_content(qlog_t *qlog, bool verbose);
bool qlog_compare(qlog_t *qlog, qlog_t *qlog_q);
qlog_t *qlog_combine(qlog_t *qlog, qlog_t *to_combine);
void qlog_flush_handler(qlog_t *qlog, bitmask_t work_id);
void qlog_handle_flush_aftermath(qlog_t *qlog);
void qlog_print_handler(qlog_t *qlog);

void qlog_backlog_item_delete(qlog_backlog_item_t *backlog_item);
void qlog_add_to_backlog(qlog_t *qlog, block_t *block);
void qlog_backlog_handler(qlog_t *qlog);
void qlog_backlog_handler_int(qlog_t *qlog);
void qlog_delete_send_async(qlog_t *qlog);
void qlog_delete_handler(qlog_t *qlog);

#endif
