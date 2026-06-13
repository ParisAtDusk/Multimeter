add_library(platform_pico 
  platform.c
  ${IOLIBRARY_DIR}/Internet/DHCP/dhcp.c
)

target_include_directories(platform_pico PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/include
    ${CMAKE_SOURCE_DIR}/application/include
    ${IOLIBRARY_DIR}/Internet/DHCP
)

target_link_libraries(platform_pico PUBLIC
    hardware_i2c
    hardware_gpio
    hardware_spi
    pico_stdlib
    tca9535
    pcf8574
    max7219
    wiznet_port
    rp2040_spi
    pico_stdio_usb
    ad7175
)
