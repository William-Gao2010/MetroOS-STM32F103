#include "tftlcd.h"

/* Modern Smartphone Dark Palette (RGB565) */
#define C_BG         0x0000  /* Pure black */
#define C_BAR        0x0861  /* Status & Dock bar */
#define C_CARD       0x10A3  /* Slate card */
#define C_CARD_HI    0x1926  /* Highlighted tile */
#define C_BORDER     0x2965
#define C_WHITE      0xFFFF
#define C_MUTED      0x9CD3
#define C_ACCENT     0x1B9F  /* iOS/Android blue */
#define C_YELLOW     0xFFE0
#define C_CYAN       0x07FF
#define C_GREEN      0x07E0
#define C_DARKGREEN  0x0320
#define C_ORANGE     0xFD20
#define C_RED        0xF800

#define CHART_LEN 64

static int     g_page = 0; /* 0: HOME, 1: CHART, 2: CTRL */
static int     g_drawn_page = -1;
static uint8_t g_light_hist[CHART_LEN];
static uint8_t g_temp_hist[CHART_LEN];
static uint8_t g_hist_cnt = 0;

static int32_t g_light_min = 100, g_light_max = 0;
static int32_t g_temp_min = 999,  g_temp_max = -999;

static char *u_str(char *p, const char *s) {
    while (*s) *p++ = *s++;
    return p;
}

