#include <atomic>
#include <base_tools.h>
#include <condition_variable>
#include <exporter_migrate.h>
#include <iostream>
#include <quack_start.h>
#include <quack_tetris.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>

#pragma once
#ifndef QUACK_IMPORT_H
#define QUACK_IMPORT_H

namespace QuackImport {
void quack_importer_worker_thread(size_t start_range);
void quack_importer_admin_thread(void);

class QuackImporter {
public:
  QuackImporter(const QuackImporter &) = delete;
  QuackImporter &operator=(const QuackImporter &) = delete;

  static const QuackImporter &get() {
    static QuackImporter instance{QuackStart::QuackBootArgs::get()};
    return instance;
  }

  const size_t get_thread_end_range(size_t start_range) const {
    return start_range + (QUBIT_MAX_SIZE / quack_import_thread_count) - 1;
  }

  inline size_t get_thread_id(size_t start_range) const {
    return EXPORTER_MIGRATE_GET_THREAD_ID(start_range);
  }

  exporter_migrate_t *get_exporter() const { return to_import_from; };

  std::mutex inline &get_lock(size_t start_range) const {
    return locks.at(get_thread_id(start_range));
  };

  std::condition_variable &get_cond(size_t start_range) const {
    return conds.at(get_thread_id(start_range));
  }

  const inline bool is_work_ready(size_t start_range) const {
    return ready_thread_bitmask.load() & (1u << get_thread_id(start_range));
  }

  /* called by a worker before it drains, so work that lands during the drain
   * marks it ready again */
  inline void take_work(size_t start_range) const {
    ready_thread_bitmask.fetch_and(~(1u << get_thread_id(start_range)));
  }

  /* wakes every worker in ready_bitmask, returns if there were any */
  inline bool ready_new_work(uint8_t ready_bitmask) const {
    for (auto i{0uz}; i < quack_import_thread_count; ++i) {
      if ((1u << i) & ready_bitmask) {
        {
          std::lock_guard<std::mutex> _lock(locks.at(i));
          ready_thread_bitmask.fetch_or(1u << i);
        }
        conds.at(i).notify_one();
      }
    }

    return ready_bitmask != 0;
  }

  friend void quack_importer_worker_thread(size_t start_range);
  friend void quack_importer_admin_thread();

private:
  static constexpr size_t quack_import_thread_count =
      QUACK_CORE_IMPORT_THREAD_COUNT;
  static_assert(!(quack_import_thread_count - 1 & (quack_import_thread_count)));

  mutable exporter_migrate_t *to_import_from;

  std::thread admin_thread;
  std::array<std::thread, quack_import_thread_count> threads;
  mutable std::array<std::mutex, quack_import_thread_count> locks;
  mutable std::array<std::condition_variable, quack_import_thread_count> conds;

  mutable std::atomic<uint8_t> ready_thread_bitmask{0};
  static_assert(quack_import_thread_count <= 8);

  explicit QuackImporter(const QuackStart::QuackBootArgs &bootargs) {
    int exporter_shared_memfd = bootargs.get_export_migrate_memfd();

    assert(exporter_shared_memfd > 0);

    to_import_from = (exporter_migrate_t *)mmap(
        NULL, sizeof(exporter_migrate_t), PROT_READ | PROT_WRITE, MAP_SHARED,
        exporter_shared_memfd, 0);

    assert(to_import_from != MAP_FAILED);

    for (auto i{0uz}; i < quack_import_thread_count; ++i) {
      threads.at(i) =
          std::thread(quack_importer_worker_thread,
                      i * (QUBIT_MAX_SIZE / quack_import_thread_count));
    }

    admin_thread = std::thread(quack_importer_admin_thread);
  };

  ~QuackImporter() {
    for (auto &thread : threads) {
      if (thread.joinable()) {
        thread.join();
      }
    }

    if (admin_thread.joinable()) {
      admin_thread.join();
    }
  };
};
}; // namespace QuackImport
#endif
