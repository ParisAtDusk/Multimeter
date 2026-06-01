#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hardware_defs.h"

#define BTN_QUEUE_LEN 8

typedef enum { EXP_PCF, EXP_TCA } expander_id_t;

typedef enum {
	BTN_RELEASED = 0,
	BTN_PRESSED = 1,
} btn_state_t;

typedef struct {
	expander_id_t exp;
	uint8_t pin;
	bool active_low;
} led_map_t;

typedef int (*platform_i2c_fn_t)(uint8_t addr, uint8_t* buf, uint16_t len, void* ctx);

void platform_init(void);

void platform_led_set(size_t led_idx, bool on);
void platform_buttons_read_raw(btn_state_t* states);

int platform_i2c_write_raw(uint8_t addr, const uint8_t* buf, uint16_t len, void* ctx);
int platform_i2c_read_raw(uint8_t addr, uint8_t* buf, uint16_t len, void* ctx);

void platform_display_printf(const char* fmt, ...);
void platform_log(const char* fmt, ...);
void platform_debug(const char* fmt, ...);

bool platform_scpi_receive(char* buf, size_t len, uint32_t timeout_ms);

void platform_adc_start_listen(void);
void platform_adc_stop_listen(void);
bool platform_adc_drdy_fired(void);
void platform_adc_drdy_clear(void);
int32_t platform_adc_read_raw(void);
void io_adc_notify_ready(void);
void platform_set_relay(Rel_Pin_t REL_PIN);

int32_t platform_adc_read_raw(void);
