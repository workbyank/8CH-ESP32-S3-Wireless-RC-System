# Calibration and trim

> Do this with propellers removed and motors disconnected. The transmitter sends nothing during calibration, so the receiver goes to failsafe.

## Start

- Send `c` in Serial Monitor, **or**
- Power on with **both** toggle switches closed to GND.

Return the switches afterwards, or calibration runs again at the next boot.

## Procedure

1. **Centre (3 s):** release both sticks. Do not touch them.
2. **Sampling (about 1 s):** the centre is averaged from 100 readings.
3. **Move (10 s):** move both sticks to every extreme and turn both pots end to end.

The OLED version shows `CENTER STICKS`, `HOLD CENTER...`, `MOVE ALL LIMITS`, then `CAL SAVED` or `CAL FAIL - OLD KEPT`.

## Acceptance rules

- Each of the four stick axes must travel more than 400 ADC counts on both sides of centre, otherwise nothing is saved.
- A pot that moved less than 1000 counts keeps its previous range.
- 40 counts of margin are trimmed from each end.

## Trim

| Item | Behaviour |
|---|---|
| Step | 40 ADC counts shift of the centre |
| Limit | ±15 steps |
| Hold | Repeats every 130 ms; one button at a time |
| Save | 800 ms after the last change |
| Reset | `r` |
| Axes | Roll, pitch, yaw. Not throttle |

The first click from zero falls inside the 3% deadband and does not change the output; see [Known issues](KNOWN_ISSUES.md). Calibration does not reset trim, so send `r` afterwards for a clean start.
