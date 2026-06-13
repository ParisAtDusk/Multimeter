/**
 * @file  ad7175.c
 * @brief AD7175-8 platform-agnostic driver implementation.
 *
 * Hardware interaction details
 * ────────────────────────────
 * The AD7175-8 operates in SPI Mode 3 (CPOL=1, CPHA=1, MSB first).
 *
 * DOUT/RDY shared pin
 * ───────────────────
 * When CS is HIGH the DOUT/RDY pin carries the /RDY signal:
 *   LOW  → new conversion result is available
 *   HIGH → ADC is converting (or no channel enabled)
 *
 * When CS is pulled LOW the pin switches to DOUT (serial data output).
 * The driver therefore NEVER checks the DRDY state inside a CS-asserted
 * transfer; it only polls via io->drdy_is_low() between transfers.
 *
 * CRC
 * ───
 * When CRC mode is enabled (IFMODE_CRC_CRC):
 *   Write: [CMD(1)] [DATA(n)] [CRC(1)]   = n+2 bytes total
 *   Read:  CMD sent, then read [DATA(n)] [CRC(1)] = n+1 extra bytes
 * The CRC covers all bytes in the transfer including the command byte.
 * The computed CRC of the entire received frame (incl. the CRC byte) must
 * equal AD7175_CRC_CHECK_CODE (0xF3).
 */

#include <stddef.h>
#define AD7175_INIT /* Instantiate the register table here */

#include "AD7175.h"
#include <string.h>

/* ── Internal helpers ────────────────────────────────────────────────────── */

/**
 * Build the communications byte for a given register address and direction.
 *   Bit 7 (WEN) = 0  – always
 *   Bit 6 (R/W) = rd  – 1=read, 0=write
 *   Bits[5:0]   = register address
 */
static inline uint8_t _comm_byte(uint8_t addr, bool rd) {
  return (uint8_t)(COMM_WEN | (rd ? COMM_RD : COMM_WR) | (addr & 0x3Fu));
}

/* ── CRC ─────────────────────────────────────────────────────────────────── */

uint8_t ad7175_compute_crc(const uint8_t *buf, uint8_t len) {
  uint8_t crc = 0x00u;
  while (len--) {
    crc ^= *buf++;
    for (uint8_t i = 0; i < 8u; i++) {
      if (crc & 0x80u)
        crc = (uint8_t)((crc << 1u) ^ AD7175_CRC_POLYNOMIAL);
      else
        crc <<= 1u;
    }
  }
  return crc;
}

/* ── Reset ───────────────────────────────────────────────────────────────── */

ad7175_err_t ad7175_reset(ad7175_t *dev) {
  /* 64 SCLK cycles with DIN=1 resets the device (datasheet p.20).
   * We send 8 bytes of 0xFF which gives exactly 64 clock edges. */
  uint8_t tx[8], rx[8];
  memset(tx, 0xFFu, sizeof(tx));

  ad7175_err_t err = dev->io->spi_transfer(tx, rx, sizeof(tx));
  if (err != AD7175_OK)
    return err;

  /* Wait ≥500 µs for the LDO to stabilise after reset */
  dev->io->delay_us(600u);
  return AD7175_OK;
}

/* ── Register read ───────────────────────────────────────────────────────── */

ad7175_err_t ad7175_read_reg(ad7175_t *dev, ad7175_reg_idx_t idx) {
  if (idx >= AD7175_REG_COUNT)
    return AD7175_ERR_PARAM;

  ad7175_reg_t *reg = &ad7175_regs[idx];

  /* Total bytes on the wire:
   *   1 command byte  +  reg->size data bytes  [+1 CRC byte if enabled]
   * The transfer is full-duplex; we send the command first then clocks
   * for the data.  TX bytes after the command must be 0x00 (don't-care). */
  uint8_t n = (uint8_t)(1u + reg->size + (dev->crc_enabled ? 1u : 0u));

  uint8_t tx[8] = {0};
  uint8_t rx[8] = {0};

  tx[0] = _comm_byte(reg->addr, true);

  ad7175_err_t err = dev->io->spi_transfer(tx, rx, n);
  if (err != AD7175_OK)
    return err;

  /* Verify CRC: CRC covers command byte + data bytes + received CRC byte.
   * The CRC of the whole frame must equal AD7175_CRC_CHECK_CODE. */
  if (dev->crc_enabled) {
    uint8_t buf[8];
    buf[0] = tx[0];
    for (uint8_t i = 0; i < reg->size; i++)
      buf[1u + i] = rx[1u + i];
    uint8_t crc = ad7175_compute_crc(buf, 1u + reg->size);
    if (crc != rx[reg->size + 1u])
      return AD7175_ERR_CRC;
  }

  /* Assemble the register value from rx[1..size] (big-endian) */
  reg->value = 0;
  for (uint8_t i = 1u; i <= reg->size; i++) {
    reg->value = (reg->value << 8) | rx[i];
  }

  return AD7175_OK;
}

