/*
 * main.c — 8-digit counter displayed on 8× MAX7219 LED matrix modules.
 *
 * Counter runs from 0 to 99 999 999, incrementing once per second.
 * All display logic lives in the max7219 layer; this file only wires the
 * hardware driver to the display library and drives the counter loop.
 */

#include "pico/stdlib.h"

#include "max7219.h"
#include "rp2040_spi.h"

/* -------------------------------------------------------------------------
 * Pin assignments (adjust to match your PCB layout)
 *
 *   SPI0 on the Pico:
 *     GP2  — SCK   (SPI0 CLK)
 *     GP3  — MOSI  (SPI0 TX)
 *     GP5  — CS    (manual GPIO, active-low)
 * ---------------------------------------------------------------------- */
#define PIN_SCK     2u
#define PIN_MOSI    3u
#define PIN_CS      5u
#define SPI_INST    0u          /* 0 = spi0 */
#define SPI_CLOCK   8000000u    /* 8 MHz */

/* -------------------------------------------------------------------------
 * Counter limits
 * ---------------------------------------------------------------------- */
#define COUNTER_MAX     99999999u
#define TICK_MS         500u



/* -------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------- */
int main(void)
{
    /* Initialise pico stdlib (clocks, UART for debug if desired).        */
    stdio_init_all();

    /* ------------------------------------------------------------------
     * Layer 2: initialise the RP2040 SPI peripheral.
     * ------------------------------------------------------------------ */
    static const rp2040_spi_config_t spi_cfg = {
        .spi_inst_index = SPI_INST,
        .pin_sck        = PIN_SCK,
        .pin_mosi       = PIN_MOSI,
        .pin_cs         = PIN_CS,
        .clock_hz       = SPI_CLOCK,
    };
    rp2040_spi_init(&spi_cfg);

    /* ------------------------------------------------------------------
     * Build the HAL struct from the RP2040 driver.
     * ------------------------------------------------------------------ */
    max7219_hal_t hal = rp2040_spi_get_hal(&spi_cfg);

    /* ------------------------------------------------------------------
     * Layer 1: initialise the MAX7219 display library.
     * ------------------------------------------------------------------ */
    max7219_t display;
    max7219_set_font(&display, MAX7219_FONT_5X7);
    max7219_init(&display, &hal);

    /* Mid-brightness is comfortable for indoor use. */
    max7219_set_brightness(&display, 0x01);

    /* ------------------------------------------------------------------
     * Counter loop: 0 → 99 999 999, one second per tick.
     * ------------------------------------------------------------------ */
 

  uint32_t counter = 9999999u;


    for (;;) {
        max7219_printf(&display, MAX7219_ALIGN_RIGHT, "%lu.%04lumV", counter/10000, counter % 10000);

        max7219_flush(&display);

        sleep_ms(TICK_MS);

        counter = (counter >= COUNTER_MAX) ? 0u : counter + 1u;
    }
    /* Unreachable */
    return 0;
}



