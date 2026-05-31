/*
 * main.c — Multimeter with 10 MAX7219 displays.
 */

#include "main.h"

#include <stdint.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "hal.h"
#include "http_task.h"
#include "io.h"
#include "multimeter_state.h"
#include "queue.h"
#include "scpi/scpi.h"
#include "semphr.h"
#include "task.h"

#define COUNTER_MAX 99999999u
#define TICK_MS 500u

/* -------------------------------------------------------------------------
 * Shared states
 * ---------------------------------------------------------------------- */
static volatile uint32_t g_counter = 0u;

/* -------------------------------------------------------------------------
 * SCPI
 * ---------------------------------------------------------------------- */

// clang-format off
static const scpi_command_t scpi_commands[] = {
	{.pattern = "*IDN?", .callback = SCPI_CoreIdnQ},
  // {.pattern = "COUNter?", .callback = scpi_get_counter},
  // {.pattern = "COUNter:RESet", .callback = scpi_reset_counter},
  SCPI_CMD_LIST_END
};
// clang-format on

static size_t scpi_write(scpi_t *ctx, const char *data, size_t len) {
  (void)ctx;
  DEBUG(data, 1, len, stdout); // TODO: Route output to appropriate interface
  return len;
}

static int scpi_error(scpi_t *ctx, int_fast16_t err) {
  (void)ctx;
  LOG("[SCPI ERROR] %d\n", (int)err);
  return SCPI_RES_OK;
}

static scpi_interface_t scpi_iface = {
    .write = scpi_write,
    .error = scpi_error,
    .reset = NULL, /* TODO: Implement system reset */
};

static char scpi_buf[256];
static scpi_t scpi_ctx;
static scpi_error_t scpi_error_queue[16];

static void task_scpi(void *arg) {
  (void)arg;
  SCPI_Init(&scpi_ctx, scpi_commands, &scpi_iface, scpi_units_def, "Multimeter",
            "Sim", "SN001", "1.0", scpi_buf, sizeof(scpi_buf), scpi_error_queue,
            16);

  char line[128];
  for (;;) {
    if (platform_scpi_receive(line, sizeof(line), 10)) {
      SCPI_Input(&scpi_ctx, line, strlen(line));
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

/* -------------------------------------------------------------------------
 * FreeRTOS hook functions
 * ---------------------------------------------------------------------- */
void vApplicationMallocFailedHook(void) {
  LOG("[FATAL] malloc failed!\n");
  for (;;) {
  }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
  LOG("[FATAL] stack overflow in task: %s\n", pcTaskName);
  (void)xTask;
  for (;;) {
  }
}

void vApplicationIdleHook(void) {}

/* -------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------- */
int main(void) {
  platform_init();

  ioInit();

  xTaskCreate(vTaskDisplay, "display", 512, NULL, 2, NULL);
  // xTaskCreate(task_scpi, "scpi", 1024, NULL, 3, NULL);
  xTaskCreate(vTaskUpdateState, "update_state", 512, NULL, 3, NULL);
  xTaskCreate(vTaskScanButtons, "scan_btns", 512, NULL, 3, NULL);
  // xTaskCreate(vHttpTask, "HTTP", 2048, NULL, tskIDLE_PRIORITY + 1, NULL);
  xTaskCreate(vTaskTakeMeasurement, "measure", 512, NULL, 2, NULL);
  xTaskCreate(vTaskADC, "read_adc", 512, NULL, 5, NULL);

  LOG("Started");
  LOG("Free heap before scheduler: %u\n", xPortGetFreeHeapSize());
  vTaskStartScheduler();
  return 0;
}
