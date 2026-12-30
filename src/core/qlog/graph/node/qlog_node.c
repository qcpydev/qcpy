#include <assert.h>
#include <qlog_node.h>
#include <stdlib.h>
#include <string.h>

qlog_node_t *qlog_node_internal_init(qlog_entry_t *qlog_entry, uint64_t id,
                                     qubit_t qubit, bool optimize_node) {
  assert(qlog_entry);

  qlog_node_t *qlog_node = (qlog_node_t *)calloc(1, sizeof(qlog_node_t));
  assert(qlog_node);
  qlog_node->qlog_entry = *qlog_entry;
  qlog_node->id = id;
  qlog_node->qubit = qubit;
  qlog_node->optimize_node = optimize_node;

  return qlog_node;
}

qlog_node_t *qlog_node_init(block_t *block, uint64_t id, qubit_t qubit,
                            bool optimize_node) {
  qlog_node_t *qlog_node = (qlog_node_t *)calloc(1, sizeof(qlog_node_t));
  assert(qlog_node);

  qlog_entry_init(&qlog_node->qlog_entry, id, block);

  qlog_node->id = id;
  qlog_node->qubit = qubit;
  qlog_node->optimize_node = optimize_node;

  return qlog_node;
}

void qlog_node_delete(qlog_node_t *qlog_node) {
  assert(qlog_node);
  qlog_node_t *qlog_node_up = qlog_node->up;
  qlog_node_t *qlog_node_down = qlog_node->down;
  qlog_node_t *temp_delete = NULL;

  while (qlog_node_up || qlog_node_down) {
    if (qlog_node_up) {
      temp_delete = qlog_node_up;
      qlog_node_up = qlog_node_up->up;
      free(temp_delete);
    }
    if (qlog_node_down) {
      temp_delete = qlog_node_down;
      qlog_node_down = qlog_node_down->down;
      free(temp_delete);
    }
  }

  free(qlog_node);
  qlog_node = NULL;
}
