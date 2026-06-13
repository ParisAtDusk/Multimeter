// menu.c
#include "menu.h"
#include "FreeRTOS.h"
#include "hal.h"
#include "io.h"
#include "multimeter_state.h"
#include "storage.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// ─── helpers

static void menu_push(menu_ctx_t *ctx, menu_handler_fn fn) {
  configASSERT(ctx->top < MENU_STACK_DEPTH - 1);
  ctx->stack[++ctx->top] = fn;
}

static void menu_pop(menu_ctx_t *ctx) {
  if (ctx->top >= 0)
    ctx->top--;
}

static void show(const char *msg) {
  DisplayFrame_t f = {
      .type = DISP_FRAME_MESSAGE,
      .message.duration_ms = 0,
  };
  strncpy(f.message.msg, msg, sizeof(f.message.msg) - 1);
  DisplayFrameEnqueue(&f);
}

static void show_save() {
  DisplayFrame_t f = {
      .type = DISP_FRAME_MESSAGE,
      .message.duration_ms = 2000,
      .message.msg = "SAVED",
  };
  DisplayFrameEnqueue(&f);
}

// Finds the dot position in the formatted string and adjusts blinking index
static void show_blink_double(double number, int double_pos) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%.9f", number);

  const char *dot = strchr(buf, '.');
  int dot_idx = dot ? (int)(dot - buf) : (int)strlen(buf);

  int blink_idx;
  if (double_pos <= 1) {
    blink_idx = dot_idx - 1 - (1 - double_pos);
  } else {
    blink_idx = dot_idx + (double_pos - 1);
  }

  DisplayFrame_t f = {
      .type = DISP_FRAME_BLINK,
      .blink.char_index = (int8_t)blink_idx,
  };
  strncpy(f.blink.msg, buf, sizeof(f.blink.msg) - 1);
  DisplayFrameEnqueue(&f);
}

static void show_blink(const char *msg, size_t blink_pos) {

  DisplayFrame_t f = {
      .type = DISP_FRAME_BLINK,
      .blink.char_index = (int8_t)blink_pos,
  };
  strncpy(f.blink.msg, msg, sizeof(f.blink.msg) - 1);
  DisplayFrameEnqueue(&f);
}
// ─── forward declarations
// clang-format off

static bool menu_main_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_network_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_ip_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_gw_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_dns_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_subnet_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_cal_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_brightness_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static void ip_edit_enter(menu_ctx_t *ctx, char *dst_str,
                          menu_handler_fn handler);
static bool menu_cal_range_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_mod_double(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_cal_param_handler(menu_ctx_t *ctx, btn_event_t *btn_ev);
static bool menu_mod_integer(menu_ctx_t *ctx, btn_event_t *btn_ev);

// ─── main menu

typedef enum {
  MAIN_NETWORK = 0,
  MAIN_CAL,
  MAIN_BRIGHTNESS,
  MAIN_SAVE,
  MAIN_EXIT,
  MAIN_ITEM_COUNT,
} main_item_t;

static const char *s_main_labels[] = {"NETWORK", "CALIBRATION", "BRIGHTNESS", "SAVE",
                                      "EXIT"};
static int s_main_cur = 0;

static bool menu_main_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {

  switch (btn_ev->button) {
  case BTN_UP:
    s_main_cur = (s_main_cur - 1 + MAIN_ITEM_COUNT) % MAIN_ITEM_COUNT;
    break;
  case BTN_DOWN:
    s_main_cur = (s_main_cur + 1) % MAIN_ITEM_COUNT;
    break;
  case BTN_SEL:
    switch (s_main_cur) {
    case MAIN_NETWORK:
      menu_push(ctx, menu_network_handler);             // push submenu onto stack
      break;
    case MAIN_CAL:
      menu_push(ctx, menu_cal_handler);
      break;
    case MAIN_BRIGHTNESS:
      menu_push(ctx, menu_brightness_handler);
      break;
    case MAIN_SAVE:
        if(ctx->local_net_cfg->dhcp == false){
            *storage_net() = *ctx->local_net_cfg;
          }
        SaveSettings();
        show_save();
        return true;
    break;
    case MAIN_EXIT:
      return true;
    break;
    }
    break;
  case BTN_HOLD:
    return true;
      break;
  default: break;
  }
  show(s_main_labels[s_main_cur]);
  return false;
}

// ─── network menu
typedef enum {
  NET_DHCP = 0,
  NET_IP,
  NET_GATEWAY,
  NET_DNS,
  NET_SUBNET,
  NET_BACK,
  NET_ITEM_COUNT,
} net_item_t;

static int s_net_cur = 0;

static bool menu_network_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
    net_config_t *net = ctx->local_net_cfg;
    bool readonly = net->dhcp && s_net_cur >= NET_IP && s_net_cur <= NET_SUBNET;

    switch (btn_ev->button) {
    case BTN_UP:
        s_net_cur = (s_net_cur - 1 + NET_ITEM_COUNT) % NET_ITEM_COUNT;
        break;
    case BTN_DOWN:
        s_net_cur = (s_net_cur + 1) % NET_ITEM_COUNT;
        break;
    case BTN_SEL:
        if (readonly) {
            show("DHCP - READ ONLY");
            return false;
        }
        switch (s_net_cur) {
        case NET_DHCP:    net->dhcp = !net->dhcp;                        break;
        case NET_IP:      ip_edit_enter(ctx, net->ip_str,     menu_ip_handler);     break;
        case NET_GATEWAY: ip_edit_enter(ctx, net->gw_str,     menu_gw_handler);     break;
        case NET_DNS:     ip_edit_enter(ctx, net->dns_str,    menu_dns_handler);    break;
        case NET_SUBNET:  ip_edit_enter(ctx, net->subnet_str, menu_subnet_handler); break;
        case NET_BACK:    return true;
        }
        break;
    case BTN_HOLD:
        return true;
    default: break;
    }

    char buf[32];
    switch (s_net_cur) {
    case NET_DHCP:    snprintf(buf, sizeof(buf), "DHCP:%s",       net->dhcp ? "ON" : "OFF");            break;
    case NET_IP:      snprintf(buf, sizeof(buf), "IP:%s",    net->ip_str);                         break;
    case NET_GATEWAY: snprintf(buf, sizeof(buf), "GW:%s",    net->gw_str);                         break;
    case NET_DNS:     snprintf(buf, sizeof(buf), "DNS:%s",        net->dns_str);                        break;
    case NET_SUBNET:  snprintf(buf, sizeof(buf), "SUB:%s",    net->subnet_str);                     break;
    case NET_BACK:    snprintf(buf, sizeof(buf), "BACK");  break;
    }
    show(buf);
    return false;
}

