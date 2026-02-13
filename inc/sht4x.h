/*
 * Copyright (c) 2025, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-02-13     Uma          first version
 * 2025-02-13     Uma          add precision select, heater, mutex,
 *                             dew-point, EMA filter, shell commands
 */

#ifndef __SHT4X_H__
#define __SHT4X_H__

#include <rtthread.h>
#include <rtdevice.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ===================================================================
 *  I2C addresses
 * =================================================================== */
#define SHT4X_ADDR_A            0x44    /* SHT40-AD1B / SHT41 / SHT45 */
#define SHT4X_ADDR_B            0x45    /* SHT40-BD1B                  */

/* ===================================================================
 *  Command set (Sensirion SHT4x datasheet, Table 4)
 * =================================================================== */
#define SHT4X_CMD_MEAS_HIGH     0xFD
#define SHT4X_CMD_MEAS_MED      0xF6
#define SHT4X_CMD_MEAS_LOW      0xE0
#define SHT4X_CMD_READ_SERIAL   0x89
#define SHT4X_CMD_SOFT_RESET    0x94

/* Heater commands – power (mW) / duration (ms) */
#define SHT4X_CMD_HEAT_200_1000 0x39
#define SHT4X_CMD_HEAT_200_100  0x32
#define SHT4X_CMD_HEAT_110_1000 0x2F
#define SHT4X_CMD_HEAT_110_100  0x24
#define SHT4X_CMD_HEAT_20_1000  0x1E
#define SHT4X_CMD_HEAT_20_100   0x15

/* ===================================================================
 *  Timing constants (from datasheet maximum values)
 * =================================================================== */
#define SHT4X_MEAS_DURATION_HIGH_MS     9
#define SHT4X_MEAS_DURATION_MED_MS      5
#define SHT4X_MEAS_DURATION_LOW_MS      2
#define SHT4X_SOFT_RESET_DURATION_MS    1
#define SHT4X_HEATER_LONG_DURATION_MS   1100    /* 1 s + margin          */
#define SHT4X_HEATER_SHORT_DURATION_MS  120     /* 0.1 s + margin        */

/* CRC-8 parameters (common across all Sensirion sensors) */
#define SHT4X_CRC8_POLYNOMIAL  0x31
#define SHT4X_CRC8_INIT        0xFF

/* ===================================================================
 *  Kconfig-driven defaults (overridable from menuconfig)
 * =================================================================== */
#ifndef PKG_SHT4X_I2C_BUS
#define PKG_SHT4X_I2C_BUS      "i2c1"
#endif
#ifndef PKG_SHT4X_I2C_ADDR
#define PKG_SHT4X_I2C_ADDR     SHT4X_ADDR_A
#endif
#ifndef PKG_SHT4X_EMA_ALPHA
#define PKG_SHT4X_EMA_ALPHA    30      /* 0-100, higher = more weight on new sample */
#endif

/* ===================================================================
 *  Enumerations
 * =================================================================== */

/** Measurement precision / repeatability */
enum sht4x_precision
{
    SHT4X_PRECISION_HIGH = 0,           /* ±0.2 °C / ±1.8 %RH       */
    SHT4X_PRECISION_MEDIUM,             /* ±0.4 °C / ±2.5 %RH       */
    SHT4X_PRECISION_LOW,                /* ±0.8 °C / ±3.5 %RH       */
};

/** Heater power level */
enum sht4x_heater_power
{
    SHT4X_HEATER_200MW = 0,
    SHT4X_HEATER_110MW,
    SHT4X_HEATER_20MW,
};

/** Heater pulse duration */
enum sht4x_heater_duration
{
    SHT4X_HEATER_1000MS = 0,            /* 1.0 second                */
    SHT4X_HEATER_100MS,                  /* 0.1 second                */
};

/* ===================================================================
 *  Device handle
 * =================================================================== */

/** Per-instance driver state */
struct sht4x_device
{
    struct rt_i2c_bus_device *bus;
    rt_uint8_t                addr;
    struct rt_mutex           lock;      /* serialises bus access     */

    /* exponential moving average filter state */
    rt_bool_t                 ema_primed;
    float                     ema_temp;
    float                     ema_humi;

