 cmake_minimum_required(VERSION 3.20)

add_library(ad7175 STATIC
    src/AD7175.c
)

target_include_directories(ad7175
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/inc
)
