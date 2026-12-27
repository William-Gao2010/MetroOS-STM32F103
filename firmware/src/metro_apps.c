#include "metro_apps.h"

#define C_BG        0x0000
#define C_CARD      0x10A3
#define C_DARKGRAY  0x2945
#define C_BORDER    0x3186
#define C_WHITE     0xFFFF
#define C_MUTED     0xBDF7
#define C_BLUE      0x03DF
#define C_TEAL      0x040E
#define C_GREEN     0x03E2
#define C_ORANGE    0xD1C0
#define C_PURPLE    0x80B3
#define C_YELLOW    0xFFE0
#define C_CYAN      0x07FF
#define C_RED       0xF800

static char *a_str(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
static char *a_int(char *p, int32_t v) {
    char t[14]; int i = 0;
    if (v < 0) { *p++ = '-'; v = -v; }
    if (v == 0) { *p++ = '0'; return p; }
    while (v > 0 && i < 13) { t[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) *p++ = t[--i];
    return p;
}
static char *a_int2(char *p, int32_t v) { if (v < 10) *p++ = '0'; return a_int(p, v); }

/* ============================================================================
 * 1. Clock & Alarm App (alarm.mapp)
 * ============================================================================ */
static int32_t g_clock_offset_sec = 17 * 3600 + 30 * 60; /* Default 17:30:00 */
static int     g_alarm_h = 17;
static int     g_alarm_m = 31;
static int     g_alarm_on = 0;
static int     g_alarm_ringing = 0;
static int     g_alarm_last_min = -1;

void metro_clock_get_hm(uint32_t uptime_ms, int *hh, int *mm, int *ss) {
    int32_t total = (g_clock_offset_sec + (int32_t)(uptime_ms / 1000)) % 86400;
    if (total < 0) total += 86400;
    *hh = (int)(total / 3600);
    *mm = (int)((total % 3600) / 60);
    *ss = (int)(total % 60);
}

void metro_clock_set_hms(uint32_t uptime_ms, int hh, int mm, int ss) {
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 59) return;
    int32_t target = hh * 3600 + mm * 60 + ss;
    int32_t up_sec = (int32_t)((uptime_ms / 1000) % 86400);
    g_clock_offset_sec = (target - up_sec + 86400) % 86400;
}

void metro_clock_adjust_min(int delta) {
    g_clock_offset_sec = (g_clock_offset_sec + delta * 60 + 86400) % 86400;
}

void metro_alarm_stop(void) {
    g_alarm_ringing = 0;
}

int metro_alarm_tick(uint32_t uptime_ms) {
    int h, m, s;
    metro_clock_get_hm(uptime_ms, &h, &m, &s);
    if (g_alarm_on && h == g_alarm_h && m == g_alarm_m && s == 0 && g_alarm_last_min != m) {
        g_alarm_ringing = 1;
        g_alarm_last_min = m;
    }
    if (m != g_alarm_m) g_alarm_last_min = -1;
    return g_alarm_ringing;
}

void app_alarm_render(const ui_state_t *st, int full) {
    char buf[32]; char *p;
    int h, m, s;
    metro_clock_get_hm(st->uptime_ms, &h, &m, &s);

    if (full) {
        tftlcd_draw_text(16, 56, "闹钟", C_WHITE, C_BG, 2);
        tftlcd_fill(16, 106, 463, 214, C_CARD);
        tftlcd_draw_text(32, 118, "当前时间", C_MUTED, C_CARD, 1);

        tftlcd_fill(16, 232, 463, 412, C_BLUE);
        tftlcd_draw_text(32, 244, "目标定时闹钟", C_MUTED, C_BLUE, 1);

        /* + / - buttons for Hour & Minute */
        tftlcd_fill(32,  346, 124, 396, C_DARKGRAY); tftlcd_draw_text(52,  362, "小时-", C_WHITE, C_DARKGRAY, 1);
        tftlcd_fill(136, 346, 228, 396, C_DARKGRAY); tftlcd_draw_text(156, 362, "小时+", C_WHITE, C_DARKGRAY, 1);
        tftlcd_fill(252, 346, 344, 396, C_DARKGRAY); tftlcd_draw_text(272, 362, "分钟-", C_WHITE, C_DARKGRAY, 1);
        tftlcd_fill(356, 346, 448, 396, C_DARKGRAY); tftlcd_draw_text(376, 362, "分钟+", C_WHITE, C_DARKGRAY, 1);
    }

    /* Live Digital Clock */
    p = a_int2(buf, h); *p++ = ':'; p = a_int2(p, m); *p++ = ':'; p = a_int2(p, s); *p = '\0';
    tftlcd_draw_text(124, 152, buf, C_CYAN, C_CARD, 2);

    /* Alarm Target Time */
    p = a_int2(buf, g_alarm_h); *p++ = ':'; p = a_int2(p, g_alarm_m); *p = '\0';
    tftlcd_draw_text(168, 282, buf, C_YELLOW, C_BLUE, 2);

    /* Alarm Toggle / Stop Ringing Button */
    uint16_t bcol = g_alarm_ringing ? C_RED : (g_alarm_on ? C_GREEN : C_DARKGRAY);
    tftlcd_fill(16, 434, 463, 526, bcol);
    const char *lbl = g_alarm_ringing ? "正在响铃 - 点击停止" : (g_alarm_on ? "闹钟开关: 已开启" : "闹钟开关: 已关闭");
    tftlcd_draw_text(120, 470, lbl, C_WHITE, bcol, 1);
}

void app_alarm_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report) {
    (void)st; (void)force_report;
    if (is_drag) return;
    if (y >= 344 && y <= 400) {
        if (x >= 30 && x <= 126)       g_alarm_h = (g_alarm_h + 23) % 24;
        else if (x >= 134 && x <= 230) g_alarm_h = (g_alarm_h + 1) % 24;
        else if (x >= 250 && x <= 346) g_alarm_m = (g_alarm_m + 59) % 60;
        else if (x >= 354 && x <= 450) g_alarm_m = (g_alarm_m + 1) % 60;
        *force_ui = 1;
    } else if (y >= 434 && y <= 526) {
        if (g_alarm_ringing) {
            g_alarm_ringing = 0;
        } else {
            g_alarm_on = !g_alarm_on;
        }
        *force_ui = 1;
    }
}

