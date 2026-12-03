#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>

#include "../firmware/src/hal/hal.h"
#include "../firmware/src/ui/menu.h"
#include "mock_drone.h"

#define OLED_SCALE      6
#define OLED_DRAW_W     (HAL_DISPLAY_W * OLED_SCALE)
#define OLED_DRAW_H     (HAL_DISPLAY_H * OLED_SCALE)
#define BEZEL_PAD_X     36
#define BEZEL_PAD_TOP   56
#define BTN_AREA_H      128
#define WIN_CLIENT_W    (OLED_DRAW_W + BEZEL_PAD_X * 2)
#define WIN_CLIENT_H    (BEZEL_PAD_TOP + OLED_DRAW_H + BTN_AREA_H)
#define UI_BTN_COUNT    5 /* UP, DOWN, ENTER, BACK, HOLD ENTER */

typedef struct {
    RECT rc;
    const char *label;
    const char *sublabel;
    int action_id; /* 0..3 = HAL_BTN_*, 4 = auto HOLD ENTER */
} ui_btn_t;

static ui_btn_t s_ui_btns[UI_BTN_COUNT];
static uint32_t s_rgb_pixels[HAL_DISPLAY_W * HAL_DISPLAY_H];
static bool s_key_down[HAL_BTN_COUNT];
static bool s_mouse_down[HAL_BTN_COUNT];
static bool s_btn_state[HAL_BTN_COUNT];
static uint32_t s_btn_press_start[HAL_BTN_COUNT];
static uint32_t s_btn_last_repeat[HAL_BTN_COUNT];
static bool s_btn_hold_fired[HAL_BTN_COUNT];
static hal_btn_event_t s_btn_evt[HAL_BTN_COUNT];
static LARGE_INTEGER s_qpc_freq;
static LARGE_INTEGER s_qpc_t0;
static int s_mouse_btn_idx = -1;
static uint32_t s_auto_hold_until_ms = 0U;

/* Live OLED / audio hardware mirror state */
static uint8_t s_oled_contrast = 200U;
static bool s_oled_flipped = false;
static bool s_buzzer_muted = false;

static uint32_t sim_now_ms(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint32_t)(((now.QuadPart - s_qpc_t0.QuadPart) * 1000LL) / s_qpc_freq.QuadPart);
}

static uint32_t scale_rgb_contrast(uint32_t rgb, uint8_t contrast) {
    uint32_t scale = 28U + ((uint32_t)contrast * 227U) / 255U;
    uint32_t r = (((rgb >> 16) & 0xFFU) * scale) / 255U;
    uint32_t g = (((rgb >> 8) & 0xFFU) * scale) / 255U;
    uint32_t b = ((rgb & 0xFFU) * scale) / 255U;
    return (r << 16) | (g << 8) | b;
}

/* ==================== Win32 HAL Implementation ==================== */
uint32_t hal_millis(void) {
    return sim_now_ms();
}

void hal_display_flush(const uint8_t *fb) {
    int x, y;
    for (y = 0; y < HAL_DISPLAY_H; y++) {
        int page = y >> 3;
        uint8_t mask = (uint8_t)(1U << (y & 7));
        for (x = 0; x < HAL_DISPLAY_W; x++) {
            bool on = (fb[page * HAL_DISPLAY_W + x] & mask) != 0;
            int dst_x = s_oled_flipped ? (HAL_DISPLAY_W - 1 - x) : x;
            int dst_y = s_oled_flipped ? (HAL_DISPLAY_H - 1 - y) : y;
            uint32_t base_col = on ? ((y < 10) ? 0x00FFD84AU : 0x004CEEFFU) : 0x00080B10U;
            uint32_t col = on ? scale_rgb_contrast(base_col, s_oled_contrast) : base_col;
            s_rgb_pixels[dst_y * HAL_DISPLAY_W + dst_x] = col;
        }
    }
}

void hal_display_set_contrast(uint8_t contrast) {
    s_oled_contrast = contrast;
}

void hal_display_set_flip(bool flipped) {
    s_oled_flipped = flipped;
}

