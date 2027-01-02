#include <qlog_entry.h>
#include <qlog_node.h>
#include <stdint.h>

#pragma once
#ifndef QLOG_GRAPH_H
#define QLOG_GRAPH_H

/*
 * qlog graph is a 2D quantum circuit structure stored inside of a qlog that is
 * made up of qlog nodes. This structure will be sent over to quack when deemed
 * ready/compressed/etc. The optimization engine will interact with this
 * structure. Each time that we optimize, we want to update the checkpoint,
 * which will be ignored whenever the user requests the state of the quantum
 * circuit.
 */

typedef struct qlog_graph_s {
  uint64_t node_count;
  uint64_t total_node_count;
  uint64_t total_nodes_removed;
  qlog_node_t **nodes;
  qlog_node_t **nodes_last;
  qubit_t size;
  bool checkpointed;
} qlog_graph_t;

qlog_graph_t *qlog_graph_init(qubit_t size);

void qlog_graph_append(qlog_graph_t *qlog_graph, block_t *block);

void qlog_graph_delete_node(qlog_node_t **qlog_node, uint16_t idx);

void qlog_graph_update_checkpoint(qlog_graph_t *qlog_graph);

void qlog_graph_get_batch(qlog_node_t **qlog_nodes, uint32_t size);

void qlog_graph_insert(qlog_graph_t *qlog_graph, qlog_node_t *qlog_node,
                       qlog_entry_t *qlog_entry);

void qlog_graph_flush(qlog_graph_t *qlog_graph);

bool qlog_graph_delete_handler(qlog_graph_t *qlog_graph);

void qlog_graph_delete(qlog_graph_t *qlog_graph);
#endif
