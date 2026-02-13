# SHT4x – Sensirion Temperature & Humidity Sensor Driver

## 1  Overview

Professional RT-Thread software package for the **Sensirion SHT4x** family
(SHT40 / SHT41 / SHT45).  Provides hardware CRC-8 verification, thread-safe
access, configurable EMA filtering, heater control, and derived quantities
(dew point, absolute humidity).

| Feature | Detail |
|---------|--------|
| Interface | I2C, address `0x44` or `0x45` |
| Temperature | −40 … +125 °C (±0.2 °C high precision) |
| Humidity | 0 … 100 %RH (±1.8 %RH high precision) |
| Precision modes | High / Medium / Low (trade accuracy for speed) |
| On-chip heater | 3 power levels × 2 durations |
| Derived values | Dew point, absolute humidity |
| EMA filter | Configurable alpha via Kconfig |
| Thread safety | Per-device mutex on all bus operations |
| FinSH commands | `sht4x_probe` `sht4x_read` `sht4x_info` `sht4x_heater` `sht4x_reset` |

## 2  Dependencies

- RT-Thread ≥ 3.0.0
- `RT_USING_I2C`

## 3  Getting Started

### 3.1  Enable in menuconfig

```text
RT-Thread online packages  --->
  peripheral libraries and drivers  --->
    [*] SHT4x: Sensirion SHT40/SHT41/SHT45 ...
        Version (latest)  --->
        (i2c1) I2C bus name
        (0x44) I2C address
        (30)   EMA filter alpha (0-100)
        [*]    Enable SHT4x FinSH shell commands
        [ ]    Enable SHT4x sample application
```

### 3.2  Quick API example

```c
#include "sht4x.h"

sht4x_device_t dev = sht4x_init("i2c1", SHT4X_ADDR_A);

float t, rh;
sht4x_measure(dev, SHT4X_PRECISION_HIGH, &t, &rh);

float dp = sht4x_calc_dewpoint(t, rh);
float ah = sht4x_calc_absolute_humidity(t, rh);

/* smoothed values after multiple readings */
float ft, fh;
sht4x_get_filtered(dev, &ft, &fh);

sht4x_deinit(dev);
```

### 3.3  Heater usage

```c
float ht, hh;
sht4x_heater_measure(dev, SHT4X_HEATER_20MW,
                     SHT4X_HEATER_100MS, &ht, &hh);
```

### 3.4  FinSH shell commands

```text
msh > sht4x_probe          # detect sensor, print serial
msh > sht4x_read           # one-shot T / RH / dew-point
msh > sht4x_info           # measurement count, EMA values, abs. humidity
msh > sht4x_heater         # activate low-power heater pulse
msh > sht4x_reset          # soft-reset sensor
```

## 4  Full API

| Function | Description |
|----------|-------------|
| `sht4x_init()` | Allocate handle, bind I2C bus, probe sensor |
| `sht4x_deinit()` | Release resources |
| `sht4x_measure()` | Single-shot T + RH at selectable precision |
| `sht4x_get_filtered()` | Read EMA-smoothed T + RH |
| `sht4x_read_serial()` | Factory 32-bit serial number |
| `sht4x_soft_reset()` | Software reset (clears EMA state) |
| `sht4x_heater_measure()` | Heater pulse + T/RH during heat |
| `sht4x_calc_dewpoint()` | Dew point via Magnus formula |
| `sht4x_calc_absolute_humidity()` | Absolute humidity in g/m³ |
| `sht4x_get_stats()` | Measurement / error counters |

## 5  License

Apache-2.0

## 6  References

- [SHT4x Datasheet (Sensirion)](https://sensirion.com/products/catalog/SHT40/)
- [RT-Thread I2C Device](https://www.rt-thread.io/document/site/#/rt-thread-version/rt-thread-standard/programming-manual/device/i2c/i2c)

## 7  Author

Uma
