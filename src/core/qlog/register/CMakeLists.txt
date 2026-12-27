add_library(qlog_register qlog_register.c)

add_subdirectory(avl)

target_link_libraries(qlog_register PUBLIC
    qcpy_error
    qlog
    qlog_register_avl
)

target_include_directories(qlog_register PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

