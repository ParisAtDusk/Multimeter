cmake_minimum_required(VERSION 3.20)

include(FetchContent)

# ---------------------------------------------------------------------------
# Pico SDK bootstrap
# ---------------------------------------------------------------------------
set(PICO_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain/pico-sdk"
    CACHE PATH "Path to the Raspberry Pi Pico SDK")

if(NOT EXISTS "${PICO_SDK_PATH}/pico_sdk_init.cmake")
    message(FATAL_ERROR 
        "Pico SDK not found at ${PICO_SDK_PATH}\n"
        "Run ./fetch_dependencies.sh")
endif()

include(${PICO_SDK_PATH}/pico_sdk_init.cmake)



# ---------------------------------------------------------------------------
# FreeRTOS-Kernel
# ---------------------------------------------------------------------------
set(FREERTOS_KERNEL_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain/freertos-kernel"
    CACHE PATH "Path to FreeRTOS Kernel")


if(NOT EXISTS "${FREERTOS_KERNEL_PATH}/CMakeLists.txt")
    message(FATAL_ERROR 
        "FreeRTOS Kernel not found at ${FREERTOS_KERNEL_PATH}\n"
        "Run ./fetch_dependencies.sh")
endif()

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

pico_sdk_init()

# ---------------------------------------------------------------------------
# Sub-libraries
# ---------------------------------------------------------------------------
add_subdirectory(drivers/max7219)
add_subdirectory(drivers/rp2040_spi)

file(GLOB SCPI_SOURCES
    "${CMAKE_SOURCE_DIR}/lib/scpi-parser/libscpi/src/*.c"
)

add_library(scpi STATIC ${SCPI_SOURCES})

target_include_directories(scpi PUBLIC
    "${CMAKE_SOURCE_DIR}/lib/scpi-parser/libscpi/inc"
)
# ---------------------------------------------------------------------------
# Application target
# ---------------------------------------------------------------------------
add_executable(${PROJECT_NAME}
    application/src/main.c
    platform/pico/platform.c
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
        scpi
)

# Enable USB and/or UART stdio
pico_enable_stdio_usb(${PROJECT_NAME}  1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

# Generate .uf2, .bin, .hex, .map, .dis outputs
pico_add_extra_outputs(${PROJECT_NAME})
