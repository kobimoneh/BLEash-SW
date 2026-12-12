# BLEash firmware

Zephyr / nRF Connect SDK firmware for the BLEash **Buzzer** and **Tag** (nRF54L15).
The design is in [../README.md](../README.md). Changes are logged in [../HISTORY.md](../HISTORY.md).

Built and tested with **nRF Connect SDK v3.4.3** and Zephyr SDK 1.0.1.

## Layout

| Path | What |
|---|---|
| `zephyr/module.yml`, `CMakeLists.txt`, `Kconfig` | Makes this folder a Zephyr module (boards + common library) |
| `boards/bleash/bleash_buzzer` | Board definition, Buzzer_PCB pin map |
| `boards/bleash/bleash_tag` | Board definition, Tag_PCB pin map |
| `boards/bleash/common` | Devicetree shared by both boards (UART, crystals, DC/DC, battery ADC) |
| `lib/bleash_common` | Alert state machine, RSSI filter, LED patterns, battery, UUIDs |
| `app/buzzer` | Buzzer app: BLE central, alert logic, buzzer and motor, button |
| `app/tag` | Tag app: BLE peripheral, Proximity-profile services, LED |
| `tests/logic` | Unit tests (ztest on native_sim) for the state machine and RSSI filter |
| `west.yml` | Optional manifest pinning NCS v3.4.3 |

## Build

Install nRF Connect SDK **v3.4.3** (nRF Connect for VS Code, or `nrfutil sdk-manager`). Then, from the NCS folder:

```
west build -p -b bleash_buzzer/nrf54l15/cpuapp -d build_buzzer <path>\SW\firmware\app\buzzer -- -DZEPHYR_EXTRA_MODULES=<path>\SW\firmware
west build -p -b bleash_tag/nrf54l15/cpuapp    -d build_tag    <path>\SW\firmware\app\tag    -- -DZEPHYR_EXTRA_MODULES=<path>\SW\firmware
```

In VS Code: add `<path>\SW\firmware` under *nRF Connect > Board Roots*, and `-DZEPHYR_EXTRA_MODULES=<path>\SW\firmware` as an extra CMake argument in the build configuration.

Unit tests (Linux or WSL):

```
west build -p -b native_sim/native/64 -d build_test <path>/SW/firmware/tests/logic
./build_test/zephyr/zephyr.exe
```

## Flash

Connect a SWD debug probe to the Programmer's J3, and the Programmer to the board with the FFC (untwisted, same-side contacts). Then:

```
west flash -d build_buzzer
```

The first flash of a new chip may need `west flash --recover`.

## Shell (Programmer UART, 115200 8N1)

| Command | Buzzer | Tag |
|---|---|---|
| `bleash info` | firmware, state, bond, RSSI, battery | firmware, bond, connection, battery |
| `bleash led r\|g\|off` | LED test | LED test |
| `bleash tone` | buzzer 0.5 s | – |
| `bleash motor` | motor 0.5 s | – |
| `bleash pair` | forget the Tag and pair a new one | – |
| `bleash press` | simulate a short button press | – |
| `bleash unpair` | – | forget the Buzzer, reboot into pairing |
