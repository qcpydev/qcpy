add_library(quack_hive quack_hive.cc)

add_subdirectory(gpu)

target_link_libraries(quack_hive PRIVATE
    qcpy_error
    qcpy_base
    quack_dense
    quack_start
    quack_tetris
)

if (CMAKE_CUDA_COMPILER)
    target_link_libraries(quack PUBLIC
        quack_hive_gpu
    )
endif()


target_include_directories(quack_hive PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

