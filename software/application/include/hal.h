#ifndef HAL_H
#define HAL_H

#include <stdint.h>

#ifdef NDEBUG
  #define LOG(fmt, ...)  ((void)0)
#else
  #define LOG(fmt, ...)  printf(fmt, ##__VA_ARGS__)
#endif

void platform_init(void);

void platform_display(uint32_t value_uv);

#endif
