/*
 * main.c — Multimeter with 10 MAX7219 displays.
 */

#include "main.h"

#include <stdint.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "hal.h"
#include "queue.h"
#include "scpi/scpi.h"
#include "semphr.h"
#include "task.h"

#define COUNTER_MAX 99999999u
#define TICK_MS 500u

/* -------------------------------------------------------------------------
 * Shared states
 * ---------------------------------------------------------------------- */
QueueHandle_t xDisplayQueue;  // depth = 2, overwrite policy
static SemaphoreHandle_t xConfigMutex;
static MeasurementConfig g_config;
static volatile uint32_t g_counter = 0u;
static btn_event_t btn_ev;
static bool keyboard_locked = false;

static void config_set(const MeasurementConfig* c) {
	xSemaphoreTake(xConfigMutex, portMAX_DELAY);
	g_config = *c;
	xSemaphoreGive(xConfigMutex);
}

static void config_get(MeasurementConfig* c) {
	xSemaphoreTake(xConfigMutex, portMAX_DELAY);
	*c = g_config;
	xSemaphoreGive(xConfigMutex);
}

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

static size_t scpi_write(scpi_t* ctx, const char* data, size_t len) {
	(void)ctx;
	DEBUG(data, 1, len, stdout);  // TODO: Route output to appropriate interface
	return len;
}

