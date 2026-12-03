# duke-fpv-tool

Dual-target **Pocket FPV Drone Field Bench Multitool** featuring a 100% portable C99 128x64 OLED OS, real **ESP32-S3 / ESP32-C3** PlatformIO firmware, zero-dependency **Windows 60 FPS Win32 GDI simulator**, and an auto-generated **Wokwi** circuit + single-file Arduino bundle.

## Features & Bench Apps

| App | Capabilities |
| --- | --- |
| **MSP FC Tuner** (`app_msp.c`) | Betaflight/INAV MSP v1 encoder/decoder + XOR CRC, live gyro/attitude artificial horizon, interactive Roll/Pitch/Yaw PID editor, VTX Band/Channel/Power editor, EEPROM Save & FC Reboot confirm |
| **ELRS CRSF Monitor** (`app_crsf.c`) | ExpressLRS CRSF frame parser + CRC8-DVB-S2 verification, live 16-channel 11-bit stick bar graphs (CH1-8 / CH9-16), LQ%, RSSI (dBm), SNR (dB), and packet rate (Hz) |
| **PWM / ESC Tester** (`app_pwm.c`) | `1000-2000 us` step control (50Hz/300Hz), auto-sweep mode, instant `1500 us` center lock, mandatory **1.5s hold-ENTER** arming safety gate with instant BACK disarm |
| **LiPo & Continuity** (`app_lipo.c`) | 1S-6S auto-cell detection, total & per-cell voltage, storage-charge delta (`3.80V/cell`), SoC bar, low-ohm continuity short beeper, and persistent pack cycle counter |
| **I2C / UART Sniffer** (`app_sniffer.c`) | I2C bus scanner (`0x08-0x77`) identifying common drone sensors (`MPU6050`, `BMI270`, `BMP280`, `QMC5883L`, `SSD1306`) + UART baud/protocol detector |

## Repository Layout

- `hardware/pinmap.json` + `tools/gen_hw.py` — Single-source hardware pinmap generator producing `firmware/include/pinmap.h`, `wokwi/diagram.json`, `wokwi/libraries.txt`, `wokwi/sketch.ino`, and `docs/wiring_guide.md`.
- `firmware/` — PlatformIO project (`seeed_xiao_esp32s3` & `esp32c3_wokwi`), strict C99 HAL (`src/hal/hal.h`), real ESP32 Arduino HAL (`src/hal/hal_esp32.cpp`), 5x7 OLED graphics/menu (`src/ui/`), and all 5 bench apps (`src/apps/`).
- `sim/` — Virtual drone backend (`mock_drone.c`), pure Win32 GDI 60 FPS simulator (`win32_sim.c`), and automated headless verification suite (`headless_test.c`).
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
- **Navigation:** Arrow `Up` / `Down`, `Enter` (hold 1.5s to arm PWM), `Backspace` / `Esc`, or click the on-screen bezel buttons.
- **Live Fault/Event Injection:** `1`-`4` switch `1S`/`3S`/`4S`/`6S` LiPo packs, `5` toggles ELRS RSSI fade, `6` toggles continuity short, `R` resets.

### 2. Instant Wokwi Browser Simulation (Zero Manual Wiring)
1. Open [wokwi.com](https://wokwi.com/) and create a new **ESP32-C3** Arduino project.
2. Paste `wokwi/diagram.json` into **diagram.json**, `wokwi/libraries.txt` into **libraries.txt**, and `wokwi/sketch.ino` into **sketch.ino**.
3. Press **Start Simulation** — the SSD1306 OLED and 4 color-coded buttons (`UP`, `DOWN`, `ENTER`, `BACK`) are pre-wired and run immediately against the built-in virtual drone.

### 3. PlatformIO Hardware Flash (Seeed XIAO ESP32-S3)
```bash
cd firmware
pio run -e seeed_xiao_esp32s3 -t upload
```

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
