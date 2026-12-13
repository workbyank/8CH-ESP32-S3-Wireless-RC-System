# 8-Channel Wireless RC Transmitter & Receiver (ESP32-S3 + nRF24L01)

![Platform](https://img.shields.io/badge/platform-ESP32%20%7C%20ESP32--S3-blue)
![Radio](https://img.shields.io/badge/radio-nRF24L01%2B%202.4GHz-green)
![Channels](https://img.shields.io/badge/channels-8-orange)
![License](https://img.shields.io/badge/license-MIT-lightgrey)

A hand-built 8-channel radio control system: a dual-joystick ESP32-S3 transmitter, with or without an OLED, and one receiver with 8 PWM outputs. Built on perfboard by Ankit.

![Transmitter and receiver](hardware/images/front_view.jpg)

> [!CAUTION]
> Hobby and educational project. Not flight-certified. **Remove propellers** before powering anything with a motor, and read [Safety](docs/SAFETY_GUIDELINES.md) and [Known issues](docs/KNOWN_ISSUES.md) first.

> [!WARNING]
> The firmware uses **RF channel 108 (2508 MHz)**. That is above 2483.5 MHz, the upper edge of India's licence-exempt 2.4 GHz band. Check the rules where you are before transmitting. See [Known issues](docs/KNOWN_ISSUES.md#1-rf-channel-is-outside-the-24-ghz-exempt-band).

## Key features

- 8 channels: 4 stick axes, 2 potentiometers, 2 toggle switches
- 6 trim buttons, saved in ESP32 flash (NVS, via `Preferences`)
- Stick calibration, stored across reboots
- Range **up to 2 km** with the EBYTE PA+LNA module in clear, open line of sight ([conditions](#range))
- 100 packets per second with hardware auto-acknowledge
- Receiver failsafe after 1 second of silence, plus output smoothing
- Optional 128×64 OLED with stick view, link quality and flight timer

## Range

| Radio | Range |
|---|---|
| EBYTE E01-ML01DP5 PA+LNA with SMA antenna | **Up to 2 km** (expected; not yet tested with this project) |
| PCB-antenna nRF24L01+ (as photographed) | Much shorter; not measured |

EBYTE rates the module at 2.5 km in a clear, open area with 5 dBi antennas 2.5 m high at **250 kbps**. This firmware uses **1 Mbps** and `RF24_PA_HIGH` (not the maximum setting), so real range may be well below 2 km. Walls, ground level, interference and weak power supply reduce it further. Do a ground range test before relying on it. Source: [E01-ML01DP5 manual](https://dn721305.ca.archive.org/0/items/ebytecdebytedl0719/1136_E01-ML01DP5_Usermanual_EN_V1.2.pdf).

## System architecture

```mermaid
flowchart TD
    subgraph TX["Transmitter (choose ONE firmware)"]
        IN["2 joysticks, 2 pots, 2 switches, 6 trim buttons"] --> MCU["ESP32-S3"]
        MCU -. "I2C, OLED version only" .-> OLED["SSD1306 OLED (optional)"]
        MCU -- SPI --> R1["RF24 module"]
    end
    R1 == "2.4 GHz, 8-byte packet + ACK" ==> R2["RF24 module"]
    subgraph RX["Receiver (common to both transmitters)"]
        R2 -- SPI --> M2["ESP32 or ESP32-S3"]
        M2 --> OUT["8 PWM outputs, 50 Hz"]
    end
```

## Choose your transmitter firmware

| | Without OLED | With OLED |
|---|---|---|
| Sketch | [`s3tx.ino`](transmitter/TX_WITHOUT_OLED/s3tx.ino) | [`s3txwitholed.ino`](transmitter/TX_WITH_OLED/s3txwitholed.ino) |
| 8 channels, trims, calibration, ACK | Yes | Yes |
| Serial commands | `c` `s` `r` | `c` `s` `r` `t` |
| Splash screen, stick view, AUX bars | No | Yes |
| Link quality, packet stats, flight timer | Serial ACK counts only | On screen |
| Extra libraries | None | Adafruit GFX, Adafruit SSD1306 |

Upload **one** of them. Both use the same pins, radio settings and packet, so the receiver does not change. Calibration and trims use the same storage keys, so they carry over between the two unless you erase the flash.

## Receiver

[`receiver/s3rx.ino`](receiver/s3rx.ino) runs on an ESP32 or ESP32-S3 (the pin map is selected at compile time). It needs **ESP32 Arduino core 3.x**. The photographed receiver is a classic ESP32 dev board.

| Output | CH1 | CH2 | CH3 | CH4 | CH5 | CH6 | CH7 | CH8 |
|---|---|---|---|---|---|---|---|---|
| Function | Roll | Pitch | Throttle | Yaw | Pot L | Pot R | Switch 1 | Switch 2 |
| ESP32 GPIO | 13 | 27 | 16 | 17 | 21 | 22 | 25 | 26 |
| ESP32-S3 GPIO | 1 | 2 | 4 | 5 | 6 | 7 | 15 | 16 |

## Hardware

Full list with notes: [hardware/BOM.md](hardware/BOM.md).

> [!IMPORTANT]
> **The photographed prototype uses the small PCB-antenna nRF24L01+ modules, not the EBYTE SMA PA+LNA module.** The EBYTE module is a planned or alternative radio here and has not been verified with this build.

| Front | Wiring side |
|---|---|
| ![Front](hardware/images/front_view.jpg) | ![Back](hardware/images/backside_view.jpg) |
| **Transmitter with OLED running** | **Receiver bench test** |
| ![Close-up](hardware/images/closeup_view.jpg) | ![Bench](hardware/images/bench_test.jpg) |

## ⚠️ IMPORTANT: DO NOT IGNORE NRF POWER SUPPLY DECOUPLING

- Fit a **104 ceramic capacitor (100 nF)** directly across the module's VCC and GND, on **both** TX and RX.
- Add a **10–47 µF** capacitor in parallel with it.
- Power the radio from a stable **3.3 V**. **Never 5 V** (EBYTE E01-ML01DP5 maximum is 3.6 V).
- A PA+LNA module draws far more current (about 130 mA when transmitting at 20 dBm for the E01-ML01DP5). Do not assume your board's 3V3 pin can supply it.

![Capacitor wiring](assets/diagrams/nrf_capacitor_wiring.svg)

Details: [Capacitor guide](docs/CAPACITOR_GUIDE.md) · [Radio power supply](docs/NRF_POWER_SUPPLY.md)

## Pin configuration (summary)

| Radio signal | TX (ESP32-S3) | RX (ESP32-S3) | RX (ESP32) |
|---|---|---|---|
| SCK | 12 | 12 | 18 |
| MISO | 13 | 13 | 19 |
| MOSI | 11 | 11 | 23 |
| CSN | 10 | 10 | 5 |
| CE | 14 | 14 | 4 |

All other pins: [docs/PIN_CONFIGURATION.md](docs/PIN_CONFIGURATION.md).

## Quick start

1. Install Arduino IDE and **esp32 by Espressif Systems 3.x**.
2. Install **RF24** (by TMRh20). For the OLED version also install **Adafruit GFX** and **Adafruit SSD1306**.
3. Upload one TX sketch to the ESP32-S3, and `s3rx.ino` to the receiver.
4. Open Serial Monitor at **115200** baud.
5. Calibrate: send `c`, or boot with both switches closed to GND.

Full steps: [Software setup](docs/SOFTWARE_SETUP.md) · [Calibration](docs/CALIBRATION_GUIDE.md)

## Serial commands (transmitter)

| Key | Action |
|---|---|
| `c` | Start calibration (radio stops sending while it runs) |
| `s` | Show calibration values and trims |
| `r` | Reset roll, pitch and yaw trim to 0 |
| `t` | Reset flight timer (OLED version only) |

The receiver takes no commands; it only prints status.

## Known limitations

No pairing or encryption, no arming lock, no telemetry, no battery monitoring, fixed RF channel. See [Known issues](docs/KNOWN_ISSUES.md) for these and the behaviour bugs found in review.

## Future improvements

Ideas only, **not implemented**: in-band RF channel, per-pair address and packet validation, arming interlock, receiver radio-fault handling, battery voltage warning, buzzer alerts (two buzzers are already on the TX board), telemetry.

## Documentation

[Overview](docs/PROJECT_OVERVIEW.md) · [Hardware](docs/HARDWARE_REQUIREMENTS.md) · [Wiring](docs/WIRING_GUIDE.md) · [Pins](docs/PIN_CONFIGURATION.md) · [Power](docs/NRF_POWER_SUPPLY.md) · [Capacitors](docs/CAPACITOR_GUIDE.md) · [Setup](docs/SOFTWARE_SETUP.md) · [Calibration](docs/CALIBRATION_GUIDE.md) · [Troubleshooting](docs/TROUBLESHOOTING.md) · [Safety](docs/SAFETY_GUIDELINES.md) · [Known issues](docs/KNOWN_ISSUES.md)

## Verification status

Documentation was written from a reading of the source code and the photographs. The sketches were **not compiled or hardware-tested** as part of preparing this repository.

## License and contributing

[MIT](LICENSE). Issues and pull requests are welcome. State your board, core version, radio module and Serial Monitor output, and keep TX and RX protocol changes in the same pull request.
