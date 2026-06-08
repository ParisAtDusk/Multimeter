#include "flash.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/flash.h"
// #include "pico/multicore.h"
#include <string.h>

void flash_storage_erase(void) {
  uint32_t ints = save_and_disable_interrupts();
  flash_range_erase(FLASH_CAL_OFFSET, 4096u);
  restore_interrupts(ints);
}

void flash_storage_read(void *dst, size_t len) {
  assert(FLASH_CAL_OFFSET + len <= PICO_FLASH_SIZE_BYTES);
  memcpy(dst, (const void *)FLASH_CAL_ADDR, len);
}

typedef struct {
  const void *src;
  size_t len;
} flash_write_params_t;

static void __not_in_flash("flash_storage") flash_write_core(void *param) {
  static uint8_t buf[4096];
  flash_write_params_t *p = (flash_write_params_t *)param;

  memset(buf, 0xFF, sizeof(buf));
  memcpy(buf, p->src, p->len);
  flash_range_erase(FLASH_CAL_OFFSET, 4096u);
  flash_range_program(FLASH_CAL_OFFSET, buf, 4096u);
}

void flash_storage_write(const void *src, size_t len) {
  flash_write_params_t params = {
      .src = src,
      .len = len,
  };
  int rc = flash_safe_execute(flash_write_core, &params, UINT32_MAX);
  hard_assert(rc == PICO_OK);
}
