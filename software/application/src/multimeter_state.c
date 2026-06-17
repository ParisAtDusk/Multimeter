
// clang-format off
#include <FreeRTOS.h>
#include "multimeter_state.h"
#include "platform.h"
#include "portmacro.h"
#include "projdefs.h"
#include "semphr.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <hal.h>
#include <string.h>
#include "io.h"
#include "cal.h"
#include "menu.h"
#include "storage.h"
// #include "storage.h"
// clang-format on

static RuntimeState_t g_device_state;
static SemaphoreHandle_t xDevRuntimeStateMutex;
static bool s_btn_shift = false;

void dev_state_set(const RuntimeState_t *d) {
  xSemaphoreTake(xDevRuntimeStateMutex, portMAX_DELAY);
  g_device_state = *d;
  xSemaphoreGive(xDevRuntimeStateMutex);
}

// clang-format off
static bool check_overload(const MeasurementConfig_t *c, double value) {
    switch (c->type) {
    case Meas_Voltage:
        switch (c->cal.voltage.voltage_range) {
        case VRange_250m:  return value >  0.245 || value < -0.245;
        case VRange_2V5:   return value >  2.45  || value < -2.45;
        case VRange_10V:   return value >  9.95  || value < -9.95;
        case VRange_25V:   return value >  24.9  || value < -24.9;
        case VRange_750V:  return value >  740.0 || value < -740.0;
        default:           return false;
        }
    case Meas_Diode:   return value > 7.0;
    case Meas_Ohms:
    case Meas_Cont:
        switch (c->cal.resistance.resistance_range) {
        case Res_200R_Range:  return value > 240.0;
        case Res_2k_Range:    return value > 2400.0;
        case Res_20k_Range:   return value > 24000.0;
        case Res_200k_Range:  return value > 240000.0;
        case Res_2M_Range:    return value > 2400000.0;
        default:              return false;
        }
    case Meas_Current:
        switch (c->cal.current.current_range) {
        case IRange_250uA:  return value > 250.0;
        case IRange_100mA:  return value > 100.0;
        case IRange_25A:    return value > 25.0;
        default:            return false;
        }
    default:       return false;
    }
}

// clang-format on

void dev_state_get(RuntimeState_t *d) {
  xSemaphoreTake(xDevRuntimeStateMutex, portMAX_DELAY);
  *d = g_device_state;
  xSemaphoreGive(xDevRuntimeStateMutex);
}

void dev_state_set_meas(const MeasResult_t *c) {
  xSemaphoreTake(xDevRuntimeStateMutex, portMAX_DELAY);
  g_device_state.meas_result = *c;
  xSemaphoreGive(xDevRuntimeStateMutex);
}

typedef struct {
  double scale;
  int resol;
  const char *unit;
} res_fmt_t;

static void format_result(const MeasurementConfig_t *c, const MeasResult_t *r,
                          char *primary, char *unit) {

  // clang-format off
  static const res_fmt_t s_vol_fmt[] = {
    [VRange_250m] = {1e3,  3,"mV"},
    [VRange_2V5]  = {1.0, 5,"V"},
    [VRange_10V]  = {1.0,  4, "V"},
    [VRange_25V]  = {1.0,  4, "V"},
    [VRange_750V]  = {1.0,  3, "V"},
  };
  static const res_fmt_t s_cur_fmt[] = {
    [IRange_250uA] = {1e6, 4, "uA"},
    [IRange_100mA] = {1e3, 4, "mA"},
    [IRange_25A]   = {1.0, 4,"A"},
  };
  static const res_fmt_t s_res_fmt[] = {
    [Res_200R_Range]  = { 1.0,  3, "Ohm"  },
    [Res_2k_Range]    = { 1e-3, 6, "kOhm" },
    [Res_20k_Range]   = { 1e-3, 5, "kOhm" },
    [Res_200k_Range]  = { 1e-3, 4, "kOhm" },
    [Res_2M_Range]    = { 1e-6, 6, "MOhm" },
  };

  switch (c->type) {
  case Meas_Voltage:
  case Meas_Diode:{
    const res_fmt_t *f = &s_vol_fmt[c->cal.voltage.voltage_range];
    snprintf(primary, 16, "%.*f", f->resol, r->value * f->scale);
    snprintf(unit, 8, "%s%s", f->unit, (c->waveform == DC) ? "DC" : "AC");
    }
    break;
  case Meas_Ohms:
  case Meas_Cont: {
    const res_fmt_t *f = &s_res_fmt[c->cal.resistance.resistance_range];
    snprintf(primary, 16, "%.*f", f->resol, r->value * f->scale);
    snprintf(unit, 8, "%s", f->unit);
    }
    break;
  case Meas_Current:{
    const res_fmt_t *f = &s_cur_fmt[c->cal.current.current_range];
    snprintf(primary, 16, "%.*f", f->resol, r->value * f->scale);
    snprintf(unit, 8, "%s", (c->waveform == DC) ? f->unit : "AAC");
    }
    break;
  case Meas_4W:{
    snprintf(primary, 16, "%.*f", 2, r->value * 1e6);
    snprintf(unit, 8, "%s", "mohm");
    }
    break;
  default:
    snprintf(unit, 8, "?");
    break;
  }
  if (r->overload)
    snprintf(primary, 16, "OL");
}
// clang-format on