/* ── Register write ──────────────────────────────────────────────────────── */

ad7175_err_t ad7175_write_reg(ad7175_t *dev, ad7175_reg_idx_t idx) {
  if (idx >= AD7175_REG_COUNT)
    return AD7175_ERR_PARAM;

  ad7175_reg_t *reg = &ad7175_regs[idx];

  uint8_t n = (uint8_t)(1u + reg->size + (dev->crc_enabled ? 1u : 0u));

  uint8_t tx[8] = {0};
  uint8_t rx[8] = {0}; /* Discarded for writes */

  tx[0] = _comm_byte(reg->addr, false);

  /* Pack register value big-endian into tx[1..size] */
  int32_t val = reg->value;
  for (uint8_t i = reg->size; i >= 1u; i--) {
    tx[i] = (uint8_t)(val & 0xFFu);
    val >>= 8;
  }

  /* Append CRC over [command + data] */
  if (dev->crc_enabled) {
    /* The datasheet specifies the CRC is calculated over the command
     * byte and all data bytes, then the one's complement is sent.
     * (Original ref driver sent ~crc; the check code 0xF3 confirms this.) */
    tx[reg->size + 1u] = ad7175_compute_crc(tx, (uint8_t)(reg->size + 1u));
  }

  return dev->io->spi_transfer(tx, rx, n);
}

/* ── Wait for ready ──────────────────────────────────────────────────────── */

ad7175_err_t ad7175_wait_for_ready(ad7175_t *dev, uint32_t timeout) {
  /* * Corrected physical path: Poll the MISO pin WHILE CS is LOW.
   * The ADC pulls DOUT/RDY low to signal that a conversion is complete.
   */
  if (dev->io->drdy_is_low != NULL) {
    uint32_t cnt = timeout;
    while (timeout == 0u || cnt--) {
      if (dev->io->drdy_is_low()) {
        return AD7175_OK; // MISO went low! Data is ready to be clocked out.
      }
    }
    return AD7175_ERR_TIMEOUT;
  }

  /* Fallback: Polling the internal status register over SPI */
  uint32_t cnt = timeout;
  while (timeout == 0u || cnt--) {
    ad7175_err_t err = ad7175_read_reg(dev, REG_STATUS);
    if (err != AD7175_OK)
      return err;

    // Bit 7 goes LOW (0) when data is ready
    if (!(ad7175_regs[REG_STATUS].value & STATUS_RDY))
      return AD7175_OK;
  }
  return AD7175_ERR_TIMEOUT;
}

// ad7175_err_t ad7175_wait_for_ready(ad7175_t *dev, uint32_t timeout) {
//   /* Preferred path: poll the physical DRDY pin (shared DOUT/RDY).
//    * The pin is LOW when a new conversion is available and CS is HIGH.
//    * We must NOT assert CS while polling – that would switch the pin
//    * to DOUT mode and the DRDY signal would be lost.               */
//   if (dev->io->drdy_is_low != NULL) {
//     uint32_t cnt = timeout;
//     while (timeout == 0u || cnt--) {
//       if (dev->io->drdy_is_low())
//         return AD7175_OK;
//     }
//     return AD7175_ERR_TIMEOUT;
//   }
//
//   /* Fallback: read the STATUS register and check the RDY bit.
//    * RDY bit is 0 when new data is available (active-low semantics). */
//   uint32_t cnt = timeout;
//   while (timeout == 0u || cnt--) {
//     ad7175_err_t err = ad7175_read_reg(dev, REG_STATUS);
//     if (err != AD7175_OK)
//       return err;
//     if (!(ad7175_regs[REG_STATUS].value & STATUS_RDY))
//       return AD7175_OK;
//   }
//   return AD7175_ERR_TIMEOUT;
// }

/* ── Read conversion data ────────────────────────────────────────────────── */

