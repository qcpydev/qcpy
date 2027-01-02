#include <qlog_register.h>
#include <qlog_register_avl.h>
#include <stdlib.h>
#include <unistd.h>

qlog_register_pool_t qlog_register_pool;

void qlog_register_buf_delete(qlog_register_node_t *qlog_register_buf) {
  assert(qlog_register_buf);
  free(qlog_register_buf);
  qlog_register_buf = NULL;
}

void qlog_register_add(qlog_register_node_t *qlog_register_buf,
                       block_t *block) {
  assert(block->type == BLOCK_QLOG_ENTRY);

  assert(qlog_register_buf);
  assert(qlog_register_buf->qlog->id == block->reg);

  qlog_t *qlog = qlog_register_buf->qlog;

  assert(qlog_register_buf->qlog);
  assert(qlog_register_buf->qlog->id == block->reg);
  assert(qlog_register_buf->qlog->qubit_count == block->size);

  qlog_append(qlog, block);
}

static void
qlog_register_pool_cache_refresh(qlog_register_lru_item_t *qlog_reg_lru_item,
                                 qlog_register_cache_lru_t *qlog_reg_cache) {
  assert(qlog_reg_cache);
  assert(qlog_reg_lru_item);

  if (qlog_reg_lru_item == qlog_reg_cache->ptr_list) {
    return;
  }

  if (qlog_reg_lru_item == qlog_reg_cache->last) {
    qlog_reg_cache->last = qlog_reg_lru_item->prev;
  }

  if (qlog_reg_lru_item->prev) {
    qlog_reg_lru_item->prev->next = qlog_reg_lru_item->next;
  }

  if (qlog_reg_lru_item->next) {
    qlog_reg_lru_item->next->prev = qlog_reg_lru_item->prev;
  }

  qlog_reg_lru_item->prev = NULL;

  qlog_reg_lru_item->next = qlog_reg_cache->ptr_list;
  qlog_reg_cache->ptr_list->prev = qlog_reg_lru_item;

  qlog_reg_cache->ptr_list = qlog_reg_lru_item;
}

static qlog_register_node_t *qlog_register_pool_find_cache(size_t key,
                                                           reg_t reg) {
  assert(reg && key < IMPORTER_FUNNEL);
  qlog_register_assoc_cache_t *qlog_reg_cache = &qlog_register_pool.cache[key];

  qlog_register_cache_lru_t *qlog_reg_cache_lru =
      &qlog_reg_cache->sets[reg % QLOG_REG_NUM_SETS];

  qlog_register_lru_item_t *qlog_reg_lru = qlog_reg_cache_lru->ptr_list;

  while (qlog_reg_lru != NULL) {
    if (qlog_reg_lru->qlog_register_buf &&
        qlog_reg_lru->qlog_register_buf->qlog->id == reg) {
      qlog_register_pool_cache_refresh(qlog_reg_lru, qlog_reg_cache_lru);
      return qlog_reg_lru->qlog_register_buf;
    }

    qlog_reg_lru = qlog_reg_lru->next;
  }

  return NULL;
}

static void qlog_register_pool_evict(qlog_register_cache_lru_t *qlog_reg_cache,
                                     qlog_register_node_t *to_replace) {
  assert(qlog_reg_cache && to_replace);

  qlog_reg_cache->last->qlog_register_buf = to_replace;
  qlog_register_pool_cache_refresh(qlog_reg_cache->last, qlog_reg_cache);
}

static void
qlog_register_pool_cache_insert(size_t key,
                                qlog_register_node_t *qlog_register) {
  assert(qlog_register);
  qlog_register_assoc_cache_t *qlog_reg_cache = &qlog_register_pool.cache[key];

  qlog_register_cache_lru_t *qlog_reg_cache_set =
      &qlog_reg_cache->sets[qlog_register->qlog->id % QLOG_REG_NUM_SETS];

  qlog_register_lru_item_t *qlog_lru_cache_list = qlog_reg_cache_set->ptr_list;

  while (qlog_lru_cache_list != NULL) {
    if (qlog_lru_cache_list->qlog_register_buf == NULL) {
      qlog_lru_cache_list->qlog_register_buf = qlog_register;
      return;
    }

    qlog_lru_cache_list = qlog_lru_cache_list->next;
  }

  qlog_register_pool_evict(qlog_reg_cache_set, qlog_register);

  assert(qlog_register_pool_find_cache(key, qlog_register->qlog->id));
}

qlog_register_node_t *qlog_register_pool_find(size_t key, reg_t reg) {
  assert(key < IMPORTER_FUNNEL && reg != 0);

  qlog_register_node_t *qlog_reg_buf = NULL;

  qlog_reg_buf = qlog_register_pool_find_cache(key, reg);

  if (!qlog_reg_buf) {
    qlog_register_node_t *root = qlog_register_pool.list[key].root;
    qlog_reg_buf = qlog_register_node_find(root, reg);
    qlog_register_pool_cache_insert(key, qlog_reg_buf);
    assert(qlog_reg_buf);

    assert(qlog_register_pool_find_cache(key, reg));
  }

  return qlog_reg_buf;
}