/* ============================================================================
 * 2. Calculator App (calc.mapp)
 * ============================================================================ */
static int32_t g_calc_acc = 0;
static int32_t g_calc_cur = 0;
static char    g_calc_op  = 0;
static int     g_calc_new = 1;
static int     g_calc_err = 0;

static const char *g_calc_keys[4][4] = {
    {"7", "8", "9", "/"},
    {"4", "5", "6", "*"},
    {"1", "2", "3", "-"},
    {"C", "0", "=", "+"},
};

void app_calc_render(const ui_state_t *st, int full) {
    (void)st;
    char buf[32]; char *p;
    if (full) {
        tftlcd_draw_text(16, 54, "计算器", C_WHITE, C_BG, 2);
        /* 4x4 Metro Keypad */
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) {
                uint16_t kx = (uint16_t)(16 + c * 114);
                uint16_t ky = (uint16_t)(224 + r * 114);
                uint16_t bg = (c == 3) ? C_ORANGE : ((r == 3 && c == 0) ? C_RED : ((r == 3 && c == 2) ? C_BLUE : C_DARKGRAY));
                tftlcd_fill(kx, ky, kx + 104, ky + 102, bg);
                tftlcd_draw_text(kx + 42, ky + 34, g_calc_keys[r][c], C_WHITE, bg, 2);
            }
        }
    }
    /* Display Box */
    tftlcd_fill(16, 106, 463, 206, C_CARD);
    if (g_calc_err) {
        tftlcd_draw_text(32, 140, "ERROR", C_RED, C_CARD, 2);
    } else {
        p = a_int(buf, g_calc_cur); *p = '\0';
        tftlcd_draw_text(32, 140, buf, C_WHITE, C_CARD, 2);
        if (g_calc_op) {
            char op_s[2] = {g_calc_op, '\0'};
            tftlcd_draw_text(424, 120, op_s, C_YELLOW, C_CARD, 2);
        }
    }
}

