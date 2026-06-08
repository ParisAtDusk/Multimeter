// cal.c
#include "cal.h"
#include "multimeter_state.h"
#include "storage.h"
#include <stdint.h>

void cal_load(void) { storage_load(); }
void cal_save(void) { storage_save(); }

// clang-format off

uint32_t get_calibrated_current(ResistanceRange_t range) {
  // map range to current source idx
  static const uint8_t current_idx[] = {
      [Res_200R_Range]  = 3,  // 1mA + 10x gain in hw
      [Res_2k_Range]    = 3,  // 1mA
      [Res_20k_Range]   = 2,  // 100uA
      [Res_200k_Range]  = 1,  // 10uA
      [Res_2M_Range]    = 0,  // 1uA
  };
  return storage_cal()->current_source_nA[current_idx[range]];
}

double cal_apply(double raw_volts, const MeasurementConfig_t *c) {
    const cal_point_t *p = cal_resolve(cal_get(), c);
    if (!p) return raw_volts;
    return raw_volts * p->gain - p->offset;
}

const cal_point_t *cal_resolve(const cal_table_t *cal, const MeasurementConfig_t *c) {
    switch (c->type) {
    case Meas_Voltage:
        return (c->waveform == AC)
            ? &cal->voltage_ac[c->cal.voltage.voltage_range]
            : &cal->voltage_dc[c->cal.voltage.voltage_range];
    case Meas_Ohms:
        return &cal->voltage_dc[c->cal.resistance.voltage_range];
    case Meas_Diode:
    case Meas_Cont:
        return &cal->voltage_dc[c->cal.voltage.voltage_range];
    case Meas_4W:    return &cal->res_4W_vin;
    case Meas_Current:    
      return (c->waveform == DC)
            ? &cal->current_dc[c->cal.current.current_range]
            : &cal->current_ac[c->cal.current.current_range];
    default:         return NULL;
    }
}

cal_table_t *cal_get(void) { return storage_cal(); }


