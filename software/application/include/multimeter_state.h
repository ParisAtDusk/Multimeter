#pragma once

#include <stdbool.h>
#include <stdint.h>

// clang-format off

#define MEAS_TICK_MS              20u

 /* AD7175-8: 24-bit, unipolar midscale = 2^23 */
#define AD7175_MIDSCALE     (8388608.0)   /* 2^23 */
#define AD7175_FULLSCALE    (8388608.0)   /* 2^23 */
#define AD7175_VREF         (2.5)         /* internal reference */

#define AD7175_COUNTS_TO_VOLTS(counts) \
    (((double)(counts) - AD7175_MIDSCALE) / AD7175_FULLSCALE * AD7175_VREF)

typedef enum {
	Local,
	Remote,
} DeviceCommandSource_t;

typedef enum {
  DC,
  AC,
  NONE,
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
  Meas_Current,
} MeasurementType;

typedef enum {
  Res_200R_Range = 0,
  Res_2k_Range,
  Res_20k_Range,
  Res_200k_Range,
  Res_2M_Range,
  RES_RANGE_COUNT,
} ResistanceRange_t;

typedef enum {
  VRange_250m,
  VRange_2V5,
  VRange_10V,
  VRange_25V,
  VRange_750V,
  VOLTAGE_RANGE_COUNT,
} VoltageRange_t;

typedef enum {
  IRange_250uA,
  IRange_100mA,
  IRange_25A,
  CURR_RANGE_COUNT,
} CurrentRange_t;

typedef struct {
  double value;
  bool overload;
} MeasResult_t;

typedef struct {
    VoltageRange_t  voltage_range;
} cal_cfg_voltage_t;

typedef struct {
    VoltageRange_t    voltage_range;      // resistance needs to know both voltage calibration
    ResistanceRange_t resistance_range;   // values and source current
} cal_cfg_resistance_t;

typedef struct {
    CurrentRange_t  current_range;
} cal_cfg_current_t;

typedef struct {
  MeasurementType type;
  WaveformType waveform;
  union {
    cal_cfg_voltage_t     voltage;
    cal_cfg_resistance_t  resistance;
    cal_cfg_current_t     current;
  } cal;
  bool hold;
} MeasurementConfig_t;

typedef enum {
    STATE_MEASURE,
    STATE_MENU,
} DeviceState_t;

typedef struct {
  DeviceState_t state;
	DeviceCommandSource_t source;
  MeasurementConfig_t meas_config;
  MeasResult_t meas_result;
  uint32_t faults;
  uint32_t uptime;
  bool usbConnected;
  bool netConnected;
} RuntimeState_t;

enum Buttons{
  BTN_VOLTAGE,
  BTN_OHMS,
  BTN_CONT_DIODE,
  BTN_4W,
  BTN_mA_A,
  BTN_SEL,
  BTN_HOLD,
  BTN_UP,
  BTN_AUTO,
  BTN_DOWN,
  BTN_NONE, // fallback
};

void vTaskUpdateState(void *arg);
void initTaskMutexes();
void vTaskTakeMeasurement(void *arg);
void dev_state_set(const RuntimeState_t *d);
void dev_state_get(RuntimeState_t *d);
void dev_state_set_remote(const RuntimeState_t *new_state);