hal_btn_event_t hal_btn_poll(hal_btn_id_t btn) {
    hal_btn_event_t ev;
    if (btn < 0 || btn >= HAL_BTN_COUNT) return HAL_EVT_NONE;
    ev = s_btn_evt[btn];
    s_btn_evt[btn] = HAL_EVT_NONE;
    return ev;
}

bool hal_btn_is_down(hal_btn_id_t btn) {
    if (btn < 0 || btn >= HAL_BTN_COUNT) return false;
    return s_btn_state[btn];
}

uint32_t hal_btn_held_ms(hal_btn_id_t btn) {
    if (btn < 0 || btn >= HAL_BTN_COUNT) return 0;
    if (!s_btn_state[btn]) return 0;
    return sim_now_ms() - s_btn_press_start[btn];
}

void hal_buzzer_tone(uint16_t freq_hz, uint16_t duration_ms) {
    (void)freq_hz; (void)duration_ms;
}
void hal_buzzer_stop(void) {}
void hal_buzzer_set_muted(bool muted) { s_buzzer_muted = muted; }
bool hal_buzzer_is_muted(void) { return s_buzzer_muted; }

size_t hal_msp_write(const uint8_t *buf, size_t len) { return mock_drone_msp_tx(buf, len); }
size_t hal_msp_read(uint8_t *buf, size_t max_len) { return mock_drone_msp_rx(buf, max_len); }
size_t hal_crsf_read(uint8_t *buf, size_t max_len) { return mock_drone_crsf_rx(buf, max_len); }
void hal_pwm_set_us(uint16_t us, uint16_t freq_hz, bool enabled) { mock_drone_set_pwm(us, freq_hz, enabled); }
uint32_t hal_adc_read_mv(void) { return mock_drone_get_vbat_mv(); }
uint16_t hal_continuity_read_ohm(void) { return mock_drone_get_continuity_ohm(); }
bool hal_i2c_probe(uint8_t addr) { return mock_drone_i2c_probe(addr); }
void hal_uart_sniff_poll(hal_uart_sniff_t *out) { mock_drone_uart_sniff(out); }
uint32_t hal_nv_get_cycles(void) { return mock_drone_get_cycles(); }
void hal_nv_set_cycles(uint32_t cycles) { mock_drone_set_cycles(cycles); }

uint8_t hal_self_test(void) {
    return (uint8_t)(HAL_SELFTEST_OLED | HAL_SELFTEST_ADC | HAL_SELFTEST_UART | HAL_SELFTEST_PWM);
}

bool hal_nv_load_settings(hal_settings_t *out) { return mock_drone_load_settings(out); }
void hal_nv_save_settings(const hal_settings_t *in) { mock_drone_save_settings(in); }
bool hal_prefs_load_u32(const char *key, uint32_t *out_val) { return mock_drone_prefs_load_u32(key, out_val); }
bool hal_prefs_save_u32(const char *key, uint32_t val) { return mock_drone_prefs_save_u32(key, val); }

static void update_buttons(void) {
    uint32_t now = sim_now_ms();
    int i;
    bool auto_hold_active = (s_auto_hold_until_ms != 0U && now < s_auto_hold_until_ms);
    if (!auto_hold_active) {
        s_auto_hold_until_ms = 0U;
    }

    for (i = 0; i < HAL_BTN_COUNT; i++) {
        bool pressed = s_key_down[i] || s_mouse_down[i] ||
                       (i == HAL_BTN_ENTER && auto_hold_active);
        if (pressed != s_btn_state[i]) {
            s_btn_state[i] = pressed;
            if (pressed) {
                s_btn_press_start[i] = now;
                s_btn_last_repeat[i] = now;
                s_btn_hold_fired[i] = false;
                s_btn_evt[i] = HAL_EVT_PRESS;
            }
        } else if (pressed) {
            uint32_t held = now - s_btn_press_start[i];
            if ((i == HAL_BTN_UP || i == HAL_BTN_DOWN) && held >= 400U) {
                uint32_t interval = (held >= 1000U) ? 60U : 120U;
                if ((now - s_btn_last_repeat[i]) >= interval) {
                    s_btn_last_repeat[i] = now;
                    s_btn_evt[i] = HAL_EVT_PRESS;
                }
            } else if (!s_btn_hold_fired[i] && held >= 600U) {
                s_btn_hold_fired[i] = true;
                s_btn_evt[i] = HAL_EVT_HOLD;
            }
        }
    }
}

static void init_layout(void) {
    int y = BEZEL_PAD_TOP + OLED_DRAW_H + 22;
    int bw = 136;
    int bh = 48;
    int gap = 16;
    int total_w = bw * UI_BTN_COUNT + gap * (UI_BTN_COUNT - 1);
    int x0 = (WIN_CLIENT_W - total_w) / 2;
    static const char *kLabels[UI_BTN_COUNT]    = { "UP",   "DOWN", "ENTER", "BACK", "HOLD ENT" };
    static const char *kSubLabels[UI_BTN_COUNT] = { "[Up]", "[Dn]", "[Ent]", "[Esc]", "[1.6s]"  };
    int i;
    for (i = 0; i < UI_BTN_COUNT; i++) {
        s_ui_btns[i].action_id = i;
        s_ui_btns[i].label = kLabels[i];
        s_ui_btns[i].sublabel = kSubLabels[i];
        s_ui_btns[i].rc.left = x0 + i * (bw + gap);
        s_ui_btns[i].rc.top = y;
        s_ui_btns[i].rc.right = s_ui_btns[i].rc.left + bw;
        s_ui_btns[i].rc.bottom = y + bh;
    }
}

static void draw_pill(HDC hdc, int x, int y, int w, int h, COLORREF fill, COLORREF border,
                      COLORREF txt_col, const char *text) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    RECT rc = { x, y, x + w, y + h };
    HGDIOBJ old_br = SelectObject(hdc, br);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
    SetTextColor(hdc, txt_col);
    DrawTextA(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);
}

