#include "FreeRTOS.h"
#include "FreeRTOSConfig.h"
#include "hal.h"
#include "hardware/i2c.h"
#include "include/hardware_defs.h"
#include "max7219.h"
#include "pcf8574.h"
#include "pico/stdlib.h"
#include "queue.h"
#include "rp2040_spi.h"
#include "semphr.h"
#include "tca9535.h"
#include <pico/stdio.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

#define BTN_QUEUE_LEN 8

static max7219_t g_display;
static pcf8574_t g_pcf_expander;
static tca9535_t g_tca_expander;
static QueueHandle_t s_btn_queue;
static SemaphoreHandle_t s_i2c_mutex;

static const rp2040_spi_config_t spi_cfg = {
    .spi_inst_index = SPI_INST,
    .pin_sck = PIN_SCK,
    .pin_mosi = PIN_MOSI,
    .pin_cs = PIN_CS,
    .clock_hz = SPI_CLOCK,
};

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

// clang-format off
static const led_map_t LED_MAP[LED_COUNT] = {
    /* LED  0– 7 -> PCF8574 P0–P7 */
    [0] = {EXP_PCF, PCF_LED_0, true},
    [1] = {EXP_PCF, PCF_LED_1, true},
    [2] = {EXP_PCF, PCF_LED_2, true},
    [3] = {EXP_PCF, PCF_LED_3, true},
    [4] = {EXP_PCF, PCF_LED_4, true},
    [5] = {EXP_PCF, PCF_LED_5, true},
    [6] = {EXP_PCF, PCF_LED_6, true},
    [7] = {EXP_PCF, PCF_LED_7, true},
    /* LED  8–9 -> TCA9535 P16–P17 */
    [8] = {EXP_TCA, TCA_LED_0, true},
    [9] = {EXP_TCA, TCA_LED_1, true},
};
// clang-format on

typedef struct {
  uint8_t pin;
} btn_map_t;

// clang-format off
static const uint8_t BTN_MAP[BTN_COUNT] = {
    TCA_BTN_1,
    TCA_BTN_2,
    TCA_BTN_3,
    TCA_BTN_4,
    TCA_BTN_5,
    TCA_BTN_6,
    TCA_BTN_7,
    TCA_BTN_8, 
    TCA_BTN_9, 
    TCA_BTN_10,
};
// clang-format on

static btn_state_t s_btn_prev[BTN_COUNT] = {[0 ... BTN_COUNT - 1] =
                                                BTN_RELEASED};

void platform_led_set(size_t led_idx, bool on) {
  configASSERT(led_idx < LED_COUNT);
  const led_map_t *m = &LED_MAP[led_idx];
  bool pin_val = m->active_low ? !on : on;
  if (m->exp == EXP_PCF)
    pcf8574_write_pin(&g_pcf_expander, m->pin, pin_val);
  else
    tca9535_write_pin(&g_tca_expander, TCA_PORT(m->pin), TCA_PIN(m->pin),
                      pin_val);
}

bool platform_button_read(size_t btn_idx) {
  configASSERT(btn_idx < BTN_COUNT);
  uint8_t pin = BTN_MAP[btn_idx];
  uint8_t val;
  tca9535_read_pin(&g_tca_expander, TCA_PORT(pin), TCA_PIN(pin), &val);
  return val == 0;
}

static void scan_i2c() {

  int found = 0;
  uint8_t buf;

  for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
    int ret = i2c_read_blocking(HW_I2C_INST, addr, &buf, 1, false);
    if (ret >= 0) {
      DEBUG("Found: 0x%02X\n", addr);
      found++;
    }
  }

  if (found == 0)
    DEBUG("No devices found\n");
  else
    DEBUG("Found %d devices\n", found);
}

// 0x20 and 0x24

static int pico_i2c_write(uint8_t addr, const uint8_t *buf, uint16_t len,
                          void *ctx) {
  xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
  int ret = i2c_write_blocking(HW_I2C_INST, addr, buf, len, false);
  xSemaphoreGive(s_i2c_mutex);
  return (ret == (int)len) ? 0 : -1;
}

static int pico_i2c_read(uint8_t addr, uint8_t *buf, uint16_t len, void *ctx) {
  xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
  int ret = i2c_read_blocking(HW_I2C_INST, addr, buf, len, false);
  xSemaphoreGive(s_i2c_mutex);
  return (ret == (int)len) ? 0 : -1;
}

