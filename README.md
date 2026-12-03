# duke-fpv-tool (OS v0.3)

Dual-target **Pocket FPV Drone Field Bench Multitool** featuring a commercial-grade, 100% portable C99 128x64 OLED OS, real **ESP32-S3 / ESP32-C3** PlatformIO firmware with NVS/Preferences persistence, zero-dependency **Windows 60 FPS Win32 GDI simulator**, and an auto-generated **Wokwi** circuit + single-file Arduino bundle.

## OS v0.3 Highlights

- **One-Cable Field Triage (`app_triage.c`):** Top-level pre-flight & bench diagnostic dashboard that evaluates 4 subsystems in one pass (`BAT`, `CRS`, `MSP`, `BUS`) and renders a compact `OK / WN / FL` matrix plus a prioritized actionable fault hint on the 128x64 OLED.
- **Hardened PWM/ESC Bench Safety Guardrails (`app_pwm.c`):** Strict `900..2100 us` pulse clamping (`app_pwm_clamp_us`), explicit `SAFE/DISARMED` vs `ARMED` status banner, mandatory **1.5s hold-ENTER** arming gate, **0.6s hold-ENTER** disarm toggle, and automatic disarm on `BACK` exit.
- **Modular Open-Source Protocol & Device Profiles (`firmware/src/profiles/`):** Clean, table-driven C99 modules for FPV/UAV I2C sensors (`i2c_devices.c`), MSP v1/v2 & CRSF constants, VTX band/power/frequency lookups, and FPV rate/PID presets (`msp_crsf_defs.c`).
- **Real ESP32 NVS/Preferences Persistence (`hal.h`, `hal_esp32.cpp`, `app_settings.c`):** Unified `hal_prefs_load_u32` / `hal_prefs_save_u32` hooks backed by ESP32 NVS `Preferences` on hardware and an in-memory KV store on native/Wokwi simulators so contrast, 180-degree flip, buzzer mute, and auto-dim persist across reboots.

## Features & Bench Apps

| App | Capabilities |
| --- | --- |
| **Field Triage** (`app_triage.c`) | One-pass pre-flight health check across `BAT` (1S-6S voltage, `OK`/`LOW`/`STOR`, continuity short flag), `CRS` (ELRS LQ%, RSSI, `OK`/`WEAK`/`NO-RX`), `MSP` (FC link & active VTX band/power), and `BUS` (I2C device count + UART stream vs silent/short) with actionable fault hint |
| **MSP FC Tuner** (`app_msp.c`) | Betaflight/INAV MSP v1 encoder/decoder + XOR CRC, live 2D artificial horizon + attitude readout, interactive Roll/Pitch/Yaw PID editor, VTX Band/Channel/Power editor, and modal-confirmed EEPROM Save & FC Reboot |
| **ELRS CRSF Monitor** (`app_crsf.c`) | ExpressLRS CRSF frame parser + CRC8-DVB-S2 verification, live Mode 2 dual-stick gimbal visualization + LQ/RSSI/SNR/Hz telemetry bars, 16-channel 11-bit bar graphs (CH1-8 / CH9-16), and low-LQ fault banner |
| **PWM / ESC Tester** (`app_pwm.c`) | Strictly clamped `900-2100 us` step control (50Hz/300Hz), auto-sweep & `1500 us` center lock, explicit `SAFE/DISARMED` vs `ARMED` state, mandatory **1.5s hold-ENTER** arming gate, **0.6s hold-ENTER** safe toggle, instant `BACK` auto-disarm, and real-time scrolling PWM waveform trace |
| **LiPo & Continuity** (`app_lipo.c`) | 1S-6S auto-cell detection, total & per-cell voltage, storage-charge delta (`3.80V/cell`), SoC bar, real-time scrolling voltage oscilloscope (`VBAT SCOPE`), low-cell/short `FAULT` alerts, continuity short beeper, and persistent cycle counter |
| **I2C / UART Sniffer** (`app_sniffer.c`) | I2C bus scanner (`0x08-0x77`) backed by `profiles/i2c_devices.c` (`MPU6050`, `BMI270`, `BMP280`, `DPS310`, `QMC5883L`, `HMC5883L`, `INA219`, `SSD1306`) + UART baud/protocol detector |
| **Settings** (`app_settings.c`) | NVS-persisted OLED Contrast (`0..255`), Display Flip 180 (`OFF`/`ON`), Buzzer Mute (`OFF`/`ON`), Auto-Dim (`OFF`/`30s`/`60s`/`120s`), and modal Reset to Defaults |

## Extending Modular Open-Source Profiles

All protocol constants and sensor lookup tables live in `firmware/src/profiles/` as 100% pure C99 so contributors can add hardware or protocol support in one place:

1. **Add an I2C Sensor (`firmware/src/profiles/i2c_devices.c`):**
   Append an entry to `kI2cDevices[]` with `{ 7-bit addr, chip, category, display_name }`. Both `I2C/UART Sniffer` and `Field Triage` pick it up automatically, and unmapped addresses format via `i2c_profile_format()`.
2. **Add MSP v1/v2 Commands, CRSF Frame Types, or Rate Presets (`firmware/src/profiles/msp_crsf_defs.h` & `.c`):**
   Add command/frame constants, update `msp_cmd_name()` / `crsf_frametype_name()`, or append a new profile to `kRatePresets[]` (`Cinewhoop`, `Freestyle`, `Race`, `LongRange`).

## Repository Layout

