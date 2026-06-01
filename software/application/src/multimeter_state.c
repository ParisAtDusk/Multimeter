
// clang-format off
#include <FreeRTOS.h>
#include "multimeter_state.h"
#include "hardware_defs.h"
#include "platform.h"
#include "semphr.h"
#include <stddef.h>
#include <stdio.h>
#include <hal.h>
#include <string.h>
#include "io.h"
// clang-format on

static MeasurementConfig_t g_config;
static SemaphoreHandle_t xConfigMutex;

static void config_set(const MeasurementConfig_t* c) {
	xSemaphoreTake(xConfigMutex, portMAX_DELAY);
	g_config = *c;
	xSemaphoreGive(xConfigMutex);
}

static void config_get(MeasurementConfig_t* c) {
	xSemaphoreTake(xConfigMutex, portMAX_DELAY);
	*c = g_config;
	xSemaphoreGive(xConfigMutex);
}

static void format_result(const MeasResult* r, char* primary, char* unit, char* secondary) {
	if (r->overload) {
		snprintf(primary, 16, "OL");
	} else {
		snprintf(primary, 16, "%.6f", r->value);
	}

	switch (r->type) {
		case Meas_Voltage:
			snprintf(unit, 8, "V%s", r->waveform == AC ? "AC" : "DC");
			break;
		case Meas_Ohms:
		case Meas_Cont:
			snprintf(unit, 8, "Ohm");
			break;
		case Meas_4W:
			snprintf(unit, 8, "Ohm 4W");
			break;
		case Meas_mA:
			snprintf(unit, 8, "mA%s", r->waveform == AC ? "AC" : "DC");
			break;
		case Meas_A:
			snprintf(unit, 8, "A%s", r->waveform == AC ? "AC" : "DC");
			break;
		case Meas_Diode:
			snprintf(unit, 8, "V");
			break;
		default:
			snprintf(unit, 8, "?");
			break;
	}
}

static void update_btn_led(MeasurementConfig_t* meas) {
	for (size_t i = 0; i < BTN_COUNT; i++) { platform_led_set(i, led_off); }
	if (meas->hold) platform_led_set(led_hold, led_on);
	switch (meas->type) {
		case Meas_Voltage:
			platform_led_set(led_voltage, led_on);
			platform_set_relay(RELAY_ATT_1x);
			break;
		case Meas_Ohms:
			platform_led_set(led_ohms, led_on);
			break;
		case Meas_Diode:
		case Meas_Cont:
			platform_led_set(led_cont_diode, led_on);
			break;
		case Meas_4W:
			platform_led_set(led_4W, led_on);
			break;
		case Meas_mA:
		case Meas_A:
			platform_led_set(led_mA_A, led_on);
			break;
		default:
			break;
	}
}

void vTaskTakeMeasurement(void* arg) {
	(void)arg;
	DEBUG("TASK_MEAS START");
	MeasurementConfig_t config = {0};
	MeasResult result = {0};
	DisplayFrame_t frame = {0};

	int32_t raw_counts = 0;
	double raw = 0.0;

	for (;;) {
		config_get(&config);
		result.value = 0.0;
		result.type = config.type;
		result.waveform = config.waveform;
		result.range = config.range;
		result.overload = false;

		if (!config.hold && io_adc_get_sample(&raw_counts)) { raw = ((double)raw_counts - 8388608.0) / 8388608.0 * 2.5; }
		result.value = raw;

		/* TODO: Connect ADC and calc_table */

		if (config.range == 0 && result.overload) { /* TODO: config.range++, RANGE_MAX, config_set() */
		}
		result.value = raw;
		frame.type = DISP_FRAME_MEASUREMENT;
		format_result(&result, frame.meas.primary, frame.meas.unit, frame.meas.secondary);
		DisplayFrameEnqueue(&frame);
		vTaskDelay(pdMS_TO_TICKS(MEAS_TICK_MS));
	}
}

void vTaskUpdateState(void* arg) {
	(void)arg;
	DeviceCommandSource_t prev_source = Local;
	DisplayFrame_t frame = {0};
	xConfigMutex = xSemaphoreCreateMutex();
	configASSERT(xConfigMutex);
	btn_event_t btn_ev;

	MeasurementConfig_t config = {
		.type = Meas_Voltage,
		.waveform = DC,
		.range = 0,
		.source = Local,
	};
	config_set(&config);

	DEBUG("TASK_UPDATE_STATE START");
	DEBUG("SOURCE: LOCAL");

	vTaskDelay(pdMS_TO_TICKS(500));
	update_btn_led(&config);

	for (;;) {
		if (io_buttons_get_event(&btn_ev)) {
			MeasurementConfig_t cur;
			config_get(&cur);
			if (cur.source != Remote) { /* TODO: handle_local_button(&btn_ev, &cur);
										   config_set(&cur); */

				switch (btn_ev.button) {  // TODO: Implement an enum as it is easy to get lost in these buttons
					case 0:
						cur.type = Meas_Voltage;
						break;
					case 1:
						cur.type = Meas_Ohms;
						break;
					case 2:
						cur.type = Meas_Cont;
						break;
					case 3:
						cur.type = Meas_4W;
						break;
					case 4:
						if (cur.type == Meas_A)
							cur.type = Meas_mA;
						else
							cur.type = Meas_A;
						break;
					case 5:
						if (cur.type == Meas_Voltage || cur.type == Meas_mA || cur.type == Meas_A) {
							if (cur.waveform == DC)
								cur.waveform = AC;
							else
								cur.waveform = DC;
						} else if (cur.type == Meas_Cont || cur.type == Meas_Diode) {
							if (cur.type == Meas_Cont)
								cur.type = Meas_Diode;
							else
								cur.type = Meas_Cont;
						}
						break;
					case 6:
						if (cur.hold)
							cur.hold = false;
						else
							cur.hold = true;
						break;
				}
				if (btn_ev.button != 6) cur.hold = false;  // disable hold at function change
				config_set(&cur);
				update_btn_led(&cur);
			}
		}
		MeasurementConfig_t cur;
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
			DisplayFrameEnqueue(&frame);
			prev_source = cur.source;
		}

		vTaskDelay(pdMS_TO_TICKS(100));
	}
}

// EOF