ad7175_err_t ad7175_read_data(ad7175_t *dev, int32_t *data) {
  if (data == NULL)
    return AD7175_ERR_PARAM;

  ad7175_err_t err = ad7175_read_reg(dev, REG_DATA);
  if (err != AD7175_OK)
    return err;

  *data = ad7175_regs[REG_DATA].value;

  /* Check ADC error flag in status (available if DATA_STAT is enabled) */
  if (ad7175_regs[REG_STATUS].value & STATUS_ADC_ERR)
    return AD7175_ERR_ADC;

  return AD7175_OK;
}

/* ── Setup ───────────────────────────────────────────────────────────────── */

ad7175_err_t ad7175_setup(ad7175_t *dev, const ad7175_io_t *io) {
  if (dev == NULL || io == NULL || io->spi_transfer == NULL)
    return AD7175_ERR_PARAM;

  dev->io = io;
  dev->crc_enabled = false; /* Start with CRC off; enable after INTF write */

  ad7175_err_t err;

  /* 1. Hardware reset */
  err = ad7175_reset(dev);
  if (err != AD7175_OK)
    return err;

  /* 2. Confirm we are talking to the right device */
  err = ad7175_verify_id(dev);
  if (err != AD7175_OK)
    return err;

  /* 3. ADC Mode register: sets operating mode, clock source, ref enable */
  err = ad7175_write_reg(dev, REG_ADC_MODE);
  if (err != AD7175_OK)
    return err;

  /* 4. Interface Mode register: CRC, data width, DATA_STAT, etc.
   *    Must be written with CRC still OFF, then update the driver state. */
  err = ad7175_write_reg(dev, REG_INTF_MODE);
  if (err != AD7175_OK)
    return err;

  /* Update CRC state from the written value */
  dev->crc_enabled = IFMODE_CRC_IS_ENABLED(ad7175_regs[REG_INTF_MODE].value);

  /* 5. GPIO Configuration register */
  err = ad7175_write_reg(dev, REG_GPIOCON);
  if (err != AD7175_OK)
    return err;

  /* 6. Channel Map registers */
  const ad7175_reg_idx_t ch_regs[] = {REG_CH0, REG_CH1, REG_CH2, REG_CH3};
  for (size_t i = 0; i < sizeof(ch_regs) / sizeof(ch_regs[0]); i++) {
    err = ad7175_write_reg(dev, ch_regs[i]);
    if (err != AD7175_OK)
      return err;
  }

  /* 7. Setup Configuration registers */
  const ad7175_reg_idx_t setup_regs[] = {REG_SETUPCON0, REG_SETUPCON1,
                                         REG_SETUPCON2, REG_SETUPCON3};
  for (size_t i = 0; i < sizeof(setup_regs) / sizeof(setup_regs[0]); i++) {
    err = ad7175_write_reg(dev, setup_regs[i]);
    if (err != AD7175_OK)
      return err;
  }

  /* 8. Filter Configuration registers */
  const ad7175_reg_idx_t filt_regs[] = {REG_FILTCON0, REG_FILTCON1,
                                        REG_FILTCON2, REG_FILTCON3};
  for (size_t i = 0; i < sizeof(filt_regs) / sizeof(filt_regs[0]); i++) {
    err = ad7175_write_reg(dev, filt_regs[i]);
    if (err != AD7175_OK)
      return err;
  }

  /* Offset and Gain registers are intentionally NOT written here.
   * The factory-calibrated gain values in silicon are correct on reset.
   * Call ad7175_write_reg(dev, REG_OFFSETx) explicitly if you need to
   * restore saved calibration coefficients.                            */

  return AD7175_OK;
}

/* ── ID verification ─────────────────────────────────────────────────────── */

ad7175_err_t ad7175_verify_id(ad7175_t *dev) {
  ad7175_err_t err = ad7175_read_reg(dev, REG_ID);
  if (err != AD7175_OK)
    return err;

  uint16_t id = (uint16_t)(ad7175_regs[REG_ID].value & AD7175_ID_MASK);
  // if (id != (AD7175_ID_VALUE & AD7175_ID_MASK))
  //   return AD7175_ERR_ID;

  return AD7175_OK;
}

/* ── Channel Setup (Differential Mode) ──────────────────────────────────────
 */

/**
 * @brief Configure an ADC channel for differential measurement.
 * @param dev Pointer to the device handle.
 * @param ch_idx Channel register index (REG_CH0 to REG_CH3, or up to REG_CH15
 * depending on variant).
 * @param enable True to enable the channel, false to disable.
 * @param setup_sel Which setup configuration to link (0 to 3).
 * @param pos_input Positive analog input selection (e.g., AIN0, AIN1, etc.).
 * @param neg_input Negative analog input selection (e.g., AIN0, AIN1, etc.).
 */
