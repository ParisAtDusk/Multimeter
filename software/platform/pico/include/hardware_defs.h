#pragma once

/* ---- I2C ---- */
#define HW_I2C_INST i2c1
#define HW_I2C_SCL 27u
#define HW_I2C_SDA 26u

#define HW_PCF8574_ADDR 0x24
#define HW_TCA9535_ADDR 0x20

/* ---- EXPANDERS ----  */

#define PCF_LED_0 0
#define PCF_LED_1 1
#define PCF_LED_2 2
#define PCF_LED_3 3
#define PCF_LED_4 4
#define PCF_LED_5 5
#define PCF_LED_6 6
#define PCF_LED_7 7

#define TCA_BTN_1 0
#define TCA_BTN_2 1
#define TCA_BTN_3 2
#define TCA_BTN_4 3
#define TCA_BTN_5 4
#define TCA_BTN_6 5
#define TCA_BTN_7 6
#define TCA_BTN_8 7
#define TCA_BTN_9 8  /* P10 */
#define TCA_BTN_10 9 /* P11 */

#define TCA_LED_0 14 /* P16 */
#define TCA_LED_1 15

#define TCA_PORT(x) ((x) >> 3)
#define TCA_PIN(x) ((x) & 0x07)

#define LED_COUNT 10 /* 8x PCF + 2x TCA */
#define BTN_COUNT 10

/* ---- SPI ---- */

#define PIN_SCK 2u
#define PIN_MOSI 3u
#define PIN_CS 5u
#define SPI_INST 0u
#define SPI_CLOCK 8000000u
