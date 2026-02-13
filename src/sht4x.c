/*
 * Copyright (c) 2025, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-02-13     Uma          first version
 * 2025-02-13     Uma          precision select, heater, mutex, EMA,
 *                             dew-point, absolute humidity, stats
 */

#include "sht4x.h"
#include <math.h>

#define DBG_TAG "sht4x"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* ===================================================================
 *  Internal: CRC-8 (Sensirion standard, poly 0x31, init 0xFF)
 * =================================================================== */
static rt_uint8_t sht4x_crc8(const rt_uint8_t *data, rt_size_t len)
{
    rt_uint8_t crc = SHT4X_CRC8_INIT;
    while (len--)
    {
        crc ^= *data++;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x80) ? ((crc << 1) ^ SHT4X_CRC8_POLYNOMIAL)
                               : (crc << 1);
    }
    return crc;
}

/* ===================================================================
 *  Internal: I2C transport
 * =================================================================== */
static rt_err_t sht4x_write_cmd(sht4x_device_t dev, rt_uint8_t cmd)
{
    struct rt_i2c_msg msg;

    msg.addr  = dev->addr;
    msg.flags = RT_I2C_WR;
    msg.len   = 1;
    msg.buf   = &cmd;

    if (rt_i2c_transfer(dev->bus, &msg, 1) != 1)
    {
        LOG_E("i2c wr 0x%02X fail", cmd);
        return -RT_ERROR;
    }
    return RT_EOK;
}

static rt_err_t sht4x_read_words(sht4x_device_t dev,
                                  rt_uint8_t *buf,
                                  rt_size_t word_count)
{
    struct rt_i2c_msg msg;
    rt_size_t nbytes = word_count * 3;  /* 2 data + 1 CRC per word */

    msg.addr  = dev->addr;
    msg.flags = RT_I2C_RD;
    msg.len   = nbytes;
    msg.buf   = buf;

    if (rt_i2c_transfer(dev->bus, &msg, 1) != 1)
    {
        LOG_E("i2c rd %u fail", (unsigned)nbytes);
        return -RT_ERROR;
    }

    for (rt_size_t i = 0; i < word_count; i++)
    {
        const rt_uint8_t *w = &buf[i * 3];
        if (sht4x_crc8(w, 2) != w[2])
        {
            LOG_E("crc err word %u", (unsigned)i);
            return -RT_ERROR;
        }
    }
    return RT_EOK;
}

/* ===================================================================
 *  Internal: raw-tick → physical-unit conversion
 * =================================================================== */
static void sht4x_convert(const rt_uint8_t *raw, float *temp, float *humi)
{
    rt_uint16_t t_ticks  = ((rt_uint16_t)raw[0] << 8) | raw[1];
    rt_uint16_t rh_ticks = ((rt_uint16_t)raw[3] << 8) | raw[4];

    *temp = -45.0f + 175.0f * ((float)t_ticks  / 65535.0f);
    *humi =  -6.0f + 125.0f * ((float)rh_ticks / 65535.0f);

    if (*humi > 100.0f) *humi = 100.0f;
    if (*humi <   0.0f) *humi =   0.0f;
}

/* ===================================================================
 *  Internal: EMA update
 * =================================================================== */
static void sht4x_ema_update(sht4x_device_t dev, float temp, float humi)
{
    const float alpha = (float)PKG_SHT4X_EMA_ALPHA / 100.0f;

    if (!dev->ema_primed)
    {
        dev->ema_temp   = temp;
        dev->ema_humi   = humi;
        dev->ema_primed = RT_TRUE;
    }
    else
    {
        dev->ema_temp = alpha * temp + (1.0f - alpha) * dev->ema_temp;
        dev->ema_humi = alpha * humi + (1.0f - alpha) * dev->ema_humi;
    }
}

/* ===================================================================
 *  Internal: precision → command + delay lookup
 * =================================================================== */
static void sht4x_precision_cfg(enum sht4x_precision p,
                                 rt_uint8_t *cmd, rt_uint32_t *delay_ms)
{
    switch (p)
    {
    case SHT4X_PRECISION_MEDIUM:
        *cmd      = SHT4X_CMD_MEAS_MED;
        *delay_ms = SHT4X_MEAS_DURATION_MED_MS;
        break;
    case SHT4X_PRECISION_LOW:
        *cmd      = SHT4X_CMD_MEAS_LOW;
        *delay_ms = SHT4X_MEAS_DURATION_LOW_MS;
        break;
    default:                    /* HIGH */
        *cmd      = SHT4X_CMD_MEAS_HIGH;
        *delay_ms = SHT4X_MEAS_DURATION_HIGH_MS;
        break;
    }
}

