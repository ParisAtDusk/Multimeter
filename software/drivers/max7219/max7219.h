#ifndef MAX7219_H
#define MAX7219_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Number of daisy-chained MAX7219 devices */
#define MAX7219_NUM_DEVICES     8
#define MAX7219_MATRIX_SIZE     8   /* rows / cols per device */

/* MAX7219 register addresses */
#define MAX7219_REG_NOOP        0x00
#define MAX7219_REG_DIGIT0      0x01
#define MAX7219_REG_DIGIT1      0x02
#define MAX7219_REG_DIGIT2      0x03
#define MAX7219_REG_DIGIT3      0x04
#define MAX7219_REG_DIGIT4      0x05
#define MAX7219_REG_DIGIT5      0x06
#define MAX7219_REG_DIGIT6      0x07
#define MAX7219_REG_DIGIT7      0x08
#define MAX7219_REG_DECODE_MODE 0x09
#define MAX7219_REG_INTENSITY   0x0A
#define MAX7219_REG_SCAN_LIMIT  0x0B
#define MAX7219_REG_SHUTDOWN    0x0C
#define MAX7219_REG_DISPLAY_TEST 0x0F

/* Brightness range */
#define MAX7219_BRIGHTNESS_MIN  0x00
#define MAX7219_BRIGHTNESS_MAX  0x0F

#define MAX7219_TOTAL_COLS  (MAX7219_NUM_DEVICES * MAX7219_MATRIX_SIZE)

typedef enum {
    MAX7219_ALIGN_LEFT   = 0,
    MAX7219_ALIGN_RIGHT  = 1,
    MAX7219_ALIGN_CENTER = 2
} max7219_align_t;


typedef enum {
    MAX7219_FONT_5X7 = 0,
    MAX7219_FONT_8X8 = 1,
} max7219_font_t;

/*
 * HAL function-pointer struct.
 * The RP2040 driver (or any other platform) fills this in and passes it to
 * max7219_init().  The max7219 layer never calls pico-sdk directly.
 */
typedef struct {
    /**
     * Transfer exactly `len` bytes from `data` over SPI.
     * The implementation must block until all bytes have been shifted out.
     */
    void (*spi_transfer)(const uint8_t *data, size_t len, void *user_ctx);

    /** Assert CS low — called before every logical transaction. */
    void (*cs_assert)(void *user_ctx);

    /** De-assert CS high — called after every logical transaction. */
    void (*cs_deassert)(void *user_ctx);

    /** Blocking delay in milliseconds. */
    void (*delay_ms)(uint32_t ms, void *user_ctx);

    /**
     * Optional opaque pointer forwarded to every HAL call.
     * Set to NULL if not needed.
     */
    void *user_ctx;
} max7219_hal_t;

/*
 * Driver context.  Declare one per daisy-chain.
 * Callers must treat this as opaque; do not access fields directly.
 */
typedef struct {
    max7219_hal_t hal;
    /* Framebuffer: [device_index][row] — device 0 is the last in the chain
     * (furthest from the MCU), device NUM_DEVICES-1 is closest.            */
    uint8_t fb[MAX7219_NUM_DEVICES][MAX7219_MATRIX_SIZE];
    max7219_font_t font;  
} max7219_t;

/* -------------------------------------------------------------------------
 * Public API
 * ---------------------------------------------------------------------- */

void     max7219_set_font      (max7219_t *ctx, max7219_font_t font);

/**
 * Initialise the driver and configure all MAX7219 devices.
 *
 * @param ctx  Pointer to a caller-allocated max7219_t context.
 * @param hal  Filled-in HAL struct (copied into ctx).
 */
void max7219_init(max7219_t *ctx, const max7219_hal_t *hal);

/** Set every LED off and flush the blank framebuffer. */
void max7219_clear(max7219_t *ctx);

/**
 * Set a single pixel.
 *
 * @param ctx    Driver context.
 * @param x      Global column index  0 … (NUM_DEVICES * 8 - 1).
 * @param y      Row index 0 … 7.
 * @param on     Non-zero to light the pixel, zero to extinguish.
 *
 * Call max7219_flush() to push the change to hardware.
 */
void max7219_set_pixel(max7219_t *ctx, uint8_t x, uint8_t y, uint8_t on);

/**
 * Write a full row byte for one matrix device.
 *
 * @param ctx           Driver context.
 * @param device_index  0-based device index (0 = last in chain / rightmost).
 * @param row           Row 0 … 7.
 * @param byte          Bit pattern (MSB = column 7, LSB = column 0).
 *
 * Call max7219_flush() to push the change to hardware.
 */
void max7219_set_row(max7219_t *ctx, uint8_t device_index,
                     uint8_t row, uint8_t byte);

/**
 * Set display brightness for all devices.
 *
 * @param ctx    Driver context.
 * @param level  0x00 (dimmest) … 0x0F (brightest).
 */
void max7219_set_brightness(max7219_t *ctx, uint8_t level);


/**
 * Push the entire framebuffer to all MAX7219 devices via the daisy-chain
 * protocol.  Must be called after any framebuffer-modifying function to make
 * changes visible.
 */
void max7219_flush(max7219_t *ctx);

/**
 * Write a string into the framebuffer at a given x pixel offset.
 * Characters outside the visible area are clipped.
 * Call max7219_flush() after to push to hardware.
 *
 * @param ctx     Driver context.
 * @param str     Null-terminated ASCII string.
 * @param x_off   Starting column pixel offset (may be negative for scroll).
 */
void max7219_draw_string   (max7219_t *ctx, const char *str, int16_t x_off);

/**
 * Write a string aligned within the display.
 * Clears the framebuffer first, then draws the string at the computed offset.
 * Call max7219_flush() after to push to hardware.
 *
 * @param ctx    Driver context.
 * @param str    Null-terminated ASCII string.
 * @param align  MAX7219_ALIGN_LEFT, MAX7219_ALIGN_RIGHT, or MAX7219_ALIGN_CENTER.
 */
void max7219_write_string  (max7219_t *ctx, const char *str, max7219_align_t align);

/**
 * Returns the pixel width of a string using the built-in font.
 * Useful for computing manual offsets.
 *
 * @param str  Null-terminated ASCII string.
 * @return     Width in pixels (columns).
 */
uint16_t max7219_string_width  (max7219_t *ctx, const char *str);

/**
 * Format a string with snprintf and display it aligned.
 * Call max7219_flush() after.
 *
 * Example:
 *   max7219_printf(&display, MAX7219_ALIGN_RIGHT, "%6lu mV", value);
 *
 * @param ctx    Driver context.
 * @param align  MAX7219_ALIGN_LEFT, RIGHT or CENTER.
 * @param fmt    printf-style format string.
 * @param ...    Format arguments.
 */
void max7219_printf(max7219_t *ctx, max7219_align_t align, const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* MAX7219_H */
