# py_connect is every python object qcpy_connect exposes, PyInit_qcpy_connect
# included. It is an object library so all of it ends up in the qcpy_connect
# extension module (builder/libqcpy_connect_build). Python3 is found in
# builder/CMakeLists.txt, point it at the interpreter qcpy runs under with
# -DPython3_EXECUTABLE=...
add_library(dock_py_connect OBJECT dock_py_connect.c)

target_link_libraries(dock_py_connect PUBLIC
  Python3::Module
  dock
  dock_logger
  qcpy_base
)

# py_connect's extra checks run under #ifdef DEBUG
target_compile_definitions(dock_py_connect PRIVATE $<$<CONFIG:Debug>:DEBUG>)

target_include_directories(dock_py_connect PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
