#include "flash.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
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

void flash_storage_write(const void *src, size_t len) {

  static uint8_t buf[4096];
  memset(buf, 0xFF, sizeof(buf));
  memcpy(buf, src, len);

  // multicore_lockout_start_blocking();
  uint32_t ints = save_and_disable_interrupts();
  flash_range_erase(FLASH_CAL_OFFSET, 4096u);
  flash_range_program(FLASH_CAL_OFFSET, buf, 4096u);
  restore_interrupts(ints);
  // multicore_lockout_end_blocking();
}