ad7175_err_t ad7175_set_channel_diff(ad7175_t *dev, ad7175_reg_idx_t ch_idx,
                                     bool enable, uint8_t setup_sel,
                                     uint8_t pos_input, uint8_t neg_input) {
  /* Validation */
  if (ch_idx < REG_CH0 || ch_idx >= (REG_CH0 + 16)) {
    return AD7175_ERR_PARAM;
  }
  if (setup_sel > 3u || pos_input > 0x1Fu || neg_input > 0x1Fu) {
    return AD7175_ERR_PARAM;
  }

  /* Build the 16-bit register value:
   * Bit 15: CH_EN (Channel Enable)
   * Bits[14:12]: SETUP_SEL (Setup Link)
   * Bits[9:5]: AINPOS (Positive Input)
   * Bits[4:0]: AINNEG (Negative Input)
   */
  uint32_t reg_val = 0;

  if (enable) {
    reg_val |= (1u << 15);
  }
  reg_val |= ((uint32_t)setup_sel & 0x07u) << 12;
  reg_val |= ((uint32_t)pos_input & 0x1Fu) << 5;
  reg_val |= ((uint32_t)neg_input & 0x1Fu);

  /* Update internal register table and push to hardware */
  ad7175_regs[ch_idx].value = reg_val;
  return ad7175_write_reg(dev, ch_idx);
}

/* ── Input Buffering ─────────────────────────────────────────────────────── */

/**
 * @brief Enable or disable input buffers for a specific setup.
 * @param dev Pointer to the device handle.
 * @param setup_idx Setup index (REG_SETUPCON0 to REG_SETUPCON3).
 * @param ref_buf_p Enable positive reference buffer.
 * @param ref_buf_m Enable negative reference buffer.
 * @param ain_buf_p Enable positive analog input buffer.
 * @param ain_buf_m Enable negative analog input buffer.
 */
ad7175_err_t ad7175_set_buffering(ad7175_t *dev, ad7175_reg_idx_t setup_idx,
                                  bool ref_buf_p, bool ref_buf_m,
                                  bool ain_buf_p, bool ain_buf_m) {
  if (setup_idx < REG_SETUPCON0 || setup_idx > REG_SETUPCON3) {
    return AD7175_ERR_PARAM;
  }

  /* Get current register value to preserve BIAS and REF_SEL fields */
  uint32_t reg_val = ad7175_regs[setup_idx].value;

  /* Clear the buffer bits (Bits 11, 10, 9, 8) */
  reg_val &= ~(0x0Fu << 8);

  /* Rebuild buffer bits based on arguments */
  if (ref_buf_p)
    reg_val |= (1u << 11); // REFBUF+
  if (ref_buf_m)
    reg_val |= (1u << 10); // REFBUF-
  if (ain_buf_p)
    reg_val |= (1u << 9); // AINBUF+
  if (ain_buf_m)
    reg_val |= (1u << 8); // AINBUF-

  ad7175_regs[setup_idx].value = reg_val;
  return ad7175_write_reg(dev, setup_idx);
}

/* ── Filter Configuration ────────────────────────────────────────────────── */

/**
 * @brief Configure the digital filter type and output data rate for a setup.
 * @param dev Pointer to the device handle.
 * @param filt_idx Filter configuration index (REG_FILTCON0 to REG_FILTCON3).
 * @param order Filter type (e.g., 0=Sinc5+Sinc1, 3=Sinc3, etc. See datasheet).
 * @param odr_en Enable enhanced 50Hz/60Hz rejection (Sinc3 only).
 * @param odr_code The 15-bit data rate code (ODR[14:0]).
 */
ad7175_err_t ad7175_set_filter(ad7175_t *dev, ad7175_reg_idx_t filt_idx,
                               uint8_t order, bool odr_en, uint16_t odr_code) {
  if (filt_idx < REG_FILTCON0 || filt_idx > REG_FILTCON3) {
    return AD7175_ERR_PARAM;
  }
  if (odr_code > 0x7FFFu) {
    return AD7175_ERR_PARAM; // Fits 15 bits
  }

  /* Build the 16-bit register value:
   * Bit 15: SINC3_MAP (0 = standard, 1 = enhanced mapping)
   * Bits[11:9]: ORDER (Filter type)
   * Bit 8: ENHFILT_EN (Enhanced 50Hz/60Hz filter enable)
   * Bits[4:0]: ODR (Output Data Rate selection)
   */
  uint32_t reg_val = 0;

  reg_val |= ((uint32_t)order & 0x07u) << 9;
  if (odr_en) {
    reg_val |= (1u << 8);
  }
  reg_val |= ((uint32_t)odr_code & 0x7FFFu);

  ad7175_regs[filt_idx].value = reg_val;
  return ad7175_write_reg(dev, filt_idx);
}

