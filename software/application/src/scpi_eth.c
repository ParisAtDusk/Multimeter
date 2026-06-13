// #include "scpi_eth.h"
#include "hal.h"
#include "scpi_core.h"
#include "socket.h"

#define SCPI_SOCKET 5
#define SCPI_PORT 5025

static uint8_t s_rx_buf[256];

void scpi_eth_loop(void) {
  uint8_t sr = getSn_SR(SCPI_SOCKET);
  static uint8_t s_last_sr = 0xFF;
  if (sr != s_last_sr) {
    LOG("SCPI socket state: 0x%02x\n", sr);
    s_last_sr = sr;
  }
  uint8_t sock = SCPI_SOCKET;
  switch (getSn_SR(sock)) {
  case SOCK_CLOSED:
    socket(sock, Sn_MR_TCP, SCPI_PORT, 0);
    break;
  case SOCK_INIT:
    listen(sock);
    break;
  case SOCK_ESTABLISHED: {
    int32_t len = getSn_RX_RSR(sock);
    if (len <= 0)
      break;
    if (len > (int32_t)sizeof(s_rx_buf) - 1)
      len = sizeof(s_rx_buf) - 1;
    len = recv(sock, s_rx_buf, len);
    if (len <= 0)
      break;
    s_rx_buf[len] = '\0';
    SCPI_Input(&scpi_ctx_eth, (char *)s_rx_buf, len);
    break;
  }
  case SOCK_CLOSE_WAIT:
    disconnect(sock);
    break;
  default:
    break;
  }
}

size_t platform_scpi_send_eth(const char *data, size_t len) {
  if (getSn_SR(SCPI_SOCKET) != SOCK_ESTABLISHED)
    return 0;
  return (size_t)send(SCPI_SOCKET, (uint8_t *)data, len);
}
