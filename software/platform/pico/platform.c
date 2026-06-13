#include "platform.h"

#include <assert.h>
#include <hardware/gpio.h>
#include <pico/stdio.h>
#include <pico/time.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#include "AD7175.h"
#include "AD7175_regs.h"
#include "dhcp.h"
#include "hal.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "include/hardware_defs.h"
#include "io.h"
#include "max7219.h"
#include "pcf8574.h"
#include "pico/stdlib.h"
#include "platform.h"
#include "rp2040_spi.h"
#include "socket.h"
#include "storage.h"
#include "tca9535.h"
#include "wizchip_conf.h"
#include "wizchip_spi.h"

static max7219_t g_display;
static pcf8574_t g_pcf_expander;
static tca9535_t g_tca_expander;
static ad7175_t adc = {0};

#define DHCP_SOCKET 7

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
  int ret = i2c_write_blocking_until(HW_I2C_INST, addr, buf, len, false,
                                     make_timeout_time_ms(10));
  if (ret == PICO_ERROR_TIMEOUT || ret == PICO_ERROR_GENERIC) {
    i2c_init(HW_I2C_INST, 100000);
    DEBUG("I2C WRITE TIMEOUT, reset");
    return -1;
  }
  return (ret == (int)len) ? 0 : -1;
}

int platform_i2c_read_raw(uint8_t addr, uint8_t *buf, uint16_t len, void *ctx) {
  (void)ctx;
  int ret = i2c_read_blocking_until(HW_I2C_INST, addr, buf, len, false,
                                    make_timeout_time_ms(10));
  if (ret == PICO_ERROR_TIMEOUT || ret == PICO_ERROR_GENERIC) {
    i2c_init(HW_I2C_INST, 100000);
    DEBUG("I2C READ TIMEOUT, reset");
    return -1;
  }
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

static void scan_i2c(uint8_t *devs, size_t max_devs) {
  // return; // TODO: tca9535_set_directiont I2C hang and reset controller
  uint8_t buf;
  int found = 0;
  for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
    if (found >= max_devs) {
      break;
    }
    if (i2c_read_blocking(HW_I2C_INST, addr, &buf, 1, false) >= 0) {
      DEBUG("Found: 0x%02X\n", addr);
      devs[found++] = addr;
    }
  }
  DEBUG(found ? "Found %d devices\n" : "No devices found\n", found);
}

/* ── Ethernet ───────────────────────────────────────────────────────────── */

static wiz_NetInfo g_wiz_info = {0};
static bool s_eth_initialized = false;
static uint8_t s_dhcp_buffer[1024];
static bool s_dhcp_running = false;

static void dhcp_ip_assign_cb(void) {
  getIPfromDHCP(g_wiz_info.ip);
  getGWfromDHCP(g_wiz_info.gw);
  getSNfromDHCP(g_wiz_info.sn);
  getDNSfromDHCP(g_wiz_info.dns);
  ctlnetwork(CN_SET_NETINFO, &g_wiz_info);
  LOG("DHCP assigned: %d.%d.%d.%d\n", g_wiz_info.ip[0], g_wiz_info.ip[1],
      g_wiz_info.ip[2], g_wiz_info.ip[3]);
}

static void dhcp_ip_update_cb(void) {
  for (int sn = 0; sn < _WIZCHIP_SOCK_NUM_; sn++) {
    if (getSn_SR(sn) != SOCK_CLOSED) {
      close(sn);
    }
  }
  dhcp_ip_assign_cb();
}

static void dhcp_ip_conflict_cb(void) { LOG("DHCP IP conflict!\n"); }

void platform_net_dhcp_start(void) {
  if (s_dhcp_running)
    return;

  DHCP_init(DHCP_SOCKET, s_dhcp_buffer);
  reg_dhcp_cbfunc(dhcp_ip_assign_cb, dhcp_ip_update_cb, dhcp_ip_conflict_cb);
  s_dhcp_running = true;
}

void platform_net_dhcp_stop(void) {
  if (!s_dhcp_running)
    return;
  DHCP_stop();
  s_dhcp_running = false;
}

