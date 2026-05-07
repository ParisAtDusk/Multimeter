/*
 * main.c — Multimeter with 10 MAX7219 displays.
 */

#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "hal.h"
#include "scpi/scpi.h"

#define COUNTER_MAX     99999999u
#define TICK_MS         500u
#define BTN_SCAN_INTERVAL_MS 50u

/* -------------------------------------------------------------------------
 * Shared state (task → display task)
 * ---------------------------------------------------------------------- */
static volatile uint32_t g_counter = 0u;
static btn_event_t btn_ev;

/* -------------------------------------------------------------------------
 * SCPI
 * ---------------------------------------------------------------------- */
static scpi_result_t scpi_get_counter(scpi_t *ctx) {
    SCPI_ResultUInt32(ctx, g_counter);
    return SCPI_RES_OK;
}

static scpi_result_t scpi_reset_counter(scpi_t *ctx) { // TODO: Remove this in final version
    (void)ctx;
    g_counter = 0u;
    return SCPI_RES_OK;
}

static const scpi_command_t scpi_commands[] = {
    { .pattern = "*IDN?",            .callback = SCPI_CoreIdnQ },
    { .pattern = "COUNter?",         .callback = scpi_get_counter },
    { .pattern = "COUNter:RESet",    .callback = scpi_reset_counter },
    SCPI_CMD_LIST_END
};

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

static char        scpi_buf[256];
static scpi_t      scpi_ctx;
static scpi_error_t scpi_error_queue[16];

static void task_scpi(void *arg)
{ 
  (void)arg;
    SCPI_Init(&scpi_ctx,
              scpi_commands,
              &scpi_iface,
              scpi_units_def,
              "Multimeter", "Sim", "SN001", "1.0",
              scpi_buf, sizeof(scpi_buf),
              scpi_error_queue, 16);

    char line[128];
    for (;;) {
        if (platform_scpi_receive(line, sizeof(line), 10)) {
            SCPI_Input(&scpi_ctx, line, strlen(line));
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}


/* -------------------------------------------------------------------------
 * Display task
 * ---------------------------------------------------------------------- */
static void task_display(void *arg)
{
    (void)arg;
    for (;;) {
        DISPLAY("%lu.%04lumV", g_counter/10000u, g_counter % 10000u);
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
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
}


/* -------------------------------------------------------------------------
 * Multimeter state machine
 * ---------------------------------------------------------------------- */
static void task_update_state(void *arg)
{ 
  // TODO: Implement state machine
  (void)arg;
  for (;;) {
   if(platform_buttons_get_event(&btn_ev)){
      if(btn_ev.type == BTN_EVENT_PRESS)
        DEBUG("pressed BTN%d", btn_ev.button + 1);
      else 
        DEBUG("long pressed BTN%d", btn_ev.button + 1);
    } 
    vTaskDelay(pdMS_TO_TICKS(TICK_MS));
  }
}


/* -------------------------------------------------------------------------
 * Scan buttons
 * ---------------------------------------------------------------------- */
static void task_scan_buttons(void *arg)
{
  (void)arg;
  for (;;) {
    scan_buttons();
    vTaskDelay(pdMS_TO_TICKS(BTN_SCAN_INTERVAL_MS));
  }
}


/* -------------------------------------------------------------------------
 * FreeRTOS hook functions
 * ---------------------------------------------------------------------- */
void vApplicationMallocFailedHook(void)
{
    LOG("[FATAL] malloc failed!\n");
    for (;;) {}
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    LOG("[FATAL] stack overflow in task: %s\n", pcTaskName);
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
    xTaskCreate(task_scpi,    "scpi",    1024, NULL, 3, NULL);
    xTaskCreate(task_update_state,    "update_state",    128, NULL, 3, NULL);
    xTaskCreate(task_scan_buttons, "scan_btns", 256, NULL, 3, NULL);
    vTaskStartScheduler();
    return 0;
}


