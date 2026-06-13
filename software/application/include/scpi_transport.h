#pragma once
#include <stddef.h>

typedef enum {
  SCPI_TRANSPORT_ETHERNET,
  SCPI_TRANSPORT_USB,
} scpi_transport_type_t;

typedef struct {
  scpi_transport_type_t type;
} scpi_transport_t;

size_t platform_scpi_send_eth(const char *data, size_t len);
size_t platform_scpi_send_usb(const char *data, size_t len);