static void update_btn_led(MeasurementConfig_t *meas) {
  DisableAllLeds();
  if (meas->hold)
    SetLed(led_hold, led_on);
  switch (meas->type) {
  case Meas_Voltage:
    SetLed(led_voltage, led_on);
    break;
  case Meas_Ohms:
    SetLed(led_ohms, led_on);
    break;
  case Meas_Diode:
  case Meas_Cont:
    SetLed(led_cont_diode, led_on);
    break;
  case Meas_4W:
    SetLed(led_4W, led_on);
    break;
  case Meas_Current:
    SetLed(led_mA_A, led_on);
    break;
  default:
    break;
  }
}

static void ComputeResult(const MeasurementConfig_t *c, MeasResult_t *r,
                          double v_cal) {
  switch (c->type) {
  case Meas_Ohms:
  case Meas_Cont:
    r->value =
        (v_cal / get_calibrated_current(c->cal.resistance.resistance_range)) *
        1e9;
    if (r->value < 0.0)
      r->value = 0.0;
    break;
  case Meas_4W:
      r->value = (v_cal /( get_calibrated_current(c->cal.resistance.resistance_range)));
    break;
  default:
    r->value = v_cal;
    break;
  }
}

void vTaskTakeMeasurement(void *arg) {
  (void)arg;
  LOG("TAKE_MEAS stack watermark: %u words free\n",
      uxTaskGetStackHighWaterMark(NULL));
  DEBUG("TASK_MEAS START");
  MeasurementConfig_t config = {0};
  MeasResult_t result = {0};
  DisplayFrame_t frame = {0};

  frame.type = DISP_FRAME_MEASUREMENT;

  int32_t raw_adc_input = 0;
  double v_cal = 0.0;

  for (;;) {
    RuntimeState_t s;
    dev_state_get(&s);
    config = s.meas_config;

    if (config.hold) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    if (!io_adc_get_sample(&raw_adc_input))
      continue;

    double raw_volts = AD7175_COUNTS_TO_VOLTS(raw_adc_input);
    v_cal = cal_apply(raw_volts, &config);

    ComputeResult(&config, &result, v_cal);
    if (result.value <= 50 && config.type == Meas_Cont) {
      platform_buzzer(true);
    } else {
      platform_buzzer(false);
    }
    result.overload = check_overload(&config, result.value);
    format_result(&config, &result, frame.meas.primary, frame.meas.unit);
    dev_state_get(&s);

    RuntimeState_t s2; // TODO: This is just a quick fix and is a mess. It still
                       // has a chance to display measurement when entering
                       // menu. FIX: Add priority queue for menu msg in io.c
    dev_state_get(&s2);
    if (s2.state == STATE_MEASURE) // do not show when in menu. SCPI can still
                                   // process measurements
      DisplayFrameEnqueue(&frame);
    dev_state_set_meas(&result);
    // }
    // vTaskDelay(pdMS_TO_TICKS(MEAS_TICK_MS));
  }
}

// clang-format off