/* ===================================================================
 *  Internal: heater command lookup
 * =================================================================== */
static rt_uint8_t sht4x_heater_cmd(enum sht4x_heater_power pwr,
                                    enum sht4x_heater_duration dur)
{
    static const rt_uint8_t lut[3][2] =
    {
        /* 1000 ms          100 ms      */
        { SHT4X_CMD_HEAT_200_1000, SHT4X_CMD_HEAT_200_100 },  /* 200 mW */
        { SHT4X_CMD_HEAT_110_1000, SHT4X_CMD_HEAT_110_100 },  /* 110 mW */
        { SHT4X_CMD_HEAT_20_1000,  SHT4X_CMD_HEAT_20_100  },  /*  20 mW */
    };
    return lut[pwr][dur];
}

/* ===================================================================
 *  Public: Lifecycle
 * =================================================================== */
sht4x_device_t sht4x_init(const char *bus_name, rt_uint8_t addr)
{
    sht4x_device_t dev;
    rt_uint32_t serial;

    RT_ASSERT(bus_name);

    dev = (sht4x_device_t)rt_calloc(1, sizeof(struct sht4x_device));
    if (dev == RT_NULL)
    {
        LOG_E("alloc fail");
        return RT_NULL;
    }

    dev->bus = (struct rt_i2c_bus_device *)rt_device_find(bus_name);
    if (dev->bus == RT_NULL)
    {
        LOG_E("bus \"%s\" not found", bus_name);
        rt_free(dev);
        return RT_NULL;
    }

    dev->addr = addr;
    rt_mutex_init(&dev->lock, "sht4x", RT_IPC_FLAG_PRIO);

    /* probe: verify sensor is on bus by reading serial */
    if (sht4x_read_serial(dev, &serial) == RT_EOK)
    {
        LOG_I("online @ \"%s\":0x%02X  serial 0x%08X", bus_name, addr, serial);
    }
    else
    {
        LOG_E("probe fail @ \"%s\":0x%02X", bus_name, addr);
        rt_mutex_detach(&dev->lock);
        rt_free(dev);
        return RT_NULL;
    }

    return dev;
}

void sht4x_deinit(sht4x_device_t dev)
{
    if (dev == RT_NULL)
        return;
    rt_mutex_detach(&dev->lock);
    rt_free(dev);
}

/* ===================================================================
 *  Public: Measurement
 * =================================================================== */
rt_err_t sht4x_measure(sht4x_device_t dev,
                        enum sht4x_precision precision,
                        float *temp, float *humi)
{
    rt_err_t     ret;
    rt_uint8_t   cmd;
    rt_uint32_t  delay_ms;
    rt_uint8_t   raw[6];

    if (dev == RT_NULL || temp == RT_NULL || humi == RT_NULL)
        return -RT_EINVAL;

    sht4x_precision_cfg(precision, &cmd, &delay_ms);

    rt_mutex_take(&dev->lock, RT_WAITING_FOREVER);

    ret = sht4x_write_cmd(dev, cmd);
    if (ret != RT_EOK)
        goto unlock;

    rt_thread_mdelay(delay_ms);

    ret = sht4x_read_words(dev, raw, 2);
    if (ret != RT_EOK)
    {
        dev->err_count++;
        goto unlock;
    }

    sht4x_convert(raw, temp, humi);
    sht4x_ema_update(dev, *temp, *humi);
    dev->meas_count++;

unlock:
    rt_mutex_release(&dev->lock);
    return ret;
}

rt_err_t sht4x_get_filtered(sht4x_device_t dev, float *temp, float *humi)
{
    if (dev == RT_NULL || temp == RT_NULL || humi == RT_NULL)
        return -RT_EINVAL;

    rt_mutex_take(&dev->lock, RT_WAITING_FOREVER);

    if (!dev->ema_primed)
    {
        rt_mutex_release(&dev->lock);
        return -RT_EEMPTY;
    }

    *temp = dev->ema_temp;
    *humi = dev->ema_humi;

    rt_mutex_release(&dev->lock);
    return RT_EOK;
}

/* ===================================================================
 *  Public: Serial number
 * =================================================================== */
