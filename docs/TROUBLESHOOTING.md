# Troubleshooting

| Symptom | Check |
|---|---|
| `NRF: NOT CONNECTED` / OLED `NRF!` | Wiring of CE, CSN, SCK, MOSI, MISO; 3.3 V at the module; capacitors |
| `chip mila par settings galat` (chip found, wrong settings) | Unstable power or poor SPI wiring |
| OLED `LOST`, or all ACKs fail | RX powered? Same channel, rate, address? Radio power on **both** ends |
| OLED `WAIT` | Normal for the first second |
| Link drops when the board is touched or moved | Capacitors, loose joints |
| Poor range with PA+LNA | Antenna fitted, supply current, do not test with units centimetres apart |
| `OLED nahi mila` (OLED not found) | SDA 8, SCL 9, power, address 0x3C/0x3D. The TX still works without it |
| `calibration nahi hui` (not calibrated) | Run [calibration](CALIBRATION_GUIDE.md) |
| `CAL: FAIL` | Move every stick fully; check stick wiring |
| Stick dot moves the wrong way on screen only | `UI_FLIP_YAW/ROLL/PITCH` |
| Output direction reversed | `CH_REVERSE[]` (THR, YAW, ROLL, PITCH, POT_L, POT_R) |
| Switch works backwards | `SW_INVERT` |
| Throttle is 0 in the lower half | Intended: stick centre and below is 0 |
| Nothing in Serial Monitor | 115200 baud; match *USB CDC On Boot* to the port used |
| RX will not compile | Install ESP32 core 3.x |
| Servos jitter or board resets | Separate servo supply with common ground |

The sketches' serial messages are in Hinglish.

## OLED status codes

| Header | Meaning |
|---|---|
| `NRF!` | Radio not detected |
| `WAIT` | No statistics yet |
| `LOST` | 0% of packets acknowledged in the last second |
| `NN%` | Acknowledged share; 1–2 bars below 70%, 3 bars from 70%, 4 from 90% |

Bottom right `100/s F0` means packets sent and failed in the last second.
