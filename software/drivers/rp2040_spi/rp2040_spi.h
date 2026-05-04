#ifndef RP2040_SPI_H
#define RP2040_SPI_H

#include <stdint.h>
#include <stddef.h>
#include "max7219.h"   /* for max7219_hal_t */

#ifdef __cplusplus
extern "C" {
#endif

/*
 * RP2040 SPI configuration for the MAX7219 daisy-chain.
 *
 * Hardware SPI peripheral, CPOL=0 CPHA=0 (SPI mode 0), 8 MHz.
 * CS is driven as a plain GPIO (active-low) because the MAX7219 latches
 * data on the rising edge of CS, which is simpler to control manually than
 * via the SPI peripheral's built-in CS output.
 */

/** Opaque context for the RP2040 SPI HAL implementation. */
typedef struct {
    size_t          spi_inst_index; /* 0 = spi0, 1 = spi1              */
    size_t          pin_sck;        /* GPIO for SPI clock               */
    size_t          pin_mosi;       /* GPIO for SPI MOSI                */
    size_t          pin_miso; 
    size_t          pin_cs;         /* GPIO for chip-select (active-low) */
    size_t          clock_hz;       /* SPI baud rate in Hz              */
} rp2040_spi_config_t;

/**
 * Initialise the RP2040 SPI peripheral and GPIO pins.
 *
 * After this call, populate a max7219_hal_t with the four function pointers
 * from this translation unit (spi_transfer, cs_assert, cs_deassert,
 * delay_ms) and set hal.user_ctx = &config before passing it to
 * max7219_init().
 *
 * @param config  Pointer to a caller-allocated, caller-initialised config
 *                struct.  Must remain valid for the lifetime of the driver.
 */
void rp2040_spi_init(const rp2040_spi_config_t *config);

/**
 * Build and return a max7219_hal_t wired to the RP2040 SPI implementation.
 *
 * @param config  Same pointer passed to rp2040_spi_init().
 * @return        A fully populated max7219_hal_t ready for max7219_init().
 */
max7219_hal_t rp2040_spi_get_hal(const rp2040_spi_config_t *config);

/* -------------------------------------------------------------------------
 * HAL callbacks — exposed so they can be stored in function-pointer structs.
 * Normal application code should use rp2040_spi_get_hal() instead.
 * ---------------------------------------------------------------------- */
void rp2040_spi_transfer(const uint8_t *data, size_t len, void *user_ctx);
void rp2040_spi_cs_assert(void *user_ctx);
void rp2040_spi_cs_deassert(void *user_ctx);
void rp2040_spi_delay_ms(uint32_t ms, void *user_ctx);

#ifdef __cplusplus
}
#endif

#endif /* RP2040_SPI_H */
