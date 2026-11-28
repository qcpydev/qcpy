add_library(quack quack.cc)

add_subdirectory(dense)
add_subdirectory(export)
add_subdirectory(import)
add_subdirectory(hive)
add_subdirectory(start)
add_subdirectory(tetris)

target_link_libraries(quack PUBLIC
  block
  base_tools
  quack_dense
  quack_export
  quack_import
  quack_hive
  quack_start
  quack_tetris
)


target_include_directories(quack PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
