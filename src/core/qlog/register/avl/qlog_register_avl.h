#include <qlog.h>
#pragma once

#ifndef QLOG_REGISTER_AVL_H
#define QLOG_REGISTER_AVL_H

/*
 * AVL Tree for qlog registers, used for efficiently finding qlogs in hot path
 * of the qlog thread pool. Each node will then be cached into the LRU cache,
 * and evicted by the cache mechanisms. Each thread (for now) has their own
 * root tree, to split the partition of work from other workers.
 */

typedef struct qlog_register_node_s qlog_register_node_t;
struct qlog_register_node_s {
  qlog_t *qlog;
  qlog_register_node_t *left;
  qlog_register_node_t *right;
  int height;
};

qlog_register_node_t *qlog_register_node_find(qlog_register_node_t *root,
                                              reg_t reg);

qlog_register_node_t *qlog_register_node_init(qlog_register_node_t **root,
                                              reg_t reg, qubit_t qubits);

qlog_register_node_t *qlog_register_node_avl_remove(qlog_register_node_t **root,
                                                    reg_t reg);

#endif
