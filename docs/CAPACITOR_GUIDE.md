# Capacitor guide

**104** means 10 × 10⁴ pF = **100 nF = 0.1 µF**.

```text
 3V3 ──────┬───────────────┬──────────── VCC ┐
           │+              │                 │
        ===== 10–47 µF   ===== 104 (100 nF)  │ Radio module
           │               │                 │
 GND ──────┴───────────────┴──────────── GND ┘
                    ESP32 GND joins here
```

![Diagram](../assets/diagrams/nrf_capacitor_wiring.svg)

> [!IMPORTANT]
> **In parallel, never in series.** Each capacitor goes *between* VCC and GND. A capacitor in series would block the DC supply.

## Why it is needed

- The radio draws current in short bursts when it transmits.
- Long wires have resistance and inductance, so the voltage at the module dips and rings during those bursts. The result looks like random failures: "chip not connected", lost ACKs, short range.
- The **100 nF ceramic** supplies very fast, high-frequency current and shunts noise to ground. It only works well **close to the module**, because every millimetre of lead adds inductance.
- The **10–47 µF** capacitor holds more charge for the longer part of a burst.

## Fitting tips

- Solder directly to the module's VCC and GND pins or to the pads right beside its header.
- Keep leads very short.
- An electrolytic capacitor has polarity: the striped side is negative. The 104 ceramic has none.
- Do this on **both** the transmitter and the receiver.
- Follow your module datasheet if it specifies values or a filter. EBYTE's E01-ML01DP5 datasheet suggests a π filter with a capacitor and inductor.
