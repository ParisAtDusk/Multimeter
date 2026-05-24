/**
 * @file tca9535.c
 * @brief Hardware-agnostic C driver for the TCA9535PWR 16-bit I²C I/O expander.
 *
 * See tca9535.h for the full API description and design rationale.
 *
 * @copyright  Released into the public domain.  No warranty expressed or
 * implied.
 */

#include "tca9535.h"

/* =========================================================================
 * Internal register address map  (TCA9535 datasheet SCPS186, Table 3)
 * ========================================================================= */

#define REG_INPUT_PORT0 ((uint8_t)0x00u)
#define REG_INPUT_PORT1 ((uint8_t)0x01u)
#define REG_OUTPUT_PORT0 ((uint8_t)0x02u)
#define REG_OUTPUT_PORT1 ((uint8_t)0x03u)
#define REG_POLARITY_INV0 ((uint8_t)0x04u)
#define REG_POLARITY_INV1 ((uint8_t)0x05u)
#define REG_CONFIG_PORT0 ((uint8_t)0x06u)
#define REG_CONFIG_PORT1 ((uint8_t)0x07u)

/* =========================================================================
 * Power-on reset defaults  (datasheet §8.6)
 *   Output registers  : 0xFF  (all high — but irrelevant while pins are inputs)
 *   Config registers  : 0xFF  (all pins configured as inputs)
 *   Polarity registers: 0x00  (no inversion)
 * ========================================================================= */

#define POR_OUTPUT ((uint8_t)0xFFu)
#define POR_CONFIG ((uint8_t)0xFFu)

/* =========================================================================
 * Private helpers
 * ========================================================================= */

/**
 * @brief Write one register via the caller-supplied transport.
 *
 * The TCA9535 uses a command byte (register address) followed by the data byte
 * in a single I²C write transaction.
 *
 * @param dev  Device handle.
 * @param reg  Register address.
 * @param val  Byte to write.
 * @return     0 on success, TCA9535_ERR_IO on transport failure.
 */
static int write_reg(tca9535_t *dev, uint8_t reg, uint8_t val) {
  uint8_t buf[2];
  buf[0] = reg;
  buf[1] = val;
  return dev->transport.i2c_write(dev->addr, buf, 2u, dev->transport.user_ctx);
}

/**
 * @brief Read one register via the caller-supplied transport.
 *
 * Issues a 1-byte write (register pointer) followed by a 1-byte read using two
 * separate I²C transactions, which is compatible with all standard master
 * implementations.
 *
 * @param dev  Device handle.
 * @param reg  Register address.
 * @param out  Destination for the read byte.
 * @return     0 on success, TCA9535_ERR_IO on transport failure.
 */
static int read_reg(tca9535_t *dev, uint8_t reg, uint8_t *out) {
  int ret;

  /* Set the internal register pointer. */
  ret = dev->transport.i2c_write(dev->addr, &reg, 1u, dev->transport.user_ctx);
  if (ret != 0) {
    return TCA9535_ERR_IO;
  }

  /* Read the register value. */
  ret = dev->transport.i2c_read(dev->addr, out, 1u, dev->transport.user_ctx);
  if (ret != 0) {
    return TCA9535_ERR_IO;
  }

  return TCA9535_OK;
}

/**
 * @brief Return the Output register address for @p port.
 */
static uint8_t output_reg(uint8_t port) {
  return (port == 0u) ? REG_OUTPUT_PORT0 : REG_OUTPUT_PORT1;
}

/**
 * @brief Return the Configuration register address for @p port.
 */
static uint8_t config_reg(uint8_t port) {
  return (port == 0u) ? REG_CONFIG_PORT0 : REG_CONFIG_PORT1;
}

/**
 * @brief Return the Input register address for @p port.
 */
static uint8_t input_reg(uint8_t port) {
  return (port == 0u) ? REG_INPUT_PORT0 : REG_INPUT_PORT1;
}

/**
 * @brief Return the Polarity Inversion register address for @p port.
 */
static uint8_t polarity_reg(uint8_t port) {
  return (port == 0u) ? REG_POLARITY_INV0 : REG_POLARITY_INV1;
}

/**
 * @brief Validate that @p port is 0 or 1.
 * @return TCA9535_OK if valid, TCA9535_ERR_INVAL otherwise.
 */
static int validate_port(uint8_t port) {
  return (port <= 1u) ? TCA9535_OK : TCA9535_ERR_INVAL;
}

/**
 * @brief Validate that @p pin is in the range 0–7.
 * @return TCA9535_OK if valid, TCA9535_ERR_INVAL otherwise.
 */
static int validate_pin(uint8_t pin) {
  return (pin <= 7u) ? TCA9535_OK : TCA9535_ERR_INVAL;
}

/* =========================================================================
 * Public API implementation
 * ========================================================================= */

