cmake_minimum_required(VERSION 3.20)

add_library(max7219 STATIC
    max7219.c
)

target_include_directories(max7219
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Pure C99 — no platform headers required
target_compile_options(max7219
    PRIVATE
        -std=c99
        -Wall
        -Wextra
)
