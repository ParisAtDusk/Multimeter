#pragma once

// clang-format off

/* ---- I2C ---- */
#define HW_I2C_INST         i2c1
#define HW_I2C_DEVS         2     // 2 I2C devices
#define HW_I2C_SCL          27u
#define HW_I2C_SDA          26u

#define HW_PCF8574_ADDR     0x24
#define HW_TCA9535_ADDR     0x20

/* ---- EXPANDERS ----  */

#define PCF_LED_0           0
#define PCF_LED_1           1
#define PCF_LED_2           2
#define PCF_LED_3           3
#define PCF_LED_4           4
#define PCF_LED_5           5
#define PCF_LED_6           6
#define PCF_LED_7           7

#define TCA_BTN_1           0
#define TCA_BTN_2           1
#define TCA_BTN_3           2
#define TCA_BTN_4           3
#define TCA_BTN_5           4
#define TCA_BTN_6           5
#define TCA_BTN_7           6
#define TCA_BTN_8           7
#define TCA_BTN_9           8  /* P10 */
#define TCA_BTN_10          9 /* P11 */

#define TCA_LED_0           14 /* P16 */
#define TCA_LED_1           15

#define TCA_PORT(x)         ((x) >> 3)
#define TCA_PIN(x)          ((x) & 0x07)


/* ---- SPI ---- */

#define EXT_PIN_SCK         14u
#define EXT_PIN_MOSI        15u
#define EXT_PIN_MISO        12u
#define EXT_PIN_DISP_CS     11u
#define EXT_SPI_ADC_CS      13u
#define EXT_SPI_INST        1u
#define EXT_SPI_CLOCK       4000000u

/* ----- BIPOLAR RELAYS ------ */
#define REL_ATT_300x_PIN      0u
#define REL_ATT_10x_PIN       1u
#define REL_ATT_4x_PIN        2u
#define REL_ATT_1x_PIN        3u
#define REL_SHUNT_10k1_PIN    5u
#define REL_SHUNT_100R_PIN    6u

#define EN_CURR_SOURCE_PIN    4u
#define BUZZER_PIN            7u

#define ADC_GPIO_CURR_SEL_A0            3u
#define ADC_GPIO_CURR_SEL_A1            2u
#define ADC_GPIO_TRMS_SOURCE_SEL_PIN    1u
#define ADC_GPIO_10X_INPUT_GAIN         0u

