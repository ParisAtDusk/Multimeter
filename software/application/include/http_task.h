/* http_task.h
 *
 * Public interface for the W55RP20 HTTP server module.
 * Include this in main.c (or wherever tasks are created) and call
 * vHttpTaskStart() after the network is up.
 */
#ifndef HTTP_TASK_H
#define HTTP_TASK_H

#include "FreeRTOS.h"
#include "task.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Stack size for the HTTP server task (words, not bytes) */
#define HTTP_TASK_STACK_SIZE (512U)

/* Task priority – adjust to fit your priority scheme */
#define HTTP_TASK_PRIORITY (tskIDLE_PRIORITY + 1U)

/* ── socket / buffer config ─────────────────────────────────────────────── */
#define HTTP_SOCKET_COUNT 4
#define DATA_BUF_SIZE 2048

/**
 * @brief  Create and start the HTTP server task.
 *
 * Call once after the Ethernet/W5500 link is up.
 * Internally creates a 1-second software timer for CPU-load measurement.
 *
 * @return pdPASS on success, pdFAIL if task creation failed.
 */
BaseType_t xHttpTaskStart(void);

/**
 * @brief  FreeRTOS task function (exposed so you can create the task
 *         manually with xTaskCreate if you prefer).
 *
 * Prefer xHttpTaskStart() for normal use.
 */
void vHttpTask(void *pvParameters);

#ifdef __cplusplus
}
#endif

#endif /* HTTP_TASK_H */
