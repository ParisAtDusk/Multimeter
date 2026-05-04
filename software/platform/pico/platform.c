#include "hal.h"
#include "max7219.h"
#include "rp2040_spi.h"
#include "pico/stdlib.h"

#define PIN_SCK    2u
#define PIN_MOSI   3u
#define PIN_CS     5u
#define SPI_INST   0u
#define SPI_CLOCK  8000000u

static max7219_t g_display;

static const rp2040_spi_config_t spi_cfg = {
    .spi_inst_index = SPI_INST,
    .pin_sck        = PIN_SCK,
    .pin_mosi       = PIN_MOSI,
    .pin_cs         = PIN_CS,
    .clock_hz       = SPI_CLOCK,
};

void platform_init(void)
{
    stdio_init_all();

    uint32_t usb_wait = 0;
    while (!stdio_usb_connected() && usb_wait < 2000u) {
        sleep_ms(10);
        usb_wait += 10;
    }

    rp2040_spi_init(&spi_cfg);
    max7219_hal_t hal = rp2040_spi_get_hal(&spi_cfg);
    max7219_set_font(&g_display, MAX7219_FONT_5X7);
    max7219_init(&g_display, &hal);
    max7219_set_brightness(&g_display, 0x01);
}

void platform_display(uint32_t value_uv)
{
    max7219_printf(&g_display, MAX7219_ALIGN_RIGHT,
                   "%lu.%04lumV", value_uv / 10000u, value_uv % 10000u);
    max7219_flush(&g_display);
}
