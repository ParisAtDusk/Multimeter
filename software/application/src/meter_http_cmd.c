/* meter_cmd.c
 *
 * Parses POST /meter_cmd from the web UI and pushes a
 * MeterCmd_t into a FreeRTOS queue for consumption by
 * your measurement task.
 *
 * Body format (application/x-www-form-urlencoded):
 *   fn=VDC&range=0
 */

#include "FreeRTOS.h"
#include "meter_json.h"
#include "queue.h"
#include <stdlib.h>
#include <string.h>

/* ── Public types ──────────────────────────────────────────────────── */

typedef enum {
  FN_VDC = 0,
  FN_OHM = 1,
  FN_DIODE = 2,
  FN_ADC = 3,
} MeterFn_t;

typedef struct {
  MeterFn_t fn;
  uint8_t range; /* 0-based index matching FUNCTIONS[fn].ranges in JS */
} MeterCmd_t;

/* ── Queue handle (extern this in a shared header) ─────────────────── */

QueueHandle_t xMeterCmdQueue;

/* Call once at startup, before the HTTP task starts */
static void vMeterCmdQueueCreate(void) {
  xMeterCmdQueue = xQueueCreate(4, sizeof(MeterCmd_t));
  configASSERT(xMeterCmdQueue != NULL);
}

/* ── Parser ────────────────────────────────────────────────────────── */
/*
 * Call this from your HTTP request handler when:
 *   - method is POST
 *   - URI is "/meter_cmd"
 *
 * body     – pointer to the raw POST body (NOT null-terminated is fine,
 *            we use body_len)
 * body_len – length of the body
 *
 * Returns pdTRUE if a command was successfully queued.
 */
static BaseType_t xMeterCmdParse(const char *body, size_t body_len) {

  /* Work on a local null-terminated copy so strstr() is safe */
  char buf[64];
  if (body_len >= sizeof(buf))
    body_len = sizeof(buf) - 1;
  memcpy(buf, body, body_len);
  buf[body_len] = '\0';

  /* ── parse fn= ── */
  MeterFn_t fn;
  const char *fn_str = strstr(buf, "fn=");
  if (!fn_str)
    return pdFALSE;
  fn_str += 3; /* skip "fn=" */

  if (strncmp(fn_str, "VDC", 3) == 0)
    fn = FN_VDC;
  else if (strncmp(fn_str, "OHM", 3) == 0)
    fn = FN_OHM;
  else if (strncmp(fn_str, "DIODE", 5) == 0)
    fn = FN_DIODE;
  else if (strncmp(fn_str, "ADC", 3) == 0)
    fn = FN_ADC;
  else
    return pdFALSE;

  /* ── parse range= ── */
  const char *range_str = strstr(buf, "range=");
  if (!range_str)
    return pdFALSE;
  range_str += 6; /* skip "range=" */
  uint8_t range = (uint8_t)atoi(range_str);

  /* ── push to queue (don't block – HTTP task must not stall) ── */
  MeterCmd_t cmd = {.fn = fn, .range = range};
  return xQueueSend(xMeterCmdQueue, &cmd, 0);
}

/* ── Measurement task: consuming the queue ─────────────────────────── */
/*
 * Example of how your measurement task waits for and acts on commands.
 * Replace the switch body with your actual hardware calls.
 */
void vMeasurementTask(void *pvParameters) {
  (void)pvParameters;

  MeterCmd_t cmd;

  /* Set a sane default on startup */
  cmd.fn = FN_VDC;
  cmd.range = 0;

  for (;;) {
    /* Block until a new command arrives, then apply it immediately.
     * Use a timeout so you can also run continuous sampling below. */
    if (xQueueReceive(xMeterCmdQueue, &cmd, pdMS_TO_TICKS(10)) == pdTRUE) {
      switch (cmd.fn) {
      case FN_VDC:
        /* TODO: configure ADC mux for voltage, set gain for range */
        break;
      case FN_OHM:
        /* TODO: enable excitation current, set range resistor */
        break;
      case FN_DIODE:
        /* TODO: configure for diode forward-voltage measurement */
        break;
      case FN_ADC:
        /* TODO: switch to current shunt input */
        break;
      }
    }

    /* Continuous sampling – runs regardless of whether a new command
     * arrived; cmd always holds the last received state. */
    float reading = 0.0f;
    bool overload = false;

    /* TODO: take a real measurement here using cmd.fn / cmd.range */

    /* Write result into the JSON buffer the HTTP task serves */
    build_meter_json(reading, overload, cmd.range);

    vTaskDelay(pdMS_TO_TICKS(100)); /* 10 sps */
  }
}
