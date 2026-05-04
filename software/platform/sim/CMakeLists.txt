# platform/sim/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)
project(MultimeterSim)

set(FREERTOS_KERNEL_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../toolchain/freertos-kernel")

add_executable(sim
    ../../application/src/main.c
    platform.c
    ${FREERTOS_KERNEL_PATH}/tasks.c
    ${FREERTOS_KERNEL_PATH}/queue.c
    ${FREERTOS_KERNEL_PATH}/list.c
    ${FREERTOS_KERNEL_PATH}/timers.c
    ${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix/port.c
    ${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix/utils/wait_for_event.c
    ${FREERTOS_KERNEL_PATH}/portable/MemMang/heap_4.c
)

target_include_directories(sim PRIVATE
    ../../application/include
    ${FREERTOS_KERNEL_PATH}/include
    ${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix
    ${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/Posix/utils
    .    # FreeRTOSConfig.h for POSIX
)

target_compile_options(sim PRIVATE -g -fsanitize=address)
target_link_options(sim PRIVATE -fsanitize=address)
target_link_libraries(sim PRIVATE pthread)
