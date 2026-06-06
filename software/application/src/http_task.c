/* http_task.c
 *
 * FreeRTOS HTTP server task for W55RP20.
 * Serves:
 *   GET /           → index.html  (from web_page.h, generated at build time)
 *   GET /index.html → same
 *   GET /data.json  → live system stats (updated each second by timer)
 *
 * CPU load measurement
 * ────────────────────
 * vApplicationIdleHook() increments a counter every tick it runs.
 * A 1-second software timer converts that to a percentage and resets it.
 *
 * FreeRTOSConfig.h requirements:
 *   #define configUSE_IDLE_HOOK          1
 *   #define configUSE_TICKLESS_IDLE      0
 *   #define configUSE_TRACE_FACILITY     1   (for uxTaskGetSystemState)
 */

#include "FreeRTOS.h"
#include "hal.h"
#include "task.h"
#include "timers.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "httpServer.h" /* WIZnet ioLibrary */
#include "http_task.h"
#include "meter_json.h"
#include "web_page.h" /* AUTO-GENERATED – WEB_PAGE_INDEX_HTML[] */

/* ── socket / buffer config ─────────────────────────────────────────────── */
#define HTTP_SOCKET_COUNT 4
#define DATA_BUF_SIZE 2048

static uint8_t http_tx_buf[DATA_BUF_SIZE * HTTP_SOCKET_COUNT];
static uint8_t http_rx_buf[DATA_BUF_SIZE * HTTP_SOCKET_COUNT];
static const uint8_t sockets[HTTP_SOCKET_COUNT] = {2, 3, 4, 5};

static char s_meter_buf[256];

// void build_meter_json(float v, bool ol, uint8_t range) {
//   snprintf(s_meter_buf, sizeof(s_meter_buf),
//            "{\"v\":%.4f,\"ol\":%s,\"range\":%u}", v, ol ? "true" : "false",
//            (unsigned)range);
// }
// call from your measurement task whenever a new sample is ready,
// then register once at startup:

/* ── /data.json ─────────────────────────────────────────────────────────── */
/*
 * reg_httpServer_cbfunc() only accepts MCU-reset / WDT-reset callbacks
 * (see httpServer.h line 89).  It cannot inject dynamic content.
 *
 * Instead we pre-render the JSON into a static buffer every second (same
 * timer that computes CPU load) and register it as a normal static page via
 * reg_httpServer_webContent().  The HTTP server then serves whatever is in
 * the buffer at the time of the request – accurate to ±1 s.
 */
// #define JSON_BUF_SIZE 1024
// static char s_json_buf[JSON_BUF_SIZE];
//
// static void build_data_json(void) {
// #define MAX_TASKS 16
//   TaskStatus_t task_array[MAX_TASKS];
//   UBaseType_t task_count;
//   uint32_t total_runtime;
//
//   task_count = uxTaskGetSystemState(task_array, MAX_TASKS, &total_runtime);
//
//   size_t heap_free = (size_t)xPortGetFreeHeapSize();
//
//   int pos = 0;
// #define J(fmt, ...) \
//   pos += snprintf(s_json_buf + pos, JSON_BUF_SIZE - (size_t)pos, fmt, \
//                   ##__VA_ARGS__)
//
//   J("{");
//   J("\"heap_free\":%u,", (unsigned)heap_free);
//   J("\"tasks\":[");
//
//   J("]}");
// #undef J
// }

/* ── HTTP server task ───────────────────────────────────────────────────── */
void vHttpTask(void *pvParameters) {
  (void)pvParameters;
  LOG("HTTP stack watermark: %u words free\n",
      uxTaskGetStackHighWaterMark(NULL));
  DEBUG("TASK HTTP START");
  /* Prime the JSON buffer before the server starts */
  // build_data_json();

  /* 1-second periodic timer for CPU load + JSON refresh */

  httpServer_init(http_tx_buf, http_rx_buf, HTTP_SOCKET_COUNT,
                  (uint8_t *)sockets);

  /* reg_httpServer_cbfunc takes (mcu_reset_cb, wdt_reset_cb) only */
  reg_httpServer_cbfunc(NULL, NULL);

  /* Static page from generated header */
  reg_httpServer_webContent((uint8_t *)"index.html",
                            (uint8_t *)WEB_PAGE_INDEX_HTML);

  reg_httpServer_webContent((uint8_t *)"meter.json",
                            (uint8_t *)pcMeterJsonBuf()); /* <-- was s_json_buf
/* Register JSON under both "data.json" and "/data.json".
* WIZnet's URI matching behaviour varies by SDK version – some strip the
* leading '/', some don't.  Registering both costs one extra table slot
* and guarantees a hit either way.
* NOTE: reg_httpServer_webContent stores the pointer, not a copy.
* s_json_buf is a static array so the pointer stays valid forever, and
* the timer updates the contents in-place each second. */
  reg_httpServer_webContent((uint8_t *)"meter.json", (uint8_t *)s_meter_buf);
  reg_httpServer_webContent((uint8_t *)"meter_cmd", (uint8_t *)"OK");

  while (1) {
    for (uint8_t i = 0; i < HTTP_SOCKET_COUNT; i++) {
      httpServer_run(i);
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

/* ── public helper ──────────────────────────────────────────────────────── */
BaseType_t xHttpTaskStart(void) {
  return xTaskCreate(vHttpTask, "HTTP", HTTP_TASK_STACK_SIZE, NULL,
                     HTTP_TASK_PRIORITY, NULL);
}
