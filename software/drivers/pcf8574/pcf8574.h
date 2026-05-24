/**
 * @file pcf8574.h
 * @brief Hardware-agnostic C driver for the PCF8574 / PCF8574R 8-bit I²C I/O
 * expander.
 *
 * @details
 * ### PCF8574 Architecture — Why There Is No Direction Register
 *
 * Unlike GPIO peripherals with explicit direction (DDR) registers, the PCF8574
 * implements **quasi-bidirectional** I/O pins.  Each pin is individually driven
 * by an open-drain pull-up/pull-down transistor pair inside the device:
 *
 *  - Writing a **1** to a pin enables only the weak pull-up (~100 µA).  The
 * line is held high by this pull-up but an external low-side driver can still
 * pull it low, and the PCF8574 will faithfully report that low level on the
 * next read.  **This is the "input" mode**: write 1, then sample the bus.
 *
 *  - Writing a **0** to a pin activates a strong pull-down (~25 mA sink).  The
 *    line is driven low and cannot be overridden by external signals.
 *    **This is the "output-low" mode**.
 *
 * There is no concept of a direction register because the pin direction is
 * implicitly determined by the last value written to it.
 *
 * ### Correct Usage Pattern for Input Pins
 *
 * Before calling pcf8574_read_pin() or pcf8574_read_port(), every pin intended
 * to act as an input **must** first be written high:
 *
 * @code
 *   // Release all pins to quasi-bidirectional input mode
 *   pcf8574_write_port(&dev, 0xFF);
 *
 *   // Now read the actual external logic levels
 *   uint8_t port_val;
 *   pcf8574_read_port(&dev, &port_val);
 * @endcode
 *
 * Failing to write 1 first leaves the pin strongly driven low, so the read will
 * always return 0 regardless of external signals.
 *
 * ### Protocol
 *
 * The PCF8574 uses a **single-byte** I²C protocol — no sub-address or register
 * byte is ever transmitted.  A write transaction places one data byte on the
 * bus; a read transaction retrieves one data byte from the bus.
 *
 * ### Transport Abstraction
 *
 * All platform I²C calls are isolated behind two function pointers supplied by
 * the caller at initialisation.  The library itself has zero platform
 * dependencies and no dynamic allocation.
 *
 * @version 1.0.0
 * @copyright Zero-clause BSD — use freely, no attribution required.
 */

#ifndef PCF8574_H
#define PCF8574_H

#include <stddef.h> /* NULL */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------
 * Constants
 * ---------------------------------------------------------------------- */

/** @brief Base I²C address for PCF8574 with A2:A0 = 0b000. */
#define PCF8574_BASE_ADDR (0x20u)

/** @brief Base I²C address for PCF8574A variant with A2:A0 = 0b000. */
#define PCF8574A_BASE_ADDR (0x38u)

/* -------------------------------------------------------------------------
 * Transport abstraction
 * ---------------------------------------------------------------------- */

/**
 * @brief Platform I²C transport interface.
 *
 * The caller fills this struct with two thin wrapper functions that forward
 * calls to the real hardware I²C driver.  The @p user_ctx pointer is passed
 * through unchanged on every call, allowing the wrappers to carry any
 * platform state they need (e.g. a pointer to an STM32 @c I2C_HandleTypeDef).
 *
 * @note Both function pointers **must** be non-NULL when passed to
 *       pcf8574_init(); init will return -EINVAL otherwise.
 */
typedef struct {
  /**
   * @brief Write @p len bytes from @p buf to the I²C device at @p dev_addr.
   *
   * @param dev_addr  7-bit I²C device address (not shifted).
   * @param buf       Pointer to the data to transmit.
   * @param len       Number of bytes to transmit.
   * @param ctx       Opaque context pointer supplied by the caller.
   * @return 0 on success, negative errno on failure.
   */
  int (*i2c_write)(uint8_t dev_addr, const uint8_t *buf, uint16_t len,
                   void *ctx);

  /**
   * @brief Read @p len bytes into @p buf from the I²C device at @p dev_addr.
   *
   * @param dev_addr  7-bit I²C device address (not shifted).
   * @param buf       Pointer to the receive buffer.
   * @param len       Number of bytes to receive.
   * @param ctx       Opaque context pointer supplied by the caller.
   * @return 0 on success, negative errno on failure.
   */
  int (*i2c_read)(uint8_t dev_addr, uint8_t *buf, uint16_t len, void *ctx);

  /** @brief Opaque context forwarded verbatim to i2c_write and i2c_read. */
  void *user_ctx;
} pcf8574_transport_t;