/*
 * Valid combinations:
 * Voltage AC / DC with all attenuator types
 * Current DC / AC on 25A range - no attenuators - single shunt
 * Current mA - 2 ranges, DC only
 * Resistance - attenuators disabled, 5 ranges - one is with 10x gain 
 * Resistance - 4W - single range, input from diff opamp
 * Diode voltage drop - single range with attenuators disabled
*/


typedef struct {
    AdcInput_t        adc_input;
    bool              gain_10x;
    Shunt_t           shunt;              // ignore if type != Meas_Current
} hw_cfg_input_t;

typedef struct{
    MeasCurrentSet_t  curr_source_val;
    bool              curr_source_en;
} hw_cfg_curr_source;


static const InputAtten_t s_atten[] = {
    [VRange_250m] = V_INPUT_ATTEN_1X,
    [VRange_2V5]  = V_INPUT_ATTEN_1X,
    [VRange_10V]  = V_INPUT_ATTEN_4x,
    [VRange_25V]  = V_INPUT_ATTEN_10x,
    [VRange_750V] = V_INPUT_ATTEN_300x,
};

static const VoltageRange_t s_res_to_vrange[] = {
    [Res_200R_Range]  = VRange_250m,  // Lowest range uses gain on the input
    [Res_2k_Range]    = VRange_2V5,
    [Res_20k_Range]   = VRange_2V5,
    [Res_200k_Range]  = VRange_2V5,
    [Res_2M_Range]    = VRange_2V5,
};

#define DIODE_VOLTAGE_RANGE   VRange_10V
#define CONT_VOLTAGE_RANGE    VRange_250m
#define CONT_RES_RANGE        Res_200R_Range

// ------- Voltage -------
static const hw_cfg_input_t s_hw_voltage_dc[] = {
    [VRange_250m] = { ADC_INPUT_VOLTAGE_DC, .gain_10x = true },
    [VRange_2V5]  = { ADC_INPUT_VOLTAGE_DC },
    [VRange_10V]  = { ADC_INPUT_VOLTAGE_DC },
    [VRange_25V]  = { ADC_INPUT_VOLTAGE_DC },
    [VRange_750V] = { ADC_INPUT_VOLTAGE_DC },
};

static const hw_cfg_input_t s_hw_voltage_ac[] = {
    [VRange_250m] = { ADC_INPUT_VOLTAGE_AC, .gain_10x = true },
    [VRange_2V5]  = { ADC_INPUT_VOLTAGE_AC },
    [VRange_10V]  = { ADC_INPUT_VOLTAGE_AC },
    [VRange_25V]  = { ADC_INPUT_VOLTAGE_AC },
    [VRange_750V] = { ADC_INPUT_VOLTAGE_AC },
};

// ------- Current mA -------
static const hw_cfg_input_t s_hw_mA[] = {
    [IRange_250uA] = { ADC_INPUT_mA, .shunt = SHUNT_mA_10k1 },
    [IRange_100mA] = { ADC_INPUT_mA, .shunt = SHUNT_mA_100R },
};

// ------- Current A -------
static const hw_cfg_input_t s_hw_A[] = {
    [DC] = { ADC_INPUT_25ADC },
    [AC] = { ADC_INPUT_25AAC },
};

 // ------- Current source -------
static const hw_cfg_curr_source s_hw_curr_source_resistance[] = {
    [Res_200R_Range]  = { .curr_source_val = MEAS_CURRENT_1mA,   .curr_source_en = true },
    [Res_2k_Range]    = { .curr_source_val = MEAS_CURRENT_1mA,   .curr_source_en = true },
    [Res_20k_Range]   = { .curr_source_val = MEAS_CURRENT_100uA, .curr_source_en = true },
    [Res_200k_Range]  = { .curr_source_val = MEAS_CURRENT_10uA,  .curr_source_en = true },
    [Res_2M_Range]    = { .curr_source_val = MEAS_CURRENT_1uA,   .curr_source_en = true },
};

static const hw_cfg_curr_source s_hw_curr_source_fixed = {
    .curr_source_val = MEAS_CURRENT_1mA,
    .curr_source_en  = true,
};

