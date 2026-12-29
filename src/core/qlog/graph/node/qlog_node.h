#include <qlog_entry.h>

#pragma once
#ifndef QLOG_NODE_H
#define QLOG_NODE_H

/*
 * qlog nodes make up a qlog graph
 */
#define DUMMY_NODE_ID (0)
typedef struct qlog_node_t qlog_node_t;
struct qlog_node_t {
  qlog_entry_t qlog_entry;
  qlog_node_t *next;
  qlog_node_t *prev;
  qlog_node_t *up;
  qlog_node_t *down;
  uint64_t id;
  qubit_t qubit;
  bool optimize_node;
};

qlog_node_t *qlog_node_init(block_t *block, uint64_t id, qubit_t qubit,
                            bool optimize_node);
void qlog_node_delete(qlog_node_t *qlog_node);

#endif
