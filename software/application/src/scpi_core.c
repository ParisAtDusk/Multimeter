#include "scpi_core.h"
#include "hal.h"
#include "scpi/scpi.h"
#include "scpi/units.h"
#include "scpi_commands.h"

#define IDN_1 "Multimeter"
#define IDN_2 "PROTO_HW_1.0"
#define IDN_3 "SN001"
#define IDN_4 "1.0"

static size_t scpi_write(scpi_t *ctx, const char *data, size_t len) {
  LOG("SCPI write: '%.*s'\n", (int)len, data);
  scpi_transport_t *t = (scpi_transport_t *)ctx->user_context;
  if (!t)
    return 0;
  switch (t->type) {
  case SCPI_TRANSPORT_ETHERNET:
    return platform_scpi_send_eth(data, len);
  case SCPI_TRANSPORT_USB:
    return platform_scpi_send_usb(data, len);
  default:
    return 0;
  }
}

static int scpi_error(scpi_t *ctx, int_fast16_t err) {
  (void)ctx;
  LOG("[SCPI ERROR] %d\n", (int)err);
  return SCPI_RES_OK;
}

static scpi_interface_t scpi_iface = {
    .write = scpi_write,
    .error = scpi_error,
    .reset = NULL,
};

// — ethernet context —
static scpi_transport_t s_eth_transport = {.type = SCPI_TRANSPORT_ETHERNET};
static char s_eth_buf[256];
static scpi_error_t s_eth_err_queue[16];
scpi_t scpi_ctx_eth;

// — usb context —
static scpi_transport_t s_usb_transport = {.type = SCPI_TRANSPORT_USB};
static char s_usb_buf[256];
static scpi_error_t s_usb_err_queue[16];
scpi_t scpi_ctx_usb;

void scpi_core_init(void) {
  LOG("scpi_core_init called\n");
  SCPI_Init(&scpi_ctx_eth, scpi_commands, &scpi_iface, scpi_units_def, IDN_1,
            IDN_2, IDN_3, IDN_4, s_eth_buf, sizeof(s_eth_buf), s_eth_err_queue,
            16);
  scpi_ctx_eth.user_context = &s_eth_transport;

  SCPI_Init(&scpi_ctx_usb, scpi_commands, &scpi_iface, scpi_units_def, IDN_1,
            IDN_2, IDN_3, IDN_4, s_usb_buf, sizeof(s_usb_buf), s_usb_err_queue,
            16);
  scpi_ctx_usb.user_context = &s_usb_transport;
}
