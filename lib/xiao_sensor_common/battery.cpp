/**
 * battery.cpp — Battery voltage and SOC for XIAO nRF52840 nodes
 */

#include "battery.h"

// ---------------------------------------------------------------------------
// LiPo discharge curve — piecewise linear, 10% steps
// Source: typical single-cell LiPo at 0.2C discharge.
// Columns: { voltage, SOC% }
// ---------------------------------------------------------------------------
static const float LIPO_CURVE[][2] = {
    {4.20f, 100},
    {4.10f, 90},
    {3.98f, 80},
    {3.88f, 70},
    {3.81f, 60},
    {3.76f, 50},
    {3.72f, 40},
    {3.67f, 30},
    {3.59f, 20},
    {3.47f, 10},
    {3.00f, 0},
};
static const uint8_t LIPO_POINTS = sizeof(LIPO_CURVE) / sizeof(LIPO_CURVE[0]);

// ---------------------------------------------------------------------------

float readBatteryVoltage()
{
  digitalWrite(VBAT_ENABLE, LOW);
  delay(10);
  analogRead(PIN_VBAT); // dummy read to settle
  delay(10);

  uint32_t sum = 0;
  for (int i = 0; i < 4; i++)
  {
    sum += analogRead(PIN_VBAT);
    delay(5);
  }

  digitalWrite(VBAT_ENABLE, HIGH);
  NRF_SAADC->ENABLE = 0; // disable SAADC peripheral — saves ~0.5µA

  float vAdc = (sum / 4.0f) * (2.4f / 4096.0f);
  return vAdc * (1510.0f / 510.0f) * VBAT_CAL_FACTOR;
}

uint8_t voltageToPercent(float v)
{
  if (v >= LIPO_CURVE[0][0])
    return 100;
  if (v <= LIPO_CURVE[LIPO_POINTS - 1][0])
    return 0;

  for (uint8_t i = 0; i < LIPO_POINTS - 1; i++)
  {
    float vHi = LIPO_CURVE[i][0];
    float vLo = LIPO_CURVE[i + 1][0];
    float sHi = LIPO_CURVE[i][1];
    float sLo = LIPO_CURVE[i + 1][1];
    if (v <= vHi && v > vLo)
    {
      float soc = sLo + (v - vLo) / (vHi - vLo) * (sHi - sLo);
      return (uint8_t)constrain(soc, 0, 100);
    }
  }
  return 0;
}