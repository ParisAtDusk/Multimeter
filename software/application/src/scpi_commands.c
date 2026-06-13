#include "scpi_commands.h"
#include "multimeter_state.h"
#include "scpi/scpi.h"

// ── helpers ─────────────────────────────────────────────────────────────────

// clang-format off

static const char *meas_type_str(MeasurementType t, WaveformType w) {
    switch (t) {
        case Meas_Voltage: return (w == AC) ? "VOLT:AC" : "VOLT:DC";
        case Meas_Current: return (w == AC) ? "CURR:AC" : "CURR:DC";
        case Meas_Ohms:    return "RES";
        case Meas_4W:      return "4WRES";
        case Meas_Diode:   return "DIOD";
        case Meas_Cont:    return "CONT";
        default:           return "UNKNOWN";
    }
}

static const char *volt_range_str(VoltageRange_t r) {
    switch (r) {
        case VRange_250m: return "0.25";
        case VRange_2V5:  return "2.5";
        case VRange_10V:  return "10";
        case VRange_25V:  return "25";
        case VRange_750V: return "750";
        default:          return "0";
    }
}

static const char *curr_range_str(CurrentRange_t r) {
    switch (r) {
        case IRange_250uA: return "0.00025";
        case IRange_100mA: return "0.1";
        case IRange_25A:   return "25";
        default:           return "0";
    }
}

static const char *res_range_str(ResistanceRange_t r) {
    switch (r) {
        case Res_200R_Range:  return "200";
        case Res_2k_Range:    return "2000";
        case Res_20k_Range:   return "20000";
        case Res_200k_Range:  return "200000";
        case Res_2M_Range:    return "2000000";
        default:              return "0";
    }
}

// ── *IDN? ────────────────────────────────────────────────────────────────────

// ── MEASure[:SCALar]? ────────────────────────────────────────────────────────
// Returns the latest measurement value

scpi_result_t scpi_meas_scalar_q(scpi_t *ctx) {
    RuntimeState_t s;
    dev_state_get(&s);
    if (s.meas_result.overload) {
        SCPI_ResultCharacters(ctx, "9.9E+37", 7); // SCPI overload sentinel
    } else {
        SCPI_ResultDouble(ctx, s.meas_result.value);
    }
    return SCPI_RES_OK;
}

// ── SENSe:FUNCtion ───────────────────────────────────────────────────────────

scpi_result_t scpi_sense_func_q(scpi_t *ctx) {
    RuntimeState_t s;
    dev_state_get(&s);
    SCPI_ResultCharacters(ctx,
        meas_type_str(s.meas_config.type, s.meas_config.waveform), -1);
    return SCPI_RES_OK;
}

scpi_result_t scpi_sense_func_set(scpi_t *ctx) {
    const char *func;
    size_t len;
    if (!SCPI_ParamCharacters(ctx, &func, &len, true))
        return SCPI_RES_ERR;

    RuntimeState_t s;
    dev_state_get(&s);

    if      (strncasecmp(func, "VOLT:DC", len) == 0) { s.meas_config.type = Meas_Voltage; s.meas_config.waveform = DC;   }
    else if (strncasecmp(func, "VOLT:AC", len) == 0) { s.meas_config.type = Meas_Voltage; s.meas_config.waveform = AC;   }
    else if (strncasecmp(func, "CURR:DC", len) == 0) { s.meas_config.type = Meas_Current; s.meas_config.waveform = DC;   }
    else if (strncasecmp(func, "CURR:AC", len) == 0) { s.meas_config.type = Meas_Current; s.meas_config.waveform = AC;   }
    else if (strncasecmp(func, "RES",     len) == 0) { s.meas_config.type = Meas_Ohms;    s.meas_config.waveform = DC; }
    else if (strncasecmp(func, "4WRES",    len) == 0) { s.meas_config.type = Meas_4W;      s.meas_config.waveform = DC; }
    else if (strncasecmp(func, "DIOD",    len) == 0) { s.meas_config.type = Meas_Diode;   s.meas_config.waveform = DC; }
    else if (strncasecmp(func, "CONT",    len) == 0) { s.meas_config.type = Meas_Cont;    s.meas_config.waveform = DC; }
    else { SCPI_ErrorPush(ctx, SCPI_ERROR_ILLEGAL_PARAMETER_VALUE); return SCPI_RES_ERR; }

    s.source = Remote;
    dev_state_set_remote(&s);
    return SCPI_RES_OK;
}

// ── SENSe:VOLTage:RANGe ──────────────────────────────────────────────────────

scpi_result_t scpi_volt_range_q(scpi_t *ctx) {
    RuntimeState_t s;
    dev_state_get(&s);
    SCPI_ResultCharacters(ctx,
        volt_range_str(s.meas_config.cal.voltage.voltage_range), -1);
    return SCPI_RES_OK;
}

