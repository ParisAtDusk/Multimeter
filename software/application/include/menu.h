// menu.h
#pragma once
#include "io.h"

#define MENU_STACK_DEPTH 5

typedef struct menu_ctx_s menu_ctx_t;
typedef bool (*menu_handler_fn)(menu_ctx_t *ctx, btn_event_t *btn_ev);

typedef struct menu_ctx_s {
  menu_handler_fn stack[MENU_STACK_DEPTH];
  int top;
} menu_ctx_t;

void menu_enter(menu_ctx_t *ctx);
bool menu_dispatch(menu_ctx_t *ctx, btn_event_t *btn_ev);