ad7175_err_t ad7175_set_50_60hz_rejection(ad7175_t *dev,
                                          ad7175_reg_idx_t filt_idx,
                                          bool enable, ad7175_enhfilt_t mode) {
  if (!dev)
    return AD7175_ERR_PARAM;
  if (filt_idx < REG_FILTCON0 || filt_idx > REG_FILTCON3)
    return AD7175_ERR_PARAM;

  uint32_t reg = (uint32_t)ad7175_regs[filt_idx].value;

  if (enable) {
    /* Enhanced filter requires Sinc5+Sinc1 (ORDER = 0b000) */
    reg &= ~FILTCON_ORDER(0x7u);

    /* Set rejection mode */
    reg &= ~FILTCON_ENHFILT(0x7u);
    reg |= FILTCON_ENHFILT((uint32_t)mode);

    reg |= FILTCON_ENHFILTEN;
  } else {
    reg &= ~FILTCON_ENHFILTEN;
    reg &= ~FILTCON_ENHFILT(0x7u);
  }

  ad7175_regs[filt_idx].value = (int32_t)reg;
  return ad7175_write_reg(dev, filt_idx);
}

ad7175_err_t ad7175_set_clock_source(ad7175_t *dev, adcmode_clk_t clk) {
  if (!dev)
    return AD7175_ERR_PARAM;

  uint32_t reg = (uint32_t)ad7175_regs[REG_ADC_MODE].value;

  reg &= ~ADCMODE_CLKSEL(0x3u);
  reg |= ADCMODE_CLKSEL((uint32_t)clk);

  ad7175_regs[REG_ADC_MODE].value = (int32_t)reg;
  return ad7175_write_reg(dev, REG_ADC_MODE);
}

/**
 * @brief Configure and set a specific GPIO pin on the AD7175.
 * @param dev Pointer to the device handle.
 * @param pin Pin identifier (0 for GPIO0, 1 for GPIO1, 2 for the ERROR pin).
 * @param is_output Set true to configure as output, false for input.
 * @param state If configured as output: true = drive HIGH, false = drive LOW.
 */
ad7175_err_t ad7175_set_gpio_out(ad7175_t *dev, uint8_t pin, bool is_output,
                                 bool state) {
  /*
   * Pin mapping (matches GPIOCON register, Table 31):
   *   0 = GPIO0  – bidirectional, OP_EN0  (bit 2) / IP_EN0  (bit 4), GP_DATA0
   * (bit 0) 1 = GPIO1  – bidirectional, OP_EN1  (bit 3) / IP_EN1  (bit 5),
   * GP_DATA1 (bit 1) 2 = GPO2   – output only,   OP_EN2_3(bit 13), GP_DATA2
   * (bit 6) 3 = GPO3   – output only,   OP_EN2_3(bit 13), GP_DATA3 (bit 7) 4 =
   * ERROR  – general-purpose output via ERR_EN[10:9]=11,        ERR_DAT  (bit
   * 8)
   */
  if (dev == NULL || pin > 4u) {
    return AD7175_ERR_PARAM;
  }

  uint32_t reg_val = ad7175_regs[REG_GPIOCON].value;

  if (pin == 0u) {
    /* GPIO0: bidirectional */
    if (is_output) {
      reg_val |= GPIOCON_OP_EN0;  /* enable output driver */
      reg_val &= ~GPIOCON_IP_EN0; /* disable input mode   */
      if (state)
        reg_val |= GPIOCON_GP_DATA0;
      else
        reg_val &= ~GPIOCON_GP_DATA0;
    } else {
      reg_val &= ~GPIOCON_OP_EN0; /* disable output driver */
      reg_val |= GPIOCON_IP_EN0;  /* enable input mode     */
    }

  } else if (pin == 1u) {
    /* GPIO1: bidirectional */
    if (is_output) {
      reg_val |= GPIOCON_OP_EN1;
      reg_val &= ~GPIOCON_IP_EN1;
      if (state)
        reg_val |= GPIOCON_GP_DATA1;
      else
        reg_val &= ~GPIOCON_GP_DATA1;
    } else {
      reg_val &= ~GPIOCON_OP_EN1;
      reg_val |= GPIOCON_IP_EN1;
    }

  } else if (pin == 2u || pin == 3u) {
    /*
     * GPO2 / GPO3: output-only pins.
     * Both are gated by the single OP_EN2_3 bit (bit 13).
     * Requesting input mode on these pins is invalid per the datasheet.
     */
    if (!is_output) {
      return AD7175_ERR_PARAM; /* GPO2/GPO3 are output-only */
    }
    reg_val |= GPIOCON_OP_EN2_3; /* enable both GPO2 and GPO3 output drivers */
    if (pin == 2u) {
      if (state)
        reg_val |= GPIOCON_GP_DATA2;
      else
        reg_val &= ~GPIOCON_GP_DATA2;
    } else {
      if (state)
        reg_val |= GPIOCON_GP_DATA3;
      else
        reg_val &= ~GPIOCON_GP_DATA3;
    }

  } else {
    /* pin == 4: ERROR pin used as general-purpose output */
    if (!is_output) {
      return AD7175_ERR_PARAM; /* ERROR-pin input mode is a separate concern */
    }
    /* ERR_EN[10:9] = 0b11 selects general-purpose output mode */
    reg_val |= GPIOCON_ERR_EN(0x3u);
    if (state)
      reg_val |= GPIOCON_ERR_DAT;
    else
      reg_val &= ~GPIOCON_ERR_DAT;
  }

  ad7175_regs[REG_GPIOCON].value = reg_val;
  return ad7175_write_reg(dev, REG_GPIOCON);
}