void app_calc_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report) {
    (void)st; (void)force_report;
    if (is_drag || y < 224 || y >= 680 || x < 16 || x >= 472) return;
    int c = (x - 16) / 114;
    int r = (y - 224) / 114;
    if (c < 0 || c > 3 || r < 0 || r > 3) return;
    char k = g_calc_keys[r][c][0];

    if (k == 'C') {
        g_calc_acc = 0; g_calc_cur = 0; g_calc_op = 0; g_calc_new = 1; g_calc_err = 0;
    } else if (k >= '0' && k <= '9') {
        g_calc_err = 0;
        if (g_calc_new) { g_calc_cur = (k - '0'); g_calc_new = 0; }
        else if (g_calc_cur < 100000000 && g_calc_cur > -100000000) {
            g_calc_cur = g_calc_cur * 10 + (k - '0');
        }
    } else if (k == '+' || k == '-' || k == '*' || k == '/') {
        g_calc_acc = g_calc_cur;
        g_calc_op  = k;
        g_calc_new = 1;
    } else if (k == '=') {
        if (g_calc_op == '+')      g_calc_cur = g_calc_acc + g_calc_cur;
        else if (g_calc_op == '-') g_calc_cur = g_calc_acc - g_calc_cur;
        else if (g_calc_op == '*') g_calc_cur = g_calc_acc * g_calc_cur;
        else if (g_calc_op == '/') {
            if (g_calc_cur == 0) g_calc_err = 1;
            else g_calc_cur = g_calc_acc / g_calc_cur;
        }
        g_calc_op = 0;
        g_calc_new = 1;
    }
    *force_ui = 1;
}

/* ============================================================================
 * 3. File Manager App (files.mapp)
 * ============================================================================ */
typedef struct {
    const char *name;
    const char *meta;
    uint16_t color;
    int launch_idx; /* >=0 to launch .mapp, -1 for info only */
} vfile_t;

static const vfile_t g_vfiles[] = {
    {"sysmon.mapp",   "应用包 | 3.2 KB  [点击打开]", C_BLUE,   0},
    {"sensors.mapp",  "应用包 | 2.1 KB  [点击打开]", C_TEAL,   1},
    {"wave.mapp",     "应用包 | 2.4 KB  [点击打开]", C_GREEN,  2},
    {"alarm.mapp",    "应用包 | 1.8 KB  [点击打开]", C_ORANGE, 3},
    {"calc.mapp",     "应用包 | 1.6 KB  [点击打开]", C_PURPLE, 4},
    {"settings.mapp", "应用包 | 1.9 KB  [点击打开]", C_DARKGRAY, 6},
    {"paint.mapp",    "应用包 | 1.4 KB  [点击打开]", C_PURPLE, 7},
    {"metro.cfg",     "系统配置 | 128 字节",         C_BORDER, -1},
};
static const int g_vfile_cnt = (int)(sizeof(g_vfiles) / sizeof(g_vfiles[0]));
static int g_sel_file = -1;

void app_files_render(const ui_state_t *st, int full) {
    (void)st;
    if (!full) return;
    tftlcd_draw_text(16, 54, "文件管理器", C_WHITE, C_BG, 2);
    tftlcd_draw_text(16, 94, "路径: /root/apps  (8 个项目)", C_CYAN, C_BG, 1);

    for (int i = 0; i < g_vfile_cnt; i++) {
        uint16_t y = (uint16_t)(122 + i * 70);
        uint16_t bg = (i == g_sel_file) ? C_BLUE : C_CARD;
        tftlcd_fill(16, y, 463, y + 60, bg);
        tftlcd_fill(16, y, 26, y + 60, g_vfiles[i].color);
        tftlcd_draw_text(38, y + 10, g_vfiles[i].name, C_WHITE, bg, 1);
        tftlcd_draw_text(38, y + 34, g_vfiles[i].meta, C_MUTED, bg, 1);
    }
}

