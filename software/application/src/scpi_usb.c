#include "scpi_transport.h"

size_t platform_scpi_send_usb(const char *data, size_t len) {
  (void)data;
  (void)len;
  // TODO: tud_cdc_n_write(SCPI_CDC_ITF, data, len);
  //       tud_cdc_n_write_flush(SCPI_CDC_ITF);
  return 0;
}
