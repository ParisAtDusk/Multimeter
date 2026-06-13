#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hardware_defs.h"
#include "storage.h"
#include "wizchip_conf.h"

#define BTN_QUEUE_LEN 8

typedef enum { EXP_PCF, EXP_TCA } expander_id_t;

typedef enum {
  BTN_RELEASED = 0,
  BTN_PRESSED = 1,
} btn_state_t;

typedef enum {
  MEAS_CURRENT_1mA,
  MEAS_CURRENT_100uA,
  MEAS_CURRENT_10uA,
  MEAS_CURRENT_1uA,
} MeasCurrentSet_t;

typedef enum {
  ADC_INPUT_VOLTAGE_DC,
  ADC_INPUT_VOLTAGE_AC,
  ADC_INPUT_4W,
  ADC_INPUT_mA,
  ADC_INPUT_25ADC,
  ADC_INPUT_25AAC,
  ADC_INPUT_AUX_1,
  ADC_INPUT_AUX_2,
} AdcInput_t;

typedef enum {
  V_INPUT_ATTEN_1X = REL_ATT_1x_PIN,
  V_INPUT_ATTEN_4x = REL_ATT_4x_PIN,
  V_INPUT_ATTEN_10x = REL_ATT_10x_PIN,
  V_INPUT_ATTEN_300x = REL_ATT_300x_PIN,
} InputAtten_t;

typedef enum {
  SHUNT_mA_100R = REL_SHUNT_100R_PIN,
  SHUNT_mA_10k1 = REL_SHUNT_10k1_PIN,
} Shunt_t;

typedef enum {
  v_INPUT_GAIN_1x = 1,
  v_INPUT_GAIN_10x = 0,
} InputGain_t;

typedef enum {
  TRMS_CORE_SOURCE_V = 1,
  TRMS_CORE_SOURCE_A = 0,
} TrmsSourceCore_t;

typedef struct {
  expander_id_t exp;
  uint8_t pin;
  bool active_low;
} led_map_t;

typedef int (*platform_i2c_fn_t)(uint8_t addr, uint8_t *buf, uint16_t len,
                                 void *ctx);

void platform_init(void);

void platform_led_set(size_t led_idx, bool on);
void platform_buttons_read_raw(btn_state_t *states);
void platform_disable_all_leds(void);

int platform_i2c_write_raw(uint8_t addr, const uint8_t *buf, uint16_t len,
                           void *ctx);
int platform_i2c_read_raw(uint8_t addr, uint8_t *buf, uint16_t len, void *ctx);

void platform_display_printf(const char *fmt, ...);
void platform_log(const char *fmt, ...);
void platform_debug(const char *fmt, ...);

void platform_adc_start_listen(void);
void platform_adc_stop_listen(void);
bool platform_adc_drdy_fired(void);
void platform_adc_drdy_clear(void);
int32_t platform_adc_read_raw(void);
// void io_adc_notify_ready(void);
//
void platform_set_input_atten(InputAtten_t att);
void platform_set_mA_shunt(Shunt_t shunt);
void platform_10x_gain(bool on);
void platform_sel_adc_input(AdcInput_t input);
void platform_enable_curr_source(MeasCurrentSet_t curr);
void platform_disable_curr_source();

int32_t platform_adc_read_raw(void);
void platform_set_display_brightness(uint8_t brightness);
void platform_buzzer(bool en);
void platform_set_sampling_rate(size_t rate);
int32_t platform_read_adc_temp();
void platform_adc_cal_offset();

void platform_net_dhcp_start(void);
void platform_net_dhcp_stop(void);
bool platform_net_dhcp_is_running(void);
void platform_net_dhcp_poll(void);
bool platform_net_set_config(const net_config_t *cfg);
bool platform_net_get_info(wiz_NetInfo *out_info);
bool platform_net_get_current_config(net_config_t *out);
