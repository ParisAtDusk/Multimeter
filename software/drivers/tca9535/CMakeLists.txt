cmake_minimum_required(VERSION 3.20)

add_library(tca9535 STATIC
    tca9535.c
)

target_include_directories(tca9535
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(tca9535
    PRIVATE
        -std=c99
        -Wall
        -Wextra
)