rt_err_t sht4x_read_serial(sht4x_device_t dev, rt_uint32_t *serial)
{
    rt_err_t   ret;
    rt_uint8_t raw[6];

    if (dev == RT_NULL || serial == RT_NULL)
        return -RT_EINVAL;

    rt_mutex_take(&dev->lock, RT_WAITING_FOREVER);

    ret = sht4x_write_cmd(dev, SHT4X_CMD_READ_SERIAL);
    if (ret != RT_EOK)
        goto unlock;

    rt_thread_mdelay(1);

    ret = sht4x_read_words(dev, raw, 2);
    if (ret != RT_EOK)
        goto unlock;

    *serial = ((rt_uint32_t)raw[0] << 24) |
              ((rt_uint32_t)raw[1] << 16) |
              ((rt_uint32_t)raw[3] <<  8) |
               (rt_uint32_t)raw[4];

unlock:
    rt_mutex_release(&dev->lock);
    return ret;
}

/* ===================================================================
 *  Public: Soft reset
 * =================================================================== */
rt_err_t sht4x_soft_reset(sht4x_device_t dev)
{
    rt_err_t ret;

    if (dev == RT_NULL)
        return -RT_EINVAL;

    rt_mutex_take(&dev->lock, RT_WAITING_FOREVER);

    ret = sht4x_write_cmd(dev, SHT4X_CMD_SOFT_RESET);
    if (ret == RT_EOK)
        rt_thread_mdelay(SHT4X_SOFT_RESET_DURATION_MS);

    dev->ema_primed = RT_FALSE;     /* filter state is stale after reset */

    rt_mutex_release(&dev->lock);
    return ret;
}

/* ===================================================================
 *  Public: Heater
 * =================================================================== */
rt_err_t sht4x_heater_measure(sht4x_device_t dev,
                               enum sht4x_heater_power power,
                               enum sht4x_heater_duration duration,
                               float *temp, float *humi)
{
    rt_err_t   ret;
    rt_uint8_t cmd;
    rt_uint8_t raw[6];

    if (dev == RT_NULL || temp == RT_NULL || humi == RT_NULL)
        return -RT_EINVAL;

    cmd = sht4x_heater_cmd(power, duration);

    rt_mutex_take(&dev->lock, RT_WAITING_FOREVER);

    ret = sht4x_write_cmd(dev, cmd);
    if (ret != RT_EOK)
        goto unlock;

    rt_thread_mdelay(duration == SHT4X_HEATER_1000MS
                     ? SHT4X_HEATER_LONG_DURATION_MS
                     : SHT4X_HEATER_SHORT_DURATION_MS);

    ret = sht4x_read_words(dev, raw, 2);
    if (ret != RT_EOK)
    {
        dev->err_count++;
        goto unlock;
    }

    sht4x_convert(raw, temp, humi);

unlock:
    rt_mutex_release(&dev->lock);
    return ret;
}

/* ===================================================================
 *  Public: Derived quantities
 * =================================================================== */
float sht4x_calc_dewpoint(float temp_c, float rh)
{
    /*
     * Magnus formula with ITS-90 coefficients
     *   a = 17.62, b = 243.12 (valid −45 … +60 °C)
     */
    const float a = 17.62f;
    const float b = 243.12f;
    float gamma;

    if (rh < 0.01f) rh = 0.01f;        /* avoid log(0)              */

    gamma = (a * temp_c) / (b + temp_c) + logf(rh / 100.0f);
    return (b * gamma) / (a - gamma);
}

float sht4x_calc_absolute_humidity(float temp_c, float rh)
{
    /*
     * AH (g/m³) = 216.7 * (rh / 100 * 6.112 * exp(17.62 * T / (243.12 + T)))
     *             / (273.15 + T)
     *
     * Reference: Sensirion Application Note "Humidity at a Glance"
     */
    float t_k = 273.15f + temp_c;
    float ew  = 6.112f * expf(17.62f * temp_c / (243.12f + temp_c));
    return 216.7f * (rh / 100.0f * ew) / t_k;
}

/* ===================================================================
 *  Public: Diagnostics
 * =================================================================== */
void sht4x_get_stats(sht4x_device_t dev,
                      rt_uint32_t *meas_count,
                      rt_uint32_t *err_count)
{
    if (dev == RT_NULL)
        return;

    rt_mutex_take(&dev->lock, RT_WAITING_FOREVER);
    if (meas_count) *meas_count = dev->meas_count;
    if (err_count)  *err_count  = dev->err_count;
    rt_mutex_release(&dev->lock);
}
