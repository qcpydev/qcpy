# qcpy_connect, the CPython extension module python imports. All of its code,
# PyInit_qcpy_connect included, lives in core/dock/py_connect.
Python3_add_library(qcpy_connect MODULE WITH_SOABI)

target_link_libraries(qcpy_connect PRIVATE
  py_connect
)
