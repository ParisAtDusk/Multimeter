/*
 * main.c — Multimeter with 10 MAX7219 displays.
 */
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "hal.h"

#define COUNTER_MAX     99999999u
#define TICK_MS         500u

/* -------------------------------------------------------------------------
 * Shared state (task → display task)
 * ---------------------------------------------------------------------- */
static volatile uint32_t g_counter = 0u;


/* -------------------------------------------------------------------------
 * Display task
 * ---------------------------------------------------------------------- */
static void task_display(void *arg)
{
    (void)arg;
    for (;;) {
        platform_display(g_counter);
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
}


/* -------------------------------------------------------------------------
 * Counter task
 * ---------------------------------------------------------------------- */
static void task_counter(void *arg)
{
    (void)arg;
    for (;;) {
        g_counter = (g_counter >= COUNTER_MAX) ? 0u : g_counter + 1u;
        printf("[counter] %lu\n", g_counter);
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
}
/* -------------------------------------------------------------------------
 * FreeRTOS hook functions
 * ---------------------------------------------------------------------- */
void vApplicationMallocFailedHook(void)
{
    printf("[FATAL] malloc failed!\n");
    for (;;) {}
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    printf("[FATAL] stack overflow in task: %s\n", pcTaskName);
    (void)xTask;
    for (;;) {}
}

void vApplicationIdleHook(void) {}


/* -------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------- */
int main(void)
{
    platform_init();

    xTaskCreate(task_display, "display", 512, NULL, 2, NULL);
    xTaskCreate(task_counter, "counter", 256, NULL, 1, NULL);

    vTaskStartScheduler();
    return 0;
}


