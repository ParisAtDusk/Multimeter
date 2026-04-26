cmake_minimum_required(VERSION 3.20)

# ---------------------------------------------------------------------------
# Pico SDK bootstrap — must happen before project()
# ---------------------------------------------------------------------------
set(PICO_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain/pico-sdk"
    CACHE PATH "Path to the Raspberry Pi Pico SDK")

include(${PICO_SDK_PATH}/pico_sdk_init.cmake)

set(FREERTOS_KERNEL_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain/freertos-kernel"
    CACHE PATH "Path to FreeRTOS Kernel")


include(${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2040/FreeRTOS_Kernel_import.cmake)

# ---------------------------------------------------------------------------
# Project declaration
# ---------------------------------------------------------------------------
project(Multimeter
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
add_executable(${PROJECT_NAME}
    application/src/main.c
)

target_include_directories(${PROJECT_NAME}
    PRIVATE
        application/include
)


target_link_libraries(${PROJECT_NAME}
    PRIVATE
        max7219
        rp2040_spi
        pico_stdlib
        hardware_spi
        FreeRTOS-Kernel
        FreeRTOS-Kernel-Heap4
)

# Enable USB and/or UART stdio (choose one or both as needed)
pico_enable_stdio_usb(${PROJECT_NAME}  0)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

# Generate .uf2, .bin, .hex, .map, .dis outputs
pico_add_extra_outputs(${PROJECT_NAME})
