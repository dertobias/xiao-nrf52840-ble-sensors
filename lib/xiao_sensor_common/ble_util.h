#pragma once
/**
 * ble_util.h — BLE helpers for periodic environmental sensor nodes
 *
 * NOT used by PIR (uses System OFF, not light sleep).
 *
 * stopAdvertisingReliably():
 *   Advertising.stop() is asynchronous. Polling isRunning() ensures the
 *   SoftDevice has actually stopped before we enter tickless sleep.
 *   Without this, the radio can keep firing 1s events at ~1mA during sleep.
 *
 * adjustTxPower() / TX_POWER_TABLE:
 *   Adaptive TX — steps down after TX_SUCCESS_THRESHOLD consecutive gateway
 *   reads, steps up on any missed connection.
 *   Starting index 3 = -8 dBm. SI7021_2 should start at index 4 = -4 dBm.
 */

#include <Arduino.h>
#include <bluefruit.h>

// TX power ladder (dBm). Index 3 = -8 dBm default start.
extern const int8_t TX_POWER_TABLE[];
extern const uint8_t TX_POWER_COUNT;

// Current index into TX_POWER_TABLE — read-only outside ble_util.cpp.
extern uint8_t txPowerIndex;

/**
 * Poll Advertising.isRunning() up to 3 seconds after stop().
 * Call before entering light sleep.
 */
void stopAdvertisingReliably();

/**
 * Adjust TX power based on whether the gateway connected this cycle.
 * Call once per wake cycle, after the advertising window closes.
 * Sets Bluefruit.setTxPower() internally.
 */
void adjustTxPower(bool connected);