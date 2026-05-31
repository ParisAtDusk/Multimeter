/**
 * @file  ad7175_regs.h
 * @brief AD7175-8 register map, bit-field macros, and default init table.
 *
 * Ported from Analog Devices reference driver and extended with all
 * register addresses present in the AD7175-8 datasheet (Rev. 0).
 *
 * Bugs fixed vs. original:
 *   - ADC_MODE_REG_CLKSEL macro had a stray ')' in the original.
 *   - STATUS_REG_RDY polarity: RDY goes LOW when data is ready;
 *     the original tested for != 0 which is correct only after the
 *     bit is re-read from the register (the register bit mirrors the
 *     pin state: 0 = new data, 1 = awaiting).  Kept as-is but clearly
 *     documented.
 */

#ifndef AD7175_REGS_H
#define AD7175_REGS_H

#include <stddef.h>
#include <stdint.h>

/* ── Register structure ─────────────────────────────────────────────────── */

/** Single register descriptor used throughout the driver. */
typedef struct {
  uint8_t addr;  /**< 6-bit register address (RA[5:0] in the comms byte) */
  int32_t value; /**< Cached register value (sign-extended for data reg) */
  uint8_t size;  /**< Register width in bytes (1, 2, or 3)               */
} ad7175_reg_t;

/* ── Symbolic indices into ad7175_regs[] ────────────────────────────────── */

typedef enum {
  /* Core */
  REG_STATUS = 0,
  REG_ADC_MODE,
  REG_INTF_MODE,
  REG_DATA,
  REG_GPIOCON,
  REG_ID,

  /* Channel map (CH0–CH3 exposed; CH4–CH15 can be added) */
  REG_CH0,
  REG_CH1,
  REG_CH2,
  REG_CH3,

  /* Setup configuration (SETUPCON0–SETUPCON3) */
  REG_SETUPCON0,
  REG_SETUPCON1,
  REG_SETUPCON2,
  REG_SETUPCON3,

  /* Filter configuration (FILTCON0–FILTCON3) */
  REG_FILTCON0,
  REG_FILTCON1,
  REG_FILTCON2,
  REG_FILTCON3,

  /* Offset registers (read/write, 24-bit) */
  REG_OFFSET0,
  REG_OFFSET1,
  REG_OFFSET2,
  REG_OFFSET3,

  /* Gain registers (factory calibrated, 24-bit) */
  REG_GAIN0,
  REG_GAIN1,
  REG_GAIN2,
  REG_GAIN3,

  AD7175_REG_COUNT
} ad7175_reg_idx_t;

/* ── Default register table ─────────────────────────────────────────────── */
/*
 * Populated only when AD7175_INIT is defined (done once in ad7175.c).
 * All other translation units get the extern declaration.
 *
 * Initial values match power-on defaults from the datasheet unless noted.
 * Adjust channel-map and filter entries for your application.
 */
#ifdef AD7175_INIT

ad7175_reg_t ad7175_regs[AD7175_REG_COUNT] = {
    /* addr   value     size */
    {0x00, 0x00, 1},     /* REG_STATUS   – read-only, reset = 0x80 */
    {0x01, 0x0000, 2},   /* REG_ADC_MODE – continuous conv, int osc */
    {0x02, 0x0000, 2},   /* REG_INTF_MODE – CRC off, 24-bit data    */
    {0x04, 0x000000, 3}, /* REG_DATA     – read-only                */
    {0x06, 0x0000, 2},   /* REG_GPIOCON  – default                  */
    {0x07, 0x0000, 2},   /* REG_ID       – read-only, expect 0x3CDx */

    /* CH0: enabled, setup 0, AIN0(+) / AIN1(-)  → 0x8004  */
    /* Bit15=CH_EN, bits[14:12]=SETUP_SEL=000,              */
    /* AINPOS[4:0]=00000 (AIN0), AINNEG[4:0]=00001 (AIN1)  */
    {0x10, 0x8001, 2}, /* REG_CH0  – CH_EN, AIN0+/AIN1- (default)*/
    {0x11, 0x0001, 2}, /* REG_CH1  – disabled                     */
    {0x12, 0x0001, 2}, /* REG_CH2  – disabled                     */
    {0x13, 0x0001, 2}, /* REG_CH3  – disabled                     */

    /* SETUPCON: bipolar, AIN bufs enabled, internal 2.5 V ref → 0x1320  */
    {0x20, 0x1320, 2}, /* REG_SETUPCON0 */
    {0x21, 0x1320, 2}, /* REG_SETUPCON1 */
    {0x22, 0x1320, 2}, /* REG_SETUPCON2 */
    {0x23, 0x1320, 2}, /* REG_SETUPCON3 */

    /* FILTCON: sinc5+sinc1, ODR=0x0A (1 kSPS) → 0x020A               */
    /* bits[6:5]=ORDER=00 (sinc5+sinc1), bits[4:0]=ODR=0x0A (1000 SPS) */
    {0x28, 0x020A, 2}, /* REG_FILTCON0 */
    {0x29, 0x0200, 2}, /* REG_FILTCON1 */
    {0x2A, 0x0200, 2}, /* REG_FILTCON2 */
    {0x2B, 0x0200, 2}, /* REG_FILTCON3 */

    /* Offset registers – default 0x800000 (mid-scale, no offset) */
    {0x30, 0x800000, 3}, /* REG_OFFSET0 */
    {0x31, 0x800000, 3}, /* REG_OFFSET1 */
    {0x32, 0x800000, 3}, /* REG_OFFSET2 */
    {0x33, 0x800000, 3}, /* REG_OFFSET3 */

    /* Gain registers – factory calibrated; 0 means "do not write" */
    {0x38, 0, 3}, /* REG_GAIN0 */
    {0x39, 0, 3}, /* REG_GAIN1 */
    {0x3A, 0, 3}, /* REG_GAIN2 */
    {0x3B, 0, 3}, /* REG_GAIN3 */
};

