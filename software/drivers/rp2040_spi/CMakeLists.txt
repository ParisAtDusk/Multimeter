cmake_minimum_required(VERSION 3.20)

add_library(rp2040_spi STATIC
    rp2040_spi.c
)

target_include_directories(rp2040_spi
  PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Depend on the max7219 layer for max7219_hal_t definition
target_link_libraries(rp2040_spi PUBLIC
        pico_stdlib
        hardware_spi
        max7219
)

target_compile_options(rp2040_spi
  PRIVATE
        -std=c11
        -Wall
        -Wextra
)
