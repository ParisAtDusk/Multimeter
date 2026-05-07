#ifndef HAL_H
#define HAL_H

#include <stdint.h>
#include <stdbool.h>


#define BUTTON_COUNT 10

typedef enum {
    BTN_EVENT_PRESS,
    BTN_EVENT_LONG_PRESS,
} btn_event_type_t;

typedef struct {
    size_t          button;   /* 0-based: 0=BTN1, 1=BTN2, etc. */
    btn_event_type_t type;
} btn_event_t;

void platform_buttons_init(void);
bool platform_buttons_get_event(btn_event_t *event);
void scan_buttons(void);
  
void platform_init(void);

void platform_log(const char *fmt, ...);
void platform_debug(const char *fmt, ...);
void platform_display_printf(const char *fmt, ...);

bool platform_scpi_receive(char *buf, size_t len, uint32_t timeout_ms);


#ifdef NDEBUG
  #define DEBUG(...) ((void)0)
#else
  #define DEBUG(...)         platform_debug(__VA_ARGS__)
#endif

#define LOG(...)           platform_log(__VA_ARGS__)
#define DISPLAY(...)       platform_display_printf(__VA_ARGS__)

#endif
