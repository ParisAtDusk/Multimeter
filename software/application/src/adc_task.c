#include "io.h"
#include "platform.h"
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

static SemaphoreHandle_t s_drdy_sem;

static void drdy_isr(uint gpio, uint32_t events) {
  (void)gpio;
  (void)events;
  platform_adc_drdy_irq_disable();
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(s_drdy_sem, &woken);
  portYIELD_FROM_ISR(woken);
}

void vTaskADC(void *arg) {
  (void)arg;
  s_drdy_sem = xSemaphoreCreateBinary();

  io_spi_acquire();
  platform_adc_drdy_listen();
  platform_adc_drdy_irq_enable(drdy_isr);
  io_spi_release();

  for (;;) {
    xSemaphoreTake(s_drdy_sem, portMAX_DELAY);

    io_spi_acquire();
    platform_adc_drdy_stop_listen();
    int32_t raw = platform_adc_read_raw();
    io_spi_release();

    QueueHandle_t q = io_get_adc_queue();
    if (uxQueueSpacesAvailable(q) == 0) {
      int32_t discard;
      xQueueReceive(q, &discard, 0);
    }
    xQueueSend(q, &raw, 0);

    io_spi_acquire();
    platform_adc_drdy_listen();
    platform_adc_drdy_irq_enable(drdy_isr);
    io_spi_release();
  }
}
