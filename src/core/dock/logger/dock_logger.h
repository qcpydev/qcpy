#include <block.h>
#include <stddef.h>
#include <stdint.h>

#pragma once
#ifndef DOCK_LOGGER_H
#define DOCK_LOGGER_H

/*
 * dock logger is the per quantum circuit log of blocks that have not been sent
 * to qcpy_core yet. Every quantum circuit made in python owns exactly one
 * dock_logger_t (see py_connect), so there is no global lookup by reg: the
 * python object hands its own logger to every call.
 *
 * Layout:
 *   blocks    a dynamically allocated array of DOCK_LOGGER_CAPACITY block_t.
 *             The array is page aligned (posix_memalign with the system page
 *             size) and its byte size is a multiple of the page size, so it
 *             starts on a page boundary and covers whole pages. block_t is 64
 *             bytes, so every block sits on its own cache line as well.
 *   capacity  how many blocks fit in the array, DOCK_LOGGER_CAPACITY.
 *   used      how many blocks are logged and waiting to be flushed.
 *   reg       the reg qcpy_core gave this quantum circuit (dock_create_qc).
 *   size      how many qubits the quantum circuit has.
 *
 * Life of a logger:
 *   dock_logger_init    allocates the page aligned array, used starts at 0.
 *   dock_logger_append  builds one BLOCK_QLOG_ENTRY block in place at
 *                       blocks[used]. Bitmasks, counts and bitpacks are all
 *                       filled in here, so a flush only has to copy. When the
 *                       array becomes full it flushes itself.
 *   dock_logger_flush   sends blocks[0, used) to qcpy_core with dock_add_arr,
 *                       the same block_enqueue path every other dock request
 *                       takes, in the order they were logged, then sets used
 *                       back to 0. Python calls this before any request that
 *                       needs the gates to have arrived (state, print), when
 *                       the circuit is freed, and at interpreter exit.
 *   dock_logger_delete  flushes what is left, frees the array and zeroes the
 *                       logger.
 *
 * Checking:
 *   Every routine returns void. The caller (py_connect) validates anything a
 *   user can get wrong, such as an out of range qubit or a repeated qubit,
 *   and raises the python error before calling in here. The logger only
 *   asserts what has to hold if the caller did its job. Building with DEBUG
 *   defined adds full checks: the alignment and size of the array, every
 *   block being well formed before it is appended, and every block again
 *   before it is flushed.
 *
 * Threading:
 *   A logger is not locked. It belongs to one python object and is only used
 *   while holding the GIL, which is enough to keep appends and flushes from
 *   overlapping.
 */

#define DOCK_LOGGER_CAPACITY 512u

typedef struct dock_logger_s {
  block_t *blocks;
  size_t capacity;
  size_t used;
  reg_t reg;
  qubit_t size;
} dock_logger_t;

/*
 * Allocates the page aligned block array for a quantum circuit with the given
 * reg and number of qubits. dock_logger must not already be initialized.
 */
void dock_logger_init(dock_logger_t *dock_logger, reg_t reg, qubit_t size);

/*
 * Logs one gate. qubit_bitmask has a bit set for every qubit the gate acts
 * on. controlled_bitmask is the subset of those qubits that are controls, 0
 * for gates without controls. When it is not 0 the block gets the control
 * and target split (the targets are the remaining qubits) with their counts
 * and bitpacks; DEBUG builds check that split against the gate. Flushes on
 * its own once the array is full.
 */
void dock_logger_append(dock_logger_t *dock_logger, gate_t gate,
                        bitmask_t qubit_bitmask, bitmask_t controlled_bitmask);

/* Sends every logged block to qcpy_core, then empties the log. */
void dock_logger_flush(dock_logger_t *dock_logger);

/* Flushes, frees the array and zeroes dock_logger. Safe to call twice. */
void dock_logger_delete(dock_logger_t *dock_logger);

#endif // DOCK_LOGGER_H
