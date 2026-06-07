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
#include "portmacro.h"
#include "queue.h"
#include "scpi/scpi.h"
#include "semphr.h"
#include "storage.h"
#include "task.h"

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
  taskDISABLE_INTERRUPTS();
  LOG("[FATAL] stack overflow in task: %s\n", pcTaskName);
  (void)xTask;
  for (;;) {
  }
}

void vApplicationIdleHook(void) {}

void vDiagTask(void *pvParameters) {
  static char buf[1024];

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(5000)); // co 5 sekund

    printf("\n=== CPU USAGE ===\n");
    vTaskGetRunTimeStats(buf);
    printf("%s\n", buf);

    printf("=== STACK WATERMARKS ===\n");
    TaskStatus_t tasks[16];
    UBaseType_t count = uxTaskGetSystemState(tasks, 16, NULL);
    for (UBaseType_t i = 0; i < count; i++) {
      printf("%-20s stack min free: %4u words (%u B)\n", tasks[i].pcTaskName,
             tasks[i].usStackHighWaterMark, tasks[i].usStackHighWaterMark * 4);
    }

    printf("\n=== HEAP ===\n");
    printf("Free now:  %u B\n", xPortGetFreeHeapSize());
    printf("Minimum ever: %u B\n", xPortGetMinimumEverFreeHeapSize());
  }
}

/* -------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------- */
int main(void) {
  BaseType_t ret;

  platform_init();

  ioInit();
  initTaskMutexes();
  storage_load();

  // ret = xTaskCreate(vTaskDisplay, "display", 2048, NULL, 2, NULL);
  // configASSERT(ret == pdPASS);
  // // xTaskCreate(task_scpi, "scpi", 1024, NULL, 3, NULL);
  // ret = xTaskCreate(vTaskUpdateState, "update_state", 1024, NULL, 3, NULL);
  // configASSERT(ret == pdPASS);
  // ret = xTaskCreate(vTaskScanButtons, "scan_btns", 1024, NULL, 3, NULL);
  // configASSERT(ret == pdPASS);
  // ret = xTaskCreate(vHttpTask, "HTTP", 2048, NULL, 3, NULL);
  // configASSERT(ret == pdPASS);
  // ret = xTaskCreate(vTaskTakeMeasurement, "measure", 1024, NULL, 2, NULL);
  // configASSERT(ret == pdPASS);
  // ret = xTaskCreate(vTaskADC, "read_adc", 1024, NULL, 2, NULL);
  // configASSERT(ret == pdPASS);

  ret = xTaskCreate(vTaskUpdateLeds, "leds", 1024, NULL, 5, NULL);
  LOG("leds: %d\n", ret);

  ret = xTaskCreate(vTaskDisplay, "display", 2048, NULL, 4, NULL);
  LOG("display: %d\n", ret);

  ret = xTaskCreate(vTaskUpdateState, "update_state", 1024, NULL, 3, NULL);
  LOG("update_state: %d\n", ret);

  ret = xTaskCreate(vTaskScanButtons, "scan_btns", 1024, NULL, 6, NULL);
  LOG("scan_btns: %d\n", ret);

  ret = xTaskCreate(vHttpTask, "HTTP", 2048, NULL, 3, NULL);
  LOG("http: %d\n", ret);

  ret = xTaskCreate(vTaskTakeMeasurement, "measure", 1024, NULL, 4, NULL);
  LOG("measure: %d\n", ret);

  ret = xTaskCreate(vTaskADC, "read_adc", 1024, NULL, 4, NULL);
  LOG("adc: %d\n", ret);

  xTaskCreate(vDiagTask, "Diag", 512, NULL, 1, NULL);

  LOG("Started");
  LOG("Free heap before scheduler: %u\n", xPortGetFreeHeapSize());

  vTaskStartScheduler();
  return 0;
}