scpi_result_t scpi_volt_range_set(scpi_t *ctx) {
    double val;
    if (!SCPI_ParamDouble(ctx, &val, true))
        return SCPI_RES_ERR;

    RuntimeState_t s;
    dev_state_get(&s);

    if      (val <= 0.25)  s.meas_config.cal.voltage.voltage_range = VRange_250m;
    else if (val <= 2.5)   s.meas_config.cal.voltage.voltage_range = VRange_2V5;
    else if (val <= 10.0)  s.meas_config.cal.voltage.voltage_range = VRange_10V;
    else if (val <= 25.0)  s.meas_config.cal.voltage.voltage_range = VRange_25V;
    else                   s.meas_config.cal.voltage.voltage_range = VRange_750V;

    s.source = Remote;
    dev_state_set_remote(&s);
    return SCPI_RES_OK;
}

// ── SENSe:CURRent:RANGe ──────────────────────────────────────────────────────

scpi_result_t scpi_curr_range_q(scpi_t *ctx) {
    RuntimeState_t s;
    dev_state_get(&s);
    SCPI_ResultCharacters(ctx,
        curr_range_str(s.meas_config.cal.current.current_range), -1);
    return SCPI_RES_OK;
}

scpi_result_t scpi_curr_range_set(scpi_t *ctx) {
    double val;
    if (!SCPI_ParamDouble(ctx, &val, true))
        return SCPI_RES_ERR;

    RuntimeState_t s;
    dev_state_get(&s);

    if      (val <= 0.00025) s.meas_config.cal.current.current_range = IRange_250uA;
    else if (val <= 0.1)     s.meas_config.cal.current.current_range = IRange_100mA;
    else                     s.meas_config.cal.current.current_range = IRange_25A;

    s.source = Remote;
    dev_state_set_remote(&s);
    return SCPI_RES_OK;
}

// ── SENSe:RESistance:RANGe ───────────────────────────────────────────────────

scpi_result_t scpi_res_range_q(scpi_t *ctx) {
    RuntimeState_t s;
    dev_state_get(&s);
    SCPI_ResultCharacters(ctx,
        res_range_str(s.meas_config.cal.resistance.resistance_range), -1);
    return SCPI_RES_OK;
}

scpi_result_t scpi_res_range_set(scpi_t *ctx) {
    double val;
    if (!SCPI_ParamDouble(ctx, &val, true))
        return SCPI_RES_ERR;

    RuntimeState_t s;
    dev_state_get(&s);

    if      (val <= 200.0)    s.meas_config.cal.resistance.resistance_range = Res_200R_Range;
    else if (val <= 2000.0)   s.meas_config.cal.resistance.resistance_range = Res_2k_Range;
    else if (val <= 20000.0)  s.meas_config.cal.resistance.resistance_range = Res_20k_Range;
    else if (val <= 200000.0) s.meas_config.cal.resistance.resistance_range = Res_200k_Range;
    else                      s.meas_config.cal.resistance.resistance_range = Res_2M_Range;

    s.source = Remote;
    dev_state_set_remote(&s);
    return SCPI_RES_OK;
}

// ── SYSTem:REMote / SYSTem:LOCal ─────────────────────────────────────────────

scpi_result_t scpi_syst_remote(scpi_t *ctx) {
    (void)ctx;
    RuntimeState_t s;
    dev_state_get(&s);
    s.source = Remote;
    dev_state_set_remote(&s);
    return SCPI_RES_OK;
}

scpi_result_t scpi_syst_local(scpi_t *ctx) {
    (void)ctx;
    RuntimeState_t s;
    dev_state_get(&s);
    s.source = Local;
    dev_state_set_remote(&s);
    return SCPI_RES_OK;
}

// ── command table ────────────────────────────────────────────────────────────

const scpi_command_t scpi_commands[] = {
    { .pattern = "*IDN?",                       .callback = SCPI_CoreIdnQ         },
    { .pattern = "MEASure?",                    .callback = scpi_meas_scalar_q    },
    { .pattern = "MEASure:SCALar?",             .callback = scpi_meas_scalar_q    },
    { .pattern = "SENSe:FUNCtion?",             .callback = scpi_sense_func_q     },
    { .pattern = "SENSe:FUNCtion",              .callback = scpi_sense_func_set   },
    { .pattern = "SENSe:VOLTage:RANGe?",        .callback = scpi_volt_range_q     },
    { .pattern = "SENSe:VOLTage:RANGe",         .callback = scpi_volt_range_set   },
    { .pattern = "SENSe:CURRent:RANGe?",        .callback = scpi_curr_range_q     },
    { .pattern = "SENSe:CURRent:RANGe",         .callback = scpi_curr_range_set   },
    { .pattern = "SENSe:RESistance:RANGe?",     .callback = scpi_res_range_q      },
    { .pattern = "SENSe:RESistance:RANGe",      .callback = scpi_res_range_set    },
    { .pattern = "SYSTem:REMote",               .callback = scpi_syst_remote      },
    { .pattern = "SYSTem:LOCal",                .callback = scpi_syst_local       },
    SCPI_CMD_LIST_END
};
