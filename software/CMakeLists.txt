cmake_minimum_required(VERSION 3.20)

# ---------------------------------------------------------------------------
# Pico SDK bootstrap — must happen before project()
# ---------------------------------------------------------------------------
set(PICO_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain/pico-sdk"
    CACHE PATH "Path to the Raspberry Pi Pico SDK")

include(${PICO_SDK_PATH}/pico_sdk_init.cmake)

# ---------------------------------------------------------------------------
# Project declaration
# ---------------------------------------------------------------------------
project(led_matrix_counter
    VERSION 1.0.0
    LANGUAGES C CXX ASM
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Initialise the Pico SDK (defines pico_stdlib, hardware_spi, etc.)
pico_sdk_init()

# ---------------------------------------------------------------------------
# Sub-libraries
# ---------------------------------------------------------------------------
add_subdirectory(drivers/max7219)
add_subdirectory(drivers/rp2040_spi)

# ---------------------------------------------------------------------------
# Application target
# ---------------------------------------------------------------------------
add_executable(led_matrix_counter
    application/src/main.c
)

target_link_libraries(led_matrix_counter
    PRIVATE
        max7219
        rp2040_spi
        pico_stdlib
        hardware_spi
)

# Enable USB and/or UART stdio (choose one or both as needed)
pico_enable_stdio_usb(led_matrix_counter  0)
pico_enable_stdio_uart(led_matrix_counter 0)

# Generate .uf2, .bin, .hex, .map, .dis outputs
pico_add_extra_outputs(led_matrix_counter)
