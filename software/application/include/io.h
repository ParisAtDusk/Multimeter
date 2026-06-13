#pragma once

#include "FreeRTOS.h"
#include "semphr.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BTN_SCAN_INTERVAL_MS 50u
#define DISPLAY_REFRESH_RATE_MS 100u
#define DISPLAY_BLINK_INTERVAL_MS 500

typedef enum {
  BTN_EVENT_PRESS,
  BTN_EVENT_LONG_PRESS, // Not used for now
  BTN_EVENT_COMBO,
} btn_event_type_t;

typedef enum {
  SAMPLING_5SPS,
  SAMPLING_16SPS,
  SAMPLING_200SPS,
  SAMPLING_1000SPS,
} SamplingRate_t;

typedef struct {
  size_t button; /* 0-based: 0=BTN1, 1=BTN2, etc. */
  size_t max_pressed;
  btn_event_type_t type;
  size_t button2;
} btn_event_t;

typedef enum {
  DISP_BLINK_CHAR = -2, // placeholder
  DISP_BLINK_ALL = -1,
  DISP_BLINK_NONE = 0, // char_index >= 0 means a specific character
} DisplayBlinkMode_t;

typedef enum {
  DISP_FRAME_MEASUREMENT,
  DISP_FRAME_MESSAGE,
  DISP_FRAME_BLINK,
} DisplayFrameType_t;

typedef enum {
  led_voltage = 0,
  led_ohms,
  led_cont_diode,
  led_4W,
  led_mA_A,
  led_sel,
  led_hold,
  led_up,
  led_auto,
  led_down,
} btn_led_t;

typedef enum {
  led_off = 0,
  led_on = 1,
} led_state_t;

typedef struct {
  DisplayFrameType_t type;
  union {
    struct {
      char primary[16]; // "1.2345"
      char unit[8];     // "mV", "kΩ", "mA"
    } meas;
    struct {
      char msg[20];
      uint32_t duration_ms; // 0 = keep up to next frame
    } message;
    struct {
      char msg[20];
      int8_t char_index;
    } blink;
  };
} DisplayFrame_t;

bool io_buttons_get_event(btn_event_t *event, TickType_t timeout);
bool io_adc_get_sample(int32_t *out);
void io_adc_notify_ready(void);
void DisplayFrameEnqueue(DisplayFrame_t *frame);
void vTaskDisplay(void *arg);
void vTaskScanButtons(void *arg);
void vTaskUpdateLeds(void *arg);
void vTaskADC(void *arg);
void ioInit(void);
QueueHandle_t io_get_btn_queue(void);
void set_display_brightness(uint8_t b);
void SetSamplingRate(SamplingRate_t s);
void DisableAllLeds();
void SetLed(btn_led_t led, led_state_t state);
void SaveSettings();
int32_t ReadADCTemperature();
void CalibrateADCOffset();
