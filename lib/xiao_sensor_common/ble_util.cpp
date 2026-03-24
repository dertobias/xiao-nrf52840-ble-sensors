/**
 * ble_util.cpp — BLE helpers for periodic environmental sensor nodes
 */

#include "ble_util.h"

// ---------------------------------------------------------------------------
// TX power table
// ---------------------------------------------------------------------------

const int8_t TX_POWER_TABLE[] = {-20, -16, -12, -8, -4, 0, 4};
const uint8_t TX_POWER_COUNT = sizeof(TX_POWER_TABLE) / sizeof(TX_POWER_TABLE[0]);

static const uint8_t TX_SUCCESS_THRESHOLD = 3;

uint8_t txPowerIndex = 3; // default start: -8 dBm
static uint8_t _consecutiveSuccesses = 0;

// ---------------------------------------------------------------------------

void stopAdvertisingReliably()
{
  Bluefruit.Advertising.stop();

  uint32_t start = millis();
  while (Bluefruit.Advertising.isRunning() && (millis() - start < 3000))
  {
    sd_app_evt_wait();
  }

  if (Bluefruit.Advertising.isRunning())
  {
    Bluefruit.Advertising.stop();
    delay(100);
  }
}

void adjustTxPower(bool connected)
{
  if (!connected)
  {
    _consecutiveSuccesses = 0;
    if (txPowerIndex < TX_POWER_COUNT - 1)
      txPowerIndex++;
  }
  else
  {
    if (++_consecutiveSuccesses >= TX_SUCCESS_THRESHOLD && txPowerIndex > 0)
    {
      txPowerIndex--;
      _consecutiveSuccesses = 0;
    }
  }
  Bluefruit.setTxPower(TX_POWER_TABLE[txPowerIndex]);
}