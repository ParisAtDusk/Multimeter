#include "platform.h"
#include "AD7175.h"
#include "AD7175_regs.h"
#include "hal.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "include/hardware_defs.h"
#include "io.h"
#include "max7219.h"
#include "pcf8574.h"
#include "pico/stdlib.h"
#include "rp2040_spi.h"
#include "tca9535.h"
#include "wizchip_conf.h"
#include "wizchip_spi.h"
#include <assert.h>
#include <pico/stdio.h>
#include <pico/time.h>
#include <stdarg.h>
#include <stdio.h>

static max7219_t g_display;
static pcf8574_t g_pcf_expander;
static tca9535_t g_tca_expander;
static ad7175_t adc = {0};

static const rp2040_spi_config_t spi_disp_cfg = {
    .spi_inst_index = EXT_SPI_INST,
    .pin_sck = EXT_PIN_SCK,
    .pin_mosi = EXT_PIN_MOSI,
    .pin_miso = EXT_PIN_MISO,
    .pin_cs = EXT_PIN_DISP_CS,
    .clock_hz = EXT_SPI_CLOCK,
    .cpol = SPI_CPOL_1,
    .cpha = SPI_CPHA_1,

};

static const rp2040_spi_config_t spi_adc_cfg = {
    .spi_inst_index = EXT_SPI_INST,
    .pin_sck = EXT_PIN_SCK,
    .pin_mosi = EXT_PIN_MOSI,
    .pin_miso = EXT_PIN_MISO,
    .pin_cs = EXT_SPI_ADC_CS,
    .clock_hz = EXT_SPI_CLOCK,
    .cpol = SPI_CPOL_1,
    .cpha = SPI_CPHA_1,

};

// clang-format off
static const led_map_t LED_MAP[LED_COUNT] = {
    [0] = {EXP_PCF, PCF_LED_0, true},
    [1] = {EXP_PCF, PCF_LED_1, true},
    [2] = {EXP_PCF, PCF_LED_2, true},
    [3] = {EXP_PCF, PCF_LED_3, true},
    [4] = {EXP_PCF, PCF_LED_4, true},
    [5] = {EXP_PCF, PCF_LED_5, true},
    [6] = {EXP_PCF, PCF_LED_6, true},
    [7] = {EXP_PCF, PCF_LED_7, true},
    [8] = {EXP_TCA, TCA_LED_0, true},
    [9] = {EXP_TCA, TCA_LED_1, true},
};

static const uint8_t BTN_MAP[BTN_COUNT] = {
    TCA_BTN_1,  TCA_BTN_2,  TCA_BTN_3,  TCA_BTN_4,  TCA_BTN_5,
    TCA_BTN_6,  TCA_BTN_7,  TCA_BTN_8,  TCA_BTN_9,  TCA_BTN_10,
};
// clang-format on

/* ── Raw I2C ────── */

int platform_i2c_write_raw(uint8_t addr, const uint8_t *buf, uint16_t len,
                           void *ctx) {
  (void)ctx;
  int ret = i2c_write_blocking(HW_I2C_INST, addr, buf, len, false);
  return (ret == (int)len) ? 0 : -1;
}

int platform_i2c_read_raw(uint8_t addr, uint8_t *buf, uint16_t len, void *ctx) {
  (void)ctx;
  int ret = i2c_read_blocking(HW_I2C_INST, addr, buf, len, false);
  return (ret == (int)len) ? 0 : -1;
}

/* ── I2C bus init ───────────────────────────────────────────────────────── */

static void init_i2c(void) {
  i2c_init(HW_I2C_INST, 100000);
  gpio_set_function(HW_I2C_SDA, GPIO_FUNC_I2C);
  gpio_set_function(HW_I2C_SCL, GPIO_FUNC_I2C);
  gpio_pull_up(HW_I2C_SDA);
  gpio_pull_up(HW_I2C_SCL);
}

static void scan_i2c(void) {
  uint8_t buf;
  int found = 0;
  for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
    if (i2c_read_blocking(HW_I2C_INST, addr, &buf, 1, false) >= 0) {
      DEBUG("Found: 0x%02X\n", addr);
      found++;
    }
  }
  DEBUG(found ? "Found %d devices\n" : "No devices found\n", found);
}

/* ── Ethernet ───────────────────────────────────────────────────────────── */

