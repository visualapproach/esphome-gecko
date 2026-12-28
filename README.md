<p align="center"><img src="https://github.com/zteifel/esphome-gecko/blob/master/logo_small.png" alt="Smart Spa Heating" width="400"><img src="https://github.com/zteifel/smart-spa-heating/blob/main/logo_small.png" alt="Smart Spa Heating" width="400"></p>


Home Assistant integration for Gecko spa systems, using a single ESP32 on the spa's I2C bus. The protocol was worked out with a Gecko IN.YE-3-H3.0 (YE-3-CE) spa controller. Feel free to combine with the home assistant integration for smart heating based on electricity price [Smart Spa Heating Integration](https://github.com/zteifel/smart-spa-heating).

This is a fork of [zteifel/esphome-gecko](https://github.com/zteifel/esphome-gecko), which uses an Arduino Nano between the ESP32 and the spa. This fork does not need the Arduino.

> **Status:** the direct I2C connection compiles, but has not been tested on a spa yet. Start with `listen_only: true`.

## Architecture

```
┌──────────────────┐   I2C, 3.3 V   ┌───────────┐    I2C, 5 V    ┌─────────────┐
│ ESP32-S3 / ESP32 │◄──────────────►│  ISO1540  │◄──────────────►│  Gecko Spa  │
│ ESPHome, WiFi    │                │  isolator │     (0x17)     │   CO port   │
└──────────────────┘                └───────────┘                └─────────────┘
```

The spa and the ESP32 take turns being master on the bus, and both use address 0x17. The ESP32 is a slave by default. To send a message it waits until the bus is idle, becomes master for that one message, and goes back to being a slave.

## Table of Contents

1. [Installation](#installation)
2. [Hardware Build](#hardware-build)
3. [I2C Protocol](#i2c-protocol)
4. [TODO](#todo)
5. [Troubleshooting](#troubleshooting)
6. [Credits](#credits)
7. [Buy me a coffee](#buy-me-a-coffee)

---

## Installation

### Quick Start

1. **Set up hardware** - See [Hardware Build](#hardware-build) section below

2. **Create a secrets.yaml file** with your credentials:
   ```yaml
   wifi_ssid: "YourWiFiName"
   wifi_password: "YourWiFiPassword"
   api_encryption_key: "generate-with-openssl-rand-base64-32"
   ota_password: "your-ota-password"
   ```
   Generate the API key with: `openssl rand -base64 32`

3. **Choose a configuration** and check that `sda` and `scl` match your wiring:

   | File | Board |
   |------|-------|
   | `esphome/spa-controller.yaml` | ESP32-S3 |
   | `esphome/spa-controller-esp32.yaml` | Original ESP32 |
   | `esphome/spa-controller-olimex.yaml` | Olimex ESP32-POE-ISO, Ethernet |
   | `example.yaml` | Minimal example that fetches the component from GitHub |

4. **Flash and add to Home Assistant**:
   ```bash
   cd esphome
   esphome run spa-controller.yaml
   ```
   The device will appear in Home Assistant under **Settings → Devices & Services → ESPHome**.

5. **Test in steps.** The configurations start with `listen_only: true`: the ESP32 acknowledges what the spa sends, but never sends a message itself. When the log shows received messages (`FULL-RX`), set it to `false`. The spa may stay silent until it is asked for its status, so if nothing has arrived after a few minutes and the wiring is checked, continue with `false` anyway. Then try the light first, and temperature and pumps last.

### Component options

| Option | Default | Description |
|--------|---------|-------------|
| `sda`, `scl` | required | I2C pins |
| `listen_only` | `false` | Never send messages to the spa |
| `notif_date_format` | `Y-M-D` | Date order in the maintenance reminders, `Y-M-D` or `D-M-Y` |
| `time_id` | none | Time source for setting the spa clock |
| `clock_sync` | `false` | Set the spa clock automatically, see [Spa Clock Sync](#spa-clock-sync) |

### Spa Clock Sync

The spa clock drifts (and reminders roll over at the spa's midnight). The component can set it
from an ESPHome `time` source, either from the *Sync Spa Clock* button or automatically when it
is more than 2 minutes off (at most once per hour):

```yaml
time:
  - platform: homeassistant
    id: ha_time

gecko_spa:
  id: spa
  sda: GPIO8
  scl: GPIO9
  time_id: ha_time
  clock_sync: true  # optional, default false
```

The command uses the same layout as the spa's clock message (year, month, day, weekday, hour,
minute, second). The spa replies `… 01 00 03`. Automatic syncs are sent 10 s after a GO
handshake: a clock command sent immediately after the handshake is acknowledged but ignored.

### Home Assistant Entities

After installation, you'll have these entities:

| Entity | Type | Description |
|--------|------|-------------|
| Spa | Climate | Temperature control with current/target display |
| Spa Light | Switch | Control spa light |
| Spa Pump 1-4 | Switch | Control pumps (3 and 4 are experimental) |
| Spa Circulation | Switch | Control circulation pump |
| Spa Program | Select | Choose program (Away, Standard, Energy, Super Energy, Weekend) |
| Spa Standby | Binary Sensor | Standby mode status |
| Spa Connected | Binary Sensor | Connection status to spa |
| Spa Time | Text Sensor | Spa's internal clock (YYYY-MM-DD HH:MM:SS, or HH:MM:SS if the pack sends no date) |
| Spa Rinse Filter Due | Text Sensor | Due date for filter rinse (YYYY-MM-DD) |
| Spa Clean Filter Due | Text Sensor | Due date for filter clean (YYYY-MM-DD) |
| Spa Change Water Due | Text Sensor | Due date for water change (YYYY-MM-DD) |
| Spa Checkup Due | Text Sensor | Due date for spa checkup (YYYY-MM-DD) |
| Refresh Spa Status | Button | Manually request status update |
| Restart I2C | Button | Restart the I2C driver |
| Sync Spa Clock | Button | Set the spa clock from Home Assistant time (needs `time_id`) |

---

## Hardware Build

| Component | Notes |
|-----------|-------|
| ESP32-S3 (recommended) or original ESP32 | The S3 can hold the clock while it prepares an answer to the spa. The original ESP32 can't, so its answer is loaded in advance. |
| ISO1540 I2C isolator | Not ISO1541: the clock must also pass in both directions. |

ESP8266 is not supported.

**Do not connect the ESP32 directly to the spa.** The bus appears to run at 5 V, and ESP32 pins only tolerate 3.3 V.

### Connections

| ESP32-S3 | Original ESP32 | ISO1540 side 1 | ISO1540 side 2 | Spa CO port |
|----------|----------------|----------------|----------------|-------------|
| GPIO8 | GPIO21 | SDA1 | SDA2 | 3 (SDA) |
| GPIO9 | GPIO22 | SCL1 | SCL2 | 2 (SCL) |
| 3.3 V | 3.3 V | VCC1 | VCC2 | 5 V |
| GND | GND | GND1 | GND2 | 8 (GND) |

- Side 1 needs pull-ups to 3.3 V on SDA and SCL, for example 2.2 kΩ. Keep those wires short.
- Do not connect the ESP32's ground to the spa's ground, or the isolation is lost.
- The pin numbers come from the picture below, which shows the plug end. Mirror them for the socket, and measure before you connect anything.

Credits to agittins for the pictures

<img src="./pictures/spa_pinouts.png" width="500"><img src="./pictures/spa_power.png" width="400">

---

## I2C Protocol

### Overview

The Gecko spa uses I2C for communication between components. The spa motherboard and external controllers share address **0x17** in a multi-master configuration.

### Bus Configuration

| Parameter | Value |
|-----------|-------|
| I2C Address | 0x17 (23 decimal) |
| Bus Speed | 100kHz (standard mode) |
| Configuration | Multi-master |
| Pull-ups | 4.7kΩ (typically on spa bus) |

### Multi-Master Operation

Both the spa motherboard and the ESP32 use address 0x17. The spa sends status updates to this address, and the controller sends commands to this address. This allows bidirectional communication without address conflicts.

### Message Checksums

Most messages use XOR checksum of bytes 0 to (length-2), stored in the last byte.

```c
uint8_t calcChecksum(uint8_t* data, uint8_t len) {
    uint8_t xorVal = 0;
    for (uint8_t i = 0; i < len - 1; i++) {
        xorVal ^= data[i];
    }
    return xorVal;
}
```

---

### Messages FROM Spa (Status Updates)

#### GO Keep-Alive & Handshake Protocol

The controller sends GO every 60 seconds to trigger a handshake sequence.

**GO Message (15 bytes):**
```
17 00 00 00 00 17 09 00 00 00 00 00 01 47 4F
                                       ^^^^
                                       "GO" ASCII
```

**Handshake Sequence:**
After GO is sent, the spa responds with messages that must be acknowledged:

1. **Spa sends 33-byte config message** (contains XML filename like `inYT_C82.xml`)
2. **Controller replies with ACK** (15 bytes): `17 0A 00 00 00 17 09 00 00 00 00 00 01 00 02`
3. **Spa sends another 33-byte config message**
4. **Controller replies with ACK**
5. **Spa sends 22-byte clock message** (byte[13] = 0x4B = 'K', contains date/time)
   - Byte 14: Year (from 2000, e.g. 0x1A = 2026)
   - Byte 15: Month
   - Byte 16: Day
   - Byte 17: Day of week (0=Sun)
   - Byte 18: Hour (hex, 24h format)
   - Byte 19: Minutes (hex)
   - Byte 20: Seconds (hex)
   - Byte 21: Checksum
   - Example: `… 4B 1A 0B 08 00 0F 11 19 5F` = 2026-11-08, Sunday, 15:17:25. Some packs send `FF` for the date bytes.
6. **Controller replies with ACK**
7. **Spa sends 15-byte "LO" message**: bytes[13-14] = 0x4C 0x4F = "LO"
8. **Handshake complete** - status messages now flow normally

**Important:** Without proper handshake acknowledgment, commands may not receive immediate status responses.

#### Status Message (Multi-Part, 162 bytes concatenated)

Status data is sent as a **multi-part message** split across 3 I2C transmissions.

**Multi-Part Message Structure:**

| Part | Raw Size | Header | Payload | Description |
|------|----------|--------|---------|-------------|
| 1 | 78 bytes | 16 bytes | 62 bytes | First status part |
| 2 | 78 bytes | 16 bytes | 62 bytes | Second status part |
| 3 | 54 bytes | 16 bytes | 38 bytes | Final status part |
| **Total** | 210 bytes | 48 bytes | **162 bytes** | Concatenated payload |

**Continuation Flag (Byte 9 in raw message):**
- `0x01` = More parts coming
- `0x00` = Last part of message

**Header (16 bytes, stripped from each part):**
```
17 09 00 00 00 17 0A 01 00 XX 00 00 YY ZZ 52 51
```
Where XX = continuation flag (byte 9), YY ZZ = length/type info

**Message Identification (in concatenated 162-byte payload):**
- Byte[1] = 0x00 indicates status data

**Key Byte Positions (VERIFIED in 162-byte concatenated payload):**

| Byte | Description | Values |
|------|-------------|--------|
| 1 | Data type | 0x00 = Status data |
| 3 | Standby | 0x03 = Standby ON |
| 5 | Pump state | 0x02 = Pump ON |
| 6 | Heat flags | Bit 7 (0x80) = Circ during heating, Bit 5 (0x20) = Heating |
| 7 | Pump flag | 0x01 = Pump ON |
| 21-22 | Target temp (raw) | Big-endian, divide by 18.0 for °C |
| 23-24 | Actual temp (raw) | Big-endian, divide by 18.0 for °C |
| 26 | Heating flag | Bit 2 (0x04) = Heating |
| 53 | Light state | 0x01 = Light ON |
| 112 | Circulation | 0x01 = Circulation ON (manual toggle) |

**Example:** Raw temp bytes `02 9A` = 0x029A = 666 / 18.0 = **37.0°C**

#### Configuration Message (Multi-Part, 405 bytes concatenated)

Periodic configuration/settings dump sent by the spa, typically after handshake.

**Multi-Part Message Structure:**

Similar to status messages, this is sent as multiple I2C transmissions with 16-byte headers stripped and payloads concatenated to form a 405-byte message.

**Known Byte Positions (PARTIALLY DECODED):**

| Byte | Description | Values |
|------|-------------|--------|
| 3-4 | Target temperature (raw) | Big-endian, divide by 18.0 for °C |

**Example:** Bytes 3-4 = `02 9A` = 0x029A = 666 / 18.0 = **37.0°C**

**Note:** This message likely contains program schedules, filter cycle settings, notification intervals, and other configuration data. Further reverse engineering is needed to decode additional fields.

---

#### Program Status Message (18 bytes)

Indicates current program selection.

```
17 0B 00 00 00 17 09 00 00 00 00 00 04 4E 03 D0 [PROG] [CHK]
                                                  ^^^^
                                                  Program ID
```

**Program IDs:**

| ID | Program |
|----|---------|
| 0x00 | Away |
| 0x01 | Standard |
| 0x02 | Energy |
| 0x03 | Super Energy |
| 0x04 | Weekend |

---

#### Notification Message (77 bytes)

Maintenance reminder data, sent with byte[6] = 0x0B. The spa sends it when a reminder is
**reset** (on the keypad, or by the spa itself), not when the menu is only viewed, so the
component stores the last values in flash and restores them after a reboot.

**Entry Format (6 bytes each, starting at byte 16):**

```
[ID] [YY] [MM] [DD] [INTERVAL_LO] [INTERVAL_HI]
```

| Byte | Description |
|------|-------------|
| ID | Notification type (see below) |
| YY | Reset year (from 2000, e.g. 0x1A = 2026) |
| MM | Reset month (1-12) |
| DD | Reset day (1-31) |
| INTERVAL_LO | Interval low byte |
| INTERVAL_HI | Interval high byte |

The date is year-month-day, the same order as the clock message. If your dates look wrong,
`notif_date_format: D-M-Y` on `gecko_spa` switches back to the old interpretation.

**Notification IDs:**

| ID | Notification |
|----|--------------|
| 0x01 | Rinse Filter |
| 0x02 | Clean Filter |
| 0x03 | Change Water |
| 0x04 | Spa Checkup |

**Interval:** 16-bit little-endian value representing days between reminders.

**Due Date Calculation:** `due_date = reset_date + interval_days`

**Example:** Entry `01 1A 0B 08 1E 00` = Rinse Filter, reset 2026-11-08, interval 30 days → due 2026-12-08

---

### Messages TO Spa (Commands)

#### On/Off Command (20 bytes)

Controls light, pump, and circulation.

```
17 0A 00 00 00 17 09 00 00 00 00 00 06 46 52 51 01 [FUNC] [STATE] [CHK]
                                                    ^^^^   ^^^^^   ^^^
                                                    Function ID    Checksum
```

**Function IDs:**

| ID | Function | ON State | OFF State |
|----|----------|----------|-----------|
| 0x33 | Light | 0x01 | 0x00 |
| 0x03 | Pump | 0x02 | 0x00 |
| 0x6B | Circulation | 0x01 | 0x00 |

**Note:** Pump uses 0x02 for ON state, not 0x01.

**Example - Light ON:**
```
17 0A 00 00 00 17 09 00 00 00 00 00 06 46 52 51 01 33 01 [CHK]
```

#### Program Select Command (18 bytes)

Changes the spa program.

```
17 0B 00 00 00 17 09 00 00 00 00 00 04 4E 03 D0 [PROG] [CHK]
```

**Pre-calculated Commands:**

| Program | Command (hex) |
|---------|---------------|
| Away | `17 0B 00 00 00 17 09 00 00 00 00 00 04 4E 03 D0 00 9B` |
| Standard | `17 0B 00 00 00 17 09 00 00 00 00 00 04 4E 03 D0 01 9A` |
| Energy | `17 0B 00 00 00 17 09 00 00 00 00 00 04 4E 03 D0 02 99` |
| Super Energy | `17 0B 00 00 00 17 09 00 00 00 00 00 04 4E 03 D0 03 98` |
| Weekend | `17 0B 00 00 00 17 09 00 00 00 00 00 04 4E 03 D0 04 9F` |

#### Temperature Set Command (21 bytes)

Sets the target temperature for the spa.

```
17 0A 00 00 00 17 09 00 00 00 00 00 07 46 52 51 00 01 [TEMP_HI] [TEMP_LO] [CHK]
                                                      ^^^^^^^^^^^^^^^^^^
                                                      16-bit big-endian raw temp
```

**Temperature Encoding:**

Same format as the temperatures in the status message: a big-endian 16-bit value in 1/18 °C units.

```
TEMP_RAW = temperature_celsius × 18
```

| Temperature | Calculation | Raw Value | Bytes |
|-------------|-------------|-----------|-------|
| 26.0°C | 26 × 18 = 468 | 0x01D4 | `01 D4` |
| 36.5°C | 36.5 × 18 = 657 | 0x0291 | `02 91` |
| 37.0°C | 37 × 18 = 666 | 0x029A | `02 9A` |
| 40.0°C | 40 × 18 = 720 | 0x02D0 | `02 D0` |

> Between 28.5°C and 42.6°C the high byte is always `0x02`, which is why it was earlier mistaken for a constant.

**Example - Set 37°C:**
```
17 0A 00 00 00 17 09 00 00 00 00 00 07 46 52 51 00 01 02 9A [CHK]
```

---

## TODO

- Scheduling of economy intervals and filter cycles in programs (decoding of i2c protocol complete)
- Find out whether a synced spa clock stops reminders resetting at midnight ([#13](https://github.com/zteifel/esphome-gecko/issues/13))


## Troubleshooting

### No messages from the spa

- Check that SDA and SCL are not swapped, and that both sides of the isolator have power
- Check the pull-ups on the ESP32 side
- Press **Refresh Spa Status**, which asks the spa to repeat its handshake (not in listen-only mode)

### "Could not send" in the log

- The spa did not acknowledge the message, or the bus was never idle. Each message is tried three times.

### "Ignored ... command" in the log

- Commands are not sent until the spa has reported its version and status after a restart

---

## Credits
Credit to https://github.com/agittins for the pictures and initial research.

## Buy me a coffee
https://www.buymeacoffee.com/zteifel
## License

MIT License - See LICENSE file for details.