void app_files_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report) {
    (void)x; (void)st; (void)force_report;
    if (is_drag || y < 122) return;
    int idx = (y - 122) / 70;
    if (idx >= 0 && idx < g_vfile_cnt) {
        g_sel_file = idx;
        if (g_vfiles[idx].launch_idx >= 0) {
            metro_os_launch_app(g_vfiles[idx].launch_idx);
        }
        *force_ui = 1;
    }
}

/* ============================================================================
 * 4. Settings App (settings.mapp)
 * ============================================================================ */
void app_settings_render(const ui_state_t *st, int full) {
    char buf[40]; char *p;
    if (full) tftlcd_draw_text(16, 54, "设置", C_WHITE, C_BG, 2);

    uint16_t c1 = st->led1 ? C_GREEN : C_DARKGRAY;
    tftlcd_fill(16, 108, 231, 224, c1);
    tftlcd_draw_text(30, 126, "板载绿灯 LED1", C_WHITE, c1, 1);
    tftlcd_draw_text(30, 166, st->led1 ? "开启" : "关闭", C_YELLOW, c1, 2);

    uint16_t c2 = st->led0_auto ? C_BLUE : C_DARKGRAY;
    tftlcd_fill(247, 108, 463, 224, c2);
    tftlcd_draw_text(261, 126, "心跳闪烁 LED0", C_WHITE, c2, 1);
    tftlcd_draw_text(261, 166, st->led0_auto ? "开启" : "关闭", C_YELLOW, c2, 2);

    uint16_t c3 = st->touch_sound ? C_TEAL : C_DARKGRAY;
    tftlcd_fill(16, 240, 231, 356, c3);
    tftlcd_draw_text(30, 258, "触摸提示音", C_WHITE, c3, 1);
    tftlcd_draw_text(30, 298, st->touch_sound ? "开启" : "静音", C_YELLOW, c3, 2);

    tftlcd_fill(247, 240, 463, 356, C_ORANGE);
    tftlcd_draw_text(261, 258, "蜂鸣器测试", C_WHITE, C_ORANGE, 1);
    tftlcd_draw_text(261, 298, "点击", C_YELLOW, C_ORANGE, 2);

    tftlcd_fill(16, 372, 463, 474, C_PURPLE);
    tftlcd_draw_text(30, 386, "采样刷新率 (点击切换)", C_MUTED, C_PURPLE, 1);
    p = a_int(buf, st->sample_ms); p = a_str(p, " 毫秒   "); *p = '\0';
    tftlcd_draw_text(30, 422, buf, C_WHITE, C_PURPLE, 2);

    /* Clock calibration buttons */
    tftlcd_fill(16,  490, 231, 566, C_CARD); tftlcd_draw_text(52,  520, "时间校准 -1分", C_CYAN, C_CARD, 1);
    tftlcd_fill(247, 490, 463, 566, C_CARD); tftlcd_draw_text(282, 520, "时间校准 +1分", C_CYAN, C_CARD, 1);

    tftlcd_fill(16, 584, 463, 686, C_DARKGRAY);
    tftlcd_draw_text(30, 600, "关于本机: MetroOS v2.0 (STM32F103ZET6)", C_WHITE, C_DARKGRAY, 1);
    tftlcd_draw_text(30, 636, "屏幕: ILI9806 480x800 | 主频: 72MHz", C_MUTED, C_DARKGRAY, 1);
}

void app_settings_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report) {
    if (is_drag) return;
    if (y >= 108 && y <= 224) {
        if (x < 240) { st->led1 = !st->led1; *force_report = 1; }
        else         { st->led0_auto = !st->led0_auto; }
        *force_ui = 1;
    } else if (y >= 240 && y <= 356) {
        if (x < 240) { st->touch_sound = !st->touch_sound; *force_ui = 1; }
        else         { *force_report = 2; }
    } else if (y >= 372 && y <= 474) {
        st->sample_ms = (st->sample_ms == 250) ? 500 : ((st->sample_ms == 500) ? 1000 : 250);
        *force_ui = 1;
    } else if (y >= 490 && y <= 566) {
        metro_clock_adjust_min((x < 240) ? -1 : 1);
        *force_ui = 1;
    }
}