static wiz_NetInfo g_net_info = {
    .mac = {0x00, 0x08, 0xDC, 0xAB, 0xCD, 0xEF},
    .ip = {192, 168, 1, 100},
    .sn = {255, 255, 255, 0},
    .gw = {192, 168, 1, 1},
    .dns = {8, 8, 8, 8},
    .dhcp = NETINFO_STATIC,
};

static void ethernet_init(void) {
  wizchip_spi_initialize();
  wizchip_reset();
  wizchip_cris_initialize();
  wizchip_initialize();
  network_initialize(g_net_info);
  print_network_information(g_net_info);

  ctlnetwork(CN_SET_NETINFO, &g_net_info);

  wiz_NetInfo check;
  ctlnetwork(CN_GET_NETINFO, &check);
  wizchip_check();
  printf("IP readback: %d.%d.%d.%d\n", check.ip[0], check.ip[1], check.ip[2],
         check.ip[3]);

  uint8_t link;
  ctlwizchip(CW_GET_PHYLINK, &link);
  printf("LINK=%d SR0=%02X\n", link, getSn_SR(0));
  sleep_ms(500);
}

/* ── LED / button ───────────────────────────────────────────────────────── */

void platform_led_set(size_t led_idx, bool on) {
  assert(led_idx < LED_COUNT);
  const led_map_t *m = &LED_MAP[led_idx];
  bool pin_val = m->active_low ? !on : on;
  if (m->exp == EXP_PCF)
    pcf8574_write_pin(&g_pcf_expander, m->pin, pin_val);
  else
    tca9535_write_pin(&g_tca_expander, TCA_PORT(m->pin), TCA_PIN(m->pin),
                      pin_val);
}

void platform_buttons_read_raw(btn_state_t *states) {
  uint8_t port_val[2] = {0u, 0u};

  tca9535_read_port(&g_tca_expander, 0, &port_val[0]);
  tca9535_read_port(&g_tca_expander, 1, &port_val[1]);

  for (size_t i = 0; i < BTN_COUNT; i++) {
    uint8_t pin = BTN_MAP[i];
    uint8_t val = (port_val[TCA_PORT(pin)] >> TCA_PIN(pin)) & 0x01u;
    states[i] = (val == 0) ? BTN_PRESSED : BTN_RELEASED;
  }
}

/* ── Display ────────────────────────────────────────────────────────────── */

void platform_display_printf(const char *fmt, ...) {
  char buf[32];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  max7219_write_string(&g_display, buf, MAX7219_ALIGN_RIGHT);
  max7219_flush(&g_display);
}

/* ── Logging ────────────────────────────────────────────────────────────── */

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

/* ── ADC init ───────────────────────────────────────────────────────────── */

static inline void _adc_cs_select(void) { gpio_put(EXT_SPI_ADC_CS, 0); }

static inline void _adc_cs_deselect(void) { gpio_put(EXT_SPI_ADC_CS, 1); }

static bool platform_drdy_is_low(void) {
  _adc_cs_select();
  sleep_us(1);
  bool is_low = !gpio_get(EXT_PIN_MISO);
  _adc_cs_deselect();
  return is_low;
}

static ad7175_err_t platform_spi_transfer(const uint8_t *tx_buf,
                                          uint8_t *rx_buf, uint8_t len) {
  if (len == 0 || tx_buf == NULL || rx_buf == NULL)
    return AD7175_ERR_PARAM;
  _adc_cs_select();
  sleep_us(1);
  int n = spi_write_read_blocking(spi1, tx_buf, rx_buf, len);
  _adc_cs_deselect();
  return (n == (int)len) ? AD7175_OK : AD7175_ERR_SPI;
}

static void platform_delay_us(uint32_t us) { sleep_us(us); }

const ad7175_io_t platform_io = {
    .spi_transfer = platform_spi_transfer,
    .drdy_is_low = platform_drdy_is_low,
    .delay_us = platform_delay_us,
};

void adc_init(void) {
  ad7175_err_t err = ad7175_setup(&adc, &platform_io);
  err = ad7175_setup(&adc, &platform_io);

  while (err != AD7175_OK) {
    DEBUG("Setup failed: %d\n", (int)err);
    err = ad7175_setup(&adc, &platform_io);
    sleep_ms(1000);
  }
  err = ad7175_set_filter(&adc, REG_FILTCON0, FILTER_SINC3, true, ODR_5);

  ad7175_set_gpio_out(&adc, 0, 1, 1); // set input buffer gain 0 = x10
}

