#include "io.h"
#include "hal.h"
#include "platform.h"
#include "portmacro.h"
#include "projdefs.h"
#include "storage.h"
#include <FreeRTOS.h>
#include <semphr.h>
#include <stdint.h>
#include <string.h>
#include <task.h>

/* ── Shared state ────────────────────────────────────────────────────────── */

static QueueHandle_t s_display_queue;
static QueueHandle_t s_btn_queue;
static QueueHandle_t s_adc_queue;
static SemaphoreHandle_t s_i2c_mutex;
static SemaphoreHandle_t s_spi_mutex;
// static SemaphoreHandle_t s_adc_ready_sem;

btn_state_t s_btn_prev[BTN_COUNT];
static size_t s_combo_btns[2] = {0, 0};
static bool s_combo_handled = false;

static TaskHandle_t s_adc_task_handle;

typedef struct {
  bool disable_all;
  btn_led_t led;
  led_state_t state;
} led_request_t;

static QueueHandle_t s_led_queue;

/* ── SPI / I2C mutex API ─────────────────────────────────────────────────── */

void io_spi_acquire(void) { xSemaphoreTake(s_spi_mutex, portMAX_DELAY); }
void io_spi_release(void) { xSemaphoreGive(s_spi_mutex); }

void io_i2c_acquire(void) { xSemaphoreTake(s_i2c_mutex, portMAX_DELAY); }
void io_i2c_release(void) { xSemaphoreGive(s_i2c_mutex); }

// static int locked_i2c_write(uint8_t addr, const uint8_t *buf, uint16_t len,
//                             void *ctx) {
//   (void)ctx;
//   xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
//   int rc = platform_i2c_write_raw(addr, buf, len, NULL);
//   xSemaphoreGive(s_i2c_mutex);
//   return rc;
// }
//
// static int locked_i2c_read(uint8_t addr, uint8_t *buf, uint16_t len,
//                            void *ctx) {
//   (void)ctx;
//   xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
//   int rc = platform_i2c_read_raw(addr, buf, len, NULL);
//   xSemaphoreGive(s_i2c_mutex);
//   return rc;
// }

/* ── ADC queue API ───────────────────────────────────────────────────────── */

QueueHandle_t io_get_adc_queue(void) { return s_adc_queue; }

bool io_adc_get_sample(int32_t *out) {
  // return xQueuePeek(s_adc_queue, out, 0) == pdTRUE;
  return xQueueReceive(s_adc_queue, out, portMAX_DELAY) == pdTRUE;
}

/* ── Button scanning ─────────────────────────────────────────────────────── */

static void scan_buttons(void) {
  btn_state_t current[BTN_COUNT];
  platform_buttons_read_raw(current);
  size_t now_pressed = 0;
  for (size_t i = 0; i < BTN_COUNT; i++)
    if (current[i] == BTN_PRESSED)
      now_pressed++;

  if (now_pressed >= 2 && s_combo_btns[1] == 0) {
    size_t idx = 0;
    for (size_t i = 0; i < BTN_COUNT && idx < 2; i++)
      if (current[i] == BTN_PRESSED)
        s_combo_btns[idx++] = i;
  }

  for (size_t i = 0; i < BTN_COUNT; i++) {
    if (current[i] == BTN_RELEASED && s_btn_prev[i] == BTN_PRESSED) {
      if (s_combo_btns[1] != 0 && !s_combo_handled) {
        btn_event_t ev = {
            .button = s_combo_btns[0],
            .button2 = s_combo_btns[1],
            .type = BTN_EVENT_COMBO,
        };
        xQueueSend(s_btn_queue, &ev, 0);
        s_combo_handled = true;
      } else if (s_combo_btns[1] == 0) {
        btn_event_t ev = {.button = i, .type = BTN_EVENT_PRESS};
        xQueueSend(s_btn_queue, &ev, 0);
      }
    }
    s_btn_prev[i] = current[i];
  }

  if (now_pressed == 0) {
    s_combo_btns[0] = 0;
    s_combo_btns[1] = 0;
    s_combo_handled = false;
  }
}

void SetLed(btn_led_t led, led_state_t state) {
  led_request_t req = {.disable_all = false, .led = led, .state = state};

  // return;
  xQueueSend(s_led_queue, &req, 0);
}

