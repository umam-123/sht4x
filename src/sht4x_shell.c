/*
 * Copyright (c) 2025, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-02-13     Uma          first version
 *
 * FinSH interactive commands for the SHT4x sensor.
 * Enable via Kconfig: PKG_USING_SHT4X_SHELL
 */

#include <rtthread.h>
#include "sht4x.h"

/* ------------------------------------------------------------------ */
/*  Shared device handle (lazy-init on first command)                   */
/* ------------------------------------------------------------------ */
static sht4x_device_t s_dev = RT_NULL;

static sht4x_device_t sht4x_shell_get_dev(void)
{
    if (s_dev == RT_NULL)
    {
        s_dev = sht4x_init(PKG_SHT4X_I2C_BUS, PKG_SHT4X_I2C_ADDR);
        if (s_dev == RT_NULL)
            rt_kprintf("[sht4x] init failed (%s @ 0x%02X)\n",
                       PKG_SHT4X_I2C_BUS, PKG_SHT4X_I2C_ADDR);
    }
    return s_dev;
}

/* ------------------------------------------------------------------ */
/*  sht4x_probe  – verify sensor presence and print serial             */
/* ------------------------------------------------------------------ */
static int cmd_sht4x_probe(int argc, char **argv)
{
    rt_uint32_t serial;
    sht4x_device_t dev = sht4x_shell_get_dev();
    if (dev == RT_NULL) return -1;

    if (sht4x_read_serial(dev, &serial) == RT_EOK)
        rt_kprintf("[sht4x] probe OK, serial: 0x%08X\n", serial);
    else
        rt_kprintf("[sht4x] probe FAIL\n");

    return 0;
}
MSH_CMD_EXPORT_ALIAS(cmd_sht4x_probe, sht4x_probe,
                     probe SHT4x sensor and print serial number);

/* ------------------------------------------------------------------ */
/*  sht4x_read  – one-shot T / RH + dew-point                         */
/* ------------------------------------------------------------------ */
static void kprintf_float(const char *label, float val, const char *unit)
{
    int i = (int)val;
    int f = (int)(val * 10.0f) % 10;
    if (f < 0) f = -f;
    rt_kprintf("%s%d.%d %s", label, i, f, unit);
}

static int cmd_sht4x_read(int argc, char **argv)
{
    float temp, humi, dp;
    sht4x_device_t dev = sht4x_shell_get_dev();
    if (dev == RT_NULL) return -1;

    if (sht4x_measure(dev, SHT4X_PRECISION_HIGH, &temp, &humi) != RT_EOK)
    {
        rt_kprintf("[sht4x] read error\n");
        return -1;
    }

    dp = sht4x_calc_dewpoint(temp, humi);

    kprintf_float("[sht4x] T: ", temp, "C");
    kprintf_float("  RH: ", humi, "%");
    kprintf_float("  Dp: ", dp, "C\n");

    return 0;
}
MSH_CMD_EXPORT_ALIAS(cmd_sht4x_read, sht4x_read,
                     read temperature humidity and dew point);

/* ------------------------------------------------------------------ */
/*  sht4x_info  – print stats, filtered values, absolute humidity      */
/* ------------------------------------------------------------------ */
static int cmd_sht4x_info(int argc, char **argv)
{
    rt_uint32_t mc, ec;
    float ft, fh, ah;
    sht4x_device_t dev = sht4x_shell_get_dev();
    if (dev == RT_NULL) return -1;

    sht4x_get_stats(dev, &mc, &ec);
    rt_kprintf("[sht4x] measurements: %u  errors: %u\n", mc, ec);

    if (sht4x_get_filtered(dev, &ft, &fh) == RT_EOK)
    {
        ah = sht4x_calc_absolute_humidity(ft, fh);
        kprintf_float("[sht4x] EMA T: ", ft, "C");
        kprintf_float("  RH: ", fh, "%");
        kprintf_float("  AH: ", ah, "g/m3\n");
    }
    else
    {
        rt_kprintf("[sht4x] no filtered data yet\n");
    }
    return 0;
}
MSH_CMD_EXPORT_ALIAS(cmd_sht4x_info, sht4x_info,
                     show SHT4x statistics and filtered values);

/* ------------------------------------------------------------------ */
/*  sht4x_heater  – activate heater (low power, short pulse)          */
/* ------------------------------------------------------------------ */
static int cmd_sht4x_heater(int argc, char **argv)
{
    float temp, humi;
    sht4x_device_t dev = sht4x_shell_get_dev();
    if (dev == RT_NULL) return -1;

    rt_kprintf("[sht4x] heater pulse 20 mW / 0.1 s ...\n");
    if (sht4x_heater_measure(dev, SHT4X_HEATER_20MW,
                             SHT4X_HEATER_100MS,
                             &temp, &humi) == RT_EOK)
    {
        kprintf_float("[sht4x] during heat: T=", temp, "C");
        kprintf_float("  RH=", humi, "%\n");
    }
    else
    {
        rt_kprintf("[sht4x] heater failed\n");
    }
    return 0;
}
MSH_CMD_EXPORT_ALIAS(cmd_sht4x_heater, sht4x_heater,
                     activate SHT4x heater and measure);

/* ------------------------------------------------------------------ */
/*  sht4x_reset  – soft-reset sensor                                  */
/* ------------------------------------------------------------------ */
static int cmd_sht4x_reset(int argc, char **argv)
{
    sht4x_device_t dev = sht4x_shell_get_dev();
    if (dev == RT_NULL) return -1;

    if (sht4x_soft_reset(dev) == RT_EOK)
        rt_kprintf("[sht4x] reset OK\n");
    else
        rt_kprintf("[sht4x] reset FAIL\n");
    return 0;
}
MSH_CMD_EXPORT_ALIAS(cmd_sht4x_reset, sht4x_reset, soft reset SHT4x sensor);
