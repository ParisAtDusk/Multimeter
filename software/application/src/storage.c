// storage.c
#include "storage.h"
#include "flash.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define STORAGE_MAGIC 0xDEADF001u

static persistent_storage_t g_storage;

static const net_config_t s_net_default = {
    .ip_str = "192.168.1.100",
    .gw_str = "192.168.1.1",
    .dns_str = "8.8.8.8",
    .subnet_str = "255.255.255.0",
    .dhcp = true,
};

// clang-format off

static const cal_table_t s_cal_default = {
  .voltage_dc = {
    {.gain = 0.1, .offset = -0.000305},
    {.gain = 1.003406, .offset = -0.00036},
    {.gain = 4.5427, .offset = -0.00046},
    {.gain = 10.2208, .offset = -0.0008},
    {.gain = 300.0, .offset = -0.012},
  },
  .voltage_ac = {
    {.gain = 0.1, .offset = 0.0057},
    {.gain = 1.0, .offset = 0.0063},
    {.gain = 4.0, .offset = 0.0045},
    {.gain = 10.0, .offset = 0.0043},
    {.gain = 300.0, .offset = 0.006},
  },
/*
 * 1uA = 1.0uA
 * 10uA = 9.8 uA
 * 100uA = 99.7 uA
 * 1mA = 1002 uA
*/

  .current_source_nA = {
    1000,
    9800,
    99700,
    1002000,
  },
  .res_4W_vin  = {.gain = 1000.0, .offset = 0.0},
  .current = {
    {.gain = 1.0, .offset = 0.0},
    {.gain = 1.0, .offset = 0.0},
    {.gain = 1.0, .offset = 0.0023},  // DC 25A range
  },
  .current_A_ac = {.gain = 1.0, .offset = 0.0},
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
  // flash_storage_read(&tmp, sizeof(tmp));
  // if (storage_verify(&tmp)) {
  //   g_storage = tmp;
  // } else {
  memset(&g_storage, 0, sizeof(g_storage));
  g_storage.magic = STORAGE_MAGIC;
  g_storage.cal = s_cal_default;
  g_storage.net = s_net_default;
  g_storage.brightness = 0xFF;
  // }
}

void storage_save(void) {
  g_storage.magic = STORAGE_MAGIC;
  g_storage.checksum = storage_checksum(&g_storage);
  flash_storage_write(&g_storage, sizeof(g_storage));
}

cal_table_t *storage_cal(void) { return &g_storage.cal; }
net_config_t *storage_net(void) { return &g_storage.net; }
uint8_t storage_brightness_get(void) { return g_storage.brightness; }
void storage_brightness_set(uint8_t v) { g_storage.brightness = v; }