#else
extern ad7175_reg_t ad7175_regs[AD7175_REG_COUNT];
#endif /* AD7175_INIT */

/* ── Hardware constants ──────────────────────────────────────────────────── */

#define AD7175_ID_VALUE 0x3CD0u /**< Expected ID[15:4] from ID reg */
#define AD7175_ID_MASK 0xFFF0u  /**< Mask off revision nibble       */

#define AD7175_CRC_POLYNOMIAL 0x07u /**< x^8 + x^2 + x + 1 (MSB-first) */
#define AD7175_CRC_CHECK_CODE 0xF3u /**< CRC of [cmd + data + crc] == this */

/* ── Communications register ─────────────────────────────────────────────── */

#define COMM_WEN (0u << 7) /**< Must be 0 to enable comms */
#define COMM_WR (0u << 6)  /**< Write operation           */
#define COMM_RD (1u << 6)  /**< Read operation            */

/* ── Status register (addr 0x00, read-only) ─────────────────────────────── */

/** RDY: 0 = new conversion available, 1 = awaiting conversion */
#define STATUS_RDY (1u << 7)
#define STATUS_ADC_ERR (1u << 6)
#define STATUS_CRC_ERR (1u << 5)
#define STATUS_REG_ERR (1u << 4)
#define STATUS_CH_MASK (0x0Fu)

/* ── ADC Mode register (addr 0x01) ──────────────────────────────────────── */

#define ADCMODE_REF_EN (1u << 15)
#define ADCMODE_HIDE_DELAY (1u << 14)
#define ADCMODE_SING_CYC (1u << 13)
#define ADCMODE_DELAY(x) (((x) & 0x7u) << 8)
#define ADCMODE_MODE(x) (((x) & 0x7u) << 4)
#define ADCMODE_CLKSEL(x) (((x) & 0x3u) << 2)

/** ADC Mode values for ADCMODE_MODE() */
typedef enum {
  ADCMODE_CONTINUOUS = 0x0,
  ADCMODE_SINGLE = 0x1,
  ADCMODE_STANDBY = 0x2,
  ADCMODE_POWERDOWN = 0x3,
  ADCMODE_CAL_INT_OFF = 0x4, /**< Internal offset calibration  */
  ADCMODE_CAL_SYS_OFF = 0x6, /**< System  offset calibration   */
  ADCMODE_CAL_SYS_FS = 0x7,  /**< System full-scale calibration */
} adcmode_mode_t;

/** Clock source values for ADCMODE_CLKSEL() */
typedef enum {
  ADCMODE_CLK_INT = 0x0,     /**< Internal oscillator (default)           */
  ADCMODE_CLK_INT_OUT = 0x1, /**< Int. osc + output on XTAL2/CLKIO        */
  ADCMODE_CLK_EXT = 0x2,     /**< External clock on XTAL2/CLKIO           */
  ADCMODE_CLK_XTAL = 0x3,    /**< External crystal on XTAL1/XTAL2         */
} adcmode_clk_t;

/* ── Interface Mode register (addr 0x02) ────────────────────────────────── */

#define IFMODE_ALT_SYNC (1u << 12)
#define IFMODE_IOSTRENGTH (1u << 11)
#define IFMODE_DOUT_RESET (1u << 8)
#define IFMODE_CONTREAD (1u << 7)
#define IFMODE_DATA_STAT (1u << 6)
#define IFMODE_REG_CHECK (1u << 5)
#define IFMODE_CRC_EN(x) (((x) & 0x3u) << 2)
#define IFMODE_WL16 (1u << 0)

/** CRC_EN values for IFMODE_CRC_EN() */
typedef enum {
  IFMODE_CRC_DISABLED = 0x0,
  IFMODE_CRC_XOR = 0x1, /**< XOR checksum on reads, CRC on writes  */
  IFMODE_CRC_CRC = 0x2, /**< CRC on both reads and writes           */
} ifmode_crc_t;

/* Helper: true when CRC mode is active */
#define IFMODE_CRC_IS_ENABLED(val)                                             \
  (((val) & IFMODE_CRC_EN(0x3)) == IFMODE_CRC_EN(IFMODE_CRC_CRC))