/* -------------------------------------------------------------------------
 * Device handle
 * ---------------------------------------------------------------------- */

/**
 * @brief PCF8574 device handle.
 *
 * Allocate one instance per physical device.  Do **not** access members
 * directly; use the public API functions exclusively.
 *
 * The struct must remain valid for the lifetime of all API calls that use it.
 * No dynamic memory is allocated internally.
 */
typedef struct {
  /** @brief I²C transport (read/write callbacks + context). */
  pcf8574_transport_t transport;

  /**
   * @brief 7-bit I²C device address.
   *
   * Computed as PCF8574_BASE_ADDR | (A2 << 2) | (A1 << 1) | A0.
   */
  uint8_t addr;

  /**
   * @brief Shadow register holding the last value written to the port.
   *
   * Used by pcf8574_write_pin() and pcf8574_toggle_pin() to perform
   * read-modify-write operations without an extra I²C transaction.
   * Initialised to 0xFF by pcf8574_init().
   */
  uint8_t shadow;
} pcf8574_t;

/* -------------------------------------------------------------------------
 * Public API
 * ---------------------------------------------------------------------- */

/**
 * @brief Initialise a PCF8574 device handle.
 *
 * Stores the transport and address in @p dev, sets the shadow register to
 * 0xFF (all pins released to quasi-bidirectional input mode), and performs
 * an initial write of 0xFF to the device to synchronise hardware state.
 *
 * @param[out] dev        Pointer to an uninitialised pcf8574_t struct.
 * @param[in]  transport  Filled transport struct (both function pointers must
 *                        be non-NULL).
 * @param[in]  addr       7-bit I²C address of the device, e.g.
 *                        PCF8574_BASE_ADDR | 0x03 for A2:A0 = 0b011.
 *
 * @return  0        Success.
 * @return -EINVAL   @p dev is NULL, either transport function pointer is NULL,
 *                   or @p addr is outside [0x20, 0x27] ∪ [0x38, 0x3F].
 * @return <0        I²C error propagated from i2c_write.
 */
int pcf8574_init(pcf8574_t *dev, pcf8574_transport_t transport, uint8_t addr);

/**
 * @brief Write a single pin high or low.
 *
 * Performs a read-modify-write on the internal shadow register and writes
 * the resulting byte to the device in a single I²C transaction.
 *
 * @param[in] dev    Initialised device handle.
 * @param[in] pin    Pin index, 0 (P0) … 7 (P7).
 * @param[in] value  0 to drive the pin low; any non-zero value to release it
 *                   high (quasi-bidirectional).
 *
 * @return  0        Success.
 * @return -EINVAL   @p dev is NULL or @p pin > 7.
 * @return <0        I²C error propagated from i2c_write.
 */
int pcf8574_write_pin(pcf8574_t *dev, uint8_t pin, uint8_t value);

/**
 * @brief Write all 8 pins simultaneously.
 *
 * Transmits @p value directly to the device and updates the shadow register.
 * Each bit corresponds to one pin: bit 0 → P0, …, bit 7 → P7.
 *
 * @param[in] dev    Initialised device handle.
 * @param[in] value  Byte to write to the port.
 *
 * @return  0        Success.
 * @return -EINVAL   @p dev is NULL.
 * @return <0        I²C error propagated from i2c_write.
 */
int pcf8574_write_port(pcf8574_t *dev, uint8_t value);

/**
 * @brief Read the logic level of a single pin.
 *
 * Issues a one-byte I²C read and extracts the requested bit.
 *
 * @note The pin must have been previously written high (quasi-bidirectional
 *       input mode) for an external signal to be detectable.  Call
 *       pcf8574_write_pin(dev, pin, 1) or pcf8574_write_port(dev, 0xFF)
 *       before reading if the pin was ever driven low.
 *
 * @param[in]  dev  Initialised device handle.
 * @param[in]  pin  Pin index, 0 (P0) … 7 (P7).
 * @param[out] out  Set to 0 or 1 reflecting the pin's external logic level.
 *
 * @return  0        Success.
 * @return -EINVAL   @p dev is NULL, @p out is NULL, or @p pin > 7.
 * @return <0        I²C error propagated from i2c_read.
 */
int pcf8574_read_pin(pcf8574_t *dev, uint8_t pin, uint8_t *out);