// ─── IP editor
// ────────────────────────────────────────────────────────────────

typedef struct {
  uint8_t octets[4];
  int cur_octet;
  char *dst;
} ip_edit_ctx_t;

static ip_edit_ctx_t s_ip_edit;

static void ip_edit_enter(menu_ctx_t *ctx, char *dst_str,
                          menu_handler_fn handler) {
  sscanf(dst_str, "%hhu.%hhu.%hhu.%hhu", &s_ip_edit.octets[0],
         &s_ip_edit.octets[1], &s_ip_edit.octets[2], &s_ip_edit.octets[3]);
  s_ip_edit.cur_octet = 0;
  s_ip_edit.dst = dst_str;
  menu_push(ctx, handler);
}

static bool ip_edit_handle(menu_ctx_t *ctx, btn_event_t *btn_ev) {
    uint8_t *oct = &s_ip_edit.octets[s_ip_edit.cur_octet];

    switch (btn_ev->button) {
    case BTN_UP:
        *oct = (*oct == 255) ? 0 : *oct + 1;
        break;
    case BTN_DOWN:
        *oct = (*oct == 0) ? 255 : *oct - 1;
        break;
    case BTN_SEL:
        if (s_ip_edit.cur_octet < 3) {
            s_ip_edit.cur_octet++;
        } else {
            snprintf(s_ip_edit.dst, 16, "%u.%u.%u.%u",
                     s_ip_edit.octets[0], s_ip_edit.octets[1],
                     s_ip_edit.octets[2], s_ip_edit.octets[3]);
            return true;
        }
        break;
    case BTN_HOLD:
        return true;
    }

char buf[32];
    snprintf(buf, sizeof(buf), "%d/4: %3u",
             s_ip_edit.cur_octet + 1,
             s_ip_edit.octets[s_ip_edit.cur_octet]);
    show(buf);
    return false;
}

static bool menu_ip_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  return ip_edit_handle(ctx, btn_ev);
}
static bool menu_gw_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  return ip_edit_handle(ctx, btn_ev);
}
static bool menu_dns_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  return ip_edit_handle(ctx, btn_ev);
}
static bool menu_subnet_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  return ip_edit_handle(ctx, btn_ev);
}

// CAL / brightness


enum cal_menu_func{
  CAL_MENU_VOLTAGE = 0,
  CAL_MENU_CURRENT,
  CAL_MENU_CURRENT_SOURCE,
  CAL_MENU_4W,
  CAL_MENU_COUNT,
};

typedef enum {
  CAL_TYPE_VOLTAGE,
  CAL_TYPE_CURRENT,
  CAL_TYPE_CURRENT_SRC,
  CAL_TYPE_4W,
} cal_type_t;

