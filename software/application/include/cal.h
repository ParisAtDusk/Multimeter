#pragma once
#include "multimeter_state.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  double gain;
  double offset;
} cal_point_t;

typedef struct {
  cal_point_t voltage_dc[VOLTAGE_RANGE_COUNT];
  cal_point_t voltage_ac[VOLTAGE_RANGE_COUNT];
  cal_point_t res_4W_vin;
  cal_point_t current_dc[CURR_RANGE_COUNT];
  cal_point_t current_ac[CURR_RANGE_COUNT]; // This hardware has only 1 AC range
  uint32_t current_source_nA[RES_RANGE_COUNT];
  uint32_t magic;
  uint32_t checksum;
} cal_table_t;

void cal_load(void);
void cal_save(void);
double cal_apply(double raw_volts, const MeasurementConfig_t *c);
const cal_point_t *cal_resolve(const cal_table_t *cal,
                               const MeasurementConfig_t *c);
cal_table_t *cal_get(void);
void cal_set_default(void);
const cal_point_t *cal_resolve(const cal_table_t *cal,
                               const MeasurementConfig_t *c);
uint32_t get_calibrated_current(ResistanceRange_t range);
