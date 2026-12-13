# Software setup

## Libraries

| Library | TX without OLED | TX with OLED | RX |
|---|---|---|---|
| RF24 (TMRh20) | Required | Required | Required |
| Adafruit GFX | | Required | |
| Adafruit SSD1306 (accept the BusIO dependency) | | Required | |
| SPI, Preferences, Wire | Included with the ESP32 core | | |

## Steps

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. In *Preferences → Additional boards manager URLs* add `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
3. *Boards Manager*: install **esp32 by Espressif Systems**, version **3.0.0 or newer** (the receiver refuses to compile on 2.x).
4. *Library Manager*: install the libraries above.
5. Select the board: **ESP32S3 Dev Module** for the transmitter; **ESP32 Dev Module** (or ESP32S3 Dev Module) for the receiver.
6. Connect the TX by USB and pick its port.
   - Cable in the port marked **UART**: leave *USB CDC On Boot* **Disabled**.
   - Cable in the port marked **USB**: set *USB CDC On Boot* **Enabled**.
7. Open **one** TX sketch from its folder and upload.
8. Connect the receiver, select its board and port, upload `receiver/s3rx.ino`.
9. Open Serial Monitor at **115200** baud.

If an upload will not start, hold **BOOT**, tap **RESET**, release BOOT, then upload.

## Verify the link

With both powered:

| Where | Expected |
|---|---|
| TX serial | `NRF: CONNECTED, OK` and `LINK: ... ACK OK=...` with few failures |
| RX serial | `SIGNAL: RECEIVING` at about 100 pkt/s |
| TX OLED | Percentage and signal bars instead of `LOST` |

Move each control and check the matching `CH` value on the receiver.
