#pragma once
#include "hardware/flash.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FLASH_CAL_OFFSET (PICO_FLASH_SIZE_BYTES - 4096u)
#define FLASH_CAL_ADDR (XIP_BASE + FLASH_CAL_OFFSET)

void flash_storage_read(void *dst, size_t len);
void __not_in_flash("flash_storage")
    flash_storage_write(const void *src, size_t len);
