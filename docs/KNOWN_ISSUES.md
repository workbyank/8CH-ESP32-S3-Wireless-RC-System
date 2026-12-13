# Known issues and limitations

Found by reading the code. The firmware in this repository is **unchanged**. None of these were reproduced on hardware.

## 1. RF channel is outside the 2.4 GHz exempt band
`RF_CH 108` is 2400 + 108 = **2508 MHz**. India's licence exemption covers 2400–2483.5 MHz ([2005 rules](https://www.latestlaws.com/mobile/app/bare-acts/64464); check for later amendments).
**Suggested fix:** set the same channel, 82 or lower, in all three sketches, for example `76`, and re-upload TX and RX.

## 2. A receiver radio fault may not trigger failsafe
The receiver accepts whatever `radio.available()` and `radio.read()` return. If the radio or its MISO line fails so that SPI reads nonsense, the library might report data, giving wrong channel values with no timeout. Depends on the RF24 version and the fault.
**Test (nothing connected to outputs):** disconnect the radio's MISO or power and watch the serial output.
**Suggested fix:** force failsafe when `isChipConnected()` is false and reject impossible values (for example aux3/aux4 above 1).

## 3. No pairing or authentication
Address `00001` and the channel are fixed and public. Another RF24 device with the same settings can drive the receiver, and two of these systems nearby will interfere.

## 4. First trim click does nothing
One step (40 counts, about 2% of half travel) is smaller than the 3% deadband. With a typical calibration the output stays at 128 after one click and changes from the second.
**Suggested fix:** apply trim after the deadband, or use a larger step.

## 5. Smaller points
- No arming lock or throttle check at boot.
- Calibration blocks the loop for about 14 s; the receiver goes to failsafe.
- TX centre is 128 (about 1502 µs) but failsafe centre is 127 (about 1498 µs).
- A broken switch wire reads as open, giving 2000 µs on that channel.
- RX sets `setRetries(5,15)`, which does nothing for a receiver.
- Before the first packet, during the first second after boot, the RX status line can read `RECEIVING`.
- Buzzers fitted on the TX board are unused.
