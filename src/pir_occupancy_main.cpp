/**
 * XIAO nRF52840 BLE PIR Occupancy Sensor
 * Sensor: Panasonic EKMB1101112
 * v2.1
 *
 * Wake → green blink → advertise OCCUPIED
 * Gateway reads → red blink → go silent
 * PIR fires again → green blink, reset timer, stay silent (already read)
 * No motion 30s → advertise CLEAR → gateway reads → sleep
 *
 * No Serial. No analogWrite. No Bluefruit.disconnect().
 * BSP: Seeed nRF52 Boards (non-mbed)
 */

#include <Arduino.h>
#include <bluefruit.h>
#include <flash_util.h>
#include <battery.h>

// ==================== CONFIGURATION ====================

#define DEVICE_NAME "XIAOPIROccupancy"
#define PIR_PIN PIN_A3
const uint32_t CLEAR_TIMEOUT_SEC = 30;
const uint32_t COLD_BOOT_SETTLE_MS = 5000;

// ==================== LED ====================
// Active-LOW. No PWM. No analogWrite. Ever.

static void ledGreenBlink()
{
  digitalWrite(LED_GREEN, LOW);
  delay(100);
  digitalWrite(LED_GREEN, HIGH);
}
static void ledRedBlink()
{
  digitalWrite(LED_RED, LOW);
  delay(100);
  digitalWrite(LED_RED, HIGH);
}

// ==================== BLE ====================

BLEDis bledis;
BLEBas blebas;
BLEService occService(0x181A);
BLECharacteristic occupancyChar(0x2A72);
BLECharacteristic eventCountChar(0x2A21);

// ==================== STATE ====================

volatile bool isConnected = false;
volatile bool pirTriggered = false;
uint16_t eventCount = 0;

// ==================== SYSTEM OFF ====================

void enterSystemOff()
{
  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_BLUE, HIGH);
  digitalWrite(LED_RED, HIGH);
  Bluefruit.Advertising.stop();
  delay(50);
  NRF_UART0->ENABLE = 0;
#ifdef NRF_QSPI
  NRF_QSPI->ENABLE = 0;
#endif
  nrf_gpio_cfg_sense_input(
      g_ADigitalPinMap[PIR_PIN],
      NRF_GPIO_PIN_PULLDOWN,
      NRF_GPIO_PIN_SENSE_HIGH);
  NRF_POWER->SYSTEMOFF = 1;
  __WFE();
  while (1)
    ;
}

// ==================== BLE CALLBACKS ====================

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

// ==================== PIR ISR ====================

void pirISR()
{
  pirTriggered = true;
}

// ==================== ADVERTISING ====================

void startAdvertising()
{
  if (Bluefruit.Advertising.isRunning())
    Bluefruit.Advertising.stop();

  Bluefruit.Advertising.clearData();
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  Bluefruit.Advertising.addService(occService);
  Bluefruit.Advertising.addService(blebas);
  Bluefruit.Advertising.addName();
  Bluefruit.Advertising.restartOnDisconnect(false);
  Bluefruit.Advertising.setInterval(32, 32);
  Bluefruit.Advertising.setFastTimeout(0);
  Bluefruit.Advertising.start(0);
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

  pinMode(PIR_PIN, INPUT);

  uint32_t resetReas = NRF_POWER->RESETREAS;
  NRF_POWER->RESETREAS = 0xFFFFFFFF;
  bool wokenByPIR = (resetReas & (1UL << 16)) != 0;
  bool coldBoot = (resetReas == 0) || (resetReas & 0x01);

  if (coldBoot && !wokenByPIR)
  {
    delay(COLD_BOOT_SETTLE_MS);
    if (digitalRead(PIR_PIN) == LOW)
    {
      enterSystemOff();
    }
  }

  eventCount++;
  ledGreenBlink();

  Bluefruit.begin();
  Bluefruit.autoConnLed(false);
  Bluefruit.setTxPower(-4);
  Bluefruit.setName(DEVICE_NAME);
  Bluefruit.Periph.setConnectCallback(connectCallback);
  Bluefruit.Periph.setDisconnectCallback(disconnectCallback);

  bledis.setManufacturer("Seeed Studio");
  bledis.setModel("XIAO nRF52840");
  bledis.begin();

  blebas.begin();
  occService.begin();

  occupancyChar.setProperties(CHR_PROPS_READ | CHR_PROPS_NOTIFY);
  occupancyChar.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  occupancyChar.setFixedLen(1);
  occupancyChar.begin();
  uint8_t occ = 1;
  occupancyChar.write(&occ, 1);

  eventCountChar.setProperties(CHR_PROPS_READ);
  eventCountChar.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  eventCountChar.setFixedLen(2);
  eventCountChar.begin();
  eventCountChar.write(&eventCount, 2);

  blebas.write(voltageToPercent(readBatteryVoltage()));

  attachInterrupt(digitalPinToInterrupt(PIR_PIN), pirISR, RISING);

  startAdvertising();
}

// ==================== LOOP ====================
//
// State machine:
//   ADVERTISING → gateway connects → wait for disconnect → SILENT
//   SILENT + PIR  → green blink, reset timer, stay SILENT (already read)
//   SILENT + clear timeout → advertise CLEAR → wait for read → sleep
//   ADVERTISING + PIR → green blink, reset timer (already advertising)

void loop()
{
  static uint32_t lastMotionMs = millis();

  if (pirTriggered)
  {
    pirTriggered = false;
    lastMotionMs = millis();
    ledGreenBlink();
  }

  if (millis() - lastMotionMs >= CLEAR_TIMEOUT_SEC * 1000UL)
  {
    detachInterrupt(digitalPinToInterrupt(PIR_PIN));

    uint8_t occ = 0;
    occupancyChar.write(&occ, 1);
    startAdvertising();

    uint32_t clearStart = millis();
    while (!isConnected && (millis() - clearStart < 60000UL))
    {
      delay(100);
    }
    if (isConnected)
    {
      uint32_t connStart = millis();
      while (isConnected && (millis() - connStart < 5000))
      {
        delay(100);
      }
    }
    isConnected = false;
    enterSystemOff();
  }

  if (isConnected)
  {
    uint32_t connStart = millis();
    while (isConnected && (millis() - connStart < 5000))
    {
      delay(100);
    }
    isConnected = false;
    ledRedBlink();
    Bluefruit.Advertising.stop();
  }

  delay(50);
}