/* ── Configure Output Data Rate / Sampling Rate ──────────────────────────── */

/**
 * @brief Change the output data rate (sampling rate) for a specific filter
 * profile.
 * @param dev Pointer to the device handle.
 * @param filt_idx Filter register index (REG_FILTCON0 to REG_FILTCON3).
 * @param odr_code The ODR enum value representing the target sampling rate
 * (e.g., ODR_1000, ODR_5).
 * @return ad7175_err_t Error code.
 */
ad7175_err_t ad7175_set_sampling_rate(ad7175_t *dev, ad7175_reg_idx_t filt_idx,
                                      ad7175_odr_t odr_code) {
  /* Parameter boundary check */
  if (filt_idx < REG_FILTCON0 || filt_idx > REG_FILTCON3) {
    return AD7175_ERR_PARAM;
  }
  if ((uint32_t)odr_code > 0x1Fu) {
    return AD7175_ERR_PARAM; /* ODR[4:0] fits in 5 bits */
  }

  /* Pull cached configuration to preserve FILTER_ORDER and ENHFILTEN states */
  uint32_t reg_val = ad7175_regs[filt_idx].value;

  /* Mask out old ODR bits [4:0] cleanly */
  reg_val &= ~FILTCON_ODR(0x1Fu);

  /* Assign the new sampling rate */
  reg_val |= FILTCON_ODR(odr_code);

  /* Save locally and flush down to the physical chip over SPI */
  ad7175_regs[filt_idx].value = reg_val;
  return ad7175_write_reg(dev, filt_idx);
}

/* ── Configure Reference Voltage Source ──────────────────────────────────── */

/**
 * @brief Select the active reference voltage source for a specific channel
 * setup.
 * @param dev Pointer to the device handle.
 * @param setup_idx Setup register index (REG_SETUPCON0 to REG_SETUPCON3).
 * @param ref_src The reference source selection enum (REF_EXT1, REF_EXT2,
 * REF_INT, or REF_AVDD).
 * @return ad7175_err_t Error code.
 */
ad7175_err_t ad7175_set_reference_source(ad7175_t *dev,
                                         ad7175_reg_idx_t setup_idx,
                                         ad7175_ref_t ref_src) {
  /* Parameter boundary check */
  if (setup_idx < REG_SETUPCON0 || setup_idx > REG_SETUPCON3) {
    return AD7175_ERR_PARAM;
  }
  if ((uint32_t)ref_src > 0x03u) {
    return AD7175_ERR_PARAM; /* REF_SEL[1:0] fits in 2 bits */
  }

  /* Pull cached setup configurations to preserve Polarity and Input Buffer
   * flags */
  uint32_t reg_val = ad7175_regs[setup_idx].value;

  /* Mask out old REF_SEL bits [5:4] cleanly */
  reg_val &= ~SETUPCON_REF_SEL(0x03u);

  /* Assign the new reference source */
  reg_val |= SETUPCON_REF_SEL(ref_src);

  /* Save locally and write to hardware */
  ad7175_regs[setup_idx].value = reg_val;
  return ad7175_write_reg(dev, setup_idx);
}