static void init_i2c(void) {
  i2c_init(HW_I2C_INST, 10000);
  gpio_set_function(HW_I2C_SDA, GPIO_FUNC_I2C);
  gpio_set_function(HW_I2C_SCL, GPIO_FUNC_I2C);
  gpio_pull_up(HW_I2C_SDA);
  gpio_pull_up(HW_I2C_SCL);
}

void platform_init(void) {
  stdio_init_all();

  uint32_t usb_wait = 0;
  while (!stdio_usb_connected() && usb_wait < 2000u) {
    sleep_ms(10);
    usb_wait += 10;
  }

  s_i2c_mutex = xSemaphoreCreateMutex();
  configASSERT(s_i2c_mutex);

  rp2040_spi_init(&spi_cfg);
  max7219_hal_t hal = rp2040_spi_get_hal(&spi_cfg);
  max7219_set_font(&g_display, MAX7219_FONT_5X7);
  max7219_init(&g_display, &hal);
  max7219_set_brightness(&g_display, 0xFF);

  init_i2c();
  scan_i2c();

  pcf8574_transport_t pcf_transport = {
      .i2c_write = pico_i2c_write,
      .i2c_read = pico_i2c_read,
      .user_ctx = NULL,
  };
  int rc = pcf8574_init(&g_pcf_expander, pcf_transport, HW_PCF8574_ADDR);
  configASSERT(rc == 0);

  tca9535_transport_t tca_transport = {
      .i2c_write = pico_i2c_write,
      .i2c_read = pico_i2c_read,
      .user_ctx = NULL,
  };
  rc = tca9535_init(&g_tca_expander, tca_transport, HW_TCA9535_ADDR);
  configASSERT(rc == TCA9535_OK);

  platform_buttons_init();
}

#warning                                                                       \
    "bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms) not implemented"
bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms) {

  return false;
  /* TODO: Implement receivers */
}

void platform_log(const char *fmt, ...) {
  va_list args;
  printf("[LOG] ");
  va_start(args, fmt);
  vprintf(fmt, args);
  va_end(args);
  printf("\n");
  stdio_flush();
}

void platform_debug(const char *fmt, ...) {
  va_list args;
  printf("[DEBUG] ");
  va_start(args, fmt);
  vprintf(fmt, args);
  va_end(args);
  printf("\n");
  stdio_flush();
}

void platform_display_printf(const char *fmt, ...) {
  char buf[32];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  max7219_write_string(&g_display, buf, MAX7219_ALIGN_RIGHT);
  max7219_flush(&g_display);
}

// clang-format off
void platform_buttons_init(void) {
    s_btn_queue = xQueueCreate(BTN_QUEUE_LEN, sizeof(btn_event_t));
    configASSERT(s_btn_queue);
    for (size_t i = 0; i < BTN_COUNT; i++) {
        uint8_t pin = BTN_MAP[i];
        tca9535_set_direction(&g_tca_expander, TCA_PORT(pin), 1 << TCA_PIN(pin), TCA9535_DIR_INPUT);
    }

    tca9535_set_direction(&g_tca_expander, TCA_PORT(TCA_LED_0), 1 << TCA_PIN(TCA_LED_0), TCA9535_DIR_OUTPUT);
    tca9535_set_direction(&g_tca_expander, TCA_PORT(TCA_LED_1), 1 << TCA_PIN(TCA_LED_1), TCA9535_DIR_OUTPUT);

      for (size_t i = 0; i < BTN_COUNT; i++) {
        uint8_t pin = BTN_MAP[i];
        uint8_t val;
        tca9535_read_pin(&g_tca_expander, TCA_PORT(pin), TCA_PIN(pin), &val);
        s_btn_prev[i] = (val == 0) ? BTN_PRESSED : BTN_RELEASED;
    }
}
// clang-format on

void scan_buttons(void) {
  for (size_t i = 0; i < BTN_COUNT; i++) {
    uint8_t pin = BTN_MAP[i];
    uint8_t val;
    tca9535_read_pin(&g_tca_expander, TCA_PORT(pin), TCA_PIN(pin), &val);

    btn_state_t state = (val == 0) ? BTN_PRESSED : BTN_RELEASED;

    if (state == BTN_PRESSED && s_btn_prev[i] == BTN_RELEASED) {
      btn_event_t ev = {.button = i, .type = BTN_EVENT_PRESS};
      xQueueSend(s_btn_queue, &ev, 0);
    }
    s_btn_prev[i] = state;
  }
}

bool platform_buttons_get_event(btn_event_t *event) {
  return xQueueReceive(s_btn_queue, event, 0) == pdTRUE;
}
