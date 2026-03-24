# Power

## Measured sleep currents

Measured with a Nordic PPK2 on the battery pads, USB disconnected.

| Node | Mode | Avg | Max | Charge |
| ------ | ------ | ----- | ----- | -------- |
| BME280 | FreeRTOS tickless | 11.86 µA | 303.92 µA | 3.56 mC / 5 min |
| SI7021 | FreeRTOS tickless | 5.15 µA | 45.17 µA | 1.54 mC / 5 min |
| SI7021 distant room | FreeRTOS tickless | 5.03 µA | 47.15 µA | 1.51 mC / 5 min |
| PIR | System OFF | 3.98 µA | 43.68 µA | 891.91 µC / 3:44 min |

---
The BME280 node runs ~12 µA vs ~5 µA for the SI7021 nodes. The difference
is the GY-280 breakout board — its onboard regulator and pull-up resistors
draw current that can't be disabled in software.

## What was wrong and what fixed it

### `sd_app_evt_wait()` loop instead of `delay()`

Using `sd_app_evt_wait()` in a polling loop looks correct — most nRF52
BLE examples do it. On this BSP the FreeRTOS tick wakes the CPU every ~1ms regardless,
keeping current in the mA range.
Switching to `delay()` dropped it to 5 µA (SI7021) / 12 µA (BME280).
Took three dead battery packs to find.

### QSPI flash not powered down

The onboard P25Q16H flash draws current in its default standby state.
`flashDeepPowerDown()` sends command 0xB9 at the top of `setup()`.
The flash is never used at runtime so it stays powered down.

### Advertising stop is asynchronous

`Advertising.stop()` returns before the radio actually stops.
`stopAdvertisingReliably()` polls `isRunning()` for up to 3 seconds
before returning, otherwise the radio keeps transmitting into the
sleep window.

### SAADC left enabled after battery read

`NRF_SAADC->ENABLE = 0` after each ADC measurement. Saves ~0.5 µA.

### I²C pins not released

`Wire.end()` followed by setting SDA and SCL to `INPUT` before sleep.

### `Bluefruit.autoConnLed(false)` not called

Removing LED code from the application does not disable the Bluefruit
library's own connection LED. `autoConnLed(false)` after
`Bluefruit.begin()` suppresses it.

### Sleep inside a conditional

If the sleep call is gated on `isConnected`, a cycle where the gateway
misses the sensor leaves it awake advertising until the battery dies.
Sleep is unconditional — every code path reaches it.

---

## Sleep implementation

Periodic sensors:

```cpp
stopAdvertisingReliably();
Wire.end();
pinMode(PIN_WIRE_SDA, INPUT);
pinMode(PIN_WIRE_SCL, INPUT);
NRF_UART0->ENABLE = 0;
NRF_QSPI->ENABLE  = 0;
sd_power_mode_set(NRF_POWER_MODE_LOWPWR);
delay(seconds * 1000UL);   // FreeRTOS tickless idle
```

PIR sensor:

```cpp
Bluefruit.Advertising.stop();
delay(50);
NRF_UART0->ENABLE = 0;
NRF_QSPI->ENABLE  = 0;
nrf_gpio_cfg_sense_input(
    g_ADigitalPinMap[PIR_PIN],
    NRF_GPIO_PIN_PULLDOWN,
    NRF_GPIO_PIN_SENSE_HIGH
);
NRF_POWER->SYSTEMOFF = 1;
__WFE();
while (1);
```

---

## Battery SOC curve

Linear voltage-to-percentage overstates remaining capacity in the
3.7–3.9 V plateau where a LiPo spends most of its discharge.
The library uses a piecewise-linear curve instead:

| Voltage | SOC |
| --------- | ----- |
| 4.20 V | 100% |
| 4.10 V | 90% |
| 3.98 V | 80% |
| 3.88 V | 70% |
| 3.81 V | 60% |
| 3.76 V | 50% |
| 3.72 V | 40% |
| 3.67 V | 30% |
| 3.59 V | 20% |
| 3.47 V | 10% |
| 3.00 V | 0% |

---

## DC/DC converter

```cpp
NRF_POWER->DCDCEN  = 1;
NRF_POWER->DCDCEN0 = 1;
```

Set at the top of every `setup()`. The nRF52840 defaults to linear
regulators. DC/DC reduces losses during BLE TX in particular.
