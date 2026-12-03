# duke-fpv-tool (Bench OS v0.4)

Dual-target **Pocket FPV Drone Field Bench Multitool** featuring a commercial-grade, 100% portable C99 128x64 OLED OS, real **ESP32-S3 / ESP32-C3** PlatformIO firmware with NVS/Preferences persistence, zero-dependency **Windows 60 FPS Win32 GDI cockpit simulator**, and an auto-generated **Wokwi** circuit + single-file Arduino bundle.

## Bench OS v0.4 Highlights

- **Ultra-Clean Commercial OLED UI (`firmware/src/ui/`):** Crisp **7x9 hero numeric typography** (`gfx_draw_num_lg`), rounded pill badges (`gfx_draw_badge`), ticked progress meters (`gfx_progress_bar_ticks`), live status-bar telemetry ticker (active mode, RF/bus health, voltage & `1S–6S` cell count, short warning), and a standardized bottom **Quick-Action Context Strip** on every screen.
- **Smart Crash & Pre-Flight Health Score (`app_triage.c`):** Computes a weighted **0–100% Health Score** and `GO` / `CAUTION` / `FAULT` verdict across `BAT`, `CRS`, `MSP`, and `BUS`, ranks the **#1 probable root cause** (`SHORT DETECTED`, `LOW CELL`, `RX NO LINK`, `FC UART SILENT`, `I2C BUS EMPTY`, `WEAK RF LINK`), and offers one-press `RE-SCAN` plus a toggleable detailed diagnostics matrix.
- **LiPo Pack Health, Sag & Storage Helper (`app_lipo.c`):** Auto-detects `1S–6S` `LiPo`/`LiHV`, shows per-cell nominal voltage, storage-charge delta (`3.80V/cell` target with `CHARGE` / `DISCHG` / `STOR OK` guidance), live peak-to-peak **sag/ripple delta** on the oscilloscope, continuity short buzzer alert, and persistent pack cycle counter.
- **MSP Presets & ELRS Link Diagnostics (`app_msp.c`, `app_crsf.c`, `profiles/`):** Integrated `Cinewhoop`, `Freestyle`, `Race`, and `LongRange` rate/PID presets applied directly via MSP, live 2D artificial horizon + dual-stick gimbals, ELRS link grading (`EXCL`/`GOOD`/`WEAK`/`LOST`) with **RF sensitivity margin (dB)**, and 15 FPV/UAV I2C sensor profiles (`ICM42688`, `SPL06`, `MS5611`, `VL53L1X`, `PCA9685`, `MPU6050`, `BMI270`, `BMP280`, `DPS310`, `QMC5883L`, `HMC5883L`, `INA219`, `AT24C`, `SSD1306`).
- **Dark Commercial Win32 Cockpit (`sim/win32_sim.c`, `sim/mock_drone.c`):** Live cockpit status pills (`BRT`, `FLIP`, `BEEP`, `SCEN`, `PWM`), 5 clickable hardware buttons including one-click **`HOLD ENT (1.6s)`**, fast-repeat `UP`/`DOWN` acceleration, and interactive fault scenarios (`1S–6S`, low-volt sag, RSSI fade, short-circuit, I2C fault, FC silent).

## Effortless 4-Button UX (Muscle Memory Across Every Screen)

| Button | Standard Action |
| --- | --- |
| **`UP` / `DOWN`** | Smooth selection, page switching, or value stepping (with **fast-repeat acceleration** when held). |
| **`ENTER`** | Drill in, toggle option, apply preset, or trigger one-press `RE-SCAN` in Field Triage. |
| **Hold `ENTER` (~1.2–1.5s)** | Guarded/destructive actions: arming/disarming PWM motor output, EEPROM save / FC reboot, resetting pack cycles, or factory settings reset. |
| **`BACK`** | Instant step-back / cancel / safe-exit (always **auto-disarms PWM** immediately when leaving `PWM ESC Test`). |

## Bench & Field Apps

