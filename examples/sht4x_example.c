/*
 * Copyright (c) 2025, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-02-13     Uma          first version
 *
 * SHT4x sample – periodic T/RH with EMA filter and dew-point display.
 *
 * Usage from FinSH:
 *   msh > sht4x_sample
 */

#include <rtthread.h>
#include "sht4x.h"

#define SAMPLE_PERIOD_MS  2000
#define SAMPLE_STACK_SIZE 1536
#define SAMPLE_PRIO       25

static void sht4x_sample_thread(void *arg)
{
    sht4x_device_t dev;
    float temp, humi, dp, ft, fh;
    rt_uint32_t serial;
    int ti, tf, hi, hf, di, df;

    dev = sht4x_init(PKG_SHT4X_I2C_BUS, PKG_SHT4X_I2C_ADDR);
    if (dev == RT_NULL)
    {
        rt_kprintf("[sht4x] init failed\n");
        return;
    }

    if (sht4x_read_serial(dev, &serial) == RT_EOK)
        rt_kprintf("[sht4x] serial: 0x%08X\n", serial);

    while (1)
    {
        if (sht4x_measure(dev, SHT4X_PRECISION_HIGH, &temp, &humi) == RT_EOK)
        {
            dp = sht4x_calc_dewpoint(temp, humi);

            ti = (int)temp; tf = (int)(temp * 10.0f) % 10;
            hi = (int)humi; hf = (int)(humi * 10.0f) % 10;
            di = (int)dp;   df = (int)(dp   * 10.0f) % 10;
            if (tf < 0) tf = -tf;
            if (df < 0) df = -df;

            rt_kprintf("[sht4x] T:%d.%dC  RH:%d.%d%%  Dp:%d.%dC",
                       ti, tf, hi, hf, di, df);

            if (sht4x_get_filtered(dev, &ft, &fh) == RT_EOK)
            {
                ti = (int)ft; tf = (int)(ft * 10.0f) % 10;
                hi = (int)fh; hf = (int)(fh * 10.0f) % 10;
                if (tf < 0) tf = -tf;
                rt_kprintf("  [avg T:%d.%dC RH:%d.%d%%]", ti, tf, hi, hf);
            }
            rt_kprintf("\n");
        }
        else
        {
            rt_kprintf("[sht4x] read err\n");
        }

        rt_thread_mdelay(SAMPLE_PERIOD_MS);
    }
}

static int sht4x_sample(void)
{
    rt_thread_t tid;

    tid = rt_thread_create("sht4x",
                           sht4x_sample_thread, RT_NULL,
                           SAMPLE_STACK_SIZE, SAMPLE_PRIO, 10);
    if (tid != RT_NULL)
        rt_thread_startup(tid);

    return RT_EOK;
}
MSH_CMD_EXPORT(sht4x_sample, SHT4x periodic measurement with EMA and dew point);