static void ConfigureInputHardware(MeasurementConfig_t *c) {
    platform_disable_curr_source();
    platform_10x_gain(0);

    const hw_cfg_input_t *hw = NULL;
    const hw_cfg_curr_source *cs = NULL;

    switch (c->type) {
    case Meas_Voltage:
        hw = (c->waveform == AC)
            ? &s_hw_voltage_ac[c->cal.voltage.voltage_range]
            : &s_hw_voltage_dc[c->cal.voltage.voltage_range];
        break;
    case Meas_Ohms:
    case Meas_Cont:
        hw = &s_hw_voltage_dc[c->cal.resistance.voltage_range];
        cs = (c->type == Meas_Ohms)
            ? &s_hw_curr_source_resistance[c->cal.resistance.resistance_range]
            : &s_hw_curr_source_fixed;
        break;
    case Meas_Diode:
        hw = &s_hw_voltage_dc[c->cal.voltage.voltage_range];
        cs = &s_hw_curr_source_fixed;
        break;
    case Meas_4W:
        hw = &(hw_cfg_input_t){ ADC_INPUT_4W };
        cs = &s_hw_curr_source_fixed;
        break;
    case Meas_Current:
      if(c->cal.current.current_range == IRange_25A) hw = &s_hw_A[c->waveform];
      else  {
        hw = &s_hw_mA[c->cal.current.current_range];
        platform_set_mA_shunt(hw->shunt);
      }
        break;
    default:
        return;
    }

    platform_sel_adc_input(hw->adc_input);
    platform_10x_gain(hw->gain_10x ? 1 : 0);
    platform_set_input_atten(s_atten[c->cal.voltage.voltage_range]);

    if (cs && cs->curr_source_en)
        platform_enable_curr_source(cs->curr_source_val);
}

// clang-format on
static void config_update_resistance(MeasurementConfig_t *c) {
  c->cal.resistance.voltage_range =
      s_res_to_vrange[c->cal.resistance.resistance_range];
}

static void range_up(MeasurementConfig_t *c) {
  switch (c->type) {
  case Meas_Voltage:
    if (c->cal.voltage.voltage_range < VRange_750V)
      c->cal.voltage.voltage_range++;
    break;
  case Meas_Ohms:
    if (c->cal.resistance.resistance_range < Res_2M_Range)
      c->cal.resistance.resistance_range++;
    config_update_resistance(c);
    break;
  case Meas_Current:
    if (c->cal.current.current_range < IRange_25A)
      c->cal.current.current_range++;
    break;
  default:
    break;
  }
}

static void range_down(MeasurementConfig_t *c) {
  switch (c->type) {
  case Meas_Voltage:
    if (c->cal.voltage.voltage_range > VRange_250m)
      c->cal.voltage.voltage_range--;
    break;
  case Meas_Ohms:
    if (c->cal.resistance.resistance_range > Res_200R_Range)
      c->cal.resistance.resistance_range--;
    config_update_resistance(c);
    break;
  case Meas_Current:
    if (c->cal.current.current_range > IRange_250uA)
      c->cal.current.current_range--;
    break;
  default:
    break;
  }
}

static void config_init_cal(MeasurementConfig_t *c) {
  switch (c->type) {
  case Meas_Voltage:
    break;
  case Meas_Cont:
    c->cal.voltage.voltage_range = CONT_VOLTAGE_RANGE;
    c->cal.resistance.resistance_range = CONT_RES_RANGE;
    break;
  case Meas_Diode:
    c->cal.voltage.voltage_range = DIODE_VOLTAGE_RANGE;
    break;
  case Meas_Ohms:
    break;
  case Meas_4W:
    c->cal.voltage.voltage_range = CONT_VOLTAGE_RANGE;
    c->cal.resistance.resistance_range = CONT_RES_RANGE;
    break;
  case Meas_Current:
    break;
  default:
    break;
  }
}

static void UpdateDeviceState(RuntimeState_t *s) {

  MeasurementConfig_t meas = s->meas_config;

  // Only 25A range has AC measurement
  if (meas.type == Meas_Current && meas.cal.current.current_range != IRange_25A)
    meas.waveform = DC;

  if (meas.type == Meas_Cont) {
    SetSamplingRate(SAMPLING_200SPS);
  } else {
    SetSamplingRate(SAMPLING_16SPS);
  }

  config_init_cal(&meas);
  ConfigureInputHardware(&meas);
  update_btn_led(&meas);
  s->meas_config = meas;
  dev_state_set(s);
}

