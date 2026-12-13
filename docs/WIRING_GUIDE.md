# Wiring guide

Pin numbers are in [PIN_CONFIGURATION.md](PIN_CONFIGURATION.md). Wire colours in the photos are not a standard; follow the signal names.

1. **Power rails.** One common GND for the ESP32, radio, sticks, pots, switches, buttons and OLED.
2. **Radio.** SCK, MISO, MOSI, CSN, CE as listed; VCC to 3.3 V; GND to common. Fit the capacitors ([guide](CAPACITOR_GUIDE.md)). Keep SPI wires short.
3. **Joysticks.** VCC to 3.3 V, GND, then VRx/VRy to the throttle, yaw, roll and pitch GPIOs. The joystick push switch is not used.
4. **Pots.** Outer legs to 3.3 V and GND, wiper to GPIO 6 or 7.
5. **Toggle switches and trim buttons.** Between the GPIO and GND. No external resistors needed.
6. **OLED (optional).** SDA to 8, SCL to 9, VCC, GND.
7. **Receiver outputs.** Signal pin of each servo or ESC to its channel GPIO, grounds common.

## Servo and ESC power

- Do **not** power servos from the ESP32's 3V3 pin. Use a suitable BEC or regulator.
- An ESC with a built-in BEC puts voltage on its red wire. Connecting that while USB is also plugged in may feed one supply into the other, depending on your board. **Check your board schematic** or disconnect one source.
- 3.3 V PWM is accepted by many, but not all, servos and ESCs. Verify yours.
- Never connect a LiPo pack directly to the ESP32 or radio.
