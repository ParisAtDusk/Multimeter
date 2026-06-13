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
#include "semphr.h"
#include "storage.h"
#include "task.h"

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
      printf("%-20s stack min free: %4lu words (%lu B)\n", tasks[i].pcTaskName,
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