/* ── GPIO Configuration register (addr 0x06) ────────────────────────────── */

#define GPIOCON_PDSW (1u << 14)
#define GPIOCON_OP_EN2_3 (1u << 13)
#define GPIOCON_MUX_IO (1u << 12)
#define GPIOCON_SYNC_EN (1u << 11)
#define GPIOCON_ERR_EN(x) (((x) & 0x3u) << 9)
#define GPIOCON_ERR_DAT (1u << 8)
#define GPIOCON_GP_DATA3 (1u << 7)
#define GPIOCON_GP_DATA2 (1u << 6)
#define GPIOCON_IP_EN1 (1u << 5)
#define GPIOCON_IP_EN0 (1u << 4)
#define GPIOCON_OP_EN1 (1u << 3)
#define GPIOCON_OP_EN0 (1u << 2)
#define GPIOCON_GP_DATA1 (1u << 1)
#define GPIOCON_GP_DATA0 (1u << 0)

/* ── Channel Map register (0x10–0x1F) ───────────────────────────────────── */

#define CH_EN (1u << 15)
#define CH_SETUP_SEL(x) (((x) & 0x7u) << 12)
#define CH_AINPOS(x) (((x) & 0x1Fu) << 5)
#define CH_AINNEG(x) (((x) & 0x1Fu) << 0)

/** Analog input pin codes for CH_AINPOS() / CH_AINNEG() */
typedef enum {
  AIN0 = 0x00,
  AIN1 = 0x01,
  AIN2 = 0x02,
  AIN3 = 0x03,
  AIN4 = 0x04,
  AIN5 = 0x05,
  AIN6 = 0x06,
  AIN7 = 0x07,
  AIN8 = 0x08,
  AIN9 = 0x09,
  AIN10 = 0x0A,
  AIN11 = 0x0B,
  AIN12 = 0x0C,
  AIN13 = 0x0D,
  AIN14 = 0x0E,
  AIN15 = 0x0F,
  AIN16 = 0x10,
  TEMP_SENSOR_P = 0x11,
  TEMP_SENSOR_N = 0x12,
  AVDD_DIV5_P = 0x13,
  AVDD_DIV5_N = 0x14,
  REF_P = 0x15,
  REF_N = 0x16,
} ad7175_ain_t;

/* ── Setup Configuration register (0x20–0x27) ───────────────────────────── */

#define SETUPCON_BI_UNIPOLAR (1u << 12)
#define SETUPCON_REFBUF_P (1u << 11)
#define SETUPCON_REFBUF_N (1u << 10)
#define SETUPCON_AINBUF_P (1u << 9)
#define SETUPCON_AINBUF_N (1u << 8)
#define SETUPCON_BURNOUT_EN (1u << 7)
#define SETUPCON_REF_SEL(x) (((x) & 0x3u) << 4)

/** Reference source values for SETUPCON_REF_SEL() */
typedef enum {
  REF_EXT1 = 0x0, /**< External reference on REF+/REF-          */
  REF_EXT2 = 0x1, /**< External reference on AIN1/REF2+, AIN0/REF2- */
  REF_INT = 0x2,  /**< Internal 2.5 V reference (default)        */
  REF_AVDD = 0x3, /**< AVDD1-AVSS (diagnostic use)               */
} ad7175_ref_t;

/* ── Filter Configuration register (0x28–0x2F) ──────────────────────────── */

#define FILTCON_SINC3_MAP (1u << 15)
#define FILTCON_ENHFILTEN (1u << 11)
#define FILTCON_ENHFILT(x) (((x) & 0x7u) << 8)
#define FILTCON_ORDER(x) (((x) & 0x3u) << 5)
#define FILTCON_ODR(x) (((x) & 0x1Fu) << 0)

/** Filter order values for FILTCON_ORDER() */
typedef enum {
  FILTER_SINC5_SINC1 = 0x0, /**< Sinc5 + Sinc1 (default)  */
  FILTER_SINC3 = 0x3,       /**< Sinc3                     */
} ad7175_filter_t;

/**
 * Output Data Rate codes for FILTCON_ODR() when using sinc5+sinc1.
 * See datasheet Tables 19–22.
 */
typedef enum {
  ODR_250000 = 0x00,
  ODR_125000 = 0x01,
  ODR_62500 = 0x02,
  ODR_50000 = 0x03,
  ODR_31250 = 0x04,
  ODR_25000 = 0x05,
  ODR_15625 = 0x06,
  ODR_10000 = 0x07,
  ODR_5000 = 0x08,
  ODR_2500 = 0x09,
  ODR_1000 = 0x0A,
  ODR_500 = 0x0B,
  ODR_397_5 = 0x0C,
  ODR_200 = 0x0D,
  ODR_100 = 0x0E,
  ODR_59_92 = 0x0F,
  ODR_49_96 = 0x10,
  ODR_20 = 0x11,
  ODR_16_66 = 0x12,
  ODR_10 = 0x13,
  ODR_5 = 0x14,
} ad7175_odr_t;

#endif /* AD7175_REGS_H */