typedef enum {
  CAL_PARAM_GAIN,
  CAL_PARAM_OFFSET,
  CAL_PARAM_COUNT,
} cal_param_t;


static bool menu_cal_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  (void)ctx;
  static int s_cal_menu = CAL_MENU_VOLTAGE;

  const char *cal_names[] = {
    [CAL_MENU_VOLTAGE] = "Cal. Voltage",
    [CAL_MENU_CURRENT] = "Cal. Current",
    [CAL_MENU_CURRENT_SOURCE] = "Cal. Current Sources",
    [CAL_MENU_4W]      = "Cal. 4W",
  };

  switch (btn_ev->button) {
    case BTN_UP:    s_cal_menu = (s_cal_menu + 1) % CAL_MENU_COUNT; break;
    case BTN_DOWN:  s_cal_menu = (s_cal_menu - 1 + CAL_MENU_COUNT) % CAL_MENU_COUNT; break;
    case BTN_SEL:
      ctx->sel.cal.type = s_cal_menu;
      if(s_cal_menu == CAL_MENU_4W) {
        ctx->sel.cal.range = 0;
        menu_push(ctx, menu_cal_param_handler);
      } else {
        menu_push(ctx, menu_cal_range_handler);
      }
    break;
    case BTN_HOLD:  s_cal_menu = CAL_MENU_VOLTAGE; return true;
  }

  show(cal_names[s_cal_menu]);
  return false;
}

static bool menu_cal_range_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  static int s_sel = 0;

  const char *volt_ranges[]   = { 
  "250mV DC", "2.5V DC", "10V DC", "25V DC", "750V DC", 
  "250mV AC", "2.5V AC", "10V AC", "25V AC", "750V AC", "4W vin"};
  const char *cur_ranges[]    = { "250uA DC", "100mA DC", "25A DC", "25A AC" };
  const char *cursrc_ranges[] = { "1uA", "10uA", "100uA", "1mA" }; 

  const char **ranges;
  int range_count;
  switch (ctx->sel.cal.type) {
    case CAL_TYPE_VOLTAGE:
      ranges = volt_ranges;   range_count = ARRAY_SIZE(volt_ranges);   break;
    case CAL_TYPE_CURRENT:
      ranges = cur_ranges;    range_count = ARRAY_SIZE(cur_ranges);     break;
    case CAL_TYPE_CURRENT_SRC:
      ranges = cursrc_ranges; range_count = ARRAY_SIZE(cursrc_ranges);  break;
    default: return true;
  }

  if(range_count <= 0) return true;

  switch (btn_ev->button) {
    case BTN_UP:   s_sel = (s_sel + 1) % range_count;              break;
    case BTN_DOWN: s_sel = (s_sel - 1 + range_count) % range_count; break;
    case BTN_SEL:
      ctx->sel.cal.range = s_sel;
      // current sources have no param other that value
      if(ctx->sel.cal.type == CAL_TYPE_CURRENT_SRC){
        cal_table_t *table = cal_get();
        uint32_t *cur_src_nA = &table->current_source_nA[s_sel];
        ctx->edit_integer = cur_src_nA;
        menu_push(ctx,menu_mod_integer);
      }else {
        menu_push(ctx, menu_cal_param_handler);
      }
      break;
    case BTN_HOLD: s_sel = 0; return true;
    default: break;
  }
  show(ranges[s_sel]);
  return false;
}

static bool menu_cal_param_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  static int s_sel = 0;

  const char *param_names[] = {
    [CAL_PARAM_GAIN]   = "Gain",
    [CAL_PARAM_OFFSET] = "Offset",
  };

  int type  = ctx->sel.cal.type;
  int range = ctx->sel.cal.range;

  cal_table_t *table = cal_get();

  if (type == CAL_TYPE_CURRENT_SRC) return true; // separate editor needed

  cal_point_t *entry = NULL;
  switch (type) {
    case CAL_TYPE_VOLTAGE:
      entry = (range < VOLTAGE_RANGE_COUNT)
        ? &table->voltage_dc[range]
        : &table->voltage_ac[range - VOLTAGE_RANGE_COUNT];
      break;
    case CAL_TYPE_CURRENT:
      entry = (range < CURR_RANGE_COUNT)
        ? &table->current_dc[range]
        : &table->current_ac[range - CURR_RANGE_COUNT];
      break;
    case CAL_TYPE_4W: entry = &table->res_4W_vin; break;
    default: return true;
  }

  switch (btn_ev->button) {
    case BTN_UP:   s_sel = (s_sel + 1) % CAL_PARAM_COUNT;                   break;
    case BTN_DOWN: s_sel = (s_sel - 1 + CAL_PARAM_COUNT) % CAL_PARAM_COUNT; break;
    case BTN_SEL:
      ctx->edit_double = (s_sel == CAL_PARAM_GAIN)
        ? &entry->gain
        : &entry->offset;
      menu_push(ctx, menu_mod_double);
      break;
    case BTN_HOLD: s_sel = 0; return true;
    default: break;
  }

  show(param_names[s_sel]);
  return false;
}

