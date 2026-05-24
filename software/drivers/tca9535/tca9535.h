/**
 * @file tca9535.h
 * @brief Hardware-agnostic C driver for the TCA9535PWR 16-bit I²C I/O expander.
 *
 * This library is transport-agnostic: the caller supplies two thin function
 * pointers (write / read) at initialisation time and the library never touches
 * any platform SDK directly.  It targets the register map defined in the
 * Texas Instruments TCA9535 datasheet (SCPS186):
 *
 *   | Register              | Address |
 *   |-----------------------|---------|
 *   | Input  Port 0         |  0x00   |
 *   | Input  Port 1         |  0x01   |
 *   | Output Port 0         |  0x02   |
 *   | Output Port 1         |  0x03   |
 *   | Polarity Inversion 0  |  0x04   |
 *   | Polarity Inversion 1  |  0x05   |
 *   | Configuration Port 0  |  0x06   |
 *   | Configuration Port 1  |  0x07   |
 *
 * @note  All functions return 0 on success and a negative errno-style value on
 *        failure.  The library performs no dynamic memory allocation and has no
 *        dependency on any external header beyond <stdint.h>.
 *
 * @copyright  Released into the public domain.  No warranty expressed or
 * implied.
 */

#ifndef TCA9535_H
#define TCA9535_H

#include <stddef.h> /* NULL */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Error codes
 * ========================================================================= */

/** @defgroup tca9535_errors Error codes
 *  @{
 */
#define TCA9535_OK 0          /**< Operation completed successfully.          */
#define TCA9535_ERR_IO -1     /**< Transport (I²C) error.                     */
#define TCA9535_ERR_INVAL -22 /**< Invalid argument (matches POSIX EINVAL). */
/** @} */

/* =========================================================================
 * Pin direction constants
 * ========================================================================= */

/** @defgroup tca9535_direction Pin direction values
 *  @{
 */
#define TCA9535_DIR_OUTPUT 0 /**< Configure pin(s) as outputs. */
#define TCA9535_DIR_INPUT 1  /**< Configure pin(s) as inputs.  */
/** @} */

/* =========================================================================
 * Transport abstraction
 * ========================================================================= */

/**
 * @brief I²C transport abstraction.
 *
 * The caller fills in both function pointers and the @p user_ctx field before
 * passing the struct to tca9535_init().  The library forwards @p user_ctx
 * verbatim to every call so the implementation can carry HAL handles, file
 * descriptors, or any other platform state without global variables.
 */
typedef struct {
  /**
   * @brief Write bytes to the I²C bus.
   *
   * @param dev_addr  7-bit I²C device address (right-justified, no R/W bit).
   * @param buf       Pointer to the bytes to transmit.
   * @param len       Number of bytes to transmit.
   * @param ctx       Opaque pointer forwarded from
   * tca9535_transport_t::user_ctx.
   * @return          0 on success, negative on error.
   */
  int (*i2c_write)(uint8_t dev_addr, const uint8_t *buf, uint16_t len,
                   void *ctx);

  /**
   * @brief Read bytes from the I²C bus.
   *
   * @param dev_addr  7-bit I²C device address (right-justified, no R/W bit).
   * @param buf       Buffer to receive the incoming bytes.
   * @param len       Number of bytes to read.
   * @param ctx       Opaque pointer forwarded from
   * tca9535_transport_t::user_ctx.
   * @return          0 on success, negative on error.
   */
  int (*i2c_read)(uint8_t dev_addr, uint8_t *buf, uint16_t len, void *ctx);

  /**
   * @brief Opaque pointer passed through to every transport call.
   *
   * Typically a pointer to a HAL_I2C_HandleTypeDef, a Linux i2c_client, or
   * similar platform-specific handle.  May be NULL if the platform callbacks
   * do not need it.
   */
  void *user_ctx;
} tca9535_transport_t;

/* =========================================================================
 * Device handle
 * ========================================================================= */

/**
 * @brief TCA9535 device handle.
 *
 * Allocate one of these (stack or static) per physical IC on the bus.
 * Do not access the fields directly after calling tca9535_init(); treat the
 * struct as opaque.
 */
typedef struct {
  tca9535_transport_t transport; /**< Populated transport callbacks. */
  uint8_t addr; /**< 7-bit I²C address (0x20–0x27).             */

  /* Shadow registers — kept in sync so the library avoids unnecessary reads. */
  uint8_t out[2]; /**< Shadow of Output Port 0 (idx 0) and 1 (idx 1).  */
  uint8_t cfg[2]; /**< Shadow of Config Port 0 (idx 0) and 1 (idx 1).  */
} tca9535_t;

