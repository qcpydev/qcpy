#include <chrono>
#include <condition_variable>
#include <exporter_migrate.h>
#include <quack_import.h>

#define QUACK_IMPORT_IDLE_POLLS 1000u

void QuackImport::quack_importer_worker_thread(size_t start_range) {
  const auto &quack_importer = QuackImporter::QuackImporter::get();
  const auto &quack_tetris = QuackTetris::QuackImporterTetris::get();

  exporter_migrate_t *export_migrate = quack_importer.get_exporter();

  assert(export_migrate);
  size_t end_range = quack_importer.get_thread_end_range(start_range);

  qlog_entry_t qlog_entry{};

  std::unique_lock<std::mutex> _lock(quack_importer.get_lock(start_range));
  std::condition_variable &cv = quack_importer.get_cond(start_range);

  for (;;) {
    cv.wait(_lock, [start_range, &quack_importer] {
      return quack_importer.is_work_ready(start_range);
    });

    quack_importer.take_work(start_range);

    /* the lock only guards the wake up, holding it here would block admin */
    _lock.unlock();

    bool drained{false};

    while (!drained) {
      drained = true;

      for (size_t qubit{start_range}; qubit <= end_range; ++qubit) {
        ::exporter_migrate_dequeue_single(export_migrate, qubit, &qlog_entry);

        /* qubit_count of 0 is an empty queue */
        if (qlog_entry.qubit_count == 0) {
          continue;
        }

        drained = false;
        quack_tetris.insert_entry(qlog_entry, qubit,
                                  export_migrate->qubits_used,
                                  export_migrate->last_entry_id);
      }
    }

    _lock.lock();
  }
}

void QuackImport::quack_importer_admin_thread() {
  const auto &quack_importer = QuackImport::QuackImporter::QuackImporter::get();

  exporter_migrate_t *export_migrate = quack_importer.get_exporter();
  assert(export_migrate);

  size_t idle_polls{0};

  for (;;) {
    if (quack_importer.ready_new_work(export_migrate->ready.exchange(0))) {
      idle_polls = 0;
    } else if (++idle_polls < QUACK_IMPORT_IDLE_POLLS) {
      std::this_thread::yield();
    } else {
      /* nothing for a while, stop burning a core */
      std::this_thread::sleep_for(std::chrono::microseconds(BLOCK_FULL_SLEEP));
    }
  }
}