int tca9535_init(tca9535_t *dev, tca9535_transport_t transport, uint8_t addr) {
  int ret;

  if (dev == NULL || transport.i2c_write == NULL ||
      transport.i2c_read == NULL) {
    return TCA9535_ERR_INVAL;
  }

  dev->transport = transport;
  dev->addr = addr;

  /* Initialise shadow registers to power-on reset defaults. */
  dev->out[0] = POR_OUTPUT;
  dev->out[1] = POR_OUTPUT;
  dev->cfg[0] = POR_CONFIG;
  dev->cfg[1] = POR_CONFIG;

  /* Push Output Port 0 default to device. */
  ret = write_reg(dev, REG_OUTPUT_PORT0, dev->out[0]);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  /* Push Output Port 1 default to device. */
  ret = write_reg(dev, REG_OUTPUT_PORT1, dev->out[1]);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  /* Push Configuration Port 0 default to device. */
  ret = write_reg(dev, REG_CONFIG_PORT0, dev->cfg[0]);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  /* Push Configuration Port 1 default to device. */
  ret = write_reg(dev, REG_CONFIG_PORT1, dev->cfg[1]);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  return TCA9535_OK;
}

int tca9535_set_direction(tca9535_t *dev, uint8_t port, uint8_t pin_mask,
                          uint8_t direction) {
  int ret;
  uint8_t new_cfg;

  if (dev == NULL) {
    return TCA9535_ERR_INVAL;
  }

  ret = validate_port(port);
  if (ret != TCA9535_OK) {
    return ret;
  }

  if (direction != TCA9535_DIR_OUTPUT && direction != TCA9535_DIR_INPUT) {
    return TCA9535_ERR_INVAL;
  }

  /*
   * In the TCA9535 Configuration register a '1' bit means input and a '0'
   * bit means output — the same polarity as direction (TCA9535_DIR_INPUT=1,
   * TCA9535_DIR_OUTPUT=0).
   *
   * To apply direction to only the masked pins:
   *   - Clear masked bits first.
   *   - Then set them if direction == INPUT (1).
   */
  new_cfg = dev->cfg[port] & (uint8_t)(~pin_mask);
  if (direction == TCA9535_DIR_INPUT) {
    new_cfg |= pin_mask;
  }

  ret = write_reg(dev, config_reg(port), new_cfg);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  /* Update shadow only after a successful write. */
  dev->cfg[port] = new_cfg;

  return TCA9535_OK;
}

int tca9535_write_pin(tca9535_t *dev, uint8_t port, uint8_t pin,
                      uint8_t value) {
  int ret;
  uint8_t new_out;

  if (dev == NULL) {
    return TCA9535_ERR_INVAL;
  }

  ret = validate_port(port);
  if (ret != TCA9535_OK) {
    return ret;
  }

  ret = validate_pin(pin);
  if (ret != TCA9535_OK) {
    return ret;
  }

  new_out = dev->out[port];

  if (value != 0u) {
    new_out |= (uint8_t)(1u << pin);
  } else {
    new_out &= (uint8_t)(~(uint8_t)(1u << pin));
  }

  ret = write_reg(dev, output_reg(port), new_out);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  dev->out[port] = new_out;

  return TCA9535_OK;
}

int tca9535_write_port(tca9535_t *dev, uint8_t port, uint8_t value) {
  int ret;

  if (dev == NULL) {
    return TCA9535_ERR_INVAL;
  }

  ret = validate_port(port);
  if (ret != TCA9535_OK) {
    return ret;
  }

  ret = write_reg(dev, output_reg(port), value);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  dev->out[port] = value;

  return TCA9535_OK;
}

int tca9535_read_pin(tca9535_t *dev, uint8_t port, uint8_t pin, uint8_t *out) {
  int ret;
  uint8_t port_val = 0u;

  if (dev == NULL || out == NULL) {
    return TCA9535_ERR_INVAL;
  }

  ret = validate_port(port);
  if (ret != TCA9535_OK) {
    return ret;
  }

  ret = validate_pin(pin);
  if (ret != TCA9535_OK) {
    return ret;
  }

  ret = read_reg(dev, input_reg(port), &port_val);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  *out = (port_val >> pin) & 0x01u;

  return TCA9535_OK;
}

int tca9535_read_port(tca9535_t *dev, uint8_t port, uint8_t *out) {
  int ret;

  if (dev == NULL || out == NULL) {
    return TCA9535_ERR_INVAL;
  }

  ret = validate_port(port);
  if (ret != TCA9535_OK) {
    return ret;
  }

  ret = read_reg(dev, input_reg(port), out);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  return TCA9535_OK;
}

int tca9535_set_polarity(tca9535_t *dev, uint8_t port, uint8_t pin_mask) {
  int ret;

  if (dev == NULL) {
    return TCA9535_ERR_INVAL;
  }

  ret = validate_port(port);
  if (ret != TCA9535_OK) {
    return ret;
  }

  /*
   * The Polarity Inversion register is write-only from the library's
   * perspective (there is no shadow kept for it) because it is an
   * infrequently changed diagnostic feature.  A full register write with
   * pin_mask as the new value is both safe and simple.
   */
  ret = write_reg(dev, polarity_reg(port), pin_mask);
  if (ret != TCA9535_OK) {
    return TCA9535_ERR_IO;
  }

  return TCA9535_OK;
}
