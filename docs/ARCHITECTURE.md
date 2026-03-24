# Architecture

## Why GATT and not advertisement packets

GATT was the starting point because OpenHAB's BLE binding reads standard
ESS characteristics by UUID. It stayed for a practical reason: the
gateway knows it successfully read the data. With advertisement-only a
missed packet is silently lost. For the PIR sensor, which can sleep for
hours between events, a missed packet means a missed event.

## Why the sensor never disconnects

The sensor firmware never calls `Bluefruit.disconnect()`. Early versions
did, and it crashed the NimBLE stack on the ESP32 — disconnecting while
the gateway is mid-read leaves the client in a broken state. The gateway
owns the full connection lifecycle: connect, read, disconnect. The sensor
waits until its disconnect callback fires, then sleeps.

## Why `delay()` and not `sd_app_evt_wait()` for sleep

Most nRF52 BLE examples use `sd_app_evt_wait()` in a loop to yield the
CPU while waiting. On this BSP (Seeed nRF52 Boards, FreeRTOS-based) that
does not sleep the CPU — the FreeRTOS tick fires every ~1ms on RTC1 and
wakes the processor regardless, keeping current in the mA range.

`delay()` calls `vTaskDelay()`, suspends the task, and lets FreeRTOS
suppress the tick for the full sleep duration. Measured sleep current:
5 µA on SI7021 nodes, 12 µA on BME280 (breakout regulator sets the floor,
not the chip). Documented in the Adafruit nRF52 BSP forums and confirmed
in the BSP source — `configTICK_RATE_HZ = 1024`.

`sd_app_evt_wait()` is still used in short polling windows where
responsiveness matters — waiting for a BLE connection during the
advertising window. Only the long sleep between measurements uses
`delay()`.

## System OFF for the PIR

The PIR sensor can be idle for hours between events. Between wakes the
device is in System OFF — all clocks stop, the nRF52840 itself draws
sub-µA. Measured system current is ~4 µA, set by the Panasonic EKMB1101112
module in standby, not the chip.

On wake the device goes through a full reset and `setup()` runs again.
`NRF_POWER->RESETREAS` distinguishes a PIR-triggered wake from a cold boot
— on cold boot the PIR output may already be high, so advertising OCCUPIED
immediately would be wrong.

## Shared library

`flashDeepPowerDown()`, `readBatteryVoltage()`, `voltageToPercent()`,
`stopAdvertisingReliably()` and `adjustTxPower()` were duplicated across
sensor files. They live in `lib/xiao_sensor_common/` which PlatformIO
discovers automatically.

`stopAdvertisingReliably()` exists because `Advertising.stop()` is
asynchronous. Without waiting for `isRunning()` to go false, the radio
can still be transmitting when `delay()` starts.
