# BLEash Software – Change History

## 2026-12-13
- **Buzzer accelerometer:** Added U2 ST LIS2DW12 to the Buzzer devicetree: I2C21 (TWIM) with SCL P1.11 and SDA P1.12 at 400 kHz, address 0x18 (SA0 = GND), INT1 on P1.13. Alias `accel0`. The driver builds with `CONFIG_SENSOR`/`CONFIG_LIS2DW12`, but the app doesn't enable it yet (the feature is TBD).
- **Buzzer TP1/GPIO1** moved from P1.11 to P1.06. Pin map updated.

## 2026-12-12 (evening)
- **BUZZ_B → P1.03** (U1 pin 4), from the hardware change. Buzzer DTS: PWM20 OUT1 = P1.03 (was a P1.06 placeholder). BUZZ_A on P1.02 and BUZZ_B on P1.03 give differential antiphase drive.
- **Crystals:** Y101 Epson FC-12M 32.768 kHz CL 9 pF, Y102 Epson FA-128 32 MHz CL 8 pF, same on both boards. Internal load caps set to 17 pF (LFXO) and 13 pF (HFXO) per pin. Verify by measuring frequency on the first boards.
- Both apps rebuilt without errors.

## 2026-12-12 (firmware v0.1.0-dev)
- **BUZZ_B:** Kobi decided to move BUZZ_B from P2.01 to a P1 pin (hardware change in progress). Firmware drives the buzzer in antiphase on PWM20 ch0/ch1, with P1.06 as a placeholder for BUZZ_B.
- **Behavior:** Firmware follows the recommended option (the Buzzer alerts when the Tag is lost or too far). Kobi has not confirmed it yet.
- **Firmware:** First version in `firmware/` for nRF Connect SDK v3.4.3.
  - Board definitions `bleash_buzzer` and `bleash_tag` from the netlist pin map, including UART20 on P1.04/P1.05, DC/DC, internal crystal load caps (DK values, TODO), NFC pins as GPIO, and battery ADC on internal VDD.
  - Common library: alert state machine, RSSI filter with hysteresis, LED pattern engine, battery (CR2450 curve).
  - Tag: connectable advertising with a 60 s pairing window (then System OFF), bonded-only advertising with fast/slow intervals, Link Loss / Immediate Alert / Tx Power / Battery / BLEash services, shell commands.
  - Buzzer: pairing by proximity (RSSI > −65 dBm), auto-reconnect through the filter accept list, RSSI read every 1 s, button (short / 3 s / 8 s), buzzer + motor player with motor soft-start and never both at once, System OFF with button wake, shell commands.
  - Both apps build without errors. Unit tests: 12 of 12 pass on native_sim. Not yet run on hardware.

## 2026-12-12 (design)
- Created the SW folder with README.md (software design draft) and HISTORY.md.
- Extracted the nRF54L15 pin map for Buzzer and Tag from the EasyEDA backup `HW\backup\ProPrj_BLEash_2026-12-12.epro2` (README §3).
- Found hardware items that affect software (README §4): BUZZ_B is on P2.01, where PWM is not available. NFC pin P1.02 is used as GPIO. Test pad ports differ from the HW README.
- Drafted the BLE design (Proximity-profile services, Buzzer = central, Tag = peripheral), state machines, driver and power plan, Programmer host tooling and test plan.
- Open questions for Kobi are listed in README §9.
