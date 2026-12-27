add_library(qlog_register_avl qlog_register_avl.c)

target_link_libraries(qlog_register_avl PUBLIC
    qcpy_error
    qlog
    qlog_register
)

target_include_directories(qlog_register_avl PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