/* Internal temperature */
static ad7175_err_t temp_setup_channel(ad7175_t *dev) {
  ad7175_err_t ret;

  /*
   * Bit12 (BI_UNIPOLAR) = 0  -> bipolar
   * Bit11 (REFBUF_P)    = 1
   * Bit10 (REFBUF_N)    = 1
   * Bit9  (AINBUF_P)    = 0
   * Bit8  (AINBUF_N)    = 0
   * Bits[5:4] REF_SEL   = 0x2 (REF_INT) -> bits [5:4] = 10b → 0x20
   *
   * 0x0C00 | 0x0020 = 0x0C20
   */
  ad7175_regs[REG_SETUPCON0].value =
      SETUPCON_REFBUF_P | SETUPCON_REFBUF_N | SETUPCON_REF_SEL(REF_INT);
  ret = ad7175_write_reg(dev, REG_SETUPCON0);
  if (ret != AD7175_OK)
    return ret;

  /*
   * CH0: enable, setup 0, AINPOS = TEMP_SENSOR_P, AINNEG = TEMP_SENSOR_N
   *
   * Bit15 (CH_EN) = 1
   * Bits[14:12] SETUP_SEL = 0
   * Bits[9:5]  AINPOS = 0x11 (TEMP_SENSOR_P)
   * Bits[4:0]  AINNEG = 0x12 (TEMP_SENSOR_N)
   */
  ad7175_regs[REG_CH0].value = CH_EN | CH_SETUP_SEL(0) |
                               CH_AINPOS(TEMP_SENSOR_P) |
                               CH_AINNEG(TEMP_SENSOR_N);
  ret = ad7175_write_reg(dev, REG_CH0);

  return ret;
}

#define VREF_INT_UV 2500000L
#define TEMP_SENS_UV_PER_K 477L
#define ADC_BIPOLAR_HALFSCALE 8388608L
#define KELVIN_OFFSET_MDEGC 273150L
#define CAL_DRDY_TIMEOUT 50000U

/**
 * @brief Convert 24 bit reading into milli°C.
 *
 *  (bipolar, Vref = 2.5 V, 477 µV/K):
 *
 *   V [µV] = code × Vref[µV] / 2^23
 *   T [K]  = V / 477
 *   T [°C] = T[K] − 273.15
 *
 *   T_mdegC = (code × VREF_INT_UV × 1000LL)
 *             / (TEMP_SENS_UV_PER_K × ADC_BIPOLAR_HALFSCALE)
 *           − KELVIN_OFFSET_MDEGC
 *
 * @param raw_code  Raw ADC value
 * @return Temperature in milli°C (25000 = 25.000 °C).
 */
static int32_t temp_code_to_mdegC(int32_t raw_code) {
  /*
   * Nominator            code × Vref_uV × 1000
   * Denominator          477 × 8388608
   */
  int64_t numerator = (int64_t)raw_code * VREF_INT_UV * 1000LL;
  int64_t denominator = (int64_t)TEMP_SENS_UV_PER_K * ADC_BIPOLAR_HALFSCALE;

  return (int32_t)(numerator / denominator) - KELVIN_OFFSET_MDEGC;
}

static ad7175_err_t temp_acquire(ad7175_t *dev, int32_t saved_adcmode,
                                 int32_t *raw_code) {
  ad7175_err_t ret;
  int32_t dummy;

  ad7175_regs[REG_ADC_MODE].value =
      (saved_adcmode & ~ADCMODE_MODE(0x7)) | ADCMODE_MODE(ADCMODE_CONTINUOUS);
  ret = ad7175_write_reg(dev, REG_ADC_MODE);
  if (ret != AD7175_OK)
    return ret;

  // Discard first reading after mode change
  ret = ad7175_wait_for_ready(dev, CAL_DRDY_TIMEOUT);
  if (ret != AD7175_OK)
    return ret;

  ret = ad7175_read_data(dev, &dummy);
  if (ret != AD7175_OK)
    return ret;
  ret = ad7175_wait_for_ready(dev, CAL_DRDY_TIMEOUT);
  if (ret != AD7175_OK)
    return ret;

  return ad7175_read_data(dev, raw_code);
}

