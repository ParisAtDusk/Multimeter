#pragma once

#include <stdbool.h>
#include <stdint.h>

// clang-format off

#define MEAS_TICK_MS              100u


typedef enum {
	Local,
	Remote,
} DeviceCommandSource_t;

typedef enum {
  DC,
  AC,
} WaveformType;

typedef struct{
  uint32_t Min;
  uint32_t Max;
} MeasRange_t;

typedef enum {
  Meas_Voltage,
  Meas_Ohms,
  Meas_Diode,
  Meas_Cont,
  Meas_4W,
  Meas_mA,
  Meas_A,
} MeasurementType;

typedef struct {
  double value;
  MeasurementType type;
  WaveformType waveform;
  uint8_t range;
  bool overload;
  bool underload;
} MeasResult;

typedef struct {
	MeasurementType type;
	WaveformType waveform;
	uint8_t range;	// 0 = auto
	DeviceCommandSource_t source;
  bool hold;
} MeasurementConfig_t;

typedef struct {
  // DeviceState_t state;
  uint32_t faults;
  uint32_t uptime;
  bool usbConnected;
  bool netConnected;
} RuntimeState_t;


void vTaskUpdateState(void *arg);
void vTaskTakeMeasurement(void *arg);