static char *u_int(char *p, int32_t v) {
    char tmp[12];
    int i = 0;
    if (v < 0) { *p++ = '-'; v = -v; }
    if (v == 0) { *p++ = '0'; return p; }
    while (v > 0 && i < 11) { tmp[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) *p++ = tmp[--i];
    return p;
}

static char *u_int2(char *p, int32_t v) {
    if (v < 10) *p++ = '0';
    return u_int(p, v);
}

static char *u_hex16(char *p, uint16_t v) {
    const char hex[] = "0123456789ABCDEF";
    *p++ = '0'; *p++ = 'x';
    *p++ = hex[(v >> 12) & 0xF];
    *p++ = hex[(v >> 8) & 0xF];
    *p++ = hex[(v >> 4) & 0xF];
    *p++ = hex[v & 0xF];
    return p;
}

static void draw_card(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t accent) {
    tftlcd_fill(x, y, x + w - 1, y + h - 1, C_CARD);
    tftlcd_fill(x, y, x + w - 1, y + 1, C_BORDER);
    tftlcd_fill(x, y + h - 2, x + w - 1, y + h - 1, C_BORDER);
    tftlcd_fill(x, y, x + 5, y + h - 1, accent);
}

static void draw_tile(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                      int active, uint16_t on_color, const char *title, const char *sub) {
    uint16_t bg = active ? on_color : C_CARD;
    uint16_t fg = active ? C_BG : C_WHITE;
    uint16_t sf = active ? C_BG : C_MUTED;
    tftlcd_fill(x, y, x + w - 1, y + h - 1, bg);
    tftlcd_fill(x, y, x + w - 1, y + 1, active ? C_WHITE : C_BORDER);
    tftlcd_fill(x, y + h - 2, x + w - 1, y + h - 1, C_BORDER);
    tftlcd_draw_str(x + 16, y + 22, title, fg, bg, 2);
    tftlcd_draw_str(x + 16, y + 58, sub, sf, bg, 2);
}

static void draw_pill(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                      int active, uint16_t col, const char *txt) {
    uint16_t bg = active ? col : C_BG;
    uint16_t fg = active ? C_BG : C_MUTED;
    tftlcd_fill(x, y, x + w - 1, y + h - 1, bg);
    tftlcd_fill(x, y, x + w - 1, y, C_BORDER);
    tftlcd_fill(x, y + h - 1, x + w - 1, y + h - 1, C_BORDER);
    uint16_t len = 0; while (txt[len]) len++;
    tftlcd_draw_str(x + (w - len * 12) / 2, y + (h - 16) / 2, txt, fg, bg, 2);
}

void ui_set_page(int page) {
    if (page < 0) page = 2;
    if (page > 2) page = 0;
    if (page != g_page) {
        g_page = page;
        g_drawn_page = -1;
    }
}

int ui_get_page(void) {
    return g_page;
}

void ui_reset_stats(void) {
    g_hist_cnt = 0;
    g_light_min = 100; g_light_max = 0;
    g_temp_min = 999;  g_temp_max = -999;
}

void ui_record_sample(int32_t light_pct, int32_t temp_x10) {
    if (light_pct < g_light_min) g_light_min = light_pct;
    if (light_pct > g_light_max) g_light_max = light_pct;
    if (temp_x10 < g_temp_min)   g_temp_min = temp_x10;
    if (temp_x10 > g_temp_max)   g_temp_max = temp_x10;

    uint8_t lp = (uint8_t)((light_pct < 0) ? 0 : (light_pct > 100 ? 100 : light_pct));
    int32_t tc = temp_x10 / 10;
    uint8_t tp = (uint8_t)((tc < 0) ? 0 : (tc > 80 ? 80 : tc));

    if (g_hist_cnt < CHART_LEN) {
        g_light_hist[g_hist_cnt] = lp;
        g_temp_hist[g_hist_cnt] = tp;
        g_hist_cnt++;
    } else {
        for (int i = 0; i < CHART_LEN - 1; i++) {
            g_light_hist[i] = g_light_hist[i + 1];
            g_temp_hist[i] = g_temp_hist[i + 1];
        }
        g_light_hist[CHART_LEN - 1] = lp;
        g_temp_hist[CHART_LEN - 1] = tp;
    }
}

static void draw_status_bar(const ui_state_t *st, int full) {
    if (full) {
        tftlcd_fill(0, 0, 479, 44, C_BAR);
        tftlcd_fill(0, 44, 479, 45, C_BORDER);
    }
    char buf[20];
    uint32_t sec = st->uptime_ms / 1000;
    char *p = u_int2(buf, (int32_t)((sec / 60) % 60));
    *p++ = ':';
    p = u_int2(p, (int32_t)(sec % 60));
    *p = '\0';
    tftlcd_draw_str(16, 14, buf, C_WHITE, C_BAR, 2);

    const char *title = (g_page == 0) ? "  HOME   " : ((g_page == 1) ? " CHARTS  " : " CONTROL ");
    tftlcd_draw_str(186, 14, title, C_CYAN, C_BAR, 2);

    /* Heartbeat dot */
    tftlcd_fill(390, 16, 402, 28, st->led0 ? C_GREEN : C_BORDER);

    /* Battery / VDDA indicator */
    tftlcd_fill(416, 12, 460, 32, C_BORDER);
    tftlcd_fill(461, 18, 465, 26, C_BORDER);
    tftlcd_fill(418, 14, 458, 30, C_BG);
    uint16_t bcol = (st->vdda_mv >= 3100) ? C_GREEN : C_ORANGE;
    int bars = (st->vdda_mv >= 3250) ? 38 : ((st->vdda_mv >= 3100) ? 26 : 14);
    tftlcd_fill(419, 15, 419 + (uint16_t)bars, 29, bcol);
}

static void draw_dock(void) {
    tftlcd_fill(0, 716, 479, 717, C_BORDER);
    tftlcd_fill(0, 718, 479, 799, C_BAR);
    const char *tabs[3] = {"HOME", "CHART", "CTRL"};
    for (int i = 0; i < 3; i++) {
        uint16_t x0 = (uint16_t)(i * 160);
        int sel = (i == g_page);
        if (sel) {
            tftlcd_fill(x0 + 24, 720, x0 + 136, 724, C_ACCENT);
        }
        uint16_t len = 0; while (tabs[i][len]) len++;
        tftlcd_draw_str(x0 + (160 - len * 12) / 2, 748, tabs[i], sel ? C_WHITE : C_MUTED, C_BAR, 2);
    }
}

static void draw_page_home(const ui_state_t *st, int full) {
    char buf[36];
    char *p;
    if (full) {
        draw_card(16, 62, 448, 148, C_YELLOW);
        tftlcd_draw_str(32, 74, "AMBIENT LIGHT  (PF8)", C_MUTED, C_CARD, 2);

        draw_card(16,  226, 216, 134, C_CYAN);
        tftlcd_draw_str(32, 238, "MCU TEMP", C_MUTED, C_CARD, 2);

        draw_card(248, 226, 216, 134, C_GREEN);
        tftlcd_draw_str(264, 238, "VDDA PWR", C_MUTED, C_CARD, 2);

        draw_card(16, 376, 448, 128, C_ORANGE);
        tftlcd_draw_str(32, 388, "HARDWARE SENSORS & KEYS", C_MUTED, C_CARD, 2);

        draw_card(16, 520, 448, 124, C_ACCENT);
        tftlcd_draw_str(32, 532, "QUICK ACTIONS  (TAP OR SWIPE)", C_MUTED, C_CARD, 2);

        tftlcd_draw_str(122, 672, "<  SWIPE LEFT / RIGHT  >", C_MUTED, C_BG, 2);
    }

    /* Light */
    p = u_int(buf, st->light_pct); p = u_str(p, "%   "); *p = '\0';
    tftlcd_draw_str(32, 108, buf, C_YELLOW, C_CARD, 4);

    p = u_str(buf, "ADC "); p = u_int(p, st->light_adc); p = u_str(p, "/4095 "); *p = '\0';
    tftlcd_draw_str(224, 120, buf, C_WHITE, C_CARD, 2);

    uint16_t bw = 416;
    uint16_t fw = (uint16_t)((bw * (uint32_t)st->light_pct) / 100);
    if (fw > 0) tftlcd_fill(32, 168, 32 + fw - 1, 188, C_YELLOW);
    if (fw < bw) tftlcd_fill(32 + fw, 168, 32 + bw - 1, 188, C_BG);

    /* Temp & VDDA */
    p = u_int(buf, st->temp_x10 / 10); *p++ = '.';
    int32_t fr = st->temp_x10 % 10; if (fr < 0) fr = -fr;
    p = u_int(p, fr); p = u_str(p, " C "); *p = '\0';
    tftlcd_draw_str(32, 286, buf, C_CYAN, C_CARD, 3);

    p = u_int(buf, st->vdda_mv); p = u_str(p, " mV "); *p = '\0';
    tftlcd_draw_str(264, 286, buf, C_GREEN, C_CARD, 3);

    /* Sensor pills */
    draw_pill(32,  432, 94, 46, st->ir,    C_RED,    "IR");
    draw_pill(138, 432, 94, 46, st->key0,  C_CYAN,   "KEY0");
    draw_pill(244, 432, 94, 46, st->key1,  C_CYAN,   "KEY1");
    draw_pill(350, 432, 94, 46, st->keyup, C_YELLOW, "UP");

    /* Quick action buttons */
    draw_pill(32,  572, 198, 52, st->led1, C_GREEN, st->led1 ? "LED1: ON" : "LED1: OFF");
    draw_pill(248, 572, 198, 52, 1,        C_ORANGE, "BEEP PING");
}

static void draw_page_chart(const ui_state_t *st, int full) {
    char buf[36];
    char *p;
    if (full) {
        draw_card(16, 62, 448, 340, C_ACCENT);
        tftlcd_draw_str(32, 74, "LIVE WAVEFORM  [Y:LIGHT C:TEMP]", C_MUTED, C_CARD, 2);

        draw_card(16, 418, 216, 146, C_YELLOW);
        tftlcd_draw_str(32, 430, "LIGHT STATS", C_MUTED, C_CARD, 2);

        draw_card(248, 418, 216, 146, C_CYAN);
        tftlcd_draw_str(264, 430, "TEMP STATS", C_MUTED, C_CARD, 2);

        draw_pill(16, 588, 448, 66, 1, C_ACCENT, "RESET CHART & STATS");
    }

    /* Waveform area */
    const uint16_t cx = 28, cy = 108, cw = 424, ch = 274;
    tftlcd_fill(cx, cy, cx + cw - 1, cy + ch - 1, C_BG);
    for (int g = 1; g <= 3; g++) {
        uint16_t gy = cy + (uint16_t)((ch * g) / 4);
        tftlcd_fill(cx, gy, cx + cw - 1, gy, C_BORDER);
    }
    for (uint8_t i = 0; i < g_hist_cnt; i++) {
        uint16_t px = cx + (uint16_t)((uint32_t)i * (cw - 6) / (CHART_LEN - 1));
        uint16_t yl = cy + ch - 6 - (uint16_t)((uint32_t)g_light_hist[i] * (ch - 12) / 100);
        uint16_t yt = cy + ch - 6 - (uint16_t)((uint32_t)g_temp_hist[i] * (ch - 12) / 80);
        tftlcd_fill(px, yl, px + 4, yl + 4, C_YELLOW);
        tftlcd_fill(px, yt, px + 4, yt + 4, C_CYAN);
    }

    /* Light stats */
    p = u_str(buf, "NOW: "); p = u_int(p, st->light_pct); p = u_str(p, "%   "); *p = '\0';
    tftlcd_draw_str(32, 466, buf, C_YELLOW, C_CARD, 2);
    p = u_str(buf, "MIN: "); p = u_int(p, g_light_min); p = u_str(p, "%   "); *p = '\0';
    tftlcd_draw_str(32, 498, buf, C_WHITE, C_CARD, 2);
    p = u_str(buf, "MAX: "); p = u_int(p, g_light_max); p = u_str(p, "%   "); *p = '\0';
    tftlcd_draw_str(32, 530, buf, C_WHITE, C_CARD, 2);

    /* Temp stats */
    int32_t fr = st->temp_x10 % 10; if (fr < 0) fr = -fr;
    p = u_str(buf, "NOW: "); p = u_int(p, st->temp_x10 / 10); *p++ = '.'; p = u_int(p, fr); p = u_str(p, "C "); *p = '\0';
    tftlcd_draw_str(264, 466, buf, C_CYAN, C_CARD, 2);

    int32_t tmin = (g_temp_min == 999) ? st->temp_x10 : g_temp_min;
    int32_t tmax = (g_temp_max == -999) ? st->temp_x10 : g_temp_max;
    p = u_str(buf, "MIN: "); p = u_int(p, tmin / 10); *p++ = '.'; p = u_int(p, (tmin < 0 ? -tmin : tmin) % 10); p = u_str(p, "C "); *p = '\0';
    tftlcd_draw_str(264, 498, buf, C_WHITE, C_CARD, 2);
    p = u_str(buf, "MAX: "); p = u_int(p, tmax / 10); *p++ = '.'; p = u_int(p, (tmax < 0 ? -tmax : tmax) % 10); p = u_str(p, "C "); *p = '\0';
    tftlcd_draw_str(264, 530, buf, C_WHITE, C_CARD, 2);
}

static void draw_page_ctrl(const ui_state_t *st, int full) {
    char buf[40];
    char *p;
    if (full) {
        tftlcd_draw_str(18, 60, "CONTROL CENTER", C_WHITE, C_BG, 2);
        draw_card(16, 486, 448, 198, C_BORDER);
        tftlcd_draw_str(32, 500, "SYSTEM INFO", C_MUTED, C_CARD, 2);

        p = u_str(buf, "MCU: STM32F103ZET6 (512K)"); *p = '\0';
        tftlcd_draw_str(32, 538, buf, C_WHITE, C_CARD, 2);

        p = u_str(buf, "LCD: "); p = u_hex16(p, st->lcd_id); p = u_str(p, " (480x800)"); *p = '\0';
        tftlcd_draw_str(32, 574, buf, C_CYAN, C_CARD, 2);

        tftlcd_draw_str(32, 610, "PORT: COM4 115200 8N1", C_GREEN, C_CARD, 2);
    }

    /* 4 Control Center Tiles (2x2 grid) */
    draw_tile(16,  96,  216, 112, st->led1,        C_GREEN,  "LED1 GREEN",  st->led1 ? "ON" : "OFF");
    draw_tile(248, 96,  216, 112, st->led0_auto,   C_ACCENT, "LED0 BLINK",  st->led0_auto ? "AUTO" : "OFF");
    draw_tile(16,  224, 216, 112, st->touch_sound, C_CYAN,   "TOUCH BEEP",  st->touch_sound ? "ENABLED" : "MUTED");
    draw_tile(248, 224, 216, 112, 1,               C_ORANGE, "BUZZER",      "TAP TO PING");

    /* Refresh Rate Selector Tile */
    p = u_str(buf, "SAMPLE RATE: "); p = u_int(p, st->sample_ms); p = u_str(p, " ms  (TAP)"); *p = '\0';
    draw_tile(16, 352, 448, 110, 0, C_ACCENT, "TELEMETRY SPEED", buf);

    /* Live Touch Coordinates */
    p = u_str(buf, "TOUCH: ");
    if (st->touch_active) {
        p = u_int(p, st->touch_x); *p++ = ','; p = u_int(p, st->touch_y); p = u_str(p, "     ");
    } else {
        p = u_str(p, "IDLE        ");
    }
    *p = '\0';
    tftlcd_draw_str(32, 646, buf, C_YELLOW, C_CARD, 2);
}

void ui_render(const ui_state_t *st, int force_full) {
    int full = force_full || (g_drawn_page != g_page);
    if (full) {
        g_drawn_page = g_page;
        tftlcd_fill(0, 46, 479, 715, C_BG);
        draw_status_bar(st, 1);
        draw_dock();
    } else {
        draw_status_bar(st, 0);
    }

    if (g_page == 0) {
        draw_page_home(st, full);
    } else if (g_page == 1) {
        draw_page_chart(st, full);
    } else {
        draw_page_ctrl(st, full);
    }
}
