# Pin configuration

All numbers are GPIO numbers taken from the sketches. Power and ground wiring is not defined in code and **needs hardware verification**.

## Transmitter (ESP32-S3), both versions

### Joysticks and potentiometers (ADC, 12-bit)

| Control | GPIO |
|---|---|
| Throttle | 4 |
| Yaw | 5 |
| Roll | 1 |
| Pitch | 2 |
| Left pot (CH5) | 6 |
| Right pot (CH6) | 7 |

> Power joysticks and pots from **3.3 V, not 5 V**, so the wiper never exceeds the ADC input limit.

### Toggle switches (internal pull-up, other side to GND)

| Switch | GPIO | Open | Closed to GND |
|---|---|---|---|
| Switch 1 (CH7) | 15 | 2000 µs | 1000 µs |
| Switch 2 (CH8, named `PIN_SW_ARM`) | 16 | 2000 µs | 1000 µs |

Set `SW_INVERT 1` to reverse this. CH8 is an ordinary channel; there is no arming logic.

### Trim buttons (internal pull-up, pressed = GND)

| Button | T1 | T2 | T3 | T4 | T5 | T6 |
|---|---|---|---|---|---|---|
| GPIO | 18 | 21 | 47 | 39 | 40 | 41 |
| Action | Roll + | Roll − | Pitch + | Pitch − | Yaw + | Yaw − |

### Radio (SPI)

| SCK | MISO | MOSI | CSN | CE | IRQ |
|---|---|---|---|---|---|
| 12 | 13 | 11 | 10 | 14 | not connected in code |

### OLED (OLED version only, I2C)

| Signal | Connection |
|---|---|
| SDA | GPIO 8 |
| SCL | GPIO 9 |
| Address | 0x3C, then 0x3D if that fails |
| VCC, GND | Check your module; 3.3 V recommended |

## Receiver, ESP32-S3

| Radio | SCK 12 | MISO 13 | MOSI 11 | CSN 10 | CE 14 |
|---|---|---|---|---|---|

| Output | CH1 | CH2 | CH3 | CH4 | CH5 | CH6 | CH7 | CH8 |
|---|---|---|---|---|---|---|---|---|
| GPIO | 1 | 2 | 4 | 5 | 6 | 7 | 15 | 16 |

## Receiver, classic ESP32

| Radio | SCK 18 | MISO 19 | MOSI 23 | CSN 5 | CE 4 |
|---|---|---|---|---|---|

| Output | CH1 | CH2 | CH3 | CH4 | CH5 | CH6 | CH7 | CH8 |
|---|---|---|---|---|---|---|---|---|
| GPIO | 13 | 27 | 16 | 17 | 21 | 22 | 25 | 26 |

Notes: GPIO 5 is a strapping pin. On WROVER modules with PSRAM, GPIO 16 and 17 are not free.
