#include "app_sniffer.h"
#include "../ui/menu.h"
#include <string.h>

#define SNIFF_MAX_DEVS 16

static uint8_t s_devs[SNIFF_MAX_DEVS];
static int s_dev_count;
static int s_scroll;
static bool s_uart_view;
static hal_uart_sniff_t s_uart_info;

const char *sniffer_identify_i2c(uint8_t addr) {
    switch (addr) {
    case 0x0D: return "QMC5883L Mag";
    case 0x1E: return "HMC5883L Mag";
    case 0x3C:
    case 0x3D: return "SSD1306 OLED";
    case 0x40: return "INA219 Curr";
    case 0x50: return "AT24C EEPROM";
    case 0x68: return "MPU6050 IMU";
    case 0x69: return "BMI270 IMU";
    case 0x76:
    case 0x77: return "BMP280 Baro";
    default:   return "Unknown I2C";
    }
}

static void run_i2c_scan(void) {
    uint8_t addr;
    s_dev_count = 0;
    s_scroll = 0;
    for (addr = 0x08U; addr <= 0x77U; addr++) {
        if (hal_i2c_probe(addr)) {
            if (s_dev_count < SNIFF_MAX_DEVS) {
                s_devs[s_dev_count++] = addr;
            }
        }
    }
}

void app_sniffer_init(void) {
    s_dev_count = 0;
    s_scroll = 0;
    s_uart_view = false;
    memset(&s_uart_info, 0, sizeof(s_uart_info));
}

void app_sniffer_enter(void) {
    s_uart_view = false;
    run_i2c_scan();
    hal_uart_sniff_poll(&s_uart_info);
}

void app_sniffer_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                      hal_btn_event_t enter, hal_btn_event_t back) {
    (void)now_ms;
    (void)back;

    hal_uart_sniff_poll(&s_uart_info);

    if (enter == HAL_EVT_PRESS) {
        if (!s_uart_view) {
            run_i2c_scan();
            ui_toast_show("I2C SCANNED", 700);
        } else {
            ui_toast_show("UART PROBING", 700);
        }
    }

    if (up == HAL_EVT_PRESS) {
        if (!s_uart_view && s_scroll > 0) {
            s_scroll--;
        } else {
            s_uart_view = !s_uart_view;
        }
    } else if (down == HAL_EVT_PRESS) {
        if (!s_uart_view && (s_scroll + 3) < s_dev_count) {
            s_scroll++;
        } else {
            s_uart_view = !s_uart_view;
        }
    }
}

void app_sniffer_render(gfx_t *g, uint32_t now_ms) {
    int i;
    (void)now_ms;

    if (s_uart_view) {
        gfx_draw_str(g, 2, 12, "UART BAUD/PROTO");
        if (s_uart_info.detected) {
            gfx_printf(g, 2, 24, "BAUD : %lu bps", (unsigned long)s_uart_info.baud);
            gfx_printf(g, 2, 35, "PROTO: %s", s_uart_info.proto);
            gfx_printf(g, 2, 46, "BYTES: %lu", (unsigned long)s_uart_info.bytes_seen);
        } else {
            gfx_draw_str(g, 2, 28, "LISTENING ON UART...");
            gfx_draw_str(g, 2, 40, "115200 / 420000 bps");
        }
        gfx_draw_str(g, 2, 55, "UP/DN:I2C  ENT:PROBE");
        return;
    }

    gfx_printf(g, 2, 12, "I2C SCAN (%d FOUND)", s_dev_count);
    if (s_dev_count == 0) {
        gfx_draw_str(g, 2, 28, "No I2C devices found");
    } else {
        for (i = 0; i < 3; i++) {
            int idx = s_scroll + i;
            if (idx >= s_dev_count) break;
            gfx_printf(g, 2, 23 + i * 10, "0x%02X %s",
                       (unsigned)s_devs[idx],
                       sniffer_identify_i2c(s_devs[idx]));
        }
    }
    gfx_draw_str(g, 2, 55, "UP/DN:UART ENT:SCAN");
}
