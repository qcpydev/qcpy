#include <qlog_register_avl.h>
#include <stdlib.h>
#include <unistd.h>

#define AVL_LEFT_HEAVY (2)
#define AVL_RIGHT_HEAVY (-2)

#define MAX(l, r) ((l) < (r) ? (r) : (l))

static int qlog_register_avl_get_height(qlog_register_node_t *node) {
  if (!node) {
    return 0;
  }

  return node->height;
}

static int qlog_register_avl_get_balance(qlog_register_node_t *node) {
  assert(node);

  if (!node) {
    return 0;
  }

  return qlog_register_avl_get_height(node->left) -
         qlog_register_avl_get_height(node->right);
}

static void qlog_register_avl_update_height(qlog_register_node_t *root,
                                            qlog_register_node_t *pivot) {
  root->height = 1 + MAX(qlog_register_avl_get_height(root->left),
                         qlog_register_avl_get_height(root->right));

  pivot->height = 1 + MAX(qlog_register_avl_get_height(pivot->left),
                          qlog_register_avl_get_height(pivot->right));
}

static qlog_register_node_t *
qlog_register_avl_rotate_right(qlog_register_node_t *node) {
  assert(node);
  qlog_register_node_t *to_pivot = node->left;
  qlog_register_node_t *to_orphan = to_pivot->right;

  to_pivot->right = node;
  node->left = to_orphan;

  qlog_register_avl_update_height(node, to_pivot);
  return to_pivot;
}

static qlog_register_node_t *
qlog_register_avl_rotate_left(qlog_register_node_t *node) {
  assert(node);

  qlog_register_node_t *to_pivot = node->right;
  qlog_register_node_t *to_orphan = to_pivot->left;

  to_pivot->left = node;
  node->right = to_orphan;

  qlog_register_avl_update_height(node, to_pivot);
  return to_pivot;
}

static qlog_register_node_t *
qlog_register_avl_handle_rotation(qlog_register_node_t *node) {
  assert(node);

  node->height = 1 + MAX(qlog_register_avl_get_height(node->left),
                         qlog_register_avl_get_height(node->right));

  int balance = qlog_register_avl_get_balance(node);

  if (balance >= AVL_LEFT_HEAVY) {
    if (qlog_register_avl_get_balance(node->left) < 0) {
      node->left = qlog_register_avl_rotate_left(node->left);
    }
    return qlog_register_avl_rotate_right(node);
  }

  if (balance <= AVL_RIGHT_HEAVY) {
    if (qlog_register_avl_get_balance(node->right) > 0) {
      node->right = qlog_register_avl_rotate_right(node->right);
    }
    return qlog_register_avl_rotate_left(node);
  }

  return node;
}

static qlog_register_node_t *
qlog_register_avl_insert(qlog_register_node_t *node,
                         qlog_register_node_t *to_insert) {
  assert(to_insert);

  if (!node) {
    return to_insert;
  }

  reg_t reg = to_insert->qlog->id;
  assert(reg != node->qlog->id);

  if (reg < node->qlog->id) {
    node->left = qlog_register_avl_insert(node->left, to_insert);
  } else {
    node->right = qlog_register_avl_insert(node->right, to_insert);
  }

  return qlog_register_avl_handle_rotation(node);
}

static qlog_register_node_t *
qlog_register_node_find_int(qlog_register_node_t *node, reg_t reg) {
  qlog_register_node_t *traverse = node;

  while (traverse && traverse->qlog->id != reg) {
    if (traverse->qlog->id > reg) {
      traverse = traverse->left;
    } else {
      traverse = traverse->right;
    }
  }

  return traverse;
}

qlog_register_node_t *qlog_register_node_find(qlog_register_node_t *root,
                                              reg_t reg) {
  qlog_register_node_t *qlog_reg_node = qlog_register_node_find_int(root, reg);
  return qlog_reg_node;
}

qlog_register_node_t *qlog_register_node_init(qlog_register_node_t **root,
                                              reg_t reg, qubit_t qubits) {
  assert(root);
  assert(reg != 0);
  qlog_register_node_t *qlog_reg_node = NULL;
  qlog_reg_node =
      (qlog_register_node_t *)calloc(1, sizeof(qlog_register_node_t));
  assert(qlog_reg_node);

  qlog_reg_node->qlog = qlog_init(qubits, reg);
  assert(qlog_reg_node->qlog);

  qlog_reg_node->height = 1;
  *root = qlog_register_avl_insert(*root, qlog_reg_node);
  assert(qlog_register_node_find(*root, reg));

  return qlog_reg_node;
}

/*
 * Unlinks the smallest node of the subtree and hands it back through min,
 * returns the new (rebalanced) root of the subtree.
 */
static qlog_register_node_t *
qlog_register_avl_detach_min(qlog_register_node_t *node,
                             qlog_register_node_t **min) {
  assert(node && min);

  if (!node->left) {
    *min = node;
    return node->right;
  }

  node->left = qlog_register_avl_detach_min(node->left, min);

  return qlog_register_avl_handle_rotation(node);
}

/*
 * Nodes are relinked instead of having their contents copied over, the LRU
 * cache holds pointers to nodes so a node must keep its address for as long as
 * its qlog is registered.
 */
static qlog_register_node_t *
qlog_register_node_remove(qlog_register_node_t *root, reg_t reg,
                          qlog_t **qlog) {
  assert(qlog);

  if (!root) {
    return NULL;
  }

  if (reg < root->qlog->id) {
    root->left = qlog_register_node_remove(root->left, reg, qlog);
  } else if (reg > root->qlog->id) {
    root->right = qlog_register_node_remove(root->right, reg, qlog);
  } else {
    qlog_register_node_t *left = root->left;
    qlog_register_node_t *right = root->right;

    *qlog = root->qlog;
    free(root);

    if (!left) {
      return right;
    }

    if (!right) {
      return left;
    }

    qlog_register_node_t *successor = NULL;
    right = qlog_register_avl_detach_min(right, &successor);

    successor->left = left;
    successor->right = right;
    root = successor;
  }

  return qlog_register_avl_handle_rotation(root);
}

qlog_t *qlog_register_node_avl_remove(qlog_register_node_t **root, reg_t reg) {
  assert(root && *root);
  assert(reg != 0);
  qlog_t *qlog = NULL;

  *root = qlog_register_node_remove(*root, reg, &qlog);
  assert(!qlog_register_node_find(*root, reg));
  assert(qlog);

  return qlog;
}
