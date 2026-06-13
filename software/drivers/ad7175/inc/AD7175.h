/**
 * @file  ad7175.h
 * @brief AD7175-8 platform-agnostic driver API.
 *
 * The driver is fully decoupled from the hardware layer.  All SPI traffic
 * and DRDY observation are routed through a callback table supplied by the
 * caller (typically platform.c for RP2040, or a unit-test stub).
 *
 * Typical usage
 * ─────────────
 *  1. Fill an ad7175_io_t with your platform callbacks.
 *  2. Populate ad7175_regs[] with the desired configuration.
 *  3. Call ad7175_setup().
 *  4. Call ad7175_wait_for_ready() + ad7175_read_data() in a loop.
 */

#ifndef AD7175_H
#define AD7175_H

#include "AD7175_regs.h"
#include <stdbool.h>
#include <stdint.h>

/* ── Return codes ───────────────────────────────────────────────────────────
 */

typedef enum {
  AD7175_OK = 0,
  AD7175_ERR_SPI = -1,     /**< SPI transfer failed              */
  AD7175_ERR_CRC = -2,     /**< CRC/checksum mismatch            */
  AD7175_ERR_TIMEOUT = -3, /**< Timed out waiting for DRDY       */
  AD7175_ERR_ID = -4,      /**< Unexpected device ID             */
  AD7175_ERR_ADC = -5,     /**< ADC_ERROR bit set in STATUS reg  */
  AD7175_ERR_PARAM = -6,   /**< Bad parameter                    */
} ad7175_err_t;

typedef enum {
  ENHFILT_27SPS_47DB = 2, /* 27.27 SPS, 36.67ms settling, 47 dB  */
  ENHFILT_25SPS_62DB = 3, /* 25 SPS,    40ms settling,    62 dB  */
  ENHFILT_20SPS_85DB = 5, /* 20 SPS,    50ms settling,    85 dB  */
  ENHFILT_16SPS_90DB = 6, /* 16.667 SPS, 60ms settling,   90 dB  */
} ad7175_enhfilt_t;

/** ADC Mode values for ADCMODE_MODE() */
typedef enum {
  ADCMODE_CONTINUOUS = 0x0,
  ADCMODE_SINGLE = 0x1,
  ADCMODE_STANDBY = 0x2,
  ADCMODE_POWERDOWN = 0x3,
  ADCMODE_CAL_INT_OFF = 0x4, /**< Internal offset calibration  */
  ADCMODE_CAL_SYS_OFF = 0x6, /**< System  offset calibration   */
  ADCMODE_CAL_SYS_FS = 0x7,  /**< System full-scale calibration */
} adcmode_mode_t;

/** Clock source values for ADCMODE_CLKSEL() */
typedef enum {
  ADCMODE_CLK_INT = 0x0,     /**< Internal oscillator (default)           */
  ADCMODE_CLK_INT_OUT = 0x1, /**< Int. osc + output on XTAL2/CLKIO        */
  ADCMODE_CLK_EXT = 0x2,     /**< External clock on XTAL2/CLKIO           */
  ADCMODE_CLK_XTAL = 0x3,    /**< External crystal on XTAL1/XTAL2         */
} adcmode_clk_t;

/* ── Platform I/O callback table ─────────────────────────────────────────── */

/**
 * @brief Platform I/O callbacks.
 *
 * The driver never touches hardware directly; it calls these functions.
 * Implement them in platform.c (or a test double).
 *
 * All SPI transfers use the AD7175 framing convention:
 *   - Full-duplex: tx and rx buffers are the same length.
 *   - CS is asserted (low) for the entire transfer.
 *   - Clock: SPI Mode 3 (CPOL=1, CPHA=1).
 *   - MSB first.
 *
 * @note  The DOUT/RDY pin is SHARED with MISO.  After CS rises, MISO
 *        reverts to the RDY signal.  The driver NEVER polls DRDY inside
 *        a CS-asserted transaction; it only polls via drdy_is_low().
 */
typedef struct {
  /**
   * @brief Perform a full-duplex SPI transfer (CS managed by callee).
   *
   * @param tx_buf   Data to transmit (len bytes).
   * @param rx_buf   Buffer for received data (len bytes).
   * @param len      Number of bytes to transfer.
   * @return         AD7175_OK on success, AD7175_ERR_SPI on error.
   */
  ad7175_err_t (*spi_transfer)(const uint8_t *tx_buf, uint8_t *rx_buf,
                               uint8_t len);

  /**
   * @brief Return true when the DOUT/RDY pin is LOW.
   *
   * AD7175 pulls DRDY low when a new conversion is ready.
   * This function is called ONLY when CS is high (between SPI frames).
   *
   * @return true  if DRDY pin is low (data ready).
   * @return false if DRDY pin is high (not ready / awaiting conversion).
   */
  bool (*drdy_is_low)(void);

  /**
   * @brief Busy-wait for at least us microseconds.
   *
   * Used during reset and power-up sequences.
   */
  void (*delay_us)(uint32_t us);
} ad7175_io_t;

/* ── Driver handle ──────────────────────────────────────────────────────────
 */

/**
 * @brief Driver instance context.
 *
 * Allocate one per physical AD7175-8.  Zero-initialize before calling
 * ad7175_setup().
 */
typedef struct {
  const ad7175_io_t *io; /**< Platform callbacks (must outlive handle) */
  bool crc_enabled;      /**< True when CRC mode is active             */
} ad7175_t;

/* ── Public API ─────────────────────────────────────────────────────────────
 */