/**
 * @brief Read all 8 pins simultaneously.
 *
 * Issues a one-byte I²C read and stores the full port byte in @p out.
 *
 * @note Pins must be released high before reading; see pcf8574_read_pin().
 *
 * @param[in]  dev  Initialised device handle.
 * @param[out] out  Receives the 8-bit port value; bit 0 → P0, …, bit 7 → P7.
 *
 * @return  0        Success.
 * @return -EINVAL   @p dev is NULL or @p out is NULL.
 * @return <0        I²C error propagated from i2c_read.
 */
int pcf8574_read_port(pcf8574_t *dev, uint8_t *out);

/**
 * @brief Toggle a single pin (invert its current shadow state).
 *
 * Inverts the pin's bit in the shadow register and writes the result to the
 * device.  The shadow register tracks the last written state, so toggling a
 * pin that was written high will drive it low and vice-versa.
 *
 * @param[in] dev  Initialised device handle.
 * @param[in] pin  Pin index, 0 (P0) … 7 (P7).
 *
 * @return  0        Success.
 * @return -EINVAL   @p dev is NULL or @p pin > 7.
 * @return <0        I²C error propagated from i2c_write.
 */
int pcf8574_toggle_pin(pcf8574_t *dev, uint8_t pin);

#ifdef __cplusplus
}
#endif

/* =========================================================================
 * EXAMPLE USAGE  —  STM32 HAL wiring
 * Compiled only when EXAMPLE_USAGE is defined; never part of the library.
 * ======================================================================= */
#ifdef EXAMPLE_USAGE

/*
 * This section demonstrates how to connect the PCF8574 library to an STM32
 * project using the STM32 HAL.  It is intentionally placed in the header so
 * that it ships alongside the API documentation, but the #ifdef guard ensures
 * it is invisible to the compiler in normal builds.
 *
 * Wiring assumptions:
 *   - hi2c1 is a global I2C_HandleTypeDef initialised by CubeMX.
 *   - PCF8574 address pins A2:A0 are all tied to GND → address 0x20.
 *   - P0 drives an LED (active-low), P7 reads a push-button (active-low).
 *
 * Build with: -DEXAMPLE_USAGE (add to compiler flags or project defines).
 */

#include "stm32xxxx_hal.h" /* Replace xxxx with your STM32 family. */

extern I2C_HandleTypeDef hi2c1;

/* --- Transport wrappers ------------------------------------------------- */

static int stm32_i2c_write(uint8_t dev_addr, const uint8_t *buf, uint16_t len,
                           void *ctx) {
  I2C_HandleTypeDef *hi2c = (I2C_HandleTypeDef *)ctx;
  HAL_StatusTypeDef status = HAL_I2C_Master_Transmit(
      hi2c, (uint16_t)(dev_addr << 1), /* HAL expects 8-bit addr */
      (uint8_t *)buf, len, HAL_MAX_DELAY);
  return (status == HAL_OK) ? 0 : -1;
}

static int stm32_i2c_read(uint8_t dev_addr, uint8_t *buf, uint16_t len,
                          void *ctx) {
  I2C_HandleTypeDef *hi2c = (I2C_HandleTypeDef *)ctx;
  HAL_StatusTypeDef status = HAL_I2C_Master_Receive(
      hi2c, (uint16_t)(dev_addr << 1), buf, len, HAL_MAX_DELAY);
  return (status == HAL_OK) ? 0 : -1;
}

/* --- Application entry point ------------------------------------------- */

void example_pcf8574_usage(void) {
  pcf8574_t expander;

  /* Build the transport struct, binding hi2c1 as the context. */
  pcf8574_transport_t transport = {
      .i2c_write = stm32_i2c_write,
      .i2c_read = stm32_i2c_read,
      .user_ctx = &hi2c1,
  };

  /* Initialise — drives all pins high (safe default / input mode). */
  if (pcf8574_init(&expander, transport, PCF8574_BASE_ADDR) != 0) {
    /* Handle init failure (bus error, device absent, etc.) */
    return;
  }

  /* Drive LED on P0 low (active-low LED on). */
  pcf8574_write_pin(&expander, 0, 0);

  /* Release P7 high so it acts as an input, then read the button state. */
  pcf8574_write_pin(&expander, 7, 1);
  uint8_t btn;
  pcf8574_read_pin(&expander, 7, &btn);

  /* btn == 0 means button pressed (active-low). */
  if (btn == 0) {
    /* Toggle the LED on P0 as a blink response. */
    pcf8574_toggle_pin(&expander, 0);
  }

  /* Turn all outputs off (drive all pins high — release mode). */
  pcf8574_write_port(&expander, 0xFF);
}

#endif /* EXAMPLE_USAGE */

#endif /* PCF8574_H */