static void HandleShortBtnPressNormalMeasMode(btn_event_t *btn_ev) {
  MeasurementConfig_t cur;
  RuntimeState_t r;
  dev_state_get(&r);
  cur = r.meas_config;

  switch (btn_ev->button) {
  case BTN_VOLTAGE:
    cur.waveform = DC;
    cur.type = Meas_Voltage;
    cur.cal.voltage.voltage_range = VRange_750V; // Start in highest range
    break;
  case BTN_OHMS:
    cur.cal.resistance.voltage_range = VRange_2V5;
    cur.type = Meas_Ohms;
    cur.cal.resistance.resistance_range = Res_2M_Range;
    break;
  case BTN_CONT_DIODE:
    cur.waveform = DC;
    cur.type = Meas_Cont;
    break;
  case BTN_4W:
    cur.waveform = DC;
    cur.type = Meas_4W;
    break;
  case BTN_mA_A:
    cur.type = Meas_Current;
    cur.waveform = DC;
    cur.cal.current.current_range = IRange_25A;
    break;
  case BTN_SEL:
    if (cur.type == Meas_Voltage || cur.type == Meas_Current) {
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
  case BTN_HOLD:
    if (cur.hold)
      cur.hold = false;
    else
      cur.hold = true;
    break;
  case BTN_UP:
    range_up(&cur);
    break;
  case BTN_AUTO: // Auto
    break;
  case BTN_DOWN:
    range_down(&cur);
    break;
    // clang-format on
  }

  if (btn_ev->button != BTN_HOLD) {
    cur.hold = false; // disable hold at function change
  }

  r.meas_config = cur;
  UpdateDeviceState(&r);
}

void initTaskMutexes() {
  xDevRuntimeStateMutex = xSemaphoreCreateMutex();
  configASSERT(xDevRuntimeStateMutex);
}

void dev_state_set_remote(const RuntimeState_t *new_state) {
  RuntimeState_t last_state;
  dev_state_get(&last_state);

  RuntimeState_t cur;
  cur = *new_state;

  // set defaults at meas config change
  if (last_state.meas_config.type != new_state->meas_config.type)
    switch (new_state->meas_config.type) {
    case Meas_Voltage:
      cur.meas_config.cal.voltage.voltage_range = VRange_750V;
      break;
    case Meas_Cont:
    case Meas_Ohms:
      cur.meas_config.cal.resistance.resistance_range = Res_2M_Range;
      cur.meas_config.cal.resistance.voltage_range = VRange_2V5;
      break;
    case Meas_Diode:
      break;
    case Meas_Current:
      cur.meas_config.cal.current.current_range = IRange_25A;
      break;
    case Meas_4W:
      break;
    }

  bool source_changed = (last_state.source != new_state->source);

  dev_state_set(&cur);
  UpdateDeviceState(&cur);

  if (source_changed) {
    DisplayFrame_t frame = {0};
    frame.type = DISP_FRAME_MESSAGE;
    if (new_state->source == Remote) {
      frame.message.duration_ms = 2000;
      strncpy(frame.message.msg, "REMOTE", sizeof(frame.message.msg));
      DEBUG("SOURCE: REMOTE");
    } else {
      frame.message.duration_ms = 1000;
      strncpy(frame.message.msg, "LOCAL", sizeof(frame.message.msg));
      DEBUG("SOURCE: LOCAL");
    }
    DisplayFrameEnqueue(&frame);
  }
}

void periodic_tasks() {
  int32_t temp = 0;
  static int32_t last_temp = 0;
  temp = ReadADCTemperature();
  LOG("ADC Temp: %d.%d C", temp / 1000, temp % 1000);
  if (last_temp >= temp + 500 || last_temp <= temp - 500) {
    LOG("CALIBRATION");
    CalibrateADCOffset();
    last_temp = temp;
  }
}

void vTaskUpdateState(void *arg) {
  (void)arg;
  LOG("UPDATE_STATE stack watermark: %u words free\n",
      uxTaskGetStackHighWaterMark(NULL));
  btn_event_t btn_ev;

  MeasurementConfig_t cur = {
      .type = Meas_Voltage,
      .cal.voltage.voltage_range = VRange_750V,
      .waveform = DC,
      .hold = false,
  };
  RuntimeState_t runtime_state = {
      .state = STATE_MEASURE,
      .source = Local,
      .meas_config = cur,
      .faults = 0,
      .uptime = 0,
      .usbConnected = false,
      .netConnected = false,
  };

  net_config_t local_net = *storage_net();

  dev_state_set(&runtime_state);
  menu_ctx_t s_menu = {.top = -1, .local_net_cfg = &local_net};

  DEBUG("TASK_UPDATE_STATE START");
  update_btn_led(&cur);

  xQueueReset(io_get_btn_queue()); // Discard first btn read after startup
  config_init_cal(&cur);
  ConfigureInputHardware(&cur);

  const size_t main_loop_delay_ms = 100;
  const size_t slow_timer =
      60000 / main_loop_delay_ms; // ~60s timer / main_loop_delay_ms. Not time
                                  // critical tasks
  size_t periodic_counter = 0;

  // Yes, I am aware that this nesting is awfull
  for (;;) {
    if (io_buttons_get_event(&btn_ev, pdMS_TO_TICKS(main_loop_delay_ms))) {
      RuntimeState_t s;
      dev_state_get(&s);

      if (s.source == Remote) {
        // Locked out — only Shift+HOLD unlocks
        if (btn_ev.type == BTN_EVENT_PRESS && s_btn_shift == true &&
            btn_ev.button == BTN_HOLD) {
          s.source = Local;
          s_btn_shift = false;
          dev_state_set_remote(&s);
        } else if (btn_ev.type == BTN_EVENT_COMBO && btn_ev.button == BTN_SEL &&
                   btn_ev.button2 == BTN_HOLD) {
          s_btn_shift = true;
          platform_disable_all_leds();
          SetLed(led_hold, led_on);
          SetLed(led_sel, led_on);
        } else {
          DisplayFrame_t frame = {
              .type = DISP_FRAME_MESSAGE,
              .message = {.duration_ms = 2000},
          };
          strncpy(frame.message.msg, "REM-SHFT+HLD",
                  sizeof(frame.message.msg) - 1);
          frame.message.msg[sizeof(frame.message.msg) - 1] = '\0';
          DisplayFrameEnqueue(&frame);
        }
        continue; // ignore everything else while remote
      }

      // --- Local source  ---
      if (s.state == STATE_MENU) {
        if (!menu_dispatch(&s_menu, &btn_ev)) {
          s.state = STATE_MEASURE;
          update_btn_led(&cur);
          platform_net_set_config(&local_net);
          dev_state_set(&s);
        }
      } else {
        platform_net_get_current_config(&local_net);
        if (btn_ev.type == BTN_EVENT_COMBO && btn_ev.button == BTN_SEL &&
            btn_ev.button2 == BTN_HOLD) {
          s_btn_shift = true;
          platform_disable_all_leds();
          SetLed(led_hold, led_on);
          SetLed(led_sel, led_on);

        } else if (btn_ev.type == BTN_EVENT_PRESS && s_btn_shift) {
          if (btn_ev.button == BTN_SEL) { // Shift+SEL -> menu
            s.state = STATE_MENU;
            dev_state_set(&s);
            platform_disable_all_leds();
            s_btn_shift = false;
            menu_enter(&s_menu);
          } else if (btn_ev.button == BTN_HOLD) { // Shift+HOLD -> (already
                                                  // local, no-op)
            s_btn_shift = false;
          }
        } else if (btn_ev.type == BTN_EVENT_PRESS && !s_btn_shift) {
          HandleShortBtnPressNormalMeasMode(&btn_ev);
        }
      }
    }
    platform_net_dhcp_poll();
    periodic_counter++;
    if (periodic_counter >= slow_timer) {
      periodic_counter = 0;
      periodic_tasks();
    }
  }
}
// EOF
