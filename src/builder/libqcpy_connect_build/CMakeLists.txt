Python3_add_library(qcpy_connect MODULE WITH_SOABI)

target_link_libraries(qcpy_connect PRIVATE
  dock_py_connect
)
