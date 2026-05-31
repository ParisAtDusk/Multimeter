#include "io.h"
#include "hal.h"
#include "platform.h"
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

/* ── Shared state ────────────────────────────────────────────────────────── */

static QueueHandle_t s_display_queue;
static QueueHandle_t s_btn_queue;
static QueueHandle_t s_adc_queue;
static SemaphoreHandle_t s_i2c_mutex;
static SemaphoreHandle_t s_spi_mutex;
static SemaphoreHandle_t s_adc_ready_sem;

btn_state_t s_btn_prev[BTN_COUNT];

/* ── SPI / I2C mutex API ─────────────────────────────────────────────────── */

void io_spi_acquire(void) { xSemaphoreTake(s_spi_mutex, portMAX_DELAY); }
void io_spi_release(void) { xSemaphoreGive(s_spi_mutex); }

static int locked_i2c_write(uint8_t addr, const uint8_t *buf, uint16_t len,
                            void *ctx) {
  (void)ctx;
  xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
  int rc = platform_i2c_write_raw(addr, buf, len, NULL);
  xSemaphoreGive(s_i2c_mutex);
  return rc;
}

static int locked_i2c_read(uint8_t addr, uint8_t *buf, uint16_t len,
                           void *ctx) {
  (void)ctx;
  xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
  int rc = platform_i2c_read_raw(addr, buf, len, NULL);
  xSemaphoreGive(s_i2c_mutex);
  return rc;
}

/* ── ADC queue API ───────────────────────────────────────────────────────── */

QueueHandle_t io_get_adc_queue(void) { return s_adc_queue; }

bool io_adc_get_sample(int32_t *out) {
  return xQueuePeek(s_adc_queue, out, 0) == pdTRUE;
}

/* ── Button scanning ─────────────────────────────────────────────────────── */

static void scan_buttons(void) {
  btn_state_t current[BTN_COUNT];
  platform_buttons_read_raw(current);
  for (size_t i = 0; i < BTN_COUNT; i++) {
    if (current[i] == BTN_PRESSED && s_btn_prev[i] == BTN_RELEASED) {
      // DEBUG("BTN %d pressed", i);
      btn_event_t ev = {.button = i, .type = BTN_EVENT_PRESS};
      xQueueSend(s_btn_queue, &ev, 0);
    }
    s_btn_prev[i] = current[i];
  }
}

void vTaskScanButtons(void *arg) {
  (void)arg;
  for (;;) {
    scan_buttons();
    vTaskDelay(pdMS_TO_TICKS(BTN_SCAN_INTERVAL_MS));
  }
}

bool io_buttons_get_event(btn_event_t *event) {
  return xQueueReceive(s_btn_queue, event, 0) == pdTRUE;
}

/* ── Display helpers ─────────────────────────────────────────────────────── */

static void display_draw_message(char *msg) { DISPLAY("%s", msg); }

static void display_draw_measurement(char *primary, char *unit,
                                     char *secondary) {
  if (secondary)
    DISPLAY("%s %s%s", primary, unit, secondary);
  else
    DISPLAY("%s %s", primary, unit);
}

/* ── vTaskDisplay ────────────────────────────────────────────────────────── */

void vTaskDisplay(void *arg) {
  (void)arg;
  DEBUG("TASK_DISPLAY START");
  DisplayFrame_t frame, current = {0};

  for (;;) {
    if (xQueueReceive(s_display_queue, &frame, 0) == pdTRUE) {
      if (frame.type == DISP_FRAME_MESSAGE && frame.message.duration_ms > 0) {
        io_spi_acquire();
        display_draw_message(frame.message.msg);
        io_spi_release();
        vTaskDelay(pdMS_TO_TICKS(frame.message.duration_ms));
        xQueueReset(s_display_queue);
        continue;
      }
      current = frame;
    }

    io_spi_acquire();
    switch (current.type) {
    case DISP_FRAME_MEASUREMENT:
      display_draw_measurement(current.meas.primary, current.meas.unit,
                               current.meas.secondary);
      break;
    case DISP_FRAME_MENU:
      break;
    default:
      break;
    }
    io_spi_release();

    platform_adc_start_listen();
    vTaskDelay(pdMS_TO_TICKS(DISPLAY_REFRESH_RATE_MS));
    platform_adc_stop_listen();

    io_spi_acquire();
    io_spi_release();
  }
}

/* ── vTaskADC ────────────────────────────────────────────────────────────── */

void vTaskADC(void *arg) {
  (void)arg;
  DEBUG("TASK_ADC START");

  for (;;) {
    xSemaphoreTake(s_adc_ready_sem, portMAX_DELAY);

    io_spi_acquire();
    platform_adc_stop_listen(); /* IRQ off, MISO->PI, CS=HIGH */
    int32_t raw = platform_adc_read_raw();
    platform_adc_start_listen(); /* CS=LOW, MISO->GPIO, IRQ on */
    io_spi_release();

    if (uxQueueSpacesAvailable(s_adc_queue) == 0) {
      int32_t discard;
      xQueueReceive(s_adc_queue, &discard, 0);
    }
    xQueueSend(s_adc_queue, &raw, 0);
  }
}

void DisplayFrameEnqueue(DisplayFrame_t *frame) {
  xQueueOverwrite(s_display_queue, frame);
}

void io_adc_notify_ready(void) {
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(s_adc_ready_sem, &woken);
  portYIELD_FROM_ISR(woken);
}

/* ── ioInit ──────────────────────────────────────────────────────────────── */

void ioInit(void) {
  s_i2c_mutex = xSemaphoreCreateMutex();
  s_spi_mutex = xSemaphoreCreateMutex();
  s_adc_ready_sem = xSemaphoreCreateBinary();
  s_btn_queue = xQueueCreate(BTN_QUEUE_LEN, sizeof(btn_event_t));
  s_display_queue = xQueueCreate(1, sizeof(DisplayFrame_t));
  s_adc_queue = xQueueCreate(4, sizeof(int32_t));

  configASSERT(s_i2c_mutex);
  configASSERT(s_spi_mutex);
  configASSERT(s_adc_ready_sem);
  configASSERT(s_btn_queue);
  configASSERT(s_display_queue);
  configASSERT(s_adc_queue);

  for (size_t i = 0; i < BTN_COUNT; i++)
    s_btn_prev[i] = BTN_RELEASED;
}
