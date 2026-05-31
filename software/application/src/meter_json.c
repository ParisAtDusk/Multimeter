#include "meter_json.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include <stdio.h>
#include <string.h>

#define METER_JSON_BUF_SIZE 64

static char s_buf[METER_JSON_BUF_SIZE];
static SemaphoreHandle_t s_mutex;

void vMeterJsonInit(void) {
  s_mutex = xSemaphoreCreateMutex();
  configASSERT(s_mutex != NULL);

  /* Safe default so the HTTP task never serves an empty buffer */
  strncpy(s_buf, "{\"v\":0.0,\"ol\":false,\"range\":0}", METER_JSON_BUF_SIZE);
}

void build_meter_json(float value, bool overload, uint8_t range) {
  char tmp[METER_JSON_BUF_SIZE];

  /* Build into a local buffer first so the mutex is held as briefly
   * as possible — snprintf can be slow on some embedded toolchains */
  snprintf(tmp, sizeof(tmp), "{\"v\":%.4f,\"ol\":%s,\"range\":%u}", value,
           overload ? "true" : "false", (unsigned)range);

  if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    memcpy(s_buf, tmp, sizeof(s_buf));
    xSemaphoreGive(s_mutex);
  }
  /* If the mutex times out the old value stays in the buffer —
   * the browser will just get a one-poll-stale reading, which is fine */
}

const char *pcMeterJsonBuf(void) { return s_buf; }
