#include <chrono>
#include <condition_variable>
#include <exporter_migrate.h>
#include <quack_import.h>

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

    for (size_t qubit{start_range}; qubit <= end_range; ++qubit) {
      ::exporter_migrate_dequeue_single(export_migrate, qubit, &qlog_entry);
      assert(qlog_entry.qubit_count != 0);

      quack_tetris.insert_entry(qlog_entry, qubit, export_migrate->qubits_used,
                                export_migrate->last_entry_id);
    }
  }
}

void QuackImport::quack_importer_admin_thread() {
  const auto &quack_importer = QuackImport::QuackImporter::QuackImporter::get();

  for (;;) {
    quack_importer.ready_new_work(0);
  }
}
