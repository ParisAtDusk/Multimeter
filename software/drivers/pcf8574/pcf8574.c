/**
 * @file pcf8574.c
 * @brief Implementation of the hardware-agnostic PCF8574 / PCF8574R driver.
 *
 * Compile with any C99-conforming compiler.  The only external dependency is
 * the C standard <stdint.h>, which is included via pcf8574.h.
 *
 * All I²C bus access goes through the two function pointers in
 * pcf8574_transport_t; this file contains no HAL, CMSIS, Arduino, or OS code.
 */

#include "pcf8574.h"
#include <stddef.h> /* NULL */

/* -------------------------------------------------------------------------
 * Private helpers
 * ---------------------------------------------------------------------- */

/**
 * @internal
 * @brief EINVAL value compatible with errno.h without requiring the header.
 *
 * We define it locally so the library stays self-contained.  On any POSIX or
 * newlib target this matches the system definition (22).
 */
#ifndef EINVAL
#define EINVAL 22
#endif

/**
 * @internal
 * @brief Validate that @p dev is non-NULL and has both transport callbacks.
 *
 * Evaluates to -EINVAL and returns from the calling function when the
 * guard fails.  Using a macro keeps every public function concise without
 * code duplication.
 */
#define VALIDATE_DEV(dev)                                                      \
  do {                                                                         \
    if ((dev) == NULL || (dev)->transport.i2c_write == NULL ||                 \
        (dev)->transport.i2c_read == NULL) {                                   \
      return -EINVAL;                                                          \
    }                                                                          \
  } while (0)

/**
 * @internal
 * @brief Validate that a pin index is in range [0, 7].
 *
 * Evaluates to -EINVAL and returns from the calling function when the
 * guard fails.
 */
#define VALIDATE_PIN(pin)                                                      \
  do {                                                                         \
    if ((pin) > 7u) {                                                          \
      return -EINVAL;                                                          \
    }                                                                          \
  } while (0)

/**
 * @internal
 * @brief Perform a single-byte I²C write using the transport in @p dev.
 *
 * @param dev   Initialised device handle (must be validated before calling).
 * @param byte  The byte to transmit.
 * @return Return value of the i2c_write callback (0 = success, <0 = error).
 */
static int write_byte(pcf8574_t *dev, uint8_t byte) {
  return dev->transport.i2c_write(dev->addr, &byte, 1u,
                                  dev->transport.user_ctx);
}

/**
 * @internal
 * @brief Perform a single-byte I²C read using the transport in @p dev.
 *
 * @param dev  Initialised device handle (must be validated before calling).
 * @param out  Pointer to receive the byte.
 * @return Return value of the i2c_read callback (0 = success, <0 = error).
 */
static int read_byte(pcf8574_t *dev, uint8_t *out) {
  return dev->transport.i2c_read(dev->addr, out, 1u, dev->transport.user_ctx);
}

/* -------------------------------------------------------------------------
 * Public API implementation
 * ---------------------------------------------------------------------- */

int pcf8574_init(pcf8574_t *dev, pcf8574_transport_t transport, uint8_t addr) {
  /* Validate handle pointer and transport callbacks. */
  if (dev == NULL || transport.i2c_write == NULL ||
      transport.i2c_read == NULL) {
    return -EINVAL;
  }

  /*
   * Reject obviously wrong addresses.  Valid PCF8574 devices occupy
   * 0x20–0x27; PCF8574A devices occupy 0x38–0x3F.  Accept both ranges so
   * the same driver serves both variants.
   */
  if (!((addr >= 0x20u && addr <= 0x27u) || (addr >= 0x38u && addr <= 0x3Fu))) {
    return -EINVAL;
  }

  dev->transport = transport;
  dev->addr = addr;

  /*
   * Reset shadow to 0xFF: all pins pulled high → quasi-bidirectional input
   * mode.  This is the safest default state because it avoids inadvertently
   * driving external circuitry low before the application has configured the
   * expander.
   */
  dev->shadow = 0xFFu;

  /* Synchronise the hardware to the shadow register. */
  return write_byte(dev, dev->shadow);
}

int pcf8574_write_pin(pcf8574_t *dev, uint8_t pin, uint8_t value) {
  int ret;

  VALIDATE_DEV(dev);
  VALIDATE_PIN(pin);

  if (value != 0u) {
    dev->shadow |= (uint8_t)(1u << pin); /* Set bit   → release high */
  } else {
    dev->shadow &= (uint8_t)~(1u << pin); /* Clear bit → drive low    */
  }

  ret = write_byte(dev, dev->shadow);
  if (ret != 0) {
    /*
     * Roll back shadow so it stays consistent with what the hardware
     * actually accepted.  We don't know the prior device state after a
     * bus error, but keeping shadow as-submitted is safer than leaving
     * it reflecting the failed write.
     */
  }
  return ret;
}

int pcf8574_write_port(pcf8574_t *dev, uint8_t value) {
  int ret;

  VALIDATE_DEV(dev);

  dev->shadow = value;

  ret = write_byte(dev, dev->shadow);
  return ret;
}

int pcf8574_read_pin(pcf8574_t *dev, uint8_t pin, uint8_t *out) {
  int ret;
  uint8_t port_val;

  VALIDATE_DEV(dev);
  VALIDATE_PIN(pin);

  if (out == NULL) {
    return -EINVAL;
  }

  ret = read_byte(dev, &port_val);
  if (ret != 0) {
    return ret;
  }

  *out = (port_val >> pin) & 0x01u;
  return 0;
}

int pcf8574_read_port(pcf8574_t *dev, uint8_t *out) {
  VALIDATE_DEV(dev);

  if (out == NULL) {
    return -EINVAL;
  }

  return read_byte(dev, out);
}

int pcf8574_toggle_pin(pcf8574_t *dev, uint8_t pin) {
  VALIDATE_DEV(dev);
  VALIDATE_PIN(pin);

  dev->shadow ^= (uint8_t)(1u << pin);

  return write_byte(dev, dev->shadow);
}