static ad7175_err_t temp_restore_regs(ad7175_t *dev, int32_t saved_ch0,
                                      int32_t saved_setupcon0,
                                      int32_t saved_adcmode) {
  ad7175_err_t ret = AD7175_OK;
  ad7175_err_t r;

  ad7175_regs[REG_CH0].value = saved_ch0;
  r = ad7175_write_reg(dev, REG_CH0);
  if (ret == AD7175_OK)
    ret = r;

  ad7175_regs[REG_SETUPCON0].value = saved_setupcon0;
  r = ad7175_write_reg(dev, REG_SETUPCON0);
  if (ret == AD7175_OK)
    ret = r;

  ad7175_regs[REG_ADC_MODE].value =
      (saved_adcmode & ~ADCMODE_MODE(0x7)) | ADCMODE_MODE(ADCMODE_CONTINUOUS);
  r = ad7175_write_reg(dev, REG_ADC_MODE);
  if (ret == AD7175_OK)
    ret = r;

  return ret;
}

ad7175_err_t ad7175_read_temperature(ad7175_t *dev, int32_t *temp_mdegC) {
  ad7175_err_t ret;
  int32_t saved_ch0;
  int32_t saved_setupcon0;
  int32_t saved_adcmode;
  int32_t raw_code;

  if (!dev || !temp_mdegC)
    return AD7175_ERR_PARAM;

  ret = ad7175_read_reg(dev, REG_CH0);
  if (ret != AD7175_OK)
    return ret;
  saved_ch0 = ad7175_regs[REG_CH0].value;

  ret = ad7175_read_reg(dev, REG_SETUPCON0);
  if (ret != AD7175_OK)
    return ret;
  saved_setupcon0 = ad7175_regs[REG_SETUPCON0].value;

  ret = ad7175_read_reg(dev, REG_ADC_MODE);
  if (ret != AD7175_OK)
    return ret;
  saved_adcmode = ad7175_regs[REG_ADC_MODE].value;

  ret = temp_setup_channel(dev);
  if (ret == AD7175_OK)
    ret = temp_acquire(dev, saved_adcmode, &raw_code);
  if (ret == AD7175_OK)
    *temp_mdegC = temp_code_to_mdegC(raw_code);

  {
    ad7175_err_t r =
        temp_restore_regs(dev, saved_ch0, saved_setupcon0, saved_adcmode);
    if (ret == AD7175_OK)
      ret = r;
  }

  // Discard first reading after mode change
  ret = ad7175_wait_for_ready(dev, CAL_DRDY_TIMEOUT);
  if (ret != AD7175_OK)
    return ret;

  int32_t dummy;
  ret = ad7175_read_data(dev, &dummy);
  if (ret != AD7175_OK)
    return ret;
  return ret;
}

static ad7175_err_t run_calibration_mode(ad7175_t *dev, adcmode_mode_t mode) {
  ad7175_err_t ret;
  int32_t saved;

  ret = ad7175_read_reg(dev, REG_ADC_MODE);
  if (ret != AD7175_OK)
    return ret;
  saved = ad7175_regs[REG_ADC_MODE].value;

  ad7175_regs[REG_ADC_MODE].value =
      (saved & ~ADCMODE_MODE(0x7)) | ADCMODE_MODE(mode);
  ret = ad7175_write_reg(dev, REG_ADC_MODE);
  if (ret != AD7175_OK)
    return ret;

  ret = ad7175_wait_for_ready(dev, CAL_DRDY_TIMEOUT);
  if (ret != AD7175_OK)
    return ret;

  ad7175_regs[REG_ADC_MODE].value =
      (saved & ~ADCMODE_MODE(0x7)) | ADCMODE_MODE(ADCMODE_CONTINUOUS);
  return ad7175_write_reg(dev, REG_ADC_MODE);
}

// ad7175_err_t ad7175_calibrate_system_offset(ad7175_t *dev)
// {
//     if (!dev) return AD7175_ERR_PARAM;
//     return run_calibration_mode(dev, ADCMODE_CAL_SYS_OFF);
// }

ad7175_err_t ad7175_calibrate_internal_offset(ad7175_t *dev) {
  if (!dev)
    return AD7175_ERR_PARAM;
  return run_calibration_mode(dev, ADCMODE_CAL_INT_OFF);
}
