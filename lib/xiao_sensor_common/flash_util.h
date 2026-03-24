#pragma once
/**
 * flash_util.h — QSPI flash deep power-down
 *
 * Identical on every XIAO nRF52840 node. Call once at the top of setup()
 * before any other peripheral init.
 *
 * Puts the P25Q16H QSPI flash into deep power-down (0xB9) so it does not
 * contribute to sleep current. The flash remains powered down for the entire
 * device lifetime.
 */

#include <Adafruit_SPIFlash.h>
#include <flash_devices.h>

inline void flashDeepPowerDown()
{
  static Adafruit_FlashTransport_QSPI _flashTransport;
  static Adafruit_SPIFlash _flash(&_flashTransport);
  static const SPIFlash_Device_t _dev[] = {P25Q16H};

  _flash.begin(_dev, 1);
  _flashTransport.begin();
  _flashTransport.runCommand(0xB9); // Deep Power-Down command
  delayMicroseconds(5);
  _flashTransport.end();
}