# XIAO nRF52840 BLE Sensor Network

Temperature, humidity, pressure and occupancy sensors on Seeed XIAO nRF52840,
read by an ESP32 BLE gateway and published to MQTT. Backend is OpenHAB,
InfluxDB and Grafana.

---

## How it started

OpenHAB can read BLE ESS devices directly. The initial approach was ESS
GATT firmware on the XIAO — standard UUIDs like 0x2A6E for temperature
— and OpenHAB picked them up without any custom integration.

The problem was BlueZ. When a sensor went offline and reconnected, BlueZ
would sometimes hold a stale cached connection — reporting online but
silently not updating values. Clearing it meant deleting Bluetooth state
files or restarting the machine. Not viable for something unattended.

The first version ran CircuitPython. It worked, but working closer to the
hardware and learning proper embedded C++ was the point — so it got rewritten.

The current stack is C++/Arduino BSP with an ESP32 NimBLE gateway.
NimBLE has no persistent device cache so the BlueZ ghost problem doesn't
exist. The ESS GATT UUIDs were kept because they already worked — the
gateway decodes them and publishes as MQTT JSON.

Sleep current on the sensors became its own investigation once batteries
were involved. Details in [docs/POWER.md](docs/POWER.md).

---

## Sensors

| Environment | Sensor | Sleep current |
| ------------- | -------- | -------------- |
| `bme280` | Bosch BME280 | 11.86 µA avg (PPK2) |
| `si7021` | SI7021 | 5.15 µA avg (PPK2) |
| `si7021_2` | SI7021 (distant room) | 5.03 µA avg (PPK2) |
| `pir` | Panasonic EKMB1101112 | 3.98 µA avg (PPK2) |

---

## Requirements

- PlatformIO in VS Code
- BSP: **Seeed nRF52 Boards** (non-mbed).

---

## Docs

- [Architecture](docs/ARCHITECTURE.md)
- [Power](docs/POWER.md)

---

## Related

Gateway: [esp32-ble-mqtt-gateway](https://github.com/dertobias/esp32-ble-mqtt-gateway)

---

## License

MIT
