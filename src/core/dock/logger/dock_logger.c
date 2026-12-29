#include <assert.h>
#include <base.h>
#include <dock.h>
#include <dock_logger.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

_Static_assert(sizeof(block_t) == CACHE_LINE_SIZE,
               "block_t must stay one cache line for the dock logger");

static inline bitpack_t dock_logger_pack_mask(bitmask_t mask) {
  bitpack_t packed = 0;
  unsigned slot = 0;

  while (mask) {
    packed |= (bitpack_t)__builtin_ctzll(mask) << (slot * BITPACK_RANGE);
    mask &= mask - 1;
    ++slot;
  }

  return packed;
}

static inline bitmask_t dock_logger_size_mask(qubit_t size) {
  return size >= QUBIT_MAX_SIZE ? ~(bitmask_t)0 : ((bitmask_t)1 << size) - 1;
}

void dock_logger_init(dock_logger_t *dock_logger, reg_t reg, qubit_t size) {
  assert(dock_logger);
  assert(!dock_logger->blocks);
  assert(reg != 0);
  assert(size != 0 && size <= QUBIT_MAX_SIZE);

  size_t page_size = (size_t)sysconf(_SC_PAGESIZE);
  assert(page_size && !(page_size & (page_size - 1)));

  size_t bytes = DOCK_LOGGER_CAPACITY * sizeof(block_t);
  bytes = (bytes + page_size - 1) & ~(page_size - 1);

  void *blocks = NULL;
  int err = posix_memalign(&blocks, page_size, bytes);
  assert(err == 0 && blocks);
  (void)err;

  memset(blocks, 0, bytes);

  dock_logger->blocks = (block_t *)blocks;
  dock_logger->capacity = bytes / sizeof(block_t);
  dock_logger->used = 0;
  dock_logger->reg = reg;
  dock_logger->size = size;
}

void dock_logger_append(dock_logger_t *dock_logger, gate_t gate,
                        bitmask_t qubit_bitmask, bitmask_t controlled_bitmask) {
  assert(dock_logger && dock_logger->blocks);
  assert(dock_logger->used < dock_logger->capacity);
  assert(gate < GATE_MAX);
  assert(qubit_bitmask);
  assert(!(qubit_bitmask & ~dock_logger_size_mask(dock_logger->size)));
  assert(!(controlled_bitmask & ~qubit_bitmask));

  block_t *block = &dock_logger->blocks[dock_logger->used];

  *block = (block_t){
      .qubit_bitmask = qubit_bitmask,
      .reg = dock_logger->reg,
      .gate = gate,
      .qubits = __builtin_popcountll(qubit_bitmask),
      .size = dock_logger->size,
      .type = BLOCK_QLOG_ENTRY,
  };

  if (controlled_bitmask) {
    bitmask_t target_bitmask = qubit_bitmask & ~controlled_bitmask;
    assert(target_bitmask);

    block->controlled_bitmask = controlled_bitmask;
    block->target_bitmask = target_bitmask;
    block->controlled_count = __builtin_popcountll(controlled_bitmask);
    block->target_count = __builtin_popcountll(target_bitmask);
    block->controlled_bitpack = dock_logger_pack_mask(controlled_bitmask);
    block->target_bitpack = dock_logger_pack_mask(target_bitmask);
  }

  if (++dock_logger->used == dock_logger->capacity) {
    dock_logger_flush(dock_logger);
  }
}

void dock_logger_flush(dock_logger_t *dock_logger) {
  assert(dock_logger && dock_logger->blocks);

  if (!dock_logger->used) {
    return;
  }

  dock_add_arr(dock_logger->blocks, dock_logger->used);
  dock_logger->used = 0;
}

void dock_logger_delete(dock_logger_t *dock_logger) {
  assert(dock_logger);

  if (!dock_logger->blocks) {
    return;
  }

  dock_logger_flush(dock_logger);
  free(dock_logger->blocks);
  memset(dock_logger, 0, sizeof(dock_logger_t));
}
