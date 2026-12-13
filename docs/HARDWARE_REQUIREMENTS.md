# Hardware requirements

See [BOM](../hardware/BOM.md) for quantities.

## What the photographs show

| Item | Observation |
|---|---|
| TX board | ESP32-S3 dev board with two USB-C ports (UART and USB); module marking appears to read N16R8 |
| RX board | Classic ESP32 dev board, marked "Rx" |
| Radios | nRF24L01+ modules with PCB trace antenna. **No SMA antenna is fitted** |
| Sticks | Two modules marked HW-504 |
| Switches | Two toggle switches marked 3A 250V |
| Display | 4-pin I2C OLED (yellow/blue panel) |
| Buzzers | Two on the TX board. **Neither sketch uses them** |
| Capacitors | An electrolytic capacitor on the RX board and one on the TX wiring side. A 104 ceramic cannot be confirmed from the photos |
| Bench test | 6 micro servos, a 30 A brushless ESC, a brushless motor without propeller, a 3S 3300 mAh LiPo, RX on USB |

## Radio module options

1. **Standard nRF24L01+ (as photographed).**
2. **EBYTE PA+LNA, 20 dBm, SMA-K (not verified with this build).** The description matches the E01-ML01DP5, but it does not identify the exact part.

### Verify before using an EBYTE module

- [ ] Read the model number on the module. E01-ML01DP5 uses the nRF24L01P. The similarly named **E01C**-ML01DP5 uses a Si24R1 chip, and many other EBYTE 2.4 GHz modules (UART, LoRa, other chips) do not work with the RF24 library at all.
- [ ] Compare the pinout with the datasheet for that exact model.
- [ ] Confirm supply range and current.
- [ ] Use the same kind of settings on both ends and bench-test the link.
- [ ] Fit the antenna **before** powering the module.
- [ ] Check certification and the legal power limit, including antenna gain.

E01-ML01DP5 figures from EBYTE's manual: 2.0–3.6 V (3.3 V typical), about 130 mA transmitting, about 20 mA receiving, 2400–2525 MHz. Its logic level is 3.3 V, which suits ESP32.

Sources: [E01-ML01DP5 user manual V1.2 (archived copy)](https://dn721305.ca.archive.org/0/items/ebytecdebytedl0719/1136_E01-ML01DP5_Usermanual_EN_V1.2.pdf), [datasheet on fccid.io](https://fccid.io/m/e11eac139192502b5061772d583bc3355bc925eaceebe25e92e9b4c2f1094193.pdf)