static bool menu_mod_integer(menu_ctx_t *ctx, btn_event_t *btn_ev){
const int steps_arr[] = {
    1,
    10,
    100,
    1000,
    10000,
};

  const int max_decimal = ARRAY_SIZE(steps_arr);
  const int start_pos = 0;
  uint32_t *number = ctx->edit_integer;
  if (!number) return true; 

  static size_t cursor_pos = 0;
  int step = steps_arr[cursor_pos];

  switch (btn_ev->button){
    case BTN_UP:    *number += step;   break;
    case BTN_DOWN:  *number = (*number - step > 0) ? *number - step : 0;   break;
    case BTN_AUTO:  if(cursor_pos < max_decimal)  cursor_pos++; break;
    case BTN_SEL:   if(cursor_pos > 0)            cursor_pos--; break;
    case BTN_HOLD:  cursor_pos = start_pos; return true;
    default: break;
  }  
  if(cursor_pos == max_decimal) {
    cursor_pos = start_pos;
    return true;
  }
 
  size_t max_pos = 0;
  for (size_t i = max_decimal - 1; i > 0; i--) {
      if (*number >= steps_arr[i]) {
          max_pos = i;
          break;
      }
  }
  if (cursor_pos > max_pos) cursor_pos = max_pos;

  char buf[32];  
  int num_digits = snprintf(buf, sizeof(buf), "%ld", *number);
  show_blink(buf, num_digits - 1 - cursor_pos);
  return false;
}

static bool menu_mod_double(menu_ctx_t *ctx, btn_event_t *btn_ev){
  const double steps_arr[] = {
    10.0,
    1.0,
    0.1,
    0.01,
    0.001,
    0.0001,
    0.00001,
    0.000001,
    0.0000001,
    0.00000001,
    0.000000001,
  };
  const size_t max_decimal = ARRAY_SIZE(steps_arr);
  const int start_pos = 1;
  double *number = ctx->edit_double;
  if (!number) return true; 

  // pos = 0 -> modify number by first step in array
  static int double_pos = start_pos;  // up by 0.1
  double step = 0.0;
  step = steps_arr[double_pos];

  switch (btn_ev->button){
    case BTN_UP:    *number += step;   break;
    case BTN_DOWN:  *number -= step;   break;
    case BTN_SEL:   if(double_pos < max_decimal)  double_pos++; break;
    case BTN_AUTO:  if(double_pos > 0)                double_pos--; break;
    case BTN_HOLD:  double_pos = start_pos; return true;
    default: break;
  }  
  if(double_pos == max_decimal) {
    double_pos = start_pos;
    return true;
  }
  
  if(*number < 10.0 && double_pos < 1) double_pos = 1; // Avoid +10 / -10, if less than 10.0 on display

  show_blink_double(*number, double_pos);
  return false;
}

static bool menu_brightness_handler(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  (void)ctx;
  (void)btn_ev;
  uint8_t brightness = storage_brightness_get();
  switch (btn_ev->button) {
    case BTN_UP:    if(brightness < 50) brightness++;   break;
    case BTN_DOWN:  if(brightness > 0)  brightness--;   break;
    case BTN_SEL:   return true;
    case BTN_HOLD:  return true;
    default: break;
  }
  
  storage_brightness_set(brightness);
  char buf[32];  
  snprintf(buf, sizeof(buf), "%u", brightness);
  set_display_brightness(brightness);
  show(buf);
  return false;
}

// API

void menu_enter(menu_ctx_t *ctx) {
  ctx->top = -1;
  s_main_cur = 0;
  s_net_cur = 0;

  btn_event_t evt_none ={
    .button = BTN_NONE,
    .type = BTN_EVENT_PRESS,
  };
  menu_push(ctx, menu_main_handler);
  menu_dispatch(ctx, &evt_none);
}

bool menu_dispatch(menu_ctx_t *ctx, btn_event_t *btn_ev) {
  if (ctx->top < 0)
    return false;
  bool pop = false;
  int last_top = ctx->top;
  pop = ctx->stack[ctx->top](ctx,btn_ev);
  
  if(pop){
    menu_pop(ctx);
  }
  
  if (ctx->top < 0)
    return false;

  btn_event_t evt_none ={
    .button = BTN_NONE,
    .type = BTN_EVENT_PRESS,
  };
  
  if(last_top != ctx->top){
    ctx->stack[ctx->top](ctx,&evt_none);
  }

  return true;
}
