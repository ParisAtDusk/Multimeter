// menu.h
#pragma once
#include "io.h"
#include "storage.h"
#include <stddef.h>

#define MENU_STACK_DEPTH 5
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

typedef struct menu_ctx_s menu_ctx_t;
typedef bool (*menu_handler_fn)(menu_ctx_t *ctx, btn_event_t *btn_ev);

typedef struct menu_ctx_s {
  menu_handler_fn stack[MENU_STACK_DEPTH];
  int top;
  union {
    struct {
      size_t type;
      size_t range;
    } cal;
  } sel;
  double *edit_double;
  uint32_t *edit_integer;
  net_config_t *local_net_cfg;
} menu_ctx_t;

void menu_enter(menu_ctx_t *ctx);
bool menu_dispatch(menu_ctx_t *ctx, btn_event_t *btn_ev);
