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
#define BEZEL_PAD_TOP   44
#define BTN_AREA_H      112
#define WIN_CLIENT_W    (OLED_DRAW_W + BEZEL_PAD_X * 2)
#define WIN_CLIENT_H    (BEZEL_PAD_TOP + OLED_DRAW_H + BTN_AREA_H)

typedef struct {
    RECT rc;
    const char *label;
    hal_btn_id_t id;
} ui_btn_t;

static ui_btn_t s_ui_btns[HAL_BTN_COUNT];
static uint32_t s_rgb_pixels[HAL_DISPLAY_W * HAL_DISPLAY_H];
static bool s_key_down[HAL_BTN_COUNT];
static bool s_mouse_down[HAL_BTN_COUNT];
static bool s_btn_state[HAL_BTN_COUNT];
static uint32_t s_btn_press_start[HAL_BTN_COUNT];
static bool s_btn_hold_fired[HAL_BTN_COUNT];
static hal_btn_event_t s_btn_evt[HAL_BTN_COUNT];
static LARGE_INTEGER s_qpc_freq;
static LARGE_INTEGER s_qpc_t0;
static int s_mouse_btn_idx = -1;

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
            uint32_t base_col = on ? ((y < 10) ? 0x00FFD84AU : 0x004CEEFFU) : 0x000A0D12U;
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

bool hal_nv_load_settings(hal_settings_t *out) {
    return mock_drone_load_settings(out);
}

void hal_nv_save_settings(const hal_settings_t *in) {
    mock_drone_save_settings(in);
}

bool hal_prefs_load_u32(const char *key, uint32_t *out_val) {
    return mock_drone_prefs_load_u32(key, out_val);
}

bool hal_prefs_save_u32(const char *key, uint32_t val) {
    return mock_drone_prefs_save_u32(key, val);
}

static void update_buttons(void) {
    uint32_t now = sim_now_ms();
    int i;
    for (i = 0; i < HAL_BTN_COUNT; i++) {
        bool pressed = s_key_down[i] || s_mouse_down[i];
        if (pressed != s_btn_state[i]) {
            s_btn_state[i] = pressed;
            if (pressed) {
                s_btn_press_start[i] = now;
                s_btn_hold_fired[i] = false;
                s_btn_evt[i] = HAL_EVT_PRESS;
            }
        } else if (pressed && !s_btn_hold_fired[i] && (now - s_btn_press_start[i]) >= 600U) {
            s_btn_hold_fired[i] = true;
            s_btn_evt[i] = HAL_EVT_HOLD;
        }
    }
}

static void init_layout(void) {
    int y = BEZEL_PAD_TOP + OLED_DRAW_H + 22;
    int bw = 148;
    int bh = 44;
    int gap = 24;
    int total_w = bw * 4 + gap * 3;
    int x0 = (WIN_CLIENT_W - total_w) / 2;
    static const char *kLabels[4] = { "UP (Up)", "DOWN (Dn)", "ENTER (Ent)", "BACK (Bksp)" };
    int i;
    for (i = 0; i < 4; i++) {
        s_ui_btns[i].id = (hal_btn_id_t)i;
        s_ui_btns[i].label = kLabels[i];
        s_ui_btns[i].rc.left = x0 + i * (bw + gap);
        s_ui_btns[i].rc.top = y;
        s_ui_btns[i].rc.right = s_ui_btns[i].rc.left + bw;
        s_ui_btns[i].rc.bottom = y + bh;
    }
}

static void draw_window(HDC hdc) {
    RECT full = { 0, 0, WIN_CLIENT_W, WIN_CLIENT_H };
    HBRUSH bg = CreateSolidBrush(RGB(22, 25, 31));
    HBRUSH bezel = CreateSolidBrush(RGB(12, 14, 18));
    HPEN border = CreatePen(PS_SOLID, 2, RGB(58, 66, 80));
    BITMAPINFO bmi;
    char hdr[128];
    int i;

    FillRect(hdc, &full, bg);

    /* Title header with live hardware state */
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(180, 198, 220));
    snprintf(hdr, sizeof(hdr),
             "DUKE FPV OS v0.3  |  128x64 OLED (60 FPS)  |  BRT:%3u  FLIP:%s  BEEP:%s",
             (unsigned)s_oled_contrast,
             s_oled_flipped ? "180" : "0  ",
             s_buzzer_muted ? "MUTE" : "ON  ");
    TextOutA(hdc, BEZEL_PAD_X, 14, hdr, (int)strlen(hdr));

    /* OLED bezel frame */
    SelectObject(hdc, bezel);
    SelectObject(hdc, border);
    RoundRect(hdc, BEZEL_PAD_X - 8, BEZEL_PAD_TOP - 8,
              BEZEL_PAD_X + OLED_DRAW_W + 8, BEZEL_PAD_TOP + OLED_DRAW_H + 8, 12, 12);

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

    /* Draw 4 tactile buttons */
    for (i = 0; i < HAL_BTN_COUNT; i++) {
        bool down = s_btn_state[i];
        HBRUSH bbrush = CreateSolidBrush(down ? RGB(52, 118, 190) : RGB(38, 44, 56));
        RECT rc = s_ui_btns[i].rc;
        SelectObject(hdc, bbrush);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 10, 10);
        SetTextColor(hdc, down ? RGB(255, 255, 255) : RGB(210, 220, 232));
        DrawTextA(hdc, s_ui_btns[i].label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DeleteObject(bbrush);
    }

    /* Footer hotkey legend */
    SetTextColor(hdc, RGB(125, 138, 155));
    TextOutA(hdc, BEZEL_PAD_X, WIN_CLIENT_H - 28,
             "Hotkeys: [1-4] 1S/3S/4S/6S LiPo  [5] RSSI Fade  [6] Short-Circuit  [R] Reset", 76);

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
        if (vk == '1') { mock_drone_set_cells(1); ui_toast_show("MOCK: 1S LIPO", 800); }
        else if (vk == '2') { mock_drone_set_cells(3); ui_toast_show("MOCK: 3S LIPO", 800); }
        else if (vk == '3') { mock_drone_set_cells(4); ui_toast_show("MOCK: 4S LIPO", 800); }
        else if (vk == '4') { mock_drone_set_cells(6); ui_toast_show("MOCK: 6S LIPO", 800); }
        else if (vk == '5') { mock_drone_toggle_rssi_fade(); ui_toast_show("TOGGLE RSSI FADE", 800); }
        else if (vk == '6') { mock_drone_toggle_short(); ui_toast_show("FAULT", 800); }
        else if (vk == 'R') { mock_drone_reset(); os_init(); ui_toast_show("SIM RESET", 800); }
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
        for (i = 0; i < HAL_BTN_COUNT; i++) {
            if (PtInRect(&s_ui_btns[i].rc, pt)) {
                s_mouse_btn_idx = i;
                s_mouse_down[i] = true;
                SetCapture(hwnd);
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
    hwnd = CreateWindowA(wc.lpszClassName, "duke-fpv-tool Simulator v0.3",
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