/* =========================================================================
 * Public API
 * ========================================================================= */

/**
 * @defgroup tca9535_api Public API
 * @{
 */

/**
 * @brief Initialise the device handle and synchronise shadow registers.
 *
 * Copies the transport and address into @p dev, writes the power-on default
 * values (all pins high-impedance inputs, all outputs low) to the shadow
 * registers, and pushes them to the device.
 *
 * @param dev        Pointer to a caller-allocated tca9535_t.  Must not be NULL.
 * @param transport  Populated transport struct.  Both function pointers must be
 *                   non-NULL.
 * @param addr       7-bit I²C address of the TCA9535 (typically 0x20–0x27).
 * @return           TCA9535_OK (0) on success, TCA9535_ERR_IO on bus error,
 *                   TCA9535_ERR_INVAL if @p dev is NULL or either function
 *                   pointer is NULL.
 */
int tca9535_init(tca9535_t *dev, tca9535_transport_t transport, uint8_t addr);

/**
 * @brief Set the direction of one or more pins on a port.
 *
 * Uses the shadow Configuration register to avoid a read-modify-write bus
 * transaction.
 *
 * @param dev       Initialised device handle.
 * @param port      Port number: 0 or 1.
 * @param pin_mask  Bitmask of pins to configure (bit 0 = pin 0, …, bit 7 = pin
 * 7).
 * @param direction TCA9535_DIR_OUTPUT (0) or TCA9535_DIR_INPUT (1).
 * @return          TCA9535_OK on success, TCA9535_ERR_INVAL for an invalid port
 *                  or direction, TCA9535_ERR_IO on bus error.
 */
int tca9535_set_direction(tca9535_t *dev, uint8_t port, uint8_t pin_mask,
                          uint8_t direction);

/**
 * @brief Drive a single output pin high or low.
 *
 * Uses the shadow Output register to avoid a read-modify-write bus transaction.
 * The pin must already be configured as an output via tca9535_set_direction();
 * the library does not enforce this automatically.
 *
 * @param dev   Initialised device handle.
 * @param port  Port number: 0 or 1.
 * @param pin   Pin number within the port: 0–7.
 * @param value 0 → drive low; non-zero → drive high.
 * @return      TCA9535_OK on success, TCA9535_ERR_INVAL for an invalid port or
 *              pin, TCA9535_ERR_IO on bus error.
 */
int tca9535_write_pin(tca9535_t *dev, uint8_t port, uint8_t pin, uint8_t value);

/**
 * @brief Write all eight output pins of a port simultaneously.
 *
 * Replaces the entire shadow Output register for the given port and flushes it
 * to the device in a single 2-byte I²C write.
 *
 * @param dev   Initialised device handle.
 * @param port  Port number: 0 or 1.
 * @param value Byte value to write to the port (bit 0 = pin 0).
 * @return      TCA9535_OK on success, TCA9535_ERR_INVAL for an invalid port,
 *              TCA9535_ERR_IO on bus error.
 */
int tca9535_write_port(tca9535_t *dev, uint8_t port, uint8_t value);

/**
 * @brief Read the current logical state of a single input pin.
 *
 * Performs a live read of the Input Port register.  For pins configured as
 * outputs the Input Port reflects the driven value.
 *
 * @param dev  Initialised device handle.
 * @param port Port number: 0 or 1.
 * @param pin  Pin number within the port: 0–7.
 * @param out  Output parameter; set to 0 (low) or 1 (high) on success.
 *             Must not be NULL.
 * @return     TCA9535_OK on success, TCA9535_ERR_INVAL for an invalid port,
 * pin, or NULL @p out, TCA9535_ERR_IO on bus error.
 */
int tca9535_read_pin(tca9535_t *dev, uint8_t port, uint8_t pin, uint8_t *out);

/**
 * @brief Read all eight input pins of a port simultaneously.
 *
 * Performs a live read of the Input Port register.
 *
 * @param dev  Initialised device handle.
 * @param port Port number: 0 or 1.
 * @param out  Output parameter; receives the 8-bit port value (bit 0 = pin 0).
 *             Must not be NULL.
 * @return     TCA9535_OK on success, TCA9535_ERR_INVAL for an invalid port or
 *             NULL @p out, TCA9535_ERR_IO on bus error.
 */
