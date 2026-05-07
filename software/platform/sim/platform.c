#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hal.h"
#include "FreeRTOS.h"
#include "queue.h"
#include <sys/select.h>
#include <unistd.h>
#include <pthread.h>

static QueueHandle_t g_btn_queue;
static QueueHandle_t g_scpi_queue;

void platform_init(void)
{
  printf("[sim] platform init\n");
  platform_buttons_init();
}

static void scpi_input_handler(const char *line) {
    char buf[128];
    strncpy(buf, line, sizeof(buf));
    xQueueSend(g_scpi_queue, buf, 0);
}

static void enqueue_buttons(const char *line, btn_event_type_t type) {
  const char *p = strchr(line, '[');
    if (!p) return;
    p++;
    while (*p && *p != ']') {
        int n = strtol(p, (char **)&p, 10);
        if (n >= 1 && n <= BUTTON_COUNT) {
            btn_event_t ev = { .button = n - 1, .type = type };
            xQueueSend(g_btn_queue, &ev, 0);
        }
        if (*p == ',') p++;
    }
}

static void *stdin_thread(void *arg) {
    (void)arg;
    char line[128];
    while (fgets(line, sizeof(line), stdin)) {
        if (strncmp(line, "BTNL", 4) == 0)
            enqueue_buttons(line, BTN_EVENT_LONG_PRESS);
        else if (strncmp(line, "BTN", 3) == 0)
            enqueue_buttons(line, BTN_EVENT_PRESS);
        else
            xQueueSend(g_scpi_queue, line, 0);
    }
    return NULL;
}

void platform_buttons_init(void) {
  g_btn_queue  = xQueueCreate(8, sizeof(btn_event_t));
  g_scpi_queue = xQueueCreate(8, 128);
  pthread_t t;
  pthread_create(&t, NULL, stdin_thread, NULL);
  pthread_detach(t);
}

bool platform_buttons_get_event(btn_event_t *event) {
  return xQueueReceive(g_btn_queue, event, 0) == pdTRUE;
}

bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms) {
    (void)len;
    return xQueueReceive(g_scpi_queue, buf, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void scan_buttons(void) { /* Do nothing */ }

static void platform_print(const char *prefix, const char *fmt, va_list args) {
    char buf[256];
    vsnprintf(buf, sizeof(buf), fmt, args);

    int len = strlen(buf);
    while (len > 0 && (buf[len-1] == '\n' || buf[len-1] == '\r'))
        buf[--len] = '\0';

    printf("%s%s\n", prefix, buf);
}


void platform_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    platform_print("[LOG] ", fmt, args);
    va_end(args);
}

void platform_debug(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    platform_print("[DEBUG] ", fmt, args);
    va_end(args);
}

void platform_display_printf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    platform_print("[DISPLAY] ", fmt, args);
    va_end(args);
}