    /* bookkeeping */
    rt_uint32_t               meas_count;
    rt_uint32_t               err_count;
};
typedef struct sht4x_device *sht4x_device_t;

/* ===================================================================
 *  Core API
 * =================================================================== */

/**
 * @brief  Allocate, initialise, and probe a SHT4x sensor.
 *
 * Creates the bus mutex and verifies that the sensor responds by reading
 * its serial number.
 *
 * @param  bus_name  registered I2C bus name, e.g. "i2c1"
 * @param  addr      7-bit I2C address (SHT4X_ADDR_A or SHT4X_ADDR_B)
 *
 * @return device handle, or RT_NULL on failure
 */
sht4x_device_t sht4x_init(const char *bus_name, rt_uint8_t addr);

/**
 * @brief  Free device handle and release the mutex.
 */
void sht4x_deinit(sht4x_device_t dev);

/**
 * @brief  Single-shot measurement at the specified precision.
 *
 * Thread-safe.  The result is also fed through the internal EMA filter;
 * call sht4x_get_filtered() to retrieve smoothed values.
 *
 * @param  dev        device handle
 * @param  precision  SHT4X_PRECISION_HIGH / _MEDIUM / _LOW
 * @param  temp       [out] temperature in °C
 * @param  humi       [out] relative humidity in %RH, clamped [0, 100]
 *
 * @return RT_EOK on success, -RT_ERROR on bus/CRC failure,
 *         -RT_EINVAL on bad arguments
 */
rt_err_t sht4x_measure(sht4x_device_t dev,
                        enum sht4x_precision precision,
                        float *temp, float *humi);

/**
 * @brief  Read EMA-filtered temperature and humidity.
 *
 * Returns the exponential-moving-average of all previous sht4x_measure()
 * calls.  Alpha is set via PKG_SHT4X_EMA_ALPHA (Kconfig or compile-time).
 *
 * @return -RT_EEMPTY if no measurement has been taken yet
 */
rt_err_t sht4x_get_filtered(sht4x_device_t dev, float *temp, float *humi);

/**
 * @brief  Read the factory-programmed 32-bit serial number.
 */
rt_err_t sht4x_read_serial(sht4x_device_t dev, rt_uint32_t *serial);

/**
 * @brief  Software reset (1 ms recovery time).
 */
rt_err_t sht4x_soft_reset(sht4x_device_t dev);

/* ===================================================================
 *  Heater API
 * =================================================================== */

/**
 * @brief  Activate the on-chip heater and read T/RH during the pulse.
 *
 * The heater helps evaporate condensation and can be used as a self-test.
 * The function blocks for the full heater duration + measurement time.
 *
 * @param  dev       device handle
 * @param  power     SHT4X_HEATER_200MW / _110MW / _20MW
 * @param  duration  SHT4X_HEATER_1000MS / _100MS
 * @param  temp      [out] temperature during heat pulse (°C)
 * @param  humi      [out] humidity during heat pulse (%RH)
 */
rt_err_t sht4x_heater_measure(sht4x_device_t dev,
                               enum sht4x_heater_power power,
                               enum sht4x_heater_duration duration,
                               float *temp, float *humi);

/* ===================================================================
 *  Derived quantities
 * =================================================================== */

/**
 * @brief  Compute dew-point temperature from T and RH.
 *
 * Uses the Magnus formula (ITS-90 coefficients).
 *
 * @param  temp_c   temperature in °C
 * @param  rh       relative humidity in %RH
 *
 * @return dew-point temperature in °C
 */
float sht4x_calc_dewpoint(float temp_c, float rh);

/**
 * @brief  Compute absolute humidity from T and RH.
 *
 * @param  temp_c   temperature in °C
 * @param  rh       relative humidity in %RH
 *
 * @return absolute humidity in g/m³
 */
float sht4x_calc_absolute_humidity(float temp_c, float rh);

/* ===================================================================
 *  Diagnostics
 * =================================================================== */

/**
 * @brief  Return lifetime measurement and error counters.
 */
void sht4x_get_stats(sht4x_device_t dev,
                      rt_uint32_t *meas_count,
                      rt_uint32_t *err_count);

#ifdef __cplusplus
}
#endif

#endif /* __SHT4X_H__ */
