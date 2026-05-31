#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Call once at startup before the HTTP task registers the buffer */
void vMeterJsonInit(void);

/* Call from your measurement task after every sample.
 * Thread-safe: uses a FreeRTOS mutex internally. */
void build_meter_json(float value, bool overload, uint8_t range);

/* The buffer pointer to pass to reg_httpServer_webContent().
 * Do NOT write to it directly — use build_meter_json(). */
const char *pcMeterJsonBuf(void);
