add_library(dock_logger dock_logger.c)

target_link_libraries(dock_logger PUBLIC
  block
  dock
  qcpy_base
)

# the logger's extra checks run under #ifdef DEBUG
target_compile_definitions(dock_logger PRIVATE $<$<CONFIG:Debug>:DEBUG>)

target_include_directories(dock_logger PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