- `hardware/pinmap.json` + `tools/gen_hw.py` — Single-source hardware pinmap generator producing `firmware/include/pinmap.h`, `wokwi/diagram.json`, `wokwi/libraries.txt`, `wokwi/sketch.ino`, and `docs/wiring_guide.md`.
- `firmware/` — PlatformIO project (`seeed_xiao_esp32s3` & `esp32c3_wokwi`), strict C99 HAL (`src/hal/hal.h`), real ESP32 Arduino/NVS HAL (`src/hal/hal_esp32.cpp`), modular protocol/device tables (`src/profiles/`), 5x7 OLED graphics/menu (`src/ui/`), and all 7 bench apps (`src/apps/`).
- `sim/` — Virtual drone backend (`mock_drone.c`), pure Win32 GDI 60 FPS simulator with live contrast/flip mirroring (`win32_sim.c`), and automated headless verification suite (`headless_test.c`).
- `wokwi/` — Auto-generated Wokwi diagram, libraries list, and self-contained `sketch.ino`.

## Quickstart

### 1. Windows 60 FPS Simulator & Headless Tests (PowerShell 5.1)
```powershell
.\build.ps1 -Target gen    # Regenerate pinmap.h, Wokwi bundle, and wiring guide
.\build.ps1 -Target test   # Compile & run unit + headless UI navigation tests -> build/frames/
.\build.ps1 -Target sim    # Compile zero-dependency build\duke-fpv-sim.exe
.\build.ps1 -Target all    # Run gen + test + sim
```

Launch `.\build\duke-fpv-sim.exe` for interactive bench simulation:
- **Navigation:** Arrow `Up` / `Down`, `Enter` (hold 1.5s to arm PWM, hold 0.6s to disarm; rescan in Field Triage; confirm dialogs), `Backspace` / `Esc` (skip boot splash / exit app / instant PWM auto-disarm), or click the on-screen bezel buttons.
- **Live Fault/Event Injection:** `1`-`4` switch `1S`/`3S`/`4S`/`6S` LiPo packs, `5` toggles ELRS RSSI fade, `6` toggles continuity short, `R` resets.
- **Live Hardware Mirroring:** Changing OLED Contrast, Auto-Dim, or Display Flip 180 in **Settings** updates the Win32 simulator display in real time and persists via `hal_prefs_save_u32`.

### 2. Instant Wokwi Browser Simulation (Zero Manual Wiring)
1. Open [wokwi.com](https://wokwi.com/) and create a new **ESP32-C3** Arduino project.
2. Paste `wokwi/diagram.json` into **diagram.json**, `wokwi/libraries.txt` into **libraries.txt**, and `wokwi/sketch.ino` into **sketch.ino**.
3. Press **Start Simulation** — the SSD1306 OLED and 4 color-coded buttons (`UP`, `DOWN`, `ENTER`, `BACK`) are pre-wired and run immediately against the built-in virtual drone.

### 3. Chip Deployment & ESP32 NVS Persistence (Seeed XIAO ESP32-S3 / ESP32-C3)
```bash
cd firmware
pio run -e seeed_xiao_esp32s3 -t upload
```
- **NVS Persistence:** `hal_esp32.cpp` opens the `"duke_fpv"` ESP32 `Preferences` namespace at boot and persists Settings (`cfg_v`, `cfg_ctr`, `cfg_flp`, `cfg_mut`, `cfg_dim`) and battery cycle counts (`cycles`) in non-volatile flash across power cycles.
- **PWM Bench Safety:** `PIN_PWM_OUT` is driven `LOW` at boot and whenever `PWM ESC Test` is disarmed or exited; always remove propellers before bench testing ESCs.

## Hardware BOM & Production Wiring (Seeed XIAO ESP32-S3)

- **MCU:** Seeed Studio XIAO ESP32-S3 (USB-C OTG Host capable)
- **Display:** 0.96" SSD1306 128x64 I2C OLED (`0x3C`)
- **Inputs:** 4x tactile pushbuttons (`INPUT_PULLUP` to GND on non-strapping GPIOs)
- **Audio:** Passive piezo buzzer
- **1S-6S LiPo Sense (max 25.2V):** `100k Ohm` (1%) + `10k Ohm` (1%) voltage divider (`11:1`) + `3.3V` Zener / BAT54S Schottky clamp + `100nF` filter cap

| Function | GPIO | XIAO Pad | Notes |
| --- | --- | --- | --- |
| `I2C_SDA` | GPIO5 | D4 / SDA | SSD1306 OLED SDA |
| `I2C_SCL` | GPIO6 | D5 / SCL | SSD1306 OLED SCL |
| `BTN_UP` | GPIO1 | D0 | `INPUT_PULLUP` (non-strapping) |
| `BTN_DOWN` | GPIO2 | D1 | `INPUT_PULLUP` (non-strapping) |
| `BTN_ENTER` | GPIO4 | D3 | `INPUT_PULLUP` (non-strapping) |
| `BTN_BACK` | GPIO7 | D8 | `INPUT_PULLUP` (non-strapping) |
| `BUZZER` | GPIO8 | D9 | Piezo buzzer (LEDC PWM) |
| `UART_TX` | GPIO43 | D6 / TX | MSP / CRSF UART TX |
| `UART_RX` | GPIO44 | D7 / RX | MSP / CRSF UART RX |
| `PWM_OUT` | GPIO9 | D10 | Motor/ESC/Servo PWM output |
| `ADC_VBAT` | GPIO3 | D2 / A2 | 1S-6S 100k/10k divider + 3.3V clamp |

See [docs/wiring_guide.md](docs/wiring_guide.md) for the full schematic and Wokwi pin table.
