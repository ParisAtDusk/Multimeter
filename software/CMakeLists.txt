cmake_minimum_required(VERSION 3.20)
include(FetchContent)

set(PLATFORM "pico" CACHE STRING "Target platform: pico or sim")

set(IOLIBRARY_DIR "${CMAKE_SOURCE_DIR}/lib/ioLibrary_Driver")
set(PORT_DIR "${CMAKE_SOURCE_DIR}/port")
set(WIZNET_DIR "${CMAKE_SOURCE_DIR}/lib/ioLibrary_Driver")

set(WEB_SOURCE_HTML  "${CMAKE_SOURCE_DIR}/web/index.html")
set(WEB_HEADER_OUT   "${CMAKE_SOURCE_DIR}/application/include/web_page.h")
set(WEB_GENERATOR    "${CMAKE_SOURCE_DIR}/generate_webpage.py")


add_definitions(-DBOARD_NAME=W55RP20_EVB_PICO)

# ---------------------------------------------------------------------------
# Pico SDK bootstrap
# ---------------------------------------------------------------------------
if(PLATFORM STREQUAL "pico")
    set(PICO_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain/pico-sdk"
        CACHE PATH "Path to the Raspberry Pi Pico SDK")
    if(NOT EXISTS "${PICO_SDK_PATH}/pico_sdk_init.cmake")
        message(FATAL_ERROR
            "Pico SDK not found at ${PICO_SDK_PATH}\n"
            "Run ./fetch_dependencies.sh")
    endif()
    include(${PICO_SDK_PATH}/pico_sdk_init.cmake)
endif()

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

# ---------------------------------------------------------------------------
# Platform-specific build
# ---------------------------------------------------------------------------
if(PLATFORM STREQUAL "pico")
    set(FREERTOS_KERNEL_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain/freertos-kernel"
        CACHE PATH "Path to FreeRTOS Kernel")
    if(NOT EXISTS "${FREERTOS_KERNEL_PATH}/CMakeLists.txt")
        message(FATAL_ERROR
            "FreeRTOS Kernel not found at ${FREERTOS_KERNEL_PATH}\n"
            "Run ./fetch_dependencies.sh")
    endif()
    include(${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2040/FreeRTOS_Kernel_import.cmake)

    pico_sdk_init()


    file(GLOB SCPI_SOURCES "${CMAKE_SOURCE_DIR}/lib/scpi-parser/libscpi/src/*.c")
    add_library(scpi STATIC ${SCPI_SOURCES})
    target_include_directories(scpi PUBLIC "${CMAKE_SOURCE_DIR}/lib/scpi-parser/libscpi/inc")

    # Python webpage generation 


find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(
    OUTPUT  "${WEB_HEADER_OUT}"
    COMMAND ${CMAKE_COMMAND} -E echo "-- Generating web_page.h from index.html"
    COMMAND ${Python3_EXECUTABLE} "${WEB_GENERATOR}"
                "${WEB_SOURCE_HTML}"
                "${WEB_HEADER_OUT}"
    DEPENDS "${WEB_SOURCE_HTML}" "${WEB_GENERATOR}"
    COMMENT "Converting web/index.html → application/include/web_page.h"
    VERBATIM
)
add_custom_target(generate_web_page
    DEPENDS "${WEB_HEADER_OUT}"
)

add_library(wiznet_ioLibrary STATIC
    ${WIZNET_DIR}/Ethernet/wizchip_conf.c
    ${WIZNET_DIR}/Ethernet/socket.c
    ${WIZNET_DIR}/Ethernet/W5500/w5500.c
)
target_compile_definitions(wiznet_ioLibrary PUBLIC _WIZCHIP_=W5500)

target_include_directories(wiznet_ioLibrary PUBLIC 
  ${WIZNET_DIR}/Ethernet
)

add_library(wiznet_port STATIC
    ${PORT_DIR}/ioLibrary_Driver/src/wizchip_spi.c
    ${PORT_DIR}/ioLibrary_Driver/src/wizchip_gpio_irq.c 
    ${PORT_DIR}/ioLibrary_Driver/src/wizchip_qspi_pio.c
    ${PORT_DIR}/timer/timer.c
)
target_include_directories(wiznet_port PUBLIC
    ${PORT_DIR}/ioLibrary_Driver/inc
    ${PORT_DIR}/timer
    ${PORT_DIR}
    ${FREERTOS_KERNEL_PATH}/include
    ${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2040/include
    application/include
)

target_compile_definitions(wiznet_port PUBLIC
    DEVICE_BOARD_NAME=W55RP20_EVB_PICO
    _WIZCHIP_SPI_SCLK_SPEED=40
)
target_link_libraries(wiznet_port PUBLIC
    pico_stdlib
    hardware_spi
    hardware_pio
    hardware_gpio
    wiznet_ioLibrary
    hardware_dma
    FreeRTOS-Kernel
)

pico_generate_pio_header(wiznet_port
    ${PORT_DIR}/ioLibrary_Driver/src/wizchip_qspi_pio.pio
)



    add_subdirectory(drivers/max7219)
    add_subdirectory(drivers/pcf8574)
    add_subdirectory(drivers/tca9535)
    add_subdirectory(drivers/rp2040_spi)
    add_subdirectory(platform/pico)
    add_subdirectory(drivers/ad7175)

    add_executable(${PROJECT_NAME}
        application/src/main.c
        application/src/http_task.c
        application/src/meter_json.c
        application/src/meter_http_cmd.c
        platform/pico/platform.c
        application/src/multimeter_state.c
        application/src/io.c
        application/src/flash.c
        application/src/cal.c
        application/src/storage.c
        application/src/menu.c
        application/src/scpi_commands.c
        application/src/scpi_core.c
        application/src/scpi_eth.c
        application/src/scpi_usb.c
    )

    add_dependencies(${PROJECT_NAME} generate_web_page)

    target_include_directories(${PROJECT_NAME} PRIVATE 
      application/include
      platform/pico/include
      ${IOLIBRARY_DIR}/Internet/httpServer
      ${IOLIBRARY_DIR}/Ethernet
      ${IOLIBRARY_DIR}/Ethernet/W5500
    )

    target_link_libraries(${PROJECT_NAME} PRIVATE
        max7219 rp2040_spi pico_stdlib hardware_spi hardware_i2c pcf8574 tca9535 hardware_pio
        FreeRTOS-Kernel FreeRTOS-Kernel-Heap4 scpi wiznet_port wiznet_ioLibrary platform_pico ad7175
    )

    target_compile_options(${PROJECT_NAME} PRIVATE
        -Wunused-variable
        -Wall
      )
    target_sources(${PROJECT_NAME} PRIVATE
    ${IOLIBRARY_DIR}/Internet/httpServer/httpServer.c
    ${IOLIBRARY_DIR}/Internet/httpServer/httpUtil.c
    ${IOLIBRARY_DIR}/Internet/httpServer/httpParser.c
    )

    pico_enable_stdio_usb(${PROJECT_NAME}  1)
    pico_enable_stdio_uart(${PROJECT_NAME} 0)
    pico_add_extra_outputs(${PROJECT_NAME})

elseif(PLATFORM STREQUAL "sim")
    add_subdirectory(platform/sim)

else()
    message(FATAL_ERROR "Unknown PLATFORM '${PLATFORM}'. Use -DPLATFORM=pico or -DPLATFORM=sim")
endif()