static void draw_window(HDC hdc) {
    RECT full = { 0, 0, WIN_CLIENT_W, WIN_CLIENT_H };
    HBRUSH bg = CreateSolidBrush(RGB(14, 17, 23));
    HBRUSH bezel = CreateSolidBrush(RGB(7, 9, 13));
    HPEN border = CreatePen(PS_SOLID, 2, RGB(50, 74, 102));
    HPEN inner_glow = CreatePen(PS_SOLID, 1, RGB(26, 98, 122));
    BITMAPINFO bmi;
    char pill_buf[32];
    int i;
    bool pwm_armed = mock_drone_get_pwm_enabled();
    bool is_fault = (mock_drone_get_scenario() != MOCK_SCEN_NOMINAL);

    FillRect(hdc, &full, bg);
    SetBkMode(hdc, TRANSPARENT);

    /* Top cockpit title + live mode/status pills */
    SetTextColor(hdc, RGB(215, 232, 248));
    TextOutA(hdc, BEZEL_PAD_X, 16, "DUKE FPV BENCH OS v0.4", 22);

    snprintf(pill_buf, sizeof(pill_buf), "BRT:%u", (unsigned)s_oled_contrast);
    draw_pill(hdc, 248, 12, 74, 22, RGB(24, 30, 40), RGB(54, 68, 88), RGB(175, 198, 220), pill_buf);

    snprintf(pill_buf, sizeof(pill_buf), "FLIP:%s", s_oled_flipped ? "180" : "0");
    draw_pill(hdc, 330, 12, 74, 22, RGB(24, 30, 40), RGB(54, 68, 88), RGB(175, 198, 220), pill_buf);

    snprintf(pill_buf, sizeof(pill_buf), "BEEP:%s", s_buzzer_muted ? "MUTE" : "ON");
    draw_pill(hdc, 412, 12, 82, 22, RGB(24, 30, 40), RGB(54, 68, 88), RGB(175, 198, 220), pill_buf);

    snprintf(pill_buf, sizeof(pill_buf), "SCEN:%s", mock_drone_get_scenario_name());
    draw_pill(hdc, 502, 12, 138, 22,
              is_fault ? RGB(92, 30, 30) : RGB(22, 62, 46),
              is_fault ? RGB(220, 80, 80) : RGB(60, 185, 125),
              RGB(245, 248, 252), pill_buf);

    snprintf(pill_buf, sizeof(pill_buf), "PWM:%s", pwm_armed ? "ARMED" : "SAFE");
    draw_pill(hdc, 648, 12, 118, 22,
              pwm_armed ? RGB(130, 42, 24) : RGB(24, 36, 48),
              pwm_armed ? RGB(255, 128, 64) : RGB(70, 120, 160),
              RGB(255, 255, 255), pill_buf);

    /* Dark commercial OLED bezel with subtle cyan edge accent */
    SelectObject(hdc, bezel);
    SelectObject(hdc, border);
    RoundRect(hdc, BEZEL_PAD_X - 10, BEZEL_PAD_TOP - 10,
              BEZEL_PAD_X + OLED_DRAW_W + 10, BEZEL_PAD_TOP + OLED_DRAW_H + 10, 14, 14);
    SelectObject(hdc, inner_glow);
    RoundRect(hdc, BEZEL_PAD_X - 4, BEZEL_PAD_TOP - 4,
              BEZEL_PAD_X + OLED_DRAW_W + 4, BEZEL_PAD_TOP + OLED_DRAW_H + 4, 8, 8);

    /* Blit 128x64 framebuffer scaled 6x */
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = HAL_DISPLAY_W;
    bmi.bmiHeader.biHeight = -HAL_DISPLAY_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    StretchDIBits(hdc,
                  BEZEL_PAD_X, BEZEL_PAD_TOP, OLED_DRAW_W, OLED_DRAW_H,
                  0, 0, HAL_DISPLAY_W, HAL_DISPLAY_H,
                  s_rgb_pixels, &bmi, DIB_RGB_COLORS, SRCCOPY);

    /* Draw 5 tactile cockpit buttons (UP, DOWN, ENTER, BACK, HOLD ENTER) */
    for (i = 0; i < UI_BTN_COUNT; i++) {
        bool is_hold_btn = (i == 4);
        bool down = is_hold_btn ? (s_auto_hold_until_ms != 0U) : s_btn_state[i];
        COLORREF fill = down ? (is_hold_btn ? RGB(175, 82, 26) : RGB(40, 122, 198))
                             : (is_hold_btn ? RGB(44, 34, 28) : RGB(28, 34, 44));
        COLORREF pen_col = down ? RGB(120, 210, 255) : RGB(64, 78, 98);
        HBRUSH bbrush = CreateSolidBrush(fill);
        HPEN bpen = CreatePen(PS_SOLID, 1, pen_col);
        RECT rc = s_ui_btns[i].rc;
        RECT top_rc = { rc.left, rc.top + 6, rc.right, rc.top + 26 };
        RECT bot_rc = { rc.left, rc.top + 26, rc.right, rc.bottom - 4 };

        SelectObject(hdc, bbrush);
        SelectObject(hdc, bpen);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 10, 10);

        SetTextColor(hdc, down ? RGB(255, 255, 255) : RGB(220, 232, 244));
        DrawTextA(hdc, s_ui_btns[i].label, -1, &top_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SetTextColor(hdc, down ? RGB(220, 240, 255) : RGB(130, 150, 174));
        DrawTextA(hdc, s_ui_btns[i].sublabel, -1, &bot_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        DeleteObject(bbrush);
        DeleteObject(bpen);
    }

    /* Footer hotkey legend */
    SetTextColor(hdc, RGB(128, 146, 168));
    TextOutA(hdc, BEZEL_PAD_X, WIN_CLIENT_H - 36,
             "Packs: [1-6] 1S..6S LiPo   Faults: [L] Low-Sag  [F] RSSI Fade  [S] Short  [I] I2C Fault  [M] FC Silent  [R] Reset", 114);

    DeleteObject(inner_glow);
    DeleteObject(border);
    DeleteObject(bezel);
    DeleteObject(bg);
}

static void handle_key(WPARAM vk, bool down) {
    switch (vk) {
    case VK_UP:     s_key_down[HAL_BTN_UP] = down; break;
    case VK_DOWN:   s_key_down[HAL_BTN_DOWN] = down; break;
    case VK_RETURN: s_key_down[HAL_BTN_ENTER] = down; break;
    case VK_BACK:
    case VK_ESCAPE: s_key_down[HAL_BTN_BACK] = down; break;
    default: break;
    }
    if (down) {
        if (vk >= '1' && vk <= '6') {
            uint8_t cells = (uint8_t)(vk - '0');
            char msg[24];
            mock_drone_set_cells(cells);
            snprintf(msg, sizeof(msg), "PACK: %uS LIPO", (unsigned)cells);
            ui_toast_show(msg, 800);
        } else if (vk == 'F') {
            mock_drone_toggle_rssi_fade();
            ui_toast_show("TOGGLE RF FADE", 800);
        } else if (vk == 'S') {
            mock_drone_toggle_short();
            ui_toast_show("TOGGLE SHORT", 800);
        } else if (vk == 'L') {
            mock_drone_toggle_sag_mode();
            ui_toast_show("TOGGLE LOW SAG", 800);
        } else if (vk == 'I') {
            mock_drone_toggle_i2c_fault();
            ui_toast_show("TOGGLE I2C FLT", 800);
        } else if (vk == 'M') {
            mock_drone_toggle_msp_enabled();
            ui_toast_show("TOGGLE FC UART", 800);
        } else if (vk == 'R') {
            mock_drone_reset();
            os_init();
            ui_toast_show("SIM RESET", 800);
        }
    }
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        HDC memdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, WIN_CLIENT_W, WIN_CLIENT_H);
        HGDIOBJ old = SelectObject(memdc, bmp);
        draw_window(memdc);
        BitBlt(hdc, 0, 0, WIN_CLIENT_W, WIN_CLIENT_H, memdc, 0, 0, SRCCOPY);
        SelectObject(memdc, old);
        DeleteObject(bmp);
        DeleteDC(memdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = { (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
        int i;
        for (i = 0; i < UI_BTN_COUNT; i++) {
            if (PtInRect(&s_ui_btns[i].rc, pt)) {
                if (i == 4) {
                    /* Trigger 1.6s auto-hold on ENTER */
                    s_auto_hold_until_ms = sim_now_ms() + 1600U;
                } else {
                    s_mouse_btn_idx = i;
                    s_mouse_down[i] = true;
                    SetCapture(hwnd);
                }
                break;
            }
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (s_mouse_btn_idx >= 0) {
            s_mouse_down[s_mouse_btn_idx] = false;
            s_mouse_btn_idx = -1;
            ReleaseCapture();
        }
        return 0;
    case WM_KEYDOWN:
        if ((lp & (1L << 30)) == 0) {
            handle_key(wp, true);
        }
        return 0;
    case WM_KEYUP:
        handle_key(wp, false);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    WNDCLASSA wc;
    RECT wr = { 0, 0, WIN_CLIENT_W, WIN_CLIENT_H };
    HWND hwnd;
    MSG msg;
    LARGE_INTEGER next_frame, now_qpc;
    LONGLONG frame_ticks;
    bool running = true;

    (void)hPrev; (void)lpCmd;
    QueryPerformanceFrequency(&s_qpc_freq);
    QueryPerformanceCounter(&s_qpc_t0);
    frame_ticks = s_qpc_freq.QuadPart / 60LL;
    next_frame = s_qpc_t0;

    init_layout();
    mock_drone_init();
    os_init();

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = "DukeFpvSimWnd";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    AdjustWindowRect(&wr, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    hwnd = CreateWindowA(wc.lpszClassName, "duke-fpv-tool Bench OS v0.4",
                         WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                         CW_USEDEFAULT, CW_USEDEFAULT,
                         wr.right - wr.left, wr.bottom - wr.top,
                         NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    /* Smooth 60 FPS high-resolution frame pacing loop */
    while (running) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!running) break;

        QueryPerformanceCounter(&now_qpc);
        if (now_qpc.QuadPart >= next_frame.QuadPart) {
            uint32_t now_ms = sim_now_ms();
            next_frame.QuadPart += frame_ticks;
            if (now_qpc.QuadPart > next_frame.QuadPart + frame_ticks * 4LL) {
                next_frame.QuadPart = now_qpc.QuadPart + frame_ticks;
            }
            update_buttons();
            mock_drone_tick(now_ms);
            os_tick(now_ms);
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
        } else {
            Sleep(1);
        }
    }
    return 0;
}
