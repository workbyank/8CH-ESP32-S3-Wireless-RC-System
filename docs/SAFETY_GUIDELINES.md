# Safety guidelines

- **No propellers** during any electronic testing. Disconnect propulsion where you can.
- Secure motors; keep hands, hair and tools clear.
- Check outputs with a servo tester, oscilloscope or logic analyser before connecting equipment.
- Test failsafe: switch the TX off and confirm every channel goes to a safe state **for your equipment**. CH1, CH2 and CH4 go to about 1498 µs, the rest to 1000 µs.
- Some ESCs need their own arming or throttle-range setup. Follow the ESC manual.
- There is **no arming lock**. A raised throttle at power-on is sent immediately. Keep the throttle down.
- The software failsafe does not replace an independent hardware cut-off. Read [Known issues](KNOWN_ISSUES.md) on radio faults.
- LiPo: correct charger, never short or puncture, use a fireproof location.
- Follow local radio rules and use certified modules.
- This project is not flight-certified and is not intended for autonomous flight or carrying people.
