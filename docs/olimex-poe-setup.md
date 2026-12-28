# Olimex ESP32-POE-ISO setup

Use the Olimex ESP32-POE-ISO instead of an ESP32-S3 if you want power and network over one Ethernet cable. Wiring, isolation and testing are the same as in the [main README](../README.md), except for the pins:

| Olimex pin | ISO1540 side 1 |
|------------|----------------|
| GPIO4 | SDA1 |
| GPIO14 | SCL1 |

GPIO0, 5, 12, 17, 18, 19, 21, 22, 23, 25, 26 and 27 are reserved for the Ethernet PHY, and GPIO16 for PSRAM.

Use [`esphome/spa-controller-olimex.yaml`](../esphome/spa-controller-olimex.yaml). The first flash requires USB, later updates work over Ethernet:

```bash
cd esphome
esphome run spa-controller-olimex.yaml
```

This board has the original ESP32 chip, and has not been tested with the direct I2C connection.
