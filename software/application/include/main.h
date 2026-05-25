#ifndef MAIN_H
#define MAIN_H

#include "stdbool.h"
#include "stdint.h"

// clang-format off
#define BTN_SCAN_INTERVAL_MS      50u
#define MEAS_TICK_MS              100u
#define DISPLAY_REFRESH_RATE_MS   100u
// clang-format on

typedef enum {
	DISP_FRAME_MEASUREMENT,
	DISP_FRAME_MESSAGE,
	DISP_FRAME_MENU,
} DisplayFrameType_t;

typedef struct {
	DisplayFrameType_t type;
	union {
		struct {
			char primary[16];	 // "1.2345"
			char unit[8];		 // "mV", "kΩ", "mA"
			char secondary[16];	 // Unused
		} meas;
		struct {
			char msg[20];
			uint32_t duration_ms;  // 0 = keep up to next frame
		} message;
		struct {
			char title[20];
			char items[4][20];
			uint8_t selected;
		} menu;
	};
} DisplayFrame_t;

typedef enum {
	Meas_Voltage,
	Meas_Ohms,
	Meas_Diode,
	Meas_Cont,
	Meas_4W,
	Meas_mA,
	Meas_A,
} MeasurementType;

typedef enum {
	DC,
	AC,
} WaveformType;

typedef enum {
	Local,
	Remote,
} DeviceCommandSource;

typedef struct {
	MeasurementType type;
	WaveformType waveform;
	uint8_t range;	// 0 = auto
	DeviceCommandSource source;
} MeasurementConfig;

typedef struct {
	double value;
	MeasurementType type;
	WaveformType waveform;
	uint8_t range;
	bool overload;
} MeasResult;

#endif	// ! MAIN_H
