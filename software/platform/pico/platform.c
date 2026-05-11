#include "hal.h"
#include "max7219.h"
#include "pico/stdlib.h"
#include "rp2040_spi.h"
#include <stdarg.h>
#include <stdio.h>

#define PIN_SCK 2u
#define PIN_MOSI 3u
#define PIN_CS 5u
#define SPI_INST 0u
#define SPI_CLOCK 8000000u

static max7219_t g_display;

static const rp2040_spi_config_t spi_cfg = {
    .spi_inst_index = SPI_INST,
    .pin_sck = PIN_SCK,
    .pin_mosi = PIN_MOSI,
    .pin_cs = PIN_CS,
    .clock_hz = SPI_CLOCK,
};

void platform_init(void) {
  stdio_init_all();

  uint32_t usb_wait = 0;
  while (!stdio_usb_connected() && usb_wait < 2000u) {
    sleep_ms(10);
    usb_wait += 10;
  }

  platform_buttons_init();
  rp2040_spi_init(&spi_cfg);
  max7219_hal_t hal = rp2040_spi_get_hal(&spi_cfg);
  max7219_set_font(&g_display, MAX7219_FONT_5X7);
  max7219_init(&g_display, &hal);
  max7219_set_brightness(&g_display, 0x01);
}

#warning                                                                       \
    "bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms) not implemented"
bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms) {

  return false;
  /* TODO: Implement receivers */
}

void platform_log(const char *fmt, ...) {
  va_list args;
  printf("[LOG] ");
  va_start(args, fmt);
  vprintf(fmt, args);
  va_end(args);
  printf("\n");
}

void platform_debug(const char *fmt, ...) {
  va_list args;
  printf("[DEBUG] ");
  va_start(args, fmt);
  vprintf(fmt, args);
  va_end(args);
  printf("\n");
}

void platform_display_printf(const char *fmt, ...) {
  char buf[32];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  max7219_write_string(&g_display, buf, MAX7219_ALIGN_RIGHT);
  max7219_flush(&g_display);
}

#warning "void platform_buttons_init(void) not implemented"
void platform_buttons_init(void) { /* TODO: Init I2C expanders */ }

#warning "void scan_buttons(void) not implemented"
void scan_buttons(void) { /* TODO: Periodically scan button states*/ }

#warning "bool platform_buttons_get_event(btn_event_t *event) not implemented "
bool platform_buttons_get_event(btn_event_t *event) {
  /* TODO: implement reading of buttons */
  (void)event;
  return false;
}
