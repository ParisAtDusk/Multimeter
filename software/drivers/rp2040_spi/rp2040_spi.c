#include "rp2040_spi.h"

#include "hardware/spi.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

/* -------------------------------------------------------------------------
 * Internal helper — resolve spi_inst_t* from index stored in config
 * ---------------------------------------------------------------------- */
static inline spi_inst_t *get_spi_inst(const rp2040_spi_config_t *cfg)
{
    return (cfg->spi_inst_index == 0) ? spi0 : spi1;
}

/* -------------------------------------------------------------------------
 * rp2040_spi_init
 * ---------------------------------------------------------------------- */
void rp2040_spi_init(const rp2040_spi_config_t *config)
{
    spi_inst_t *spi = get_spi_inst(config);

    /* Initialise the SPI peripheral at the requested baud rate.
     * spi_init() returns the actual frequency set; we discard it here
     * because minor rounding by the hardware is acceptable.               */
    spi_init(spi, config->clock_hz);

    /* MAX7219 requires SPI mode 0: CPOL=0, CPHA=0, MSB first, 8-bit.    */
    spi_set_format(spi,
                   8,               /* data bits              */
                   SPI_CPOL_0,      /* clock idle low         */
                   SPI_CPHA_0,      /* sample on leading edge */
                   SPI_MSB_FIRST);

    /* Assign SPI function to SCK and MOSI pins.                          */
    gpio_set_function(config->pin_sck,  GPIO_FUNC_SPI);
    gpio_set_function(config->pin_mosi, GPIO_FUNC_SPI);

    /* CS is driven manually as a GPIO so we have explicit control over
     * the latch pulse timing required by the MAX7219.                    */
    gpio_init(config->pin_cs);
    gpio_set_dir(config->pin_cs, GPIO_OUT);
    gpio_put(config->pin_cs, 1);   /* de-asserted / idle high */
}

/* -------------------------------------------------------------------------
 * HAL callbacks
 * ---------------------------------------------------------------------- */

void rp2040_spi_transfer(const uint8_t *data, size_t len, void *user_ctx)
{
    const rp2040_spi_config_t *cfg = (const rp2040_spi_config_t *)user_ctx;
    spi_inst_t *spi = get_spi_inst(cfg);

    /* spi_write_blocking blocks until all bytes have been shifted out.   */
    spi_write_blocking(spi, data, len);
}

void rp2040_spi_cs_assert(void *user_ctx)
{
    const rp2040_spi_config_t *cfg = (const rp2040_spi_config_t *)user_ctx;
    gpio_put(cfg->pin_cs, 0);   /* active low */
}

void rp2040_spi_cs_deassert(void *user_ctx)
{
    const rp2040_spi_config_t *cfg = (const rp2040_spi_config_t *)user_ctx;
    gpio_put(cfg->pin_cs, 1);   /* idle high — latches data into MAX7219 */
}

void rp2040_spi_delay_ms(uint32_t ms, void *user_ctx)
{
    (void)user_ctx;   /* not needed; pico sleep_ms is globally available */
    sleep_ms(ms);
}

/* -------------------------------------------------------------------------
 * rp2040_spi_get_hal
 * ---------------------------------------------------------------------- */
max7219_hal_t rp2040_spi_get_hal(const rp2040_spi_config_t *config)
{
    max7219_hal_t hal;
    hal.spi_transfer  = rp2040_spi_transfer;
    hal.cs_assert     = rp2040_spi_cs_assert;
    hal.cs_deassert   = rp2040_spi_cs_deassert;
    hal.delay_ms      = rp2040_spi_delay_ms;
    hal.user_ctx      = (void *)config;   /* cast away const; HAL only reads */
    return hal;
}
