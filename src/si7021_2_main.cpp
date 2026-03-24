/**
 * XIAO nRF52840 BLE ESS Sensor - SI7021 Temperature & Humidity
 * v3.6 — Shared library (flash_util, battery, ble_util)
 *
 * Changes vs v3.5:
 *   - flashDeepPowerDown(), readBatteryVoltage(), voltageToPercent(),
 *     stopAdvertisingReliably(), adjustTxPower() moved to lib/xiao_sensor_common
 *   - VBAT_CAL_FACTOR=1.040f applied via build flag (empirically calibrated)
 *   - LiPo SOC curve replaces linear voltage→% mapping
 *
 * Sleep state machine: read sensors → advertise (max 10s) → gateway read → sleep
 * Sleep is unconditional — every path reaches enterLightSleep().
 *
 * BSP: Seeed nRF52 Boards (non-mbed)
 */

#include <Arduino.h>
#include <bluefruit.h>
#include <Adafruit_Si7021.h>
#include <flash_util.h>
#include <battery.h>
#include <ble_util.h>

// ==================== CONFIGURATION ====================

#define DEVICE_NAME "ESSXiaoSI7021_2"
const uint32_t SLEEP_INTERVAL_SEC = 300;
const uint32_t ADV_TIMEOUT_SEC = 10;
const uint32_t CONN_TIMEOUT_SEC = 10;

// ==================== BLE ====================

BLEDis bledis;
BLEBas blebas;
BLEService essService(0x181A);
BLECharacteristic tempChar(0x2A6E);
BLECharacteristic humChar(0x2A6F);
BLECharacteristic intervalChar(0x2A21);

volatile bool isConnected = false;

Adafruit_Si7021 sensor = Adafruit_Si7021();

void connectCallback(uint16_t conn_handle)
{
  (void)conn_handle;
  isConnected = true;
}
void disconnectCallback(uint16_t conn_handle, uint8_t reason)
{
  (void)conn_handle;
  (void)reason;
  isConnected = false;
}

// ==================== SENSOR ====================

void updateSensorData()
{
  float temp = sensor.readTemperature();
  float hum = sensor.readHumidity();

  int16_t tempValue = (int16_t)(temp * 100);
  uint16_t humValue = (uint16_t)(hum * 100);

  tempChar.write(&tempValue, 2);
  humChar.write(&humValue, 2);

  uint16_t interval = SLEEP_INTERVAL_SEC;
  intervalChar.write(&interval, 2);

  blebas.write(voltageToPercent(readBatteryVoltage()));
}

// ==================== ADVERTISING ====================

void startAdvertising()
{
  Bluefruit.Advertising.clearData();
  Bluefruit.ScanResponse.clearData();
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  Bluefruit.Advertising.addService(essService);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(false);
  Bluefruit.Advertising.setInterval(1600, 1600);
  Bluefruit.Advertising.setFastTimeout(0);
  Bluefruit.Advertising.start(0);
}

// ==================== SLEEP ====================

void enterLightSleep(uint32_t seconds)
{
  if (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk)
  {
    delay(seconds * 1000UL);
    return;
  }

  stopAdvertisingReliably();

  Wire.end();
  pinMode(PIN_WIRE_SDA, INPUT);
  pinMode(PIN_WIRE_SCL, INPUT);
  NRF_UART0->ENABLE = 0;
#ifdef NRF_QSPI
  NRF_QSPI->ENABLE = 0;
#endif

  sd_power_mode_set(NRF_POWER_MODE_LOWPWR);
  delay(seconds * 1000UL); // FreeRTOS tickless idle — verified ~5µA on PPK2

  NRF_UART0->ENABLE = 1;
#ifdef NRF_QSPI
  NRF_QSPI->ENABLE = 1;
#endif
  Wire.begin();
  delay(10);
}

// ==================== SETUP ====================

void setup()
{
  NRF_POWER->DCDCEN = 1;
  NRF_POWER->DCDCEN0 = 1;

  flashDeepPowerDown();

  pinMode(LED_GREEN, OUTPUT);
  digitalWrite(LED_GREEN, HIGH);
  pinMode(LED_BLUE, OUTPUT);
  digitalWrite(LED_BLUE, HIGH);
  pinMode(LED_RED, OUTPUT);
  digitalWrite(LED_RED, HIGH);

  pinMode(PIN_VBAT, INPUT);
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, HIGH);
  analogReadResolution(12);
  analogReference(AR_INTERNAL_2_4);
  delay(50);

  Wire.begin();
  if (!sensor.begin())
  {
    while (1)
      delay(1000);
  }
  sensor.heater(false);

  Bluefruit.begin();
  Bluefruit.autoConnLed(false);
  Bluefruit.setTxPower(TX_POWER_TABLE[4]); // default -4 dBm
  Bluefruit.setName(DEVICE_NAME);
  Bluefruit.Periph.setConnectCallback(connectCallback);
  Bluefruit.Periph.setDisconnectCallback(disconnectCallback);

  bledis.setManufacturer("Seeed Studio");
  bledis.setModel("XIAO nRF52840");
  bledis.begin();
  blebas.begin();

  essService.begin();

  tempChar.setProperties(CHR_PROPS_READ | CHR_PROPS_NOTIFY);
  tempChar.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  tempChar.setFixedLen(2);
  tempChar.begin();

  humChar.setProperties(CHR_PROPS_READ | CHR_PROPS_NOTIFY);
  humChar.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  humChar.setFixedLen(2);
  humChar.begin();

  intervalChar.setProperties(CHR_PROPS_READ);
  intervalChar.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  intervalChar.setFixedLen(2);
  intervalChar.begin();
  uint16_t interval = SLEEP_INTERVAL_SEC;
  intervalChar.write(&interval, 2);
}

// ==================== LOOP ====================
//
// Linear state machine. Every path reaches enterLightSleep().
//   1. Read sensors → 2. Advertise (max ADV_TIMEOUT_SEC)
//   3. If connected: wait for gateway read → 4. Sleep (ALWAYS)

void loop()
{
  updateSensorData();
  startAdvertising();

  uint32_t advStart = millis();
  bool wasConnected = false;

  while (millis() - advStart < (ADV_TIMEOUT_SEC * 1000UL))
  {
    if (isConnected)
    {
      wasConnected = true;
      uint32_t connStart = millis();
      while (isConnected && (millis() - connStart < (CONN_TIMEOUT_SEC * 1000UL)))
        sd_app_evt_wait();
      isConnected = false;
      break;
    }
    sd_app_evt_wait();
  }

  adjustTxPower(wasConnected);
  enterLightSleep(SLEEP_INTERVAL_SEC);
}