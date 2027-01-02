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

  node->height = 1 + MAX(qlog_register_avl_get_height(node->left),
                         qlog_register_avl_get_height(node->right));

  int balance = qlog_register_avl_get_balance(node);

  if (balance >= AVL_LEFT_HEAVY) {
    if (reg > node->left->qlog->id) {
      node->left = qlog_register_avl_rotate_left(node->left);
    }
    return qlog_register_avl_rotate_right(node);
  }

  if (balance <= AVL_RIGHT_HEAVY) {
    if (reg < node->right->qlog->id) {
      node->right = qlog_register_avl_rotate_right(node->right);
    }
    return qlog_register_avl_rotate_left(node);
  }

  return node;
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
  assert(root);
  qlog_register_node_t *qlog_reg_node = qlog_register_node_find_int(root, reg);
  return qlog_reg_node;
}

qlog_register_node_t *qlog_register_node_init(qlog_register_node_t **root,
                                              reg_t reg, qubit_t qubits) {
  assert(&reg);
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

static qlog_register_node_t *
qlog_register_node_find_remove(qlog_register_node_t *root, reg_t reg) {
  assert(root);

  if (root->qlog->id == reg) {
    if (root->left) {
      root = root->left;
    } else if (root->right) {
      root = root->right;
    }

    return root;
  }

  qlog_register_node_t *find_parent = root;
  qlog_register_node_t *get_node = NULL;

  while (find_parent) {
    if (find_parent->left && find_parent->left->qlog->id == reg) {
      get_node = find_parent->left;

      if (find_parent->left->left) {
        find_parent->left = find_parent->left->left;
      } else if (find_parent->left->right) {
        find_parent->left = find_parent->left->right;
      }

      break;
    } else if (find_parent->right && find_parent->right->qlog->id == reg) {
      get_node = find_parent->right;

      if (find_parent->right->left) {
        find_parent->left = find_parent->left->left;
      } else if (find_parent->right->right) {
        find_parent->right = find_parent->right->right;
      }

      break;
    }

    if (reg < find_parent->qlog->id) {
      find_parent = find_parent->left;
    } else {
      find_parent = find_parent->right;
    }
  }

  assert(get_node);
  return get_node;
}

qlog_register_node_t *qlog_register_node_avl_remove(qlog_register_node_t **root,
                                                    reg_t reg) {
  assert(*root);
  assert(reg != 0);

  qlog_register_node_t *qlog_register_node =
      qlog_register_node_find_remove(*root, reg);

  assert(qlog_register_node);
  assert(!qlog_register_node_find(*root, reg));

  qlog_register_node->left = NULL;
  qlog_register_node->right = NULL;

  return qlog_register_node;
}