int tca9535_read_port(tca9535_t *dev, uint8_t port, uint8_t *out);

/**
 * @brief Configure input polarity inversion for one or more pins.
 *
 * Each bit in @p pin_mask that is set causes the corresponding input pin to
 * report the inverted physical level.  Bits that are clear leave the polarity
 * unchanged (non-inverted).  The write replaces the entire Polarity Inversion
 * register for the given port.
 *
 * @param dev      Initialised device handle.
 * @param port     Port number: 0 or 1.
 * @param pin_mask Bitmask of pins to invert (bit 0 = pin 0, …, bit 7 = pin 7).
 * @return         TCA9535_OK on success, TCA9535_ERR_INVAL for an invalid port,
 *                 TCA9535_ERR_IO on bus error.
 */
int tca9535_set_polarity(tca9535_t *dev, uint8_t port, uint8_t pin_mask);

/** @} */ /* end of tca9535_api */

/* =========================================================================
 * Usage example (STM32 HAL wiring)
 * ========================================================================= */

#ifdef EXAMPLE_USAGE
/*
 * The block below is compiled only when EXAMPLE_USAGE is defined.  It shows
 * how to wire the library to the STM32 HAL without any modification to the
 * library source files.
 *
 * Build with:
 *   -DEXAMPLE_USAGE
 * or add  #define EXAMPLE_USAGE  before including this header in your test
 * file.
 */

#include "stm32f4xx_hal.h" /* Replace with your MCU family header. */

/**
 * @brief STM32 HAL implementation of the I²C write callback.
 *
 * @p ctx must point to a HAL_I2C_HandleTypeDef.
 */
static int stm32_i2c_write(uint8_t dev_addr, const uint8_t *buf, uint16_t len,
                           void *ctx) {
  I2C_HandleTypeDef *hi2c = (I2C_HandleTypeDef *)ctx;
  HAL_StatusTypeDef status;

  /* HAL expects the 7-bit address left-shifted by 1. */
  status =
      HAL_I2C_Master_Transmit(hi2c, (uint16_t)(dev_addr << 1),
                              (uint8_t *)buf, /* HAL lacks const-correctness */
                              len, HAL_MAX_DELAY);
  return (status == HAL_OK) ? 0 : TCA9535_ERR_IO;
}

/**
 * @brief STM32 HAL implementation of the I²C read callback.
 *
 * @p ctx must point to a HAL_I2C_HandleTypeDef.
 */
static int stm32_i2c_read(uint8_t dev_addr, uint8_t *buf, uint16_t len,
                          void *ctx) {
  I2C_HandleTypeDef *hi2c = (I2C_HandleTypeDef *)ctx;
  HAL_StatusTypeDef status;

  status = HAL_I2C_Master_Receive(hi2c, (uint16_t)(dev_addr << 1), buf, len,
                                  HAL_MAX_DELAY);
  return (status == HAL_OK) ? 0 : TCA9535_ERR_IO;
}

/**
 * @brief Example: blink pin P0.0 and read back P1.7.
 *
 * Assumes hi2c1 is a globally initialised I2C_HandleTypeDef from CubeMX.
 */
static void example_main(void) {
  extern I2C_HandleTypeDef hi2c1;

  tca9535_transport_t transport = {
      .i2c_write = stm32_i2c_write,
      .i2c_read = stm32_i2c_read,
      .user_ctx = &hi2c1,
  };

  tca9535_t io;

  /* Initialise the device at I²C address 0x20 (A0=A1=A2=GND). */
  if (tca9535_init(&io, transport, 0x20) != TCA9535_OK) {
    /* Handle error. */
    return;
  }

  /* Configure port 0 pin 0 as output, port 1 pin 7 as input. */
  tca9535_set_direction(&io, 0, 0x01, TCA9535_DIR_OUTPUT);
  tca9535_set_direction(&io, 1, 0x80, TCA9535_DIR_INPUT);

  /* Drive port 0 pin 0 high. */
  tca9535_write_pin(&io, 0, 0, 1);

  /* Read port 1 pin 7. */
  uint8_t level = 0;
  tca9535_read_pin(&io, 1, 7, &level);

  /* Drive port 0 pin 0 low. */
  tca9535_write_pin(&io, 0, 0, 0);

  (void)level; /* Use the value as required by the application. */
}

#endif /* EXAMPLE_USAGE */

#ifdef __cplusplus
}
#endif

#endif /* TCA9535_H */
