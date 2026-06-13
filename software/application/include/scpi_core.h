#pragma once
#include "scpi/scpi.h"
#include "scpi_transport.h"

extern scpi_t scpi_ctx_eth;
extern scpi_t scpi_ctx_usb;

void scpi_core_init(void);