void DisableAllLeds(void) {
  led_request_t req = {.disable_all = true};

  // return;
  xQueueSend(s_led_queue, &req, 0);
}

void SetSamplingRate(SamplingRate_t s) {

  io_spi_acquire();
  platform_adc_stop_listen();
  if (s == SAMPLING_200SPS)
    platform_set_sampling_rate(200);
  else
    platform_set_sampling_rate(16);
  platform_adc_start_listen();
  io_spi_release();
}

void vTaskUpdateLeds(void *arg) {
  (void)arg;

  led_request_t req;
  for (;;) {
    if (xQueueReceive(s_led_queue, &req, portMAX_DELAY) == pdPASS) {
      io_i2c_acquire();
      if (req.disable_all) {
        platform_disable_all_leds();
      } else {
        platform_led_set(req.led, req.state);
      }
      io_i2c_release();
    }
  }
}

void vTaskScanButtons(void *arg) {
  (void)arg;
  LOG("SCAN_BUTTONS stack watermark: %u words free\n",
      uxTaskGetStackHighWaterMark(NULL));

  for (;;) {

    io_i2c_acquire();
    scan_buttons();
    io_i2c_release();
    vTaskDelay(pdMS_TO_TICKS(BTN_SCAN_INTERVAL_MS));
  }
}

QueueHandle_t io_get_btn_queue(void) { return s_btn_queue; }

bool io_buttons_get_event(btn_event_t *event, TickType_t timeout) {
  return xQueueReceive(s_btn_queue, event, timeout) == pdTRUE;
  // return xQueueReceive(s_btn_queue, event, 0) == pdTRUE;
}

/* ── Display helpers ─────────────────────────────────────────────────────── */

static void display_draw_message(char *msg) { DISPLAY("%s", msg); }

static void display_draw_measurement(char *primary, char *unit) {
  DISPLAY("%s %s", primary, unit);
}

/* ── vTaskDisplay ────────────────────────────────────────────────────────── */

static int s_scroll_offset = 0;
static TickType_t s_last_scroll = 0;
static TickType_t s_last_blink = 0;
static bool s_blink_visible = true;
#define DISPLAY_MAX_CHARS 13
#define DISPLAY_SCROLL_GAP 3

void vTaskDisplay(void *arg) {
  (void)arg;
  LOG("DISPLAY stack watermark: %u words free\n",
      uxTaskGetStackHighWaterMark(NULL));
  DEBUG("TASK_DISPLAY START");
  DisplayFrame_t frame, current = {0};

  io_spi_acquire();
  platform_adc_stop_listen();
  set_display_brightness(storage_brightness_get());
  platform_adc_start_listen();
  io_spi_release();
  for (;;) {
    io_spi_acquire();
    platform_adc_stop_listen();
    if (xQueueReceive(s_display_queue, &frame, 0) == pdTRUE) {
      s_scroll_offset = 0;
      s_last_scroll = 0;
      s_blink_visible = true;
      if (frame.type == DISP_FRAME_MESSAGE && frame.message.duration_ms > 0) {
        display_draw_message(frame.message.msg);
        io_spi_release();
        vTaskDelay(pdMS_TO_TICKS(frame.message.duration_ms));
        xQueueReset(s_display_queue);
        continue;
      }
      current = frame;
    }

    switch (current.type) {
    case DISP_FRAME_MEASUREMENT:
      display_draw_measurement(current.meas.primary, current.meas.unit);
      break;
    case DISP_FRAME_MESSAGE: {
      int len = strlen(current.message.msg);
      if (len > DISPLAY_MAX_CHARS) {
        TickType_t now = xTaskGetTickCount();
        if (now - s_last_scroll >= pdMS_TO_TICKS(300)) {
          s_scroll_offset = (s_scroll_offset + 1) % (len + DISPLAY_SCROLL_GAP);
          s_last_scroll = now;
        }
        char buf[DISPLAY_MAX_CHARS + 1];
        for (int i = 0; i < 13; i++) {
          int pos = (s_scroll_offset + i) % (len + 4);
          buf[i] = (pos < len) ? current.message.msg[pos] : ' ';
        }
        buf[DISPLAY_MAX_CHARS] = '\0';
        display_draw_message(buf);
      } else {
        s_scroll_offset = 0;
        display_draw_message(current.message.msg);
      }
      break;
    }
    case DISP_FRAME_BLINK: {
      TickType_t now = xTaskGetTickCount();
      if (now - s_last_blink >= pdMS_TO_TICKS(DISPLAY_BLINK_INTERVAL_MS)) {
        s_blink_visible = !s_blink_visible;
        s_last_blink = now;
      }

      if (current.blink.char_index == DISP_BLINK_ALL) {
        // Blink the entire message: show it or show blanks
        if (s_blink_visible) {
          display_draw_message(current.blink.msg);
        } else {
          char blank[sizeof(current.blink.msg)];
          memset(blank, ' ', sizeof(blank));
          blank[sizeof(blank) - 1] = '\0';
          display_draw_message(blank);
        }
      } else {
        // Blink a single character at char_index
        char buf[sizeof(current.blink.msg)];
        strncpy(buf, current.blink.msg, sizeof(buf));
        buf[sizeof(buf) - 1] = '\0';

        int idx = current.blink.char_index;
        int len = strlen(buf);
        if (idx >= 0 && idx < len) {
          buf[idx] = s_blink_visible ? current.blink.msg[idx] : ' ';
        }
        display_draw_message(buf);
      }
      break;
    }
    default:
      break;
    }

    platform_adc_start_listen();
    io_spi_release();
    vTaskDelay(pdMS_TO_TICKS(DISPLAY_REFRESH_RATE_MS));
  }
}

