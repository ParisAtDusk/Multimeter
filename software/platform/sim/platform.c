#include "hal.h"
#include <stdio.h>

void platform_init(void)
{
    printf("[sim] platform init\n");
}

void platform_display(uint32_t value_uv)
{
    printf("[display] %lu.%04lu mV\n", value_uv / 10000u, value_uv % 10000u);
}
