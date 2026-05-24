
cmake_minimum_required(VERSION 3.20)

add_library(pcf8574 STATIC
    pcf8574.c
)

target_include_directories(pcf8574
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(pcf8574
    PRIVATE
        -std=c99
        -Wall
        -Wextra
)
