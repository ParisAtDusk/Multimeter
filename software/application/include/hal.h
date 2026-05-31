#ifndef HAL_H
#define HAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LED_COUNT 10 /* 8x PCF + 2x TCA */
#define BTN_COUNT 10

void platform_buttons_init(void);

void platform_init(void);

void platform_log(const char *fmt, ...);
void platform_debug(const char *fmt, ...);
void platform_display_printf(const char *fmt, ...);
void platform_led_set(size_t led_idx, bool on);

bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms);

#ifdef NDEBUG
#define DEBUG(...) ((void)0)
#else
#define DEBUG(...) platform_debug(__VA_ARGS__)
#endif

#define LOG(...) platform_log(__VA_ARGS__)
#define DISPLAY(...) platform_display_printf(__VA_ARGS__)

#endif
