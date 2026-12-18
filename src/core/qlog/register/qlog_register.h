#include <block.h>
#include <qlog.h>
#include <stdbool.h>
#include <stdint.h>
#pragma once
#ifndef QLOG_REGISTER_H
#define QLOG_REGISTER_H

/*
 * qlog register is designed at organized references to qlogs in a defined place
 * this is used to insert qlog entries into designated qlogs, as well as
 * organize when a qlog needs to send it's data over to quack, or other parts of
 * the ecosystem.
 */

#define QLOG_REGISTER_BUF_SIZE 16

typedef enum {
  QLOG_REGISTER_NULL,
} qlog_register_error_e;

typedef struct qlog_register_buf_s qlog_register_buf_t;
struct qlog_register_buf_s {
  qlog_t *qlog;
  qlog_register_buf_t *next;
};

typedef struct qlog_register_buf_list_s {
  qlog_register_buf_t *last;
  qlog_register_buf_t *regs;
  size_t count;
} qlog_register_buf_list_t;

#define QLOG_REG_N_WAY_ASSOC 8

typedef struct qlog_register_lru_item_t qlog_register_lru_item_t;
struct qlog_register_lru_item_t {
  qlog_register_buf_t *qlog_register_buf;
  qlog_register_lru_item_t *next;
  qlog_register_lru_item_t *prev;
};

typedef struct qlog_resgister_cache_lru_s {
  qlog_register_lru_item_t *ptr_list;
  qlog_register_lru_item_t *last;
  size_t used;
} qlog_register_cache_lru_t;

#define QLOG_REG_NUM_SETS 4
typedef struct qlog_register_assoc_cache_s {
  qlog_register_cache_lru_t sets[QLOG_REG_NUM_SETS];
} qlog_register_assoc_cache_t;

qlog_register_buf_t *qlog_register_buf_init(size_t key, qubit_t qubits,
                                            reg_t id);

void qlog_register_buf_delete(qlog_register_buf_t *qlog_register_buf);
void qlog_register_add(qlog_register_buf_t *qlog_register_buf, block_t *block);

bool qlog_register_buf_check_id(qlog_register_buf_t *qlog_register_buf,
                                uint64_t id);

qlog_register_buf_t *qlog_register_pool_find(size_t key, reg_t reg);

void qlog_register_handle_input(size_t key, block_t *block);

void qlog_register_pool_init();
qlog_register_buf_t *qlog_register_pool_find(size_t key, reg_t reg);

typedef struct qlog_register_pool_s {
  qlog_register_buf_list_t list[IMPORTER_FUNNEL];
  qlog_register_assoc_cache_t cache[IMPORTER_FUNNEL];
} qlog_register_pool_t;

qlog_register_buf_t *qlog_register_get_start(reg_t reg);

#endif // !QLOG_REGISTER_H
