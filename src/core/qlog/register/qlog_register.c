#include <qlog_register.h>
#include <stdlib.h>
#include <unistd.h>

qlog_register_pool_t qlog_register_pool;

void qlog_register_buf_delete(qlog_register_buf_t *qlog_register_buf) {
  assert(qlog_register_buf);
  free(qlog_register_buf);
  qlog_register_buf = NULL;
}

void qlog_register_add(qlog_register_buf_t *qlog_register_buf, block_t *block) {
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

static qlog_register_buf_t *qlog_register_pool_find_cache(size_t key,
                                                          reg_t reg) {
  assert(reg && key < IMPORTER_FUNNEL);
  qlog_register_assoc_cache_t *qlog_reg_cache = &qlog_register_pool.cache[key];

  qlog_register_cache_lru_t *qlog_reg_cache_lru =
      &qlog_reg_cache->sets[reg % QLOG_REG_NUM_SETS];

  qlog_register_lru_item_t *qlog_reg_lru = qlog_reg_cache_lru->ptr_list;

  while (qlog_reg_lru != NULL) {
    if (qlog_reg_lru->qlog_register_buf->qlog->id == reg) {
      qlog_register_pool_cache_refresh(qlog_reg_lru, qlog_reg_cache_lru);
      return qlog_reg_lru->qlog_register_buf;
    }

    qlog_reg_lru = qlog_reg_lru->next;
  }

  return NULL;
}

static qlog_register_buf_t *qlog_register_pool_find_list(size_t key,
                                                         reg_t reg) {
  assert(reg && key < IMPORTER_FUNNEL);
  qlog_register_buf_t *qlog_reg_list = qlog_register_pool.list[key].regs;

  assert(qlog_reg_list);

  while (qlog_reg_list) {
    if (qlog_reg_list->qlog->id == reg) {
      return qlog_reg_list;
    }

    qlog_reg_list = qlog_reg_list->next;
  }

  assert(!"Did not find qlog reg in list, which doesnt make sense unless "
          "something stupid has happened");

  return NULL;
}

static void qlog_register_pool_evict(qlog_register_cache_lru_t *qlog_reg_cache,
                                     qlog_register_buf_t *to_replace) {
  assert(qlog_reg_cache && to_replace);

  qlog_reg_cache->last->qlog_register_buf = to_replace;
  qlog_register_pool_cache_refresh(qlog_reg_cache->last, qlog_reg_cache);
}

static void
qlog_register_pool_cache_insert(size_t key,
                                qlog_register_buf_t *qlog_register) {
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

qlog_register_buf_t *qlog_register_pool_find(size_t key, reg_t reg) {
  assert(key < IMPORTER_FUNNEL && reg != 0);

  qlog_register_buf_t *qlog_reg_buf = NULL;

  qlog_reg_buf = qlog_register_pool_find_cache(key, reg);

  if (!qlog_reg_buf) {
    qlog_reg_buf = qlog_register_pool_find_list(key, reg);
    qlog_register_pool_cache_insert(key, qlog_reg_buf);
    assert(qlog_reg_buf);

    assert(qlog_register_pool_find_cache(key, reg));
  }

  return qlog_reg_buf;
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

qlog_register_buf_t *qlog_register_buf_init(size_t key, qubit_t qubits,
                                            reg_t id) {
  qlog_register_buf_t *new_qlog_buffer;
  new_qlog_buffer =
      (qlog_register_buf_t *)calloc(1, sizeof(qlog_register_buf_t));
  assert(new_qlog_buffer);

  new_qlog_buffer->qlog = qlog_init(qubits, id);
  assert(new_qlog_buffer->qlog);

  qlog_register_buf_list_t *qlog_reg_list = &qlog_register_pool.list[key];

  if (!qlog_reg_list->regs) {
    qlog_reg_list->regs = new_qlog_buffer;
    qlog_reg_list->last = new_qlog_buffer;
  } else {
    qlog_reg_list->last->next = new_qlog_buffer;
    qlog_reg_list->last = new_qlog_buffer;
  }

  qlog_register_pool_cache_insert(key, new_qlog_buffer);

  return new_qlog_buffer;
}

void qlog_register_pool_init() {
  for (size_t i = 0; i < IMPORTER_FUNNEL; ++i) {
    qlog_register_cache_init(i);
  }
}

void qlog_register_handle_input(size_t key, block_t *block) {
  qlog_register_buf_t *qlog_register_buf = NULL;

  if (block->type != BLOCK_QLOG_CREATE) {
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
    reg_t reg = block->qubit_bitmask;

    qlog_register_buf = qlog_register_buf_init(key, block->size, reg);

    assert(qlog_register_buf);
    break;
  default:
    assert(0);
    break;
  }
}