static void qlog_register_cache_remove_entry(size_t key, reg_t reg) {
  assert(reg != 0);
  qlog_register_assoc_cache_t *qlog_reg_cache = &qlog_register_pool.cache[key];

  qlog_register_cache_lru_t *qlog_reg_cache_lru =
      &qlog_reg_cache->sets[reg % QLOG_REG_NUM_SETS];

  qlog_register_lru_item_t *qlog_reg_lru = qlog_reg_cache_lru->ptr_list;

  while (qlog_reg_lru != NULL) {
    if (qlog_reg_lru->qlog_register_buf->qlog->id == reg) {
      qlog_reg_lru->qlog_register_buf = NULL;
      return;
    }

    qlog_reg_lru = qlog_reg_lru->next;
  }
}

static void qlog_register_cache_init(size_t idx) {
  assert(idx < IMPORTER_FUNNEL);

  qlog_register_assoc_cache_t *qlog_reg_cache = &qlog_register_pool.cache[idx];

  for (size_t i = 0; i < QLOG_REG_NUM_SETS; ++i) {
    qlog_register_cache_lru_t *lru_cache = &qlog_reg_cache->sets[i];

    lru_cache->ptr_list =
        (qlog_register_lru_item_t *)calloc(1, sizeof(qlog_register_lru_item_t));

    lru_cache->last = lru_cache->ptr_list;

    for (size_t j = 0; j < QLOG_REG_N_WAY_ASSOC - 1; ++j) {
      qlog_register_lru_item_t *new_item = (qlog_register_lru_item_t *)calloc(
          1, sizeof(qlog_register_lru_item_t));
      new_item->prev = lru_cache->last;
      lru_cache->last->next = new_item;
      lru_cache->last = new_item;
    }
#ifdef DEBUG
    qlog_register_lru_item_t *debug_walk = lru_cache->ptr_list;
    qlog_register_lru_item_t *debug_backwalk = NULL;

    while (debug_walk) {
      debug_backwalk = debug_walk;
      debug_walk = debug_walk->next;
    }

    while (!debug_backwalk) {
      debug_backwalk = debug_backwalk->prev;
    }
#endif
  }
}

void qlog_register_pool_init() {
  for (size_t i = 0; i < IMPORTER_FUNNEL; ++i) {
    qlog_register_cache_init(i);
  }
}

qlog_register_node_t *qlog_register_init(reg_t reg, qubit_t qubits,
                                         size_t key) {
  assert(reg > 0);

  qlog_register_node_t **root = &qlog_register_pool.list[key].root;

  qlog_register_node_t *new_qlog_buffer =
      qlog_register_node_init(root, reg, qubits);
  assert(new_qlog_buffer && *root);

  qlog_register_pool_cache_insert(key, new_qlog_buffer);

  return new_qlog_buffer;
}

static inline bool qlog_register_is_cacheable(block_t *block) {
  assert(block);
  return block->type != BLOCK_QLOG_CREATE && block->type != BLOCK_QLOG_DELETE;
}

static void qlog_register_delete(block_t *block, size_t key) {
  assert(key < IMPORTER_FUNNEL);
  assert(block && block->reg);

  qlog_register_cache_remove_entry(key, block->reg);

  qlog_register_node_t **root = &qlog_register_pool.list[key].root;

  qlog_register_node_t *qlog_reg_node =
      qlog_register_node_avl_remove(root, block->reg);
  assert(qlog_reg_node);

  qlog_delete_send_async(qlog_reg_node->qlog);

  free(qlog_reg_node);
}

void qlog_register_handle_input(size_t key, block_t *block) {
  qlog_register_node_t *qlog_register_buf = NULL;

  if (qlog_register_is_cacheable(block)) {
    qlog_register_buf = qlog_register_pool_find(key, block->reg);
    assert(qlog_register_buf->qlog->id == block->reg);
  }

  switch (block->type) {
  case BLOCK_FLUSH_ENTRY:
    qlog_flush_handler(qlog_register_buf->qlog, block->qubit_bitmask);
    break;
  case BLOCK_QLOG_ENTRY:
    qlog_register_add(qlog_register_buf, block);
    break;
  case BLOCK_PRINT_ENTRY:
    qlog_print_handler(qlog_register_buf->qlog);
    break;
  case BLOCK_QLOG_CREATE:
    assert(sizeof(bitmask_t) == (sizeof(reg_t)));
    qlog_register_init(block->qubit_bitmask, block->size, key);
    assert(qlog_register_pool.list[key].root);
    break;
  case BLOCK_QLOG_DELETE:
    qlog_register_delete(block, key);
    break;
  default:
    assert(0);
    break;
  }
}
