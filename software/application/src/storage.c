// storage.c
#include "storage.h"
#include "flash.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define STORAGE_MAGIC 0xDEADF002u

static persistent_storage_t g_storage;

static const net_config_t s_net_default = {
    .mac = {0x00, 0x08, 0xDC, 0xAB, 0xCD, 0xEF},
    .ip_str = "192.168.1.100",
    .gw_str = "192.168.1.1",
    .dns_str = "8.8.8.8",
    .subnet_str = "255.255.255.0",
    .dhcp = true,
};

// clang-format off

static const cal_table_t s_cal_default = {
  .voltage_dc = {
    {.gain = 0.10013187,       .offset = 0.000292},     // 250mV
    {.gain = 1.01050198,  .offset = -0.000365}, // 2.5V
    {.gain = 4.58557861,    .offset = -0.0004},   // 10V
    {.gain = 10.33897793,   .offset = -0.0004},   // 25V
    {.gain = 303.63529722,     .offset = -0.003},      // 750V
  },
  .voltage_ac = {
    {.gain = 0.1, .offset = 0.0385},            // 250mVAC
    {.gain = 1.0, .offset = 0.0063},            // 2.5VAC
    {.gain = 4.0, .offset = 0.0045},            // 10VAC
    {.gain = 10.54931528, .offset = 0.0688},    // 25VAC
    {.gain = 306.34640199, .offset = 0.033},    // 750VAC
  },
/*
 * 1uA = 1.21uA
 * 10uA = 10.0 uA
 * 100uA = 100.05 uA
 * 1mA = 1003.6 uA
*/

  .current_source_nA = {
    1210,
    10000,
    100050,
    1003600,
  },
  .res_4W_vin  = {.gain = 1000.0, .offset = 0.0},
  .current_dc = {
    {.gain = 0.000502060, .offset = 0.00000000022},     // 250uA range
    {.gain = 0.212875506, .offset = 0.0000119},     // 100mA range 
    {.gain = 0.99793429, .offset = 0.0016},  // DC 25A range
  },
  .current_ac = {
    {.gain = 1.0, .offset = 0.0}, // NOT USED
    {.gain = 1.0, .offset = 0.0}, // NOT USED
    {.gain = 1.0, .offset = 0.0}, // AC 25A range
  },
};

// clang-format on

static uint32_t crc32(const uint8_t *buf, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; i++) {
    crc ^= buf[i];
    for (int b = 0; b < 8; b++)
      crc = (crc >> 1) ^ (crc & 1 ? 0xEDB88320u : 0u);
  }
  return ~crc;
}

static uint32_t storage_checksum(const persistent_storage_t *s) {
  return crc32((const uint8_t *)s, offsetof(persistent_storage_t, checksum));
}

static bool storage_verify(const persistent_storage_t *s) {
  return s->magic == STORAGE_MAGIC && s->checksum == storage_checksum(s);
}

void storage_load(void) {
  persistent_storage_t tmp;
  flash_storage_read(&tmp, sizeof(tmp));
  if (storage_verify(&tmp)) {
    g_storage = tmp;
  } else {
    memset(&g_storage, 0, sizeof(g_storage));
    g_storage.magic = STORAGE_MAGIC;
    g_storage.cal = s_cal_default;
    g_storage.net = s_net_default;
    g_storage.brightness = 0xFF;
  }
}

void storage_save(void) {
  _Static_assert(sizeof(persistent_storage_t) <= 4096, "storage too large");
  g_storage.magic = STORAGE_MAGIC;
  g_storage.checksum = storage_checksum(&g_storage);
  flash_storage_write(&g_storage, sizeof(g_storage));
}

cal_table_t *storage_cal(void) { return &g_storage.cal; }
net_config_t *storage_net(void) { return &g_storage.net; }
uint8_t storage_brightness_get(void) { return g_storage.brightness; }
void storage_brightness_set(uint8_t v) { g_storage.brightness = v; }
const net_config_t *get_default_net_config(void) { return &s_net_default; }