/**
 * @brief Issue a hardware reset (64 SCLKs with DIN=1).
 *
 * After reset, wait ≥500 µs before further communication.
 * The driver calls this automatically from ad7175_setup().
 *
 * @param dev  Driver handle.
 * @return AD7175_OK or error code.
 */
ad7175_err_t ad7175_reset(ad7175_t *dev);

/**
 * @brief Verify the ID register against the expected 0x3CDx value.
 *
 * @param dev  Driver handle.
 * @return AD7175_OK or AD7175_ERR_ID.
 */
ad7175_err_t ad7175_verify_id(ad7175_t *dev);

/**
 * @brief Read a register from the device.
 *
 * The cached value is stored in ad7175_regs[idx].value.
 *
 * @param dev  Driver handle.
 * @param idx  Register index (ad7175_reg_idx_t).
 * @return AD7175_OK, AD7175_ERR_SPI, or AD7175_ERR_CRC.
 */
ad7175_err_t ad7175_read_reg(ad7175_t *dev, ad7175_reg_idx_t idx);

/**
 * @brief Write a register to the device.
 *
 * Uses the value in ad7175_regs[idx].value.
 *
 * @param dev  Driver handle.
 * @param idx  Register index (ad7175_reg_idx_t).
 * @return AD7175_OK or AD7175_ERR_SPI.
 */
ad7175_err_t ad7175_write_reg(ad7175_t *dev, ad7175_reg_idx_t idx);

ad7175_err_t ad7175_set_clock_source(ad7175_t *dev, adcmode_clk_t clk);

/**
 * @brief Wait until a new conversion result is available.
 *
 * Polls the DRDY pin via io->drdy_is_low().  CS is NOT asserted during
 * polling, preserving the shared DOUT/RDY pin behaviour.
 *
 * Falls back to polling the STATUS register when the drdy_is_low callback
 * is NULL (e.g. in 3-wire mode without a dedicated DRDY interrupt line).
 *
 * @param dev      Driver handle.
 * @param timeout  Maximum number of poll iterations before returning
 *                 AD7175_ERR_TIMEOUT.  Use 0 for no timeout (not recommended).
 * @return AD7175_OK or AD7175_ERR_TIMEOUT.
 */
ad7175_err_t ad7175_wait_for_ready(ad7175_t *dev, uint32_t timeout);

/**
 * @brief Read the conversion result.
 *
 * Reads the DATA register.  The raw 24-bit (or 32-bit with DATA_STAT)
 * conversion code is returned in *data.  For bipolar mode the code is
 * offset binary; for unipolar it is straight binary.
 *
 * @param dev   Driver handle.
 * @param data  Output: raw conversion code.
 * @return AD7175_OK or error code.
 */
ad7175_err_t ad7175_read_data(ad7175_t *dev, int32_t *data);

/**
 * @brief Full initialisation sequence.
 *
 * 1. Resets the device.
 * 2. Verifies the device ID.
 * 3. Writes all configuration registers from the ad7175_regs[] table.
 * 4. Configures CRC state from REG_INTF_MODE.
 *
 * @param dev  Driver handle (zero-initialise before calling).
 * @param io   Platform callbacks – must remain valid for the lifetime of dev.
 * @return AD7175_OK or error code.
 */
ad7175_err_t ad7175_setup(ad7175_t *dev, const ad7175_io_t *io);

/**
 * @brief Compute the 8-bit CRC over a byte buffer.
 *
 * Polynomial: x^8 + x^2 + x + 1 (0x07, MSB-first).
 * Initial value: 0xFF.
 *
 * @param buf      Input bytes.
 * @param len      Number of bytes.
 * @return 8-bit CRC result.
 */
uint8_t ad7175_compute_crc(const uint8_t *buf, uint8_t len);

ad7175_err_t ad7175_set_channel_diff(ad7175_t *dev, ad7175_reg_idx_t ch_idx,
                                     bool enable, uint8_t setup_sel,
                                     uint8_t pos_input, uint8_t neg_input);

ad7175_err_t ad7175_set_buffering(ad7175_t *dev, ad7175_reg_idx_t setup_idx,
                                  bool ref_buf_p, bool ref_buf_m,
                                  bool ain_buf_p, bool ain_buf_m);

ad7175_err_t ad7175_set_filter(ad7175_t *dev, ad7175_reg_idx_t filt_idx,
                               uint8_t order, bool odr_en, uint16_t odr_code);

ad7175_err_t ad7175_set_gpio_out(ad7175_t *dev, uint8_t pin, bool is_output,
                                 bool state);

ad7175_err_t ad7175_set_sampling_rate(ad7175_t *dev, ad7175_reg_idx_t filt_idx,
                                      ad7175_odr_t odr_code);
ad7175_err_t ad7175_set_reference_source(ad7175_t *dev,
                                         ad7175_reg_idx_t setup_idx,
                                         ad7175_ref_t ref_src);

ad7175_err_t ad7175_set_50_60hz_rejection(ad7175_t *dev,
                                          ad7175_reg_idx_t filt_idx,
                                          bool enable, ad7175_enhfilt_t mode);

ad7175_err_t ad7175_set_ain_buffers(ad7175_t *dev, ad7175_reg_idx_t setup_idx,
                                    bool enable);

ad7175_err_t ad7175_read_temperature(ad7175_t *dev, int32_t *temp_mdegC);

ad7175_err_t ad7175_calibrate_internal_offset(ad7175_t *dev);
#endif /* AD7175_H */