static int scpi_error(scpi_t* ctx, int_fast16_t err) {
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

static void task_scpi(void* arg) {
	(void)arg;
	SCPI_Init(&scpi_ctx, scpi_commands, &scpi_iface, scpi_units_def, "Multimeter", "Sim", "SN001", "1.0", scpi_buf, sizeof(scpi_buf), scpi_error_queue, 16);

	char line[128];
	for (;;) {
		if (platform_scpi_receive(line, sizeof(line), 10)) { SCPI_Input(&scpi_ctx, line, strlen(line)); }
		vTaskDelay(pdMS_TO_TICKS(10));
	}
}

/* -------------------------------------------------------------------------
 * Display task
 * ---------------------------------------------------------------------- */

static void display_draw_message(char* mess) { DISPLAY("%s", mess); }

static void display_draw_measurement(char* primary, char* unit, char* secondary) {
	if (secondary != NULL)
		DISPLAY("%s %s%s", primary, unit, secondary);
	else
		DISPLAY("%s %s", primary, unit);
}

static void task_display(void* arg) {
	(void)arg;
	DEBUG("TASK_DISPLAY START");
	DisplayFrame_t frame;
	DisplayFrame_t current = {0};

	for (;;) {
		if (xQueueReceive(xDisplayQueue, &frame, 0) == pdTRUE) {
			DEBUG("DISPLAY got frame type=%d", frame.type);
			if (frame.type == DISP_FRAME_MESSAGE && frame.message.duration_ms > 0) {
				display_draw_message(frame.message.msg);
				vTaskDelay(pdMS_TO_TICKS(frame.message.duration_ms));
				xQueueReset(xDisplayQueue);
				continue;
			}

			current = frame;
		}

		switch (current.type) {
			case DISP_FRAME_MEASUREMENT:
				display_draw_measurement(current.meas.primary, current.meas.unit, current.meas.secondary);
				break;
			case DISP_FRAME_MENU:
				// display_draw_menu(current.menu.title, current.menu.items, current.menu.selected); // TODO: Implement menu
				break;
			default:
				break;
		}

		vTaskDelay(pdMS_TO_TICKS(DISPLAY_REFRESH_RATE_MS));
	}
}

/* -------------------------------------------------------------------------
 * Multimeter state machine
 * ---------------------------------------------------------------------- */

static void format_result(const MeasResult* r, char* primary, char* unit, char* secondary) {
	if (r->overload) {
		snprintf(primary, 16, "OL");
	} else {
		snprintf(primary, 16, "%.4f", r->value);
	}

	switch (r->type) {
		case Meas_Voltage:
			snprintf(unit, 8, "V %s", r->waveform == AC ? "AC" : "DC");
			break;
		case Meas_Ohms:
		case Meas_Cont:
			snprintf(unit, 8, "Ohm");
			break;
		case Meas_4W:
			snprintf(unit, 8, "Ohm 4W");
			break;
		case Meas_mA:
			snprintf(unit, 8, "mA %s", r->waveform == AC ? "AC" : "DC");
			break;
		case Meas_A:
			snprintf(unit, 8, "A %s", r->waveform == AC ? "AC" : "DC");
			break;
		case Meas_Diode:
			snprintf(unit, 8, "V");
			break;
		default:
			snprintf(unit, 8, "?");
			break;
	}
}

static void task_meas(void* arg) {
	(void)arg;
	DEBUG("TASK_MEAS START");
	MeasurementConfig config = {0};
	MeasResult result = {0};
	DisplayFrame_t frame = {0};

	double raw = 0.0;
	for (;;) {
		config_get(&config);

		/* TODO: Connect ADC and calc_table */
		result.value = 0.0;
		result.type = config.type;
		result.waveform = config.waveform;
		result.range = config.range;
		result.overload = false;

		if (config.range == 0 && result.overload) { /* TODO: config.range++, RANGE_MAX, config_set() */
		}
		result.value = raw;
		frame.type = DISP_FRAME_MEASUREMENT;
		format_result(&result, frame.meas.primary, frame.meas.unit, frame.meas.secondary);
		DEBUG("MEAS sending: %s %s", frame.meas.primary, frame.meas.unit);
		xQueueOverwrite(xDisplayQueue, &frame);
		raw += 0.01;
		vTaskDelay(pdMS_TO_TICKS(MEAS_TICK_MS));
	}
}

static void task_update_state(void* arg) {
	(void)arg;
	DeviceCommandSource prev_source = Local;
	DisplayFrame_t frame = {0};

	MeasurementConfig config = {
		.type = Meas_Voltage,
		.waveform = DC,
		.range = 0,
		.source = Local,
	};
	config_set(&config);

	DEBUG("TASK_UPDATE_STATE START");
	DEBUG("SOURCE: LOCAL");

	for (;;) {
		if (platform_buttons_get_event(&btn_ev)) {
			MeasurementConfig cur;
			config_get(&cur);
			if (cur.source != Remote) { /* TODO: handle_local_button(&btn_ev, &cur); config_set(&cur); */
			}
		}
		MeasurementConfig cur;
		config_get(&cur);
		if (cur.source != prev_source) {
			if (cur.source == Remote) {
				frame.message.duration_ms = 2000;
				strncpy(frame.message.msg, "REMOTE", sizeof(frame.message.msg));
				DEBUG("SOURCE: REMOTE");
			} else {
				frame.message.duration_ms = 1000;
				strncpy(frame.message.msg, "LOCAL", sizeof(frame.message.msg));
				DEBUG("SOURCE: LOCAL");
			}
			frame.type = DISP_FRAME_MESSAGE;
			xQueueOverwrite(xDisplayQueue, &frame);
			prev_source = cur.source;
		}

		vTaskDelay(pdMS_TO_TICKS(TICK_MS));
	}
}

/* -------------------------------------------------------------------------
 * Scan buttons
 * ---------------------------------------------------------------------- */
static void task_scan_buttons(void* arg) {
	(void)arg;
	for (;;) {
		scan_buttons();
		vTaskDelay(pdMS_TO_TICKS(BTN_SCAN_INTERVAL_MS));
	}
}

/* -------------------------------------------------------------------------
 * FreeRTOS hook functions
 * ---------------------------------------------------------------------- */
void vApplicationMallocFailedHook(void) {
	LOG("[FATAL] malloc failed!\n");
	for (;;) {}
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char* pcTaskName) {
	LOG("[FATAL] stack overflow in task: %s\n", pcTaskName);
	(void)xTask;
	for (;;) {}
}

void vApplicationIdleHook(void) {}

/* -------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------- */
int main(void) {
	platform_init();

	xConfigMutex = xSemaphoreCreateMutex();
	xDisplayQueue = xQueueCreate(1, sizeof(DisplayFrame_t));

	configASSERT(xConfigMutex);
	configASSERT(xDisplayQueue);

	xTaskCreate(task_display, "display", 512, NULL, 2, NULL);
	xTaskCreate(task_meas, "meas", 512, NULL, 1, NULL);
	// xTaskCreate(task_scpi, "scpi", 1024, NULL, 3, NULL);
	xTaskCreate(task_update_state, "update_state", 512, NULL, 3, NULL);
	xTaskCreate(task_scan_buttons, "scan_btns", 512, NULL, 3, NULL);
	LOG("Started");
	LOG("Free heap before scheduler: %u\n", xPortGetFreeHeapSize());
	vTaskStartScheduler();
	return 0;
}