| App | Capabilities |
| --- | --- |
| **Field Triage** (`app_triage.c`) | 0–100% pre-flight Health Score + `GO`/`CAUTION`/`FAULT` badge, ranked #1 root cause, 2x2 subsystem matrix (`BAT`/`CRS`/`MSP`/`BUS`), one-press `RE-SCAN`, and detailed telemetry view (`UP`/`DOWN`). |
| **MSP FC Tuner** (`app_msp.c`) | Betaflight/INAV MSP v1 encoder/decoder + XOR CRC, live 2D artificial horizon, interactive Roll/Pitch/Yaw PID editor, one-press **Rate/PID Presets** (`Cinewhoop`/`Freestyle`/`Race`/`LongRange`), VTX Band/Channel/Power/MHz editor, and guarded EEPROM Save & FC Reboot. |
| **ELRS CRSF Monitor** (`app_crsf.c`) | ExpressLRS CRSF parser + CRC8-DVB-S2, live Mode 2 dual-stick gimbals, 16-channel 11-bit bars (CH1–8 / CH9–16), and link-health diagnostics (LQ%, RSSI, SNR, RF margin dB, Hz, and `EXCL`/`GOOD`/`WEAK`/`LOST` grade). |
| **PWM / ESC Tester** (`app_pwm.c`) | Strictly clamped `900–2100 us` step control (50Hz/300Hz), auto-sweep & `1500 us` center lock, mandatory **1.5s hold-ENTER** arming gate, **0.6s hold-ENTER** safe disarm, instant `BACK` auto-disarm, and live PWM waveform trace. |
| **LiPo & Continuity** (`app_lipo.c`) | Hero 7x9 voltage readout, `1S–6S` `LiPo`/`LiHV` badge, per-cell voltage, `3.80V/c` storage helper (`CHARGE`/`DISCHG`/`STOR OK`), live `VBAT SCOPE` with sag/ripple delta (`mV`), continuity short beeper, and persistent cycle counter. |
| **I2C / UART Sniffer** (`app_sniffer.c`) | I2C bus scanner (`0x08–0x77`) backed by 15 FPV/UAV sensor profiles (`profiles/i2c_devices.c`) + UART baud/protocol detector. |
| **Settings** (`app_settings.c`) | NVS-persisted OLED Contrast (`0..255`), Display Flip 180 (`OFF`/`ON`), Buzzer Mute (`OFF`/`ON`), Auto-Dim (`OFF`/`30s`/`60s`/`120s`), and guarded Reset to Defaults. |

## Quickstart

### 1. Windows 60 FPS Cockpit Simulator & Headless Tests (PowerShell 5.1)
```powershell
.\build.ps1 -Target gen    # Regenerate pinmap.h, Wokwi bundle, and wiring guide
.\build.ps1 -Target test   # Compile & run unit + headless UI navigation tests -> build/frames/
.\build.ps1 -Target sim    # Compile zero-dependency build\duke-fpv-sim.exe
.\build.ps1 -Target all    # Run gen + test + sim
```

Launch `.\build\duke-fpv-sim.exe` for interactive bench simulation:
- **Navigation:** Arrow `Up` / `Down`, `Enter`, `Backspace` / `Esc`, or click the 5 cockpit buttons (`UP`, `DOWN`, `ENTER`, `BACK`, `HOLD ENT`).
- **Live Fault & Pack Injection:** `1`–`6` switch `1S`–`6S` packs, `L` toggles Low-Volt Sag, `F` toggles ELRS RSSI Fade, `S` toggles Continuity Short, `I` toggles I2C Bus Fault, `M` toggles FC UART Silent, `R` resets.
- **Live Hardware Mirroring:** OLED Contrast, Auto-Dim, and Display Flip 180 update the Win32 OLED display in real time and persist via `hal_prefs_save_u32`.

### 2. Instant Wokwi Browser Simulation (Zero Manual Wiring)
1. Open [wokwi.com](https://wokwi.com/) and create a new **ESP32-C3** Arduino project.
2. Paste `wokwi/diagram.json` into **diagram.json**, `wokwi/libraries.txt` into **libraries.txt**, and `wokwi/sketch.ino` into **sketch.ino**.
3. Press **Start Simulation** — the SSD1306 OLED and 4 buttons (`UP`, `DOWN`, `ENTER`, `BACK`) are pre-wired and run against the built-in virtual drone.

### 3. Chip Deployment & ESP32 NVS Persistence (Seeed XIAO ESP32-S3 / ESP32-C3)
```bash
cd firmware
pio run -e seeed_xiao_esp32s3 -t upload
```
- **NVS Persistence:** `hal_esp32.cpp` opens the `"duke_fpv"` ESP32 `Preferences` namespace at boot and persists Settings and battery cycle counts across power cycles.
- **PWM Bench Safety:** `PIN_PWM_OUT` is driven `LOW` at boot and whenever `PWM ESC Test` is disarmed or exited; always remove propellers before bench testing ESCs.

See [docs/wiring_guide.md](docs/wiring_guide.md) for the full hardware BOM, voltage divider schematic, and Wokwi pin table.
