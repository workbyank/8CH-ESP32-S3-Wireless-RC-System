# Radio power supply

> [!WARNING]
> **IMPORTANT: DO NOT IGNORE NRF POWER SUPPLY DECOUPLING.**

## Requirements

- Stable 3.3 V. **Never connect VCC to 5 V** unless the datasheet of your exact module allows it. The E01-ML01DP5 is damaged above 3.6 V.
- Common ground with the ESP32.
- Short, thick VCC and GND wires.
- 100 nF plus 10–47 µF at the module ([guide](CAPACITOR_GUIDE.md)).

## PA+LNA versus standard modules

| | Standard nRF24L01+ | E01-ML01DP5 (PA+LNA) |
|---|---|---|
| Peak transmit current | low, about a dozen mA | about 130 mA typical |
| On board 3V3 pin | Often adequate with capacitors | Do not assume it is enough |

The RF24 project likewise warns that many boards' 3 V regulators may not supply a PA+LNA module once the board's own load is counted.

## Choosing a regulator

Add the radio peak to the ESP32's own draw (and the OLED), then keep generous margin. EBYTE's manual asks for more than 30% margin and low ripple; one EBYTE datasheet also quotes 300 mA or more for the radio supply. A **separate 3.3 V regulator for the radio** rated at 500 mA or more is a comfortable choice. Capacitors smooth short bursts; they cannot make up for a regulator that is too small.

Sources: [RF24 common issues](https://nrf24.github.io/RF24/md_COMMON__ISSUES.html), [E01-ML01DP5 manual](https://dn721305.ca.archive.org/0/items/ebytecdebytedl0719/1136_E01-ML01DP5_Usermanual_EN_V1.2.pdf)