static volatile bool s_drdy_fired = false;

static void drdy_isr(uint gpio, uint32_t events) {
  (void)gpio;
  (void)events;
  s_drdy_fired = true;
  io_adc_notify_ready(); /* io.c ogarnia RTOS */
  /* interrupt zostaje aktywny — kolejne DRDY też będą łapane */
}

void platform_adc_start_listen(void) {
  s_drdy_fired = false;
  gpio_put(EXT_SPI_ADC_CS, 0);
  gpio_set_function(EXT_PIN_MISO, GPIO_FUNC_SIO);
  gpio_set_dir(EXT_PIN_MISO, GPIO_IN);
  gpio_pull_up(EXT_PIN_MISO);
  gpio_set_irq_enabled_with_callback(EXT_PIN_MISO, GPIO_IRQ_EDGE_FALL, true,
                                     drdy_isr);
}

void platform_adc_stop_listen(void) {
  gpio_set_irq_enabled(EXT_PIN_MISO, GPIO_IRQ_EDGE_FALL, false);
  gpio_put(EXT_SPI_ADC_CS, 1);
  gpio_set_function(EXT_PIN_MISO, GPIO_FUNC_SPI);
}

bool platform_adc_drdy_fired(void) { return s_drdy_fired; }

void platform_adc_drdy_clear(void) { s_drdy_fired = false; }

int32_t platform_adc_read_raw(void) {
  int32_t raw;
  ad7175_read_data(&adc, &raw);
  return raw;
}

/* ── Peripheral init (called before RTOS starts) ────────────────────────── */

static void platform_peripherals_init(void) {
  init_i2c();
  scan_i2c();

  /* PCF8574 — bare I2C, no mutex needed pre-RTOS */
  pcf8574_transport_t pcf_transport = {
      .i2c_write = platform_i2c_write_raw,
      .i2c_read = platform_i2c_read_raw,
      .user_ctx = NULL,
  };
  pcf8574_init(&g_pcf_expander, pcf_transport, HW_PCF8574_ADDR);

  /* TCA9535 */
  tca9535_transport_t tca_transport = {
      .i2c_write = platform_i2c_write_raw,
      .i2c_read = platform_i2c_read_raw,
      .user_ctx = NULL,
  };
  tca9535_init(&g_tca_expander, tca_transport, HW_TCA9535_ADDR);

  /* Button pin directions */
  for (size_t i = 0; i < BTN_COUNT; i++) {
    uint8_t pin = BTN_MAP[i];
    tca9535_set_direction(&g_tca_expander, TCA_PORT(pin), 1 << TCA_PIN(pin),
                          TCA9535_DIR_INPUT);
  }
  tca9535_set_direction(&g_tca_expander, TCA_PORT(TCA_LED_0),
                        1 << TCA_PIN(TCA_LED_0), TCA9535_DIR_OUTPUT);
  tca9535_set_direction(&g_tca_expander, TCA_PORT(TCA_LED_1),
                        1 << TCA_PIN(TCA_LED_1), TCA9535_DIR_OUTPUT);

  rp2040_spi_init(&spi_disp_cfg);
  rp2040_spi_init(&spi_adc_cfg); // this only initializes CS of ADC
  //
  /* Display */
  max7219_hal_t hal = rp2040_spi_get_hal(&spi_disp_cfg);
  max7219_set_font(&g_display, MAX7219_FONT_5X7);
  max7219_init(&g_display, &hal);
  max7219_set_brightness(&g_display, 0xFF);

  adc_init();

  ethernet_init();
}

/* ── Top-level init (called from main, before scheduler) ────────────────── */

