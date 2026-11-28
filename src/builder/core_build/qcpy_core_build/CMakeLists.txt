add_executable(qcpy_core qcpy_core.c)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  message(STATUS "qcpy_core debug mode")
  add_compile_options(-g -O1 -fsanitize=address -fno-omit-frame-pointer -fno-optimize-sibling-calls)
  add_compile_options(-g -O1 -fsanitize=memory -fno-omit-frame-pointer -fsanitize-memory-track-origins)
  add_compile_options(-g -O1 -fsanitize=undefined -fno-omit-frame-pointer)
  add_compile_options(-g -O1 -fsanitize=thread)
endif()

target_link_libraries(qcpy_core PRIVATE
  qcpy_error
  block
  port
  dock
  qcpy_core_boot
  qlog_register
  qlog
  qcpy_base
)
