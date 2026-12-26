add_library(dock dock.c)

target_link_libraries(dock PUBLIC
  exporter_migrate
   qcpy_error
   qcpy_base
   qcpy_core_boot
   base_tools
)

target_include_directories(dock PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

add_subdirectory(logger)
add_subdirectory(py_connect)
