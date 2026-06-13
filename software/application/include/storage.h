#pragma once
#include "cal.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint8_t mac[6];
  char ip_str[16];
  char gw_str[16];
  char dns_str[16];
  char subnet_str[16];
  bool dhcp;
  uint8_t _pad[3];
} net_config_t;

typedef struct {
  uint32_t magic;
  cal_table_t cal;
  net_config_t net;
  uint8_t brightness;
  uint32_t checksum;
} persistent_storage_t;

void storage_load(void);
void storage_save(void);
cal_table_t *storage_cal(void);
net_config_t *storage_net(void);
uint8_t storage_brightness_get(void);
void storage_brightness_set(uint8_t v);
const net_config_t *get_default_net_config(void);