void platform_init(void) {
  stdio_init_all();

  uint32_t usb_wait = 0;
  while (!stdio_usb_connected() && usb_wait < 2000u) {
    sleep_ms(10);
    usb_wait += 10;
  }

  platform_peripherals_init();

  // err = ad7175_set_channel_diff(&adc, REG_CH0,
  //                               true,  // Enable Channel 0
  //                               0,     // Connect to Setup Block 0
  //                               AIN0,  // Positive input
  //                               AIN1); // Negative input
  //
  // err = ad7175_set_buffering(&adc, REG_SETUPCON0,
  //                            false,  // REFBUF+ off
  //                            false,  // REFBUF- off
  //                            false,  // AINBUF+ ON
  //                            false); // AINBUF- ON
  // if (err != AD7175_OK) {
  //   printf("Failed to set input buffering.\n");
  //   return;
  // }
  // ad7175_set_sampling_rate(&adc, REG_FILTCON0, ODR_5);
  // ad7175_set_reference_source(&adc, REG_SETUPCON0, REF_INT);
  //
  // if (err != AD7175_OK) {
  //   printf("Failed to configure digital filter.\n");
  //   return;
  // }
  //
  //
  // printf("AIN0/AIN1 Differential pair fully configured!\n");
  //
  // uint8_t status_reg_tx[2] = {0x40, 0x00}; // Read Comm Command for Address
  // 0x00 uint8_t status_reg_rx[2] = {0x00, 0x00};
  //
  // _cs_select();
  // spi_write_read_blocking(spi1, status_reg_tx, status_reg_rx, 2);
  // _cs_deselect();
  //
  // printf("ADC Status Register Post-Config: 0x%02X\n", status_reg_rx[1]);
  //
  // ── STEP 1: FORCE HARD INTERFACE RESET (64 ONES) ────────────────────────
  // This forces the AD7175 out of any locked frame state and loads defaults
  // uint8_t sync_reset[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  // uint8_t sync_rx[8];
  //
  // _cs_select();
  // spi_write_read_blocking(spi1, sync_reset, sync_rx, 8);
  // _cs_deselect();
  //
  // Mandatory delay to let the internal digital core reload its factory trim
  // sleep_ms(2);

  uint8_t dummy_rx[3];

  // ── STEP 2: WRITE ADC MODE REGISTER (POWER ON THE REF) ──────────────────
  // Command: 0x01 (Write REG_ADC_MODE) | Value: 0x8000 (REF_EN = 1)
  // uint8_t tx_mode[3] = {0x01, 0x80, 0x00};
  uint8_t tx_mode[3] = {0x01, 0xA0, 0x00};
  _adc_cs_select();
  spi_write_read_blocking(spi1, tx_mode, dummy_rx, 3);
  _adc_cs_deselect();
  sleep_us(10);
  //
  // // ── WRITE SETUP CONFIG 0 (SET REF TO INTERNAL, BUFFERS OFF, ENABLE
  // BIPOLAR)
  // // ── Value: 0x0820 (Bit 11 high for Bipolar, Bits[5:4] = 10 for Internal
  // Ref) uint8_t tx_setup[3] = {0x20, 0x08, 0x20}; _cs_select();
  // spi_write_read_blocking(spi1, tx_setup, dummy_rx, 3);
  // _cs_deselect();
  // sleep_us(10);
  //
  // // ── STEP 4: WRITE FILTER CONFIG 0 (SET SINC5+1, ODR 1000) ───────────────
  // // Command: 0x28 (Write REG_FILTCON0) | Value: 0x0507
  // uint8_t tx_filter[3] = {0x28, 0x05, 0x07};
  // _cs_select();
  // spi_write_read_blocking(spi1, tx_filter, dummy_rx, 3);
  // _cs_deselect();
  // sleep_us(10);

  // ── STEP 5: WRITE CHANNEL 0 (ENABLE AND MAP AIN0/AIN1 TO SETUP 0) ───────
  // Command: 0x10 (Write REG_CH0) | Value: 0x8001
  uint8_t tx_ch0[3] = {0x10, 0x80, 0x01};
  _adc_cs_select();
  spi_write_read_blocking(spi1, tx_ch0, dummy_rx, 3);
  _adc_cs_deselect();
  sleep_us(10);
  return;
  int32_t raw_data = 0;

  while (1) {
    // Simple polling data collection loop
    if (ad7175_wait_for_ready(&adc, 100000u) == AD7175_OK) {
      if (ad7175_read_data(&adc, &raw_data) == AD7175_OK) {
        double voltage = ((double)raw_data - 8388608.0) / 8388608.0 * 2.5;
        printf("Raw: 0x%06X | Volts: %f V\n", raw_data, voltage);
      }
    }
  }
}

#warning "platform_scpi_receive() not implemented"
bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms) {
  (void)buf;
  (void)len;
  (void)timeout_ms;
  return false;
}
