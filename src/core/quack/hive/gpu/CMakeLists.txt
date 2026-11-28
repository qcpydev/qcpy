if (CMAKE_CUDA_COMPILER)
add_library(quack_hive_gpu quack_hive_gpu.cu)

target_link_libraries(quack_hive_gpu PRIVATE
    qcpy_error
)

target_include_directories(quack_hive_gpu PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
endif()