bool platform_net_dhcp_is_running(void) { return s_dhcp_running; }

void platform_net_dhcp_poll(void) {
  if (!s_dhcp_running)
    return;

  DHCP_time_handler();
  uint8_t ret = DHCP_run();

  switch (ret) {
  case DHCP_IP_ASSIGN:
  case DHCP_IP_CHANGED:
  case DHCP_IP_LEASED:
    break;
  case DHCP_FAILED:
    LOG("DHCP failed, retrying...\n");
    break;
  default:
    break;
  }
}

static bool parse_ip(const char *str, uint8_t out[4]) {
  int a, b, c, d;
  if (sscanf(str, "%d.%d.%d.%d", &a, &b, &c, &d) != 4)
    return false;
  if (a < 0 || a > 255 || b < 0 || b > 255 || c < 0 || c > 255 || d < 0 ||
      d > 255)
    return false;
  out[0] = (uint8_t)a;
  out[1] = (uint8_t)b;
  out[2] = (uint8_t)c;
  out[3] = (uint8_t)d;
  return true;
}

static void ip_to_str(const uint8_t ip[4], char *buf, size_t len) {
  snprintf(buf, len, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
}

bool platform_net_get_current_config(net_config_t *out) {
  if (out == NULL)
    return false;

  wiz_NetInfo info;
  if (!platform_net_get_info(&info))
    return false;

  memcpy(out->mac, info.mac, 6);
  ip_to_str(info.ip, out->ip_str, sizeof(out->ip_str));
  ip_to_str(info.gw, out->gw_str, sizeof(out->gw_str));
  ip_to_str(info.sn, out->subnet_str, sizeof(out->subnet_str));
  ip_to_str(info.dns, out->dns_str, sizeof(out->dns_str));
  out->dhcp = (info.dhcp == NETINFO_DHCP);

  return true;
}

static bool net_config_to_wiz(const net_config_t *cfg, wiz_NetInfo *out) {
  if (cfg == NULL || out == NULL)
    return false;

  wiz_NetInfo info = {0};
  memcpy(info.mac, cfg->mac, 6);

  if (cfg->dhcp) {
    info.dhcp = NETINFO_DHCP;
    memset(info.ip, 0, 4);
    memset(info.gw, 0, 4);
    memset(info.sn, 0, 4);
  } else {
    info.dhcp = NETINFO_STATIC;
    if (!parse_ip(cfg->ip_str, info.ip))
      return false;
    if (!parse_ip(cfg->gw_str, info.gw))
      return false;
    if (!parse_ip(cfg->subnet_str, info.sn))
      return false;
  }

  if (!parse_ip(cfg->dns_str, info.dns))
    return false;

  *out = info;
  return true;
}

static void ethernet_init(void) {
  const net_config_t *cfg = storage_net();

  if (!net_config_to_wiz(cfg, &g_wiz_info)) {
    LOG("Invalid net config in storage, falling back to defaults\n");
    g_wiz_info.dhcp = NETINFO_STATIC;
    net_config_to_wiz(get_default_net_config(), &g_wiz_info);
  }

  wizchip_spi_initialize();
  wizchip_reset();
  wizchip_cris_initialize();
  wizchip_initialize();
  network_initialize(g_wiz_info);
  print_network_information(g_wiz_info);
  ctlnetwork(CN_SET_NETINFO, &g_wiz_info);

  wiz_NetInfo check;
  ctlnetwork(CN_GET_NETINFO, &check);
  wizchip_check();
  LOG("IP readback: %d.%d.%d.%d\n", check.ip[0], check.ip[1], check.ip[2],
      check.ip[3]);

  uint8_t link;
  ctlwizchip(CW_GET_PHYLINK, &link);
  LOG("LINK=%d SR0=%02X\n", link, getSn_SR(0));
  sleep_ms(500);

  s_eth_initialized = true;
  if (g_wiz_info.dhcp == NETINFO_DHCP) {
    platform_net_dhcp_start();
  }
}

bool platform_net_set_config(const net_config_t *cfg) {
  if (cfg == NULL)
    return false;

  wiz_NetInfo new_info;
  if (!net_config_to_wiz(cfg, &new_info))
    return false;

  bool dhcp_was_running = s_dhcp_running;
  bool dhcp_should_run = cfg->dhcp;

  g_wiz_info = new_info;

  if (s_eth_initialized) {
    if (dhcp_was_running) {
      platform_net_dhcp_stop();
    }

    for (int sn = 0; sn < _WIZCHIP_SOCK_NUM_; sn++) {
      if (getSn_SR(sn) != SOCK_CLOSED) {
        close(sn);
      }
    }

    ctlnetwork(CN_SET_NETINFO, &g_wiz_info);

    if (dhcp_should_run) {
      platform_net_dhcp_start();
    } else {
      wiz_NetInfo check;
      ctlnetwork(CN_GET_NETINFO, &check);
      LOG("Net config updated (static), IP: %d.%d.%d.%d\n", check.ip[0],
          check.ip[1], check.ip[2], check.ip[3]);
    }
  }

  return true;
}

bool platform_net_get_info(wiz_NetInfo *out_info) {
  if (out_info == NULL)
    return false;
  if (!s_eth_initialized)
    return false;

  ctlnetwork(CN_GET_NETINFO, out_info);
  return true;
}

bool platform_net_get_ip_str(char *buf, size_t buf_len) {
  if (buf == NULL || buf_len < 16)
    return false; // "255.255.255.255\0"

  wiz_NetInfo info;
  if (!platform_net_get_info(&info))
    return false;

  snprintf(buf, buf_len, "%d.%d.%d.%d", info.ip[0], info.ip[1], info.ip[2],
           info.ip[3]);
  return true;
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

void platform_disable_all_leds(void) {
  pcf8574_write_port(&g_pcf_expander, 0xFF);
  tca9535_write_pin(&g_tca_expander, TCA_PORT(TCA_LED_0), TCA_PIN(TCA_LED_0),
                    1);
  tca9535_write_pin(&g_tca_expander, TCA_PORT(TCA_LED_1), TCA_PIN(TCA_LED_1),
                    1);
}

static void platform_enable_all_leds(void) {
  pcf8574_write_port(&g_pcf_expander, 0x00);
  tca9535_write_pin(&g_tca_expander, TCA_PORT(TCA_LED_0), TCA_PIN(TCA_LED_0),
                    0);
  tca9535_write_pin(&g_tca_expander, TCA_PORT(TCA_LED_1), TCA_PIN(TCA_LED_1),
                    0);
}

void platform_leds_read_raw(bool *states) {
  uint8_t pcf_port = 0u;
  uint8_t tca_port[2] = {0u, 0u};

  pcf8574_read_port(&g_pcf_expander, &pcf_port);
  tca9535_read_port(&g_tca_expander, 0, &tca_port[0]);
  tca9535_read_port(&g_tca_expander, 1, &tca_port[1]);

  for (size_t i = 0; i < LED_COUNT; i++) {
    const led_map_t *m = &LED_MAP[i];

    uint8_t raw;

    if (m->exp == EXP_PCF) {
      raw = (pcf_port >> m->pin) & 0x01u;
    } else {
      raw = (tca_port[TCA_PORT(m->pin)] >> TCA_PIN(m->pin)) & 0x01u;
    }

    bool on = m->active_low ? !raw : raw;
    states[i] = on;
  }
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

typedef enum {
  RES_UNKNOWN = -1,
  RES_OK = 0,
  RES_BTN_ERR,
  RES_LED_ERR,
  RES_I2C_ERR,
} Error_t;

static Error_t startup_tests() {
  Error_t ret = RES_OK;
  btn_state_t btn_states[BTN_COUNT];
  bool led_states[LED_COUNT];

#define dev_arr_size 16

  uint8_t devs[dev_arr_size] = {0};
  scan_i2c(devs, dev_arr_size);
  for (size_t i = 0; i < HW_I2C_DEVS; i++) {
    if (devs[i] != 0) {
      if (devs[i] != HW_PCF8574_ADDR && devs[i] != HW_TCA9535_ADDR) {
        ret = RES_I2C_ERR;
      }
    }
  }

  sleep_ms(100);
  platform_enable_all_leds();
  sleep_ms(500);
  platform_buttons_read_raw(btn_states);
  platform_leds_read_raw(led_states);
  for (size_t i = 0; i < BTN_COUNT; i++) {
    if (btn_states[i] == BTN_PRESSED) {
      LOG("ERR: BTN PRESSED AT STARTUP");
      ret = RES_BTN_ERR;
    }
  }
  for (size_t i = 0; i < LED_COUNT; i++) {
    if (!led_states[i]) {
      LOG("ERR: LED NOT LIT");
      ret = RES_LED_ERR;
    }
  }
  platform_disable_all_leds();
  return ret;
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
  while (err != AD7175_OK) {
    DEBUG("Setup failed: %d\n", (int)err);
    err = ad7175_setup(&adc, &platform_io);
    sleep_ms(1000);
  }
  ad7175_set_buffering(&adc, REG_SETUPCON0, true, true, false, false);
  // Enable CRC
  ad7175_regs[REG_INTF_MODE].value |= IFMODE_CRC_EN(IFMODE_CRC_CRC);
  err = ad7175_write_reg(&adc, REG_INTF_MODE);
  if (err == AD7175_OK) {
    adc.crc_enabled = true;
  } else {
    LOG("ERROR ENABLING ADC CRC");
  }

  err = ad7175_set_clock_source(&adc, ADCMODE_CLK_XTAL);
  if (err != AD7175_OK) {
    LOG("ADC CLK SOURCE ERR");
  }

  err = ad7175_set_50_60hz_rejection(&adc, REG_FILTCON0, true,
                                     ENHFILT_16SPS_90DB);
  ad7175_set_gpio_out(&adc, ADC_GPIO_10X_INPUT_GAIN, 1, 1);
  ad7175_set_gpio_out(&adc, ADC_GPIO_TRMS_SOURCE_SEL_PIN, 1, 0);
}

void platform_set_sampling_rate(size_t rate) {
  ad7175_regs[REG_ADC_MODE].value &= ~ADCMODE_MODE(0x7u);
  ad7175_regs[REG_ADC_MODE].value |= ADCMODE_MODE(ADCMODE_STANDBY);
  ad7175_write_reg(&adc, REG_ADC_MODE);
  sleep_us(100);
  ad7175_err_t err;
  if (rate == 1000) {
    err = ad7175_set_filter(&adc, REG_FILTCON0, FILTER_SINC3, true, ODR_1000);
  } else if (rate == 200) {
    err = ad7175_set_filter(&adc, REG_FILTCON0, FILTER_SINC5_SINC1, true,
                            ODR_200);
  } else {
    err = ad7175_set_50_60hz_rejection(&adc, REG_FILTCON0, true,
                                       ENHFILT_16SPS_90DB);
  }
  if (err != AD7175_OK)
    LOG("set_sampling_rate err: %d\n", err);
  ad7175_regs[REG_ADC_MODE].value &= ~ADCMODE_MODE(0x7u);
  ad7175_regs[REG_ADC_MODE].value |= ADCMODE_MODE(ADCMODE_CONTINUOUS);
  err = ad7175_write_reg(&adc, REG_ADC_MODE);
  if (err != AD7175_OK)
    LOG("set_sampling_rate err: %d\n", err);
}

static volatile bool s_drdy_fired = false;

static void drdy_isr(uint gpio, uint32_t events) {
  (void)gpio;
  (void)events;
  if (gpio_get(gpio) != 0)
    return;
  s_drdy_fired = true;
  io_adc_notify_ready();
}

void platform_adc_start_listen(void) {
  s_drdy_fired = false;
  gpio_put(EXT_SPI_ADC_CS, 0);
  gpio_set_function(EXT_PIN_MISO, GPIO_FUNC_SIO);
  gpio_set_dir(EXT_PIN_MISO, GPIO_IN);
  gpio_pull_up(EXT_PIN_MISO);
  sleep_us(10);
  gpio_acknowledge_irq(EXT_PIN_MISO, GPIO_IRQ_EDGE_FALL);
  gpio_set_irq_enabled_with_callback(EXT_PIN_MISO, GPIO_IRQ_EDGE_FALL, true,
                                     drdy_isr);
}

void platform_adc_stop_listen(void) {
  gpio_set_irq_enabled(EXT_PIN_MISO, GPIO_IRQ_EDGE_FALL, false);
  gpio_put(EXT_SPI_ADC_CS, 1);
  gpio_set_function(EXT_PIN_MISO, GPIO_FUNC_SPI);
}

bool platform_adc_drdy_fired(void) { return s_drdy_fired; }

void platform_adc_drdy_clear(void) {
  gpio_acknowledge_irq(EXT_PIN_MISO, GPIO_IRQ_EDGE_FALL);
  s_drdy_fired = false;
}

int32_t platform_adc_read_raw(void) {
  int32_t raw = 0;
  ad7175_err_t err = ad7175_read_data(&adc, &raw);
  if (err != AD7175_OK) {
    LOG("adc_read_data err: %d\n", err);
    return INT32_MIN;
  }
  return raw;
}

/* ── Peripheral init (called before RTOS starts) ────────────────────────── */

static void platform_peripherals_init(void) {
  gpio_init(REL_ATT_1x_PIN);
  gpio_init(REL_ATT_4x_PIN);
  gpio_init(REL_ATT_10x_PIN);
  gpio_init(REL_ATT_300x_PIN);
  gpio_init(REL_SHUNT_100R_PIN);
  gpio_init(REL_SHUNT_10k1_PIN);
  gpio_init(EN_CURR_SOURCE_PIN);
  gpio_init(BUZZER_PIN);
  gpio_set_dir(REL_ATT_1x_PIN, GPIO_OUT);
  gpio_set_dir(REL_ATT_4x_PIN, GPIO_OUT);
  gpio_set_dir(REL_ATT_10x_PIN, GPIO_OUT);
  gpio_set_dir(REL_ATT_300x_PIN, GPIO_OUT);
  gpio_set_dir(REL_SHUNT_100R_PIN, GPIO_OUT);
  gpio_set_dir(REL_SHUNT_10k1_PIN, GPIO_OUT);
  gpio_set_dir(EN_CURR_SOURCE_PIN, GPIO_OUT);
  gpio_set_dir(BUZZER_PIN, GPIO_OUT);

  gpio_put(REL_ATT_1x_PIN, 0);
  gpio_put(REL_ATT_4x_PIN, 0);
  gpio_put(REL_ATT_10x_PIN, 0);
  gpio_put(REL_ATT_300x_PIN, 0);
  gpio_put(REL_SHUNT_100R_PIN, 0);
  gpio_put(REL_SHUNT_10k1_PIN, 0);
  gpio_put(EN_CURR_SOURCE_PIN, 0);
  gpio_put(BUZZER_PIN, 0);

  init_i2c();

  /* PCF8574 */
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

  /* Display */
  max7219_hal_t hal = rp2040_spi_get_hal(&spi_disp_cfg);
  max7219_set_font(&g_display, MAX7219_FONT_5X7);
  max7219_init(&g_display, &hal);
  max7219_set_brightness(&g_display, 0xFF);

  adc_init();

  ethernet_init();

  Error_t r = startup_tests();

  if (r != RES_OK) {
    switch (r) {
    case RES_OK:
      break;
    case RES_BTN_ERR:
      DISPLAY("ERR BTN");
      break;
    case RES_LED_ERR:
      DISPLAY("ERR LED");
      break;
    case RES_I2C_ERR:
      DISPLAY("I2C ADDR ERR");
      break;
    default:
      DISPLAY("ERR UNKNOWN");
      break;
    }
    sleep_ms(2000);
  }
}

void platform_set_display_brightness(uint8_t brightness) {
  max7219_set_brightness(&g_display, brightness);
}

/* ── Top-level init (called from main, before scheduler) ────────────────── */

void platform_init(void) {
  stdio_init_all();

  uint32_t usb_wait = 0;
  while (!stdio_usb_connected() && usb_wait < 2000u) {
    sleep_ms(10);
    usb_wait += 10;
  }
  storage_load();
  platform_peripherals_init();

  return;
}

int32_t platform_read_adc_temp() {

  ad7175_err_t err;
  int32_t temp_mdegC;
  err = ad7175_read_temperature(&adc, &temp_mdegC);

  if (err != AD7175_OK) {
    LOG("ERROR READING ADC TEMPERATURE");
  }

  return temp_mdegC;
}

void platform_adc_cal_offset() {
  ad7175_err_t err;
  err = ad7175_calibrate_internal_offset(&adc);
  if (err != AD7175_OK) {
    LOG("ERROR READING ADC TEMPERATURE");
  }
}

static int64_t RelayAlarmCallback(alarm_id_t id, void *user_data) {
  (void)user_data;
  gpio_put(REL_ATT_1x_PIN, 0);
  gpio_put(REL_ATT_4x_PIN, 0);
  gpio_put(REL_ATT_10x_PIN, 0);
  gpio_put(REL_ATT_300x_PIN, 0);
  gpio_put(REL_SHUNT_100R_PIN, 0);
  gpio_put(REL_SHUNT_10k1_PIN, 0);

  return 0;
}

void platform_set_input_atten(InputAtten_t att) {
  gpio_put(att, 1);
  add_alarm_in_ms(200, RelayAlarmCallback, NULL, false);
}

void platform_set_mA_shunt(Shunt_t shunt) {
  gpio_put(shunt, 1);
  add_alarm_in_ms(200, RelayAlarmCallback, NULL, false);
}

void platform_10x_gain(bool on) {
  ad7175_set_gpio_out(&adc, ADC_GPIO_10X_INPUT_GAIN, 1,
                      !on); // set input buffer gain 0 = x10
}

static void platform_sel_trms_core_source(TrmsSourceCore_t source) {
  ad7175_set_gpio_out(&adc, ADC_GPIO_TRMS_SOURCE_SEL_PIN, 1,
                      source); // select TRMS core input source
}

void platform_buzzer(bool en) { gpio_put(BUZZER_PIN, en); }

// clang-format off
void platform_sel_adc_input(AdcInput_t input){
  switch (input) {
    case ADC_INPUT_VOLTAGE_DC:  ad7175_set_channel_diff(&adc, REG_CH0, true, 0, AIN1, AIN0);   break;
    case ADC_INPUT_VOLTAGE_AC:  
      ad7175_set_channel_diff(&adc, REG_CH0, true, 0, AIN3, AIN2);
      platform_sel_trms_core_source(TRMS_CORE_SOURCE_V);
      break;
    case ADC_INPUT_4W:          ad7175_set_channel_diff(&adc, REG_CH0, true, 0, AIN5, AIN4);   break;
    case ADC_INPUT_25ADC:       ad7175_set_channel_diff(&adc, REG_CH0, true, 0, AIN7, AIN6);   break;
    case ADC_INPUT_25AAC:       
      ad7175_set_channel_diff(&adc, REG_CH0, true, 0, AIN3, AIN2);    // Single TRMS converter
      platform_sel_trms_core_source(TRMS_CORE_SOURCE_A);
      break; 
    case ADC_INPUT_mA:        ad7175_set_channel_diff(&adc, REG_CH0, true, 0, AIN9, AIN8);  break;
    default: break;
  }
}
// clang-format on

void platform_enable_curr_source(MeasCurrentSet_t curr) {
  gpio_put(EN_CURR_SOURCE_PIN, 1);
  switch (curr) {
  case MEAS_CURRENT_1mA:
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A0, true, 0);
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A1, true, 0);
    break;
  case MEAS_CURRENT_100uA:
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A0, true, 1);
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A1, true, 0);
    break;
  case MEAS_CURRENT_10uA:
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A0, true, 0);
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A1, true, 1);
    break;
  case MEAS_CURRENT_1uA:
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A0, true, 1);
    ad7175_set_gpio_out(&adc, ADC_GPIO_CURR_SEL_A1, true, 1);
    break;
  }
}

void platform_disable_curr_source() { gpio_put(EN_CURR_SOURCE_PIN, 0); }
