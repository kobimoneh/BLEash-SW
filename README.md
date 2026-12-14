> **Moved:** this repo is archived. BLEash now lives in [kobimoneh/bleash](https://github.com/kobimoneh/bleash) under `SW/`, with this repo's full history.

# BLEash – Software

Software design for the three BLEash boards: **Buzzer** and **Tag** (nRF54L15 firmware) and the **Programmer** (host-side tools only, it has no MCU).

> **Status (2026-12-12):** Design draft. First firmware version in [firmware/](firmware/README.md): builds for both boards with nRF Connect SDK v3.4.3, not yet tested on hardware. Product behavior in §1 is the recommended option and is not yet confirmed in detail (see §9). Items marked **TBD** are not decided yet.
> Hardware facts come from `..\HW\README.md` and the netlist in `..\HW\backup\ProPrj_BLEash_2026-12-12.epro2`.

## 1. Assumed product behavior

BLEash = "BLE leash". The **Tag** is clipped to something you must not lose (bag, keys, child, pet). The **Buzzer** stays with the owner and alerts when the Tag gets too far away or the link is lost.

| # | Behavior (assumed) |
|---|---|
| B-1 | One Buzzer is paired with one Tag (1:1). |
| B-2 | Buzzer and Tag keep a low-power BLE connection. |
| B-3 | When the link is lost, or the Tag's RSSI stays below a threshold, the Buzzer alerts with sound + vibration + red LED. |
| B-4 | A short press on the Buzzer button silences the alert. |
| B-5 | When the Tag comes back in range, the Buzzer gives a short "found" signal (green LED, short vibration) and goes back to watching. |
| B-6 | Holding the Buzzer button 3–8 s turns it off; 8 s or more forgets the Tag and starts pairing. Any press turns it on. During pairing the Tag must be held close (RSSI > −65 dBm). |
| B-7 | The Tag has no button. It enters pairing for 60 s after the coin cell is inserted, and blinks its LED to show state. |
| B-8 | No phone app in version 1. |

## 2. Requirements

| ID | Requirement | Status |
|---|---|---|
| SW-1 | Firmware is built on the nRF Connect SDK (Zephyr), pinned to one release (latest stable at project start, v3.4.x as of 2026-12). | Draft |
| SW-2 | Buzzer and Tag firmware share one source tree with a common library. | Draft |
| SW-3 | Custom Zephyr board definitions `bleash_buzzer` and `bleash_tag` (nRF54L15 cpuapp). | Draft |
| SW-4 | Link-loss detection within **TBD** s (proposal: 4 s supervision timeout). | TBD |
| SW-5 | Out-of-range alert from filtered RSSI with hysteresis. Threshold **TBD**, calibrated on real hardware. | TBD |
| SW-6 | Only the bonded peer can connect (LE Secure Connections, filter accept list). | Draft |
| SW-7 | Battery voltage is measured (SAADC, internal VDD) and a low battery is shown to the user. | Draft |
| SW-8 | Motor is started with a PWM soft-start ramp and never runs at the same time as the buzzer, to limit CR2450 brownout (HW item 2). | Draft |
| SW-9 | Tag battery life ≥ **TBD** (proposal: 12 months), Buzzer ≥ **TBD** (proposal: 6 months). | TBD |
| SW-10 | UART console (115200 8N1) on the FFC for logs, shell and factory test. Off in production builds unless the Programmer is attached. | Draft |
| SW-11 | Firmware update over SWD through the Programmer. Over-the-air (BLE) update is **TBD**. | TBD |
| SW-12 | A host script flashes, provisions and tests a board through the Programmer and logs the result. | Draft |

## 3. Pin map (from the 2026-12-12 netlist)

QFN48 pin → port mapping comes from the nRF54L15-QFAA symbol in the EasyEDA project.

### 3.1 Buzzer

| Net | U1 pin | Port | Use in firmware |
|---|---|---|---|
| BUZZ_A | 3 | P1.02 | Buzzer PWM20 ch0. NFC pin, set as GPIO in UICR. |
| BUZZ_B | 4 | P1.03 | Buzzer PWM20 ch1, inverted (antiphase). NFC pin, set as GPIO. Moved from P2.01 on 2026-12-12. |
| UART_TX | 5 | P1.04 | UARTE20 TX |
| UART_RX | 6 | P1.05 | UARTE20 RX |
| BUTTON | 9 | P1.08 | Button, active low, internal pull-up, wakes from System OFF |
| LED_G | 13 | P2.02 | Green LED, on/off only (no PWM on P2) |
| LED_R | 14 | P2.03 | Red LED, on/off only |
| GPIO3 / TP3 | 37 | P1.09 | Test pad (spare / debug) |
| GPIO2 / TP2 | 38 | P1.10 | Test pad |
| GPIO1 / TP1 | 7 | P1.06 | Test pad (moved from P1.11 on 2026-12-13) |
| ACC_SCL | 39 | P1.11 | I2C21 SCL to U2 LIS2DW12 (clock pin) |
| ACC_SDA | 40 | P1.12 | I2C21 SDA to U2 |
| ACC_INT1 | 41 | P1.13 | LIS2DW12 INT1, GPIOTE20, can wake from System OFF |
| MOTOR_PWM | 42 | P1.14 | Motor gate (AO3400A), PWM20/21 |
| XL1/XL2 | 1, 2 | P1.00/P1.01 | 32.768 kHz crystal |

### 3.2 Tag

| Net | U1 pin | Port | Use in firmware |
|---|---|---|---|
| LED_G | 3 | P1.02 | Green LED. NFC pin, must be set as GPIO in UICR. |
| UART_TX | 5 | P1.04 | UARTE20 TX |
| UART_RX | 6 | P1.05 | UARTE20 RX |
| GPIO3 / TP3 | 21 | P2.10 | Test pad |
| GPIO2 / TP2 | 23 | P0.00 | Test pad |
| GPIO1 / TP1 | 24 | P0.01 | Test pad |
| LED_R | 37 | P1.09 | Red LED |

The Tag has **no button and no buzzer**.

## 4. Hardware findings that affect software

1. ~~**Buzzer cannot be driven differentially as wired.**~~ **Fixed 2026-12-12: BUZZ_B moved to P1.03.** On the nRF54L15, PWM only works on port P1, and P2 has no GPIOTE. BUZZ_A is on P1.02 but BUZZ_B is on P2.01. Options:
   - **Decided 2026-12-12:** move BUZZ_B to a free P1 pin (hardware change in progress). PWM20 then drives both sides in antiphase, which gives twice the voltage swing.
   - Fallback if it can't be moved: hold BUZZ_B low and drive BUZZ_A only. This works but is quieter.
2. **LEDs on P2 (Buzzer)** can only be on/off, no dimming. That is fine for blink patterns. Blink at a low duty cycle to save power.
3. **NFC pins.** P1.02 (BUZZ_A on Buzzer, LED_G on Tag) is an NFC antenna pin by default. Firmware sets `nfct-pins-as-gpios` in the UICR.
4. ~~**Test pad ports differ from the HW README.**~~ Fixed in the HW README on 2026-12-12. HW README says TP1–TP3 are P2.00–P2.02. The netlist shows P1.11/P1.10/P1.09 on the Buzzer and P0.01/P0.00/P2.10 on the Tag.
5. **Motor inrush (HW item 2).** Firmware mitigates with a soft-start ramp and by never running motor and buzzer together. It cannot replace a reservoir capacitor.
6. **Tag LED_G and LED_R** are both on P1, so both can be dimmed with PWM if needed.

## 5. Firmware architecture

Implemented in `firmware/` (see [firmware/README.md](firmware/README.md) for layout, build, flash and shell commands):

```
SW/firmware/
├── zephyr/module.yml           makes the folder a Zephyr module (boards + library)
├── boards/bleash/              bleash_buzzer, bleash_tag, common devicetree
├── lib/bleash_common/          alert state machine, RSSI filter, LED patterns, battery, UUIDs
├── app/buzzer/                 central, button, buzzer + motor player
├── app/tag/                    peripheral, GATT services, LED
└── tests/logic/                unit tests (native_sim)
```

Build targets: `bleash_buzzer/nrf54l15/cpuapp`, `bleash_tag/nrf54l15/cpuapp`. Size (v0.1.0-dev): Buzzer 235 KB flash / 39 KB RAM, Tag 222 KB / 36 KB.

### 5.1 BLE design
- **Tag = peripheral**, **Buzzer = central**. Only the Buzzer has a button and a user interface, so it drives the connection.
- Standard GATT services on the Tag, from the Bluetooth Proximity Profile:
  - Link Loss Service (0x1803)
  - Immediate Alert Service (0x1802). The Buzzer can make the Tag blink ("find my tag").
  - Tx Power Service (0x1804), used for the distance estimate
  - Battery Service (0x180F)
  - Custom BLEash service (128-bit UUID) for settings: RSSI threshold, LED on/off, firmware version.
- Connection parameters (proposal): 1 s interval, slave latency 0, supervision timeout 4 s. This gives roughly 4 s link-loss detection at a low average current. Tune after measuring.
- RSSI: the Buzzer reads the connection RSSI on every event, filters it (moving average over ~5 s), and uses two thresholds (alert / clear) for hysteresis.
- Security: LE Secure Connections, Just Works, one bond per device, filter accept list after bonding. Unpairing: Buzzer long-press (10 s); Tag: hold a test pad to GND at reset, or a shell command over the Programmer.
- Reconnect: after link loss the Tag advertises fast (30 ms) for 30 s, then slow (1 s). The Buzzer scans with a duty cycle while in alert.

### 5.2 Buzzer states

| State | Entry | Outputs | Exits |
|---|---|---|---|
| OFF | Hold 3–8 s, or battery critical | System OFF, ~1 µA | Button press wakes |
| PAIRING | Hold 8 s, or no bond | Green/red alternate | Bonded → WATCHING; 60 s timeout → OFF |
| SEARCHING | Boot with a bond | Green blink every 1 s | Connected → WATCHING; 30 s → ALERT |
| WATCHING | Connected to the bonded Tag, RSSI OK | Green blink every 5 s | Link lost or RSSI low → ALERT |
| ALERT | Link lost or out of range | Buzzer pattern + vibration + red LED | Short press → SILENCED; Tag back in range → FOUND |
| SILENCED | Short press in ALERT | Red blink only, keeps scanning | Tag back → FOUND; 5 min → ALERT again (TBD) |
| FOUND | Tag back in range | Short vibration + green | → WATCHING |

### 5.3 Tag states

| State | Entry | Outputs |
|---|---|---|
| PAIRING | Battery inserted and no bond | Fast green blink, connectable advertising |
| CONNECTED | Bonded Buzzer connected | Green flash every 10 s (TBD, or off) |
| LOST | Link lost | Fast advertising 30 s, then slow; red flash every 5 s |
| FIND | Immediate Alert written by Buzzer | Fast red/green blink |

### 5.4 Drivers and power
- Buzzer: PWM20 at 4 kHz (BZ1 resonance), 50% duty. Patterns are tables of tone/silence durations.
- Motor: PWM on P1.14 with a 20–50 ms soft-start ramp. Never on together with the buzzer.
- Battery: SAADC internal VDD channel, measured every 10 min and right after a motor or buzzer pulse (worst case). Low battery below **TBD** (proposal 2.4 V).
- Clocks: Y101 Epson FC-12M 32.768 kHz (CL 9 pF) and Y102 Epson FA-128 32 MHz (CL 8 pF), no external caps. Internal caps set in the board DTS to 17 pF (LFXO) and 13 pF (HFXO) per pin, about 2 × CL minus pin capacitance.
- DC/DC: enabled (DCC inductor is on the board).
- UART: enabled only when the Programmer is detected (RX line idle high at boot), because an active UART keeps the high-frequency clock running.

## 6. Programmer software

The Programmer has no MCU. The software side is:
- **FT231X setup** (once per board, with FTDI FT_PROG): product string "BLEash Programmer", CBUS pins set for TX/RX LED.
- **Debug probe on J3** (10-pin Cortex SWD). The probe is **TBD**. Recommended: a SEGGER J-Link, or the nRF54L15 DK's onboard J-Link through its "Debug out" connector. Both work with `west flash` and `nrfutil device`.
- **`tools/bleash_prog`** (Python):
  1. Flash the firmware (`nrfutil device program`), then verify it.
  2. Read the device ID from FICR and write the board type and serial to the settings partition.
  3. Run the factory test over UART: LEDs, buzzer, motor, button, battery voltage, radio RSSI against a reference device.
  4. Log PASS/FAIL to a CSV file.

## 7. Firmware update
- Version 1: update over SWD through the Programmer.
- Option **TBD**: MCUboot + BLE (SMP) update so devices can be updated without the cable. The nRF54L15 has 1.5 MB RRAM, enough for two image slots. Decide before the first release, because adding MCUboot later changes the flash layout.

## 8. Test plan (outline)
- Unit tests (Zephyr ztest, native_sim): alert state machine and RSSI filter, 12 tests, all pass (2026-12-12).
- Bring-up on the nRF54L15 DK first, then on BLEash boards.
- Power profiling with a Power Profiler Kit II: Tag and Buzzer average current in each state.
- Range test: RSSI vs. distance indoors and outdoors to set the thresholds (SW-5).

## 9. Open questions for Kobi
0. **Accelerometer (U2 LIS2DW12, added 2026-12-13):** what should it do? Options: wake the Buzzer from OFF on motion, auto-sleep when it lies still, or tap to silence. The board devicetree has it (I2C21, address 0x18), but no app logic uses it yet.
1. Is the assumed behavior in §1 right (Buzzer alerts when the Tag gets too far away)? Or is it the other way around, or something else?
2. One Buzzer per Tag, or can one Buzzer watch several Tags?
3. Alert trigger: link loss only, or also an adjustable distance (RSSI)?
4. Should the Tag do anything visible, or stay dark to save battery?
5. Is a phone app planned (now or later)?
6. Battery life targets for Tag and Buzzer.
7. Over-the-air firmware update: needed?
8. Which SWD debug probe will you use on the Programmer's J3?
9. ~~Hardware: move BUZZ_B to a P1 pin?~~ Done: P1.03.
10. ~~Crystal load capacitance~~ Set from Y101 FC-12M (CL 9 pF → 17 pF per pin) and Y102 FA-128 (CL 8 pF → 13 pF). Check the clock frequency on the first boards.

See [HISTORY.md](HISTORY.md) for the change log.
