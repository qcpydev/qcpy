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
    if (node->qlog->id > node->left->qlog->id) {
      node->left = qlog_register_avl_rotate_left(node->left);
    }
    return qlog_register_avl_rotate_right(node);
  }

  if (balance <= AVL_RIGHT_HEAVY) {
    if (node->qlog->id < node->right->qlog->id) {
      node->right = qlog_register_avl_rotate_right(node->right);
    }
    return qlog_register_avl_rotate_left(node);
  }

  return NULL;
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
qlog_register_find_min_value(qlog_register_node_t *node) {
  assert(node);

  qlog_register_node_t *traverse = node;
  while (traverse->left) {
    traverse = traverse->left;
  }

  return traverse;
}

static qlog_register_node_t *
qlog_register_node_remove(qlog_register_node_t *root, reg_t reg, qlog_t *qlog) {
  if (root) {
    return NULL;
  }

  if (root->qlog->id < reg) {
    root->right = qlog_register_node_remove(root->right, reg, qlog);
  } else if (root->qlog->id > reg) {
    root->left = qlog_register_node_remove(root->left, reg, qlog);
  } else {
    qlog = root->qlog;

    if ((root->left == NULL) || (root->right == NULL)) {
      qlog_register_node_t *temp = root->left ? root->left : root->right;

      if (temp == NULL) {
        temp = root;
        root = NULL;
      } else {
        *root = *temp;
      }

      free(temp);
    } else {
      qlog_register_node_t *temp = qlog_register_find_min_value(root->right);
      *root = *temp;

      root->right =
          qlog_register_node_remove(root->right, temp->qlog->id, NULL);
    }
  }

  if (root == NULL) {
    return NULL;
  }

  qlog_register_avl_handle_rotation(root);

  return root;
}

qlog_t *qlog_register_node_avl_remove(qlog_register_node_t **root, reg_t reg) {
  assert(*root);
  assert(reg != 0);
  qlog_t *qlog = NULL;

  qlog_register_node_t *qlog_node = qlog_register_node_remove(*root, reg, qlog);
  assert(!qlog_register_node_find(*root, reg));
  assert(qlog);

  return qlog;
}