/* ── vTaskADC ────────────────────────────────────────────────────────────── */

void vTaskADC(void *arg) {
  (void)arg;
  LOG("ADC stack watermark: %u words free\n",
      uxTaskGetStackHighWaterMark(NULL));
  DEBUG("TASK_ADC START");
  s_adc_task_handle = xTaskGetCurrentTaskHandle();

  int64_t iir_state = 0;
  bool iir_init = false;

  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    // static TickType_t s_last = 0;
    // TickType_t now = xTaskGetTickCount();
    // LOG("ADC interval: %lu ms\n", pdTICKS_TO_MS(now - s_last));
    // s_last = now;
    io_spi_acquire();
    platform_adc_stop_listen(); /* IRQ off, MISO->PI, CS=HIGH */
    int32_t raw = platform_adc_read_raw();
    platform_adc_start_listen(); /* CS=LOW, MISO->GPIO, IRQ on */
    io_spi_release();

    if (!iir_init) {
      iir_state = (int64_t)raw << 8;
      iir_init = true;
    }

    iir_state = 10 * (int64_t)raw + 246 * (iir_state >> 8);

    int32_t filtered = (int32_t)(iir_state >> 8);

    if (uxQueueSpacesAvailable(s_adc_queue) == 0) {
      int32_t discard;
      xQueueReceive(s_adc_queue, &discard, 0);
    }
    xQueueSend(s_adc_queue, &filtered, 0);
  }
}

void set_display_brightness(uint8_t b) { platform_set_display_brightness(b); }

void DisplayFrameEnqueue(DisplayFrame_t *frame) {
  xQueueOverwrite(s_display_queue, frame);
}

void io_adc_notify_ready(void) {
  BaseType_t woken = pdFALSE;
  vTaskNotifyGiveFromISR(s_adc_task_handle, &woken);
  portYIELD_FROM_ISR(woken);
}

void SaveSettings() { storage_save(); }

/* ── ioInit ──────────────────────────────────────────────────────────────── */

void ioInit(void) {
  s_i2c_mutex = xSemaphoreCreateMutex();
  s_spi_mutex = xSemaphoreCreateMutex();
  s_btn_queue = xQueueCreate(BTN_QUEUE_LEN, sizeof(btn_event_t));
  s_display_queue = xQueueCreate(1, sizeof(DisplayFrame_t));
  s_adc_queue = xQueueCreate(4, sizeof(int32_t));
  s_led_queue = xQueueCreate(16, sizeof(led_request_t));

  configASSERT(s_led_queue);
  configASSERT(s_i2c_mutex);
  configASSERT(s_spi_mutex);
  configASSERT(s_btn_queue);
  configASSERT(s_display_queue);
  configASSERT(s_adc_queue);

  for (size_t i = 0; i < BTN_COUNT; i++)
    s_btn_prev[i] = BTN_RELEASED;
}
