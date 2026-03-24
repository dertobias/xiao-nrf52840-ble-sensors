#pragma once

#include <Arduino.h>

// Calibration factor for the VBAT resistor divider + ADC reference tolerance.
// Set via build flag: -DVBAT_CAL_FACTOR=1.058f
// Derive it as: actual_V / computed_V at full charge.
// Default 1.040f measured on this hardware.
#ifndef VBAT_CAL_FACTOR
#define VBAT_CAL_FACTOR 1.040f
#endif

// Read battery voltage in volts.
// Enables VBAT divider, 4-sample average, disables SAADC after.
float readBatteryVoltage();

// Convert voltage to SOC % using piecewise-linear LiPo curve.
// Returns 0–100.
uint8_t voltageToPercent(float v);