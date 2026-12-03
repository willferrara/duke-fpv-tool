# duke-fpv-tool Wiring Guide & Hardware BOM

Auto-generated from `hardware/pinmap.json` by `tools/gen_hw.py`.

## 1. Production Hardware: Seeed XIAO ESP32-S3 (`TARGET_XIAO_ESP32S3`)

Display: **SSD1306 128x64** I2C (`0x3C`)

| Function | GPIO | XIAO Pad | Notes |
| --- | --- | --- | --- |
| `I2C_SDA` | GPIO5 | D4 / SDA | SSD1306 OLED SDA |
| `I2C_SCL` | GPIO6 | D5 / SCL | SSD1306 OLED SCL |
| `BTN_UP` | GPIO1 | D0 | INPUT_PULLUP (non-strapping) |
| `BTN_DOWN` | GPIO2 | D1 | INPUT_PULLUP (non-strapping) |
| `BTN_ENTER` | GPIO4 | D3 | INPUT_PULLUP (non-strapping) |
| `BTN_BACK` | GPIO7 | D8 | INPUT_PULLUP (non-strapping) |
| `BUZZER` | GPIO8 | D9 | Piezo buzzer (LEDC PWM) |
| `UART_TX` | GPIO43 | D6 / TX | MSP / CRSF UART TX |
| `UART_RX` | GPIO44 | D7 / RX | MSP / CRSF UART RX |
| `PWM_OUT` | GPIO9 | D10 | Motor/ESC/Servo PWM / DShot output |
| `ADC_VBAT` | GPIO3 | D2 / A2 | 1S-6S 100k/10k divider + 3.3V clamp |

## 2. Wokwi Simulation Hardware: ESP32-C3 DevKitM-1 (`TARGET_WOKWI_ESP32C3`)

| Function | GPIO | Wokwi Pin | Notes |
| --- | --- | --- | --- |
| `I2C_SDA` | GPIO6 | `6` | SSD1306 OLED SDA |
| `I2C_SCL` | GPIO7 | `7` | SSD1306 OLED SCL |
| `BTN_UP` | GPIO0 | `0` | UP pushbutton (INPUT_PULLUP) |
| `BTN_DOWN` | GPIO1 | `1` | DOWN pushbutton (INPUT_PULLUP) |
| `BTN_ENTER` | GPIO3 | `3` | ENTER pushbutton (INPUT_PULLUP) |
| `BTN_BACK` | GPIO4 | `4` | BACK pushbutton (INPUT_PULLUP) |
| `BUZZER` | GPIO5 | `5` | Piezo buzzer |
| `UART_TX` | GPIO21 | `TX` | UART TX / Serial Monitor |
| `UART_RX` | GPIO20 | `RX` | UART RX / Serial Monitor |
| `PWM_OUT` | GPIO10 | `10` | ESC/Servo PWM output |
| `ADC_VBAT` | GPIO2 | `2` | 1S-6S ADC sense input |

## 3. 1S-6S LiPo Voltage Divider & Protection BOM

- **Range:** 1S-6S LiPo/LiHV (up to 25.2V full 6S)
- **R_top (VBAT+ to ADC):** `100k Ohm`, 1% metal film (0805 or 1/4W)
- **R_bottom (ADC to GND):** `10k Ohm`, 1% metal film (0805 or 1/4W)
- **Divider Ratio:** `11:1` (`V_adc = V_bat / 11.0`, so `25.2V -> 2.29V` safely inside ESP32 3.3V ADC range)
- **Overvoltage Clamp:** 3.3V Zener (BZX84C3V3) + BAT54S Schottky to 3V3
- **Filter Cap:** `100nF` ceramic from `ADC_VBAT` to `GND` for switching-noise rejection
- **Buttons:** 4x tactile SPST switches wired between GPIO and `GND` (internal `INPUT_PULLUP` enabled)
- **Buzzer:** 5V/3.3V passive piezo buzzer driven via NPN/MOSFET or direct GPIO with 100 Ohm series resistor

```text
VBAT+ (1S-6S, max 25.2V)
   |
 [100k 1%]
   |----------> ADC_VBAT (GPIO3 / D2 on XIAO ESP32-S3)
   |      |----> [3.3V Zener / BAT54S clamp to 3V3/GND]
   |      |----> [100nF cap to GND]
 [10k 1%]
   |
  GND
```
