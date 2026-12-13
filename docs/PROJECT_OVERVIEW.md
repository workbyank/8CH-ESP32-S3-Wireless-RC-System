# Project overview

The system reads eight controls on a handheld transmitter, packs them into 8 bytes and sends them 100 times per second over 2.4 GHz to a receiver that produces eight servo-style PWM signals.

## Radio protocol (identical in all three sketches unless noted)

| Setting | Value |
|---|---|
| Address | `"00001"` (5-byte address field) |
| RF channel | 108 (2508 MHz) |
| Data rate | 1 Mbps |
| PA level | `RF24_PA_HIGH` |
| Payload | fixed 8 bytes |
| Auto-ACK | on (`USE_ACK 1`) |
| CRC | library default on both sides |
| Retries | TX `setRetries(2,3)` (750 µs delay, 3 retries). RX sets `(5,15)`, which has no effect on reception |

## Packet layout

| Byte | Field | Range | RX output |
|---|---|---|---|
| 0 | throttle | 0–255 | CH3 |
| 1 | pitch | 0–255 | CH2 |
| 2 | roll | 0–255 | CH1 |
| 3 | yaw | 0–255 | CH4 |
| 4 | aux1 (left pot) | 0–255 | CH5 |
| 5 | aux2 (right pot) | 0–255 | CH6 |
| 6 | aux3 (switch 1) | 0 or 1 | CH7 |
| 7 | aux4 (switch 2) | 0 or 1 | CH8 |

Packet order and output order differ; the receiver maps between them.

**Compatibility check (by code reading):** address, channel, data rate, payload size, ACK mode and `Signal` struct match between both transmitters and the receiver.

## Signal processing

- **TX:** 4× ADC oversampling, adaptive low-pass filter, calibration and trim, then for roll, pitch and yaw a 3% deadband and 20% expo. Throttle is 0 at stick centre or below and 255 at full up.
- **RX:** `µs = 1000 + value × 1000 / 255`, smoothing factor 0.30 every 10 ms on CH1–CH6. CH7 and CH8 are 1000 or 2000 µs. Output is 50 Hz, 14-bit LEDC.

## Failsafe

No packet for more than 1000 ms: throttle 0, roll/pitch/yaw 127 (about 1498 µs), CH5–CH8 at 1000 µs, applied without smoothing. The outputs keep producing pulses. These values are fixed in code.
