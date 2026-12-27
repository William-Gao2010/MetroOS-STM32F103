#include "mapp.h"
#include "metro_apps.h"

/* ============================================================================
 * MetroOS v1.3 - Crisp Chinese Native Fonts + Popup Metro Start Menu Drawer
 * ============================================================================ */
#define C_BG        0x0000  /* Pure Metro Black */
#define C_BAR       0x0841  /* Status & Nav bar */
#define C_MENU      0x1082  /* Start menu drawer bg */
#define C_CARD      0x10A3  /* Dark graph bg */
#define C_BORDER    0x3186
#define C_WHITE     0xFFFF
#define C_MUTED     0xBDF7
#define C_BLUE      0x03DF  /* Metro Cobalt Blue */
#define C_BLUE_DK   0x0210
#define C_GREEN     0x03E2  /* Metro Emerald */
#define C_ORANGE    0xD1C0  /* Metro Vivid Orange */
#define C_PURPLE    0x80B3  /* Metro Magenta */
#define C_TEAL      0x040E  /* Metro Teal */
#define C_DARKGRAY  0x2945  /* Metro Charcoal */
#define C_YELLOW    0xFFE0
#define C_CYAN      0x07FF
#define C_RED       0xF800

#define CHART_LEN 48
static uint8_t g_light_hist[CHART_LEN];
static uint8_t g_temp_hist[CHART_LEN];
static uint8_t g_hist_cnt = 0;
static int32_t g_lmin = 100, g_lmax = 0, g_tmin = 999, g_tmax = -999;

/* Current running .mapp (default = 0: sysmon.mapp) */
static int g_active_app  = 0;
static int g_drawn_app   = -1;
static int g_start_open  = 0; /* 1 = Start Menu popup drawer is open */
static int g_drawn_start = 0;
static uint16_t g_brush_color = C_CYAN;

static void anim_delay(volatile uint32_t n) {
    while (n--) { __asm volatile ("nop"); }
}

static char *m_str(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
static char *m_int(char *p, int32_t v) {
    char t[12]; int i = 0;
    if (v < 0) { *p++ = '-'; v = -v; }
    if (v == 0) { *p++ = '0'; return p; }
    while (v > 0 && i < 11) { t[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) *p++ = t[--i];
    return p;
}
static char *m_int2(char *p, int32_t v) { if (v < 10) *p++ = '0'; return m_int(p, v); }

/* ============================================================================
 * Metro Animations
 * ============================================================================ */
static void metro_boot_splash(void) {
    tftlcd_clear(C_BG);
    tftlcd_fill(176, 230, 234, 288, C_ORANGE);
    tftlcd_fill(244, 230, 302, 288, C_GREEN);
    tftlcd_fill(176, 298, 234, 356, C_BLUE);
    tftlcd_fill(244, 298, 302, 356, C_YELLOW);

    tftlcd_draw_text(184, 386, "MetroOS", C_WHITE, C_BG, 2);
    tftlcd_draw_text(176, 434, "欢迎使用系统监视器", C_CYAN, C_BG, 1);

    for (int f = 0; f < 14; f++) {
        tftlcd_fill(120, 486, 360, 498, C_BG);
        for (int d = 0; d < 4; d++) {
            int pos = 130 + ((f * 16 - d * 24 + 240) % 220);
            tftlcd_fill((uint16_t)pos, 488, (uint16_t)(pos + 8), 496, C_CYAN);
        }
        anim_delay(100000);
    }
}

static void metro_slide_transition(uint16_t accent_color) {
    for (uint16_t x = 0; x < 480; x += 60) {
        tftlcd_fill(x, 44, x + 59, 716, accent_color);
        anim_delay(14000);
        tftlcd_fill(x, 44, x + 59, 716, C_BG);
    }
}

/* ============================================================================
 * App 0: sysmon.mapp (系统监视器)
 * ============================================================================ */
static void app_sysmon_render(const ui_state_t *st, int full) {
    char buf[40]; char *p;
    if (full) {
        tftlcd_draw_text(16, 56, "系统监视器", C_WHITE, C_BG, 2);

        tftlcd_fill(16, 102, 463, 284, C_BLUE);
        tftlcd_draw_text(30, 114, "CPU 72MHz / 光照强度负载", C_MUTED, C_BLUE, 1);

        tftlcd_fill(16, 298, 231, 442, C_GREEN);
        tftlcd_draw_text(30, 310, "芯片温度 & 内存", C_MUTED, C_GREEN, 1);
        tftlcd_draw_text(30, 386, "闪存: 15K / 512K", C_YELLOW, C_GREEN, 1);
        tftlcd_draw_text(30, 410, "内存: 140B / 64K", C_WHITE, C_GREEN, 1);

        tftlcd_fill(247, 298, 463, 442, C_TEAL);
        tftlcd_draw_text(261, 310, "供电电压 VDDA", C_MUTED, C_TEAL, 1);

        tftlcd_fill(16, 456, 463, 624, C_DARKGRAY);
        tftlcd_draw_text(30, 468, "运行中的应用进程 (6 .mapp)", C_CYAN, C_DARKGRAY, 1);
        tftlcd_draw_text(30, 500, "sysmon.mapp   系统监视器  [运行中]", C_WHITE, C_DARKGRAY, 1);
        tftlcd_draw_text(30, 528, "sensors.mapp  传感器中心  [运行中]", C_WHITE, C_DARKGRAY, 1);
        tftlcd_draw_text(30, 556, "wave.mapp     实时波形    [运行中]", C_WHITE, C_DARKGRAY, 1);
        tftlcd_draw_text(30, 584, "control.mapp  硬件控制    [运行中]", C_WHITE, C_DARKGRAY, 1);
    }

    p = m_int(buf, st->light_pct); p = m_str(p, "%  "); *p = '\0';
    tftlcd_draw_text(30, 154, buf, C_WHITE, C_BLUE, 2);
    p = m_str(buf, "ADC: "); p = m_int(p, st->light_adc); p = m_str(p, " / 4095 "); *p = '\0';
    tftlcd_draw_text(30, 214, buf, C_YELLOW, C_BLUE, 1);

    uint16_t gx = 206, gy = 144, gw = 244, gh = 124;
    tftlcd_fill(gx, gy, gx + gw - 1, gy + gh - 1, C_BLUE_DK);
    tftlcd_fill(gx, gy + 41, gx + gw - 1, gy + 41, C_BLUE);
    tftlcd_fill(gx, gy + 82, gx + gw - 1, gy + 82, C_BLUE);
    for (uint8_t i = 0; i < g_hist_cnt; i++) {
        uint16_t px = gx + (uint16_t)((uint32_t)i * (gw - 4) / (CHART_LEN - 1));
        uint16_t py = gy + gh - 3 - (uint16_t)((uint32_t)g_light_hist[i] * (gh - 6) / 100);
        tftlcd_fill(px, py, px + 3, gy + gh - 2, C_CYAN);
        tftlcd_fill(px, py, px + 3, py + 2, C_WHITE);
    }

    p = m_int(buf, st->temp_x10 / 10); *p++ = '.';
    int32_t f = st->temp_x10 % 10; if (f < 0) f = -f;
    p = m_int(p, f); p = m_str(p, " C "); *p = '\0';
    tftlcd_draw_text(30, 338, buf, C_WHITE, C_GREEN, 2);

    p = m_int(buf, st->vdda_mv); p = m_str(p, " mV "); *p = '\0';
    tftlcd_draw_text(261, 338, buf, C_WHITE, C_TEAL, 2);
    tftlcd_draw_text(261, 392, st->led1 ? "绿灯状态: 开启" : "绿灯状态: 关闭", C_YELLOW, C_TEAL, 1);

    p = m_str(buf, "硬件状态  IR:"); p = m_int(p, st->ir);
    p = m_str(p, "  K0:"); p = m_int(p, st->key0);
    p = m_str(p, "  K1:"); p = m_int(p, st->key1);
    p = m_str(p, "  UP:"); p = m_int(p, st->keyup);
    *p = '\0';
    tftlcd_draw_text(16, 650, buf, C_YELLOW, C_BG, 1);
}

/* ============================================================================
 * App 1: sensors.mapp (传感器中心)
 * ============================================================================ */
static void app_sensors_render(const ui_state_t *st, int full) {
    char buf[40]; char *p;
    if (full) {
        tftlcd_draw_text(16, 56, "传感器中心", C_WHITE, C_BG, 2);
        tftlcd_fill(16, 108, 463, 260, C_BLUE);
        tftlcd_draw_text(30, 122, "光照强度传感器 (PF8 / ADC3)", C_MUTED, C_BLUE, 1);
        tftlcd_fill(16, 276, 231, 424, C_TEAL);
        tftlcd_draw_text(30, 290, "芯片温度", C_MUTED, C_TEAL, 1);
        tftlcd_fill(247, 276, 463, 424, C_GREEN);
        tftlcd_draw_text(261, 290, "供电电压", C_MUTED, C_GREEN, 1);
    }
    p = m_int(buf, st->light_pct); p = m_str(p, "%   "); *p = '\0';
    tftlcd_draw_text(30, 158, buf, C_WHITE, C_BLUE, 2);
    uint16_t bw = 418, fw = (uint16_t)((bw * (uint32_t)st->light_pct) / 100);
    if (fw > 0) tftlcd_fill(30, 218, 30 + fw - 1, 238, C_YELLOW);
    if (fw < bw) tftlcd_fill(30 + fw, 218, 30 + bw - 1, 238, C_BG);

    p = m_int(buf, st->temp_x10 / 10); *p++ = '.';
    int32_t f = st->temp_x10 % 10; if (f < 0) f = -f;
    p = m_int(p, f); p = m_str(p, " C "); *p = '\0';
    tftlcd_draw_text(30, 336, buf, C_WHITE, C_TEAL, 2);

    p = m_int(buf, st->vdda_mv); p = m_str(p, " mV "); *p = '\0';
    tftlcd_draw_text(261, 336, buf, C_WHITE, C_GREEN, 2);
}

/* ============================================================================
 * App 2: wave.mapp (实时波形)
 * ============================================================================ */
static void app_wave_render(const ui_state_t *st, int full) {
    char buf[44]; char *p;
    if (full) {
        tftlcd_draw_text(16, 56, "实时波形", C_WHITE, C_BG, 2);
        tftlcd_fill(16, 580, 463, 646, C_ORANGE);
        tftlcd_draw_text(184, 604, "清空重置波形", C_WHITE, C_ORANGE, 1);
    }
    const uint16_t cx = 16, cy = 108, cw = 448, ch = 320;
    tftlcd_fill(cx, cy, cx + cw - 1, cy + ch - 1, C_CARD);
    for (int g = 1; g <= 3; g++) {
        uint16_t gy = cy + (uint16_t)((ch * g) / 4);
        tftlcd_fill(cx, gy, cx + cw - 1, gy, C_BORDER);
    }
    for (uint8_t i = 0; i < g_hist_cnt; i++) {
        uint16_t px = cx + (uint16_t)((uint32_t)i * (cw - 6) / (CHART_LEN - 1));
        uint16_t yl = cy + ch - 6 - (uint16_t)((uint32_t)g_light_hist[i] * (ch - 12) / 100);
        uint16_t yt = cy + ch - 6 - (uint16_t)((uint32_t)g_temp_hist[i] * (ch - 12) / 80);
        tftlcd_fill(px, yl, px + 5, yl + 4, C_YELLOW);
        tftlcd_fill(px, yt, px + 5, yt + 4, C_CYAN);
    }
    p = m_str(buf, "光照强度: "); p = m_int(p, st->light_pct);
    p = m_str(p, "%  ("); p = m_int(p, g_lmin); p = m_str(p, "-"); p = m_int(p, g_lmax); p = m_str(p, ")   "); *p = '\0';
    tftlcd_draw_text(16, 456, buf, C_YELLOW, C_BG, 1);

    int32_t tmin = (g_tmin == 999) ? st->temp_x10 : g_tmin;
    int32_t tmax = (g_tmax == -999) ? st->temp_x10 : g_tmax;
    p = m_str(buf, "芯片温度: "); p = m_int(p, st->temp_x10 / 10); *p++ = '.';
    p = m_int(p, (st->temp_x10 < 0 ? -st->temp_x10 : st->temp_x10) % 10);
    p = m_str(p, "C  ("); p = m_int(p, tmin / 10); p = m_str(p, "-"); p = m_int(p, tmax / 10); p = m_str(p, ")   "); *p = '\0';
    tftlcd_draw_text(16, 492, buf, C_CYAN, C_BG, 1);
}

static void app_wave_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st,
                           int *force_ui, int *force_report) {
    (void)x; (void)st; (void)force_report;
    if (!is_drag && y >= 580 && y <= 650) {
        g_hist_cnt = 0; g_lmin = 100; g_lmax = 0; g_tmin = 999; g_tmax = -999;
        *force_ui = 1;
    }
}

/* ============================================================================
 * App 3: control.mapp (硬件控制)
 * ============================================================================ */
static void app_ctrl_render(const ui_state_t *st, int full) {
    char buf[40]; char *p;
    if (full) tftlcd_draw_text(16, 56, "硬件控制", C_WHITE, C_BG, 2);

    uint16_t c1 = st->led1 ? C_GREEN : C_DARKGRAY;
    tftlcd_fill(16, 112, 231, 242, c1);
    tftlcd_draw_text(30, 132, "板载绿灯 LED1", C_WHITE, c1, 1);
    tftlcd_draw_text(30, 174, st->led1 ? "开启" : "关闭", C_YELLOW, c1, 2);

    uint16_t c2 = st->led0_auto ? C_BLUE : C_DARKGRAY;
    tftlcd_fill(247, 112, 463, 242, c2);
    tftlcd_draw_text(261, 132, "心跳闪烁 LED0", C_WHITE, c2, 1);
    tftlcd_draw_text(261, 174, st->led0_auto ? "开启" : "关闭", C_YELLOW, c2, 2);

    uint16_t c3 = st->touch_sound ? C_TEAL : C_DARKGRAY;
    tftlcd_fill(16, 258, 231, 388, c3);
    tftlcd_draw_text(30, 278, "触摸提示音", C_WHITE, c3, 1);
    tftlcd_draw_text(30, 320, st->touch_sound ? "开启" : "静音", C_YELLOW, c3, 2);

    tftlcd_fill(247, 258, 463, 388, C_ORANGE);
    tftlcd_draw_text(261, 278, "蜂鸣器测试", C_WHITE, C_ORANGE, 1);
    tftlcd_draw_text(261, 320, "点击", C_YELLOW, C_ORANGE, 2);

    tftlcd_fill(16, 404, 463, 516, C_PURPLE);
    tftlcd_draw_text(30, 422, "采样刷新率 (点击切换)", C_MUTED, C_PURPLE, 1);
    p = m_int(buf, st->sample_ms); p = m_str(p, " 毫秒   "); *p = '\0';
    tftlcd_draw_text(30, 462, buf, C_WHITE, C_PURPLE, 2);
}

static void app_ctrl_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st,
                           int *force_ui, int *force_report) {
    if (is_drag) return;
    if (y >= 112 && y <= 242) {
        if (x < 240) { st->led1 = !st->led1; *force_report = 1; }
        else         { st->led0_auto = !st->led0_auto; }
        *force_ui = 1;
    } else if (y >= 258 && y <= 388) {
        if (x < 240) { st->touch_sound = !st->touch_sound; *force_ui = 1; }
        else         { *force_report = 2; }
    } else if (y >= 404 && y <= 516) {
        st->sample_ms = (st->sample_ms == 250) ? 500 : ((st->sample_ms == 500) ? 1000 : 250);
        *force_ui = 1;
    }
}

/* ============================================================================
 * App 4: paint.mapp (触控画板)
 * ============================================================================ */
static void app_paint_render(const ui_state_t *st, int full) {
    (void)st;
    if (!full) return;
    tftlcd_draw_text(16, 54, "触控画板", C_WHITE, C_BG, 2);
    const uint16_t cols[5] = {C_CYAN, C_YELLOW, C_GREEN, C_ORANGE, C_WHITE};
    for (int i = 0; i < 5; i++) {
        tftlcd_fill(16 + i * 74, 96, 16 + i * 74 + 62, 138, cols[i]);
    }
    tftlcd_fill(388, 96, 463, 138, C_RED);
    tftlcd_draw_text(406, 108, "清空", C_WHITE, C_RED, 1);
    tftlcd_fill(16, 152, 463, 696, C_CARD);
}

static void app_paint_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st,
                            int *force_ui, int *force_report) {
    (void)st; (void)force_ui; (void)force_report;
    if (!is_drag && y >= 94 && y <= 142) {
        const uint16_t cols[5] = {C_CYAN, C_YELLOW, C_GREEN, C_ORANGE, C_WHITE};
        if (x >= 388) tftlcd_fill(16, 152, 463, 696, C_CARD);
        else if (x >= 16) {
            int idx = (x - 16) / 74;
            if (idx >= 0 && idx < 5) g_brush_color = cols[idx];
        }
        return;
    }
    if (x >= 20 && x <= 459 && y >= 156 && y <= 692) {
        tftlcd_fill(x - 4, y - 4, x + 4, y + 4, g_brush_color);
    }
}

/* ============================================================================
 * App 5: about.mapp (应用包管理)
 * ============================================================================ */
static const mapp_package_t g_apps[];
static const int g_app_count;

static void app_about_render(const ui_state_t *st, int full) {
    (void)st;
    if (!full) return;
    tftlcd_draw_text(16, 56, "应用包管理", C_WHITE, C_BG, 2);
    tftlcd_draw_text(16, 100, "已安装 .mapp 软件包 (Magic: MAPP)", C_CYAN, C_BG, 1);
    for (int i = 0; i < g_app_count; i++) {
        uint16_t y = (uint16_t)(132 + i * 88);
        tftlcd_fill(16, y, 463, y + 74, C_DARKGRAY);
        tftlcd_fill(16, y, 26, y + 74, g_apps[i].tile_color);
        tftlcd_draw_text(38, y + 14, g_apps[i].name, C_WHITE, C_DARKGRAY, 1);
        tftlcd_draw_text(38, y + 42, g_apps[i].pkg_file, C_MUTED, C_DARKGRAY, 1);
    }
}

/* ============================================================================
 * Installed .mapp Package Registry (8 Modern Metro Apps)
 * ============================================================================ */
static const mapp_package_t g_apps[] = {
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0001, "系统监视器", "sysmon.mapp",   C_BLUE,     TILE_2X1, 0, 0, app_sysmon_render,   0 },
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0002, "传感器中心", "sensors.mapp",  C_TEAL,     TILE_1X1, 0, 0, app_sensors_render,  0 },
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0003, "实时波形",   "wave.mapp",     C_GREEN,    TILE_1X1, 0, 0, app_wave_render,     app_wave_touch },
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0004, "闹钟",       "alarm.mapp",    C_ORANGE,   TILE_1X1, 0, 0, app_alarm_render,    app_alarm_touch },
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0005, "计算器",     "calc.mapp",     C_PURPLE,   TILE_1X1, 0, 0, app_calc_render,     app_calc_touch },
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0006, "文件管理器", "files.mapp",    C_BLUE,     TILE_1X1, 0, 0, app_files_render,    app_files_touch },
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0007, "设置",       "settings.mapp", C_DARKGRAY, TILE_1X1, 0, 0, app_settings_render, app_settings_touch },
    { MAPP_MAGIC, MAPP_VERSION_1_0, 0x0008, "触控画板",   "paint.mapp",    C_TEAL,     TILE_1X1, 0, 0, app_paint_render,    app_paint_touch },
};
static const int g_app_count = (int)(sizeof(g_apps) / sizeof(g_apps[0]));

void metro_os_launch_app(int app_idx) {
    if (app_idx >= 0 && app_idx < g_app_count && g_apps[app_idx].magic == MAPP_MAGIC) {
        g_start_open = 0;
        if (app_idx != g_active_app) {
            metro_slide_transition(g_apps[app_idx].tile_color);
            g_active_app = app_idx;
        }
    }
}

/* ============================================================================
 * Popup Metro Start Menu Drawer (2x4 Grid - 8 Apps)
 * ============================================================================ */
#define MENU_TOP 210
#define MENU_X0  24
#define MENU_X1  455

static void draw_start_menu_drawer(void) {
    for (uint16_t y = 680; y >= MENU_TOP; y -= 90) {
        tftlcd_fill(MENU_X0, y, MENU_X1, 716, C_MENU);
        anim_delay(16000);
        if (y < MENU_TOP + 90) break;
    }
    tftlcd_fill(MENU_X0, MENU_TOP, MENU_X1, 716, C_MENU);
    tftlcd_fill(MENU_X0, MENU_TOP, MENU_X1, MENU_TOP + 2, C_CYAN);
    tftlcd_fill(MENU_X0, MENU_TOP, MENU_X0 + 3, 716, C_CYAN);

    tftlcd_draw_text(MENU_X0 + 18, MENU_TOP + 14, "开始菜单 - 点击打开应用 (8)", C_CYAN, C_MENU, 1);

    for (int i = 0; i < g_app_count; i++) {
        int col = i % 2;
        int row = i / 2;
        uint16_t tx = (uint16_t)(MENU_X0 + 18 + col * 204);
        uint16_t ty = (uint16_t)(MENU_TOP + 46 + row * 112);
        uint16_t tw = 192, th = 100;
        tftlcd_fill(tx, ty, tx + tw - 1, ty + th - 1, g_apps[i].tile_color);
        if (i == g_active_app) {
            tftlcd_fill(tx, ty, tx + tw - 1, ty + 3, C_WHITE);
        }
        tftlcd_draw_text(tx + 14, ty + 20, g_apps[i].name, C_WHITE, g_apps[i].tile_color, 1);
        tftlcd_draw_text(tx + 14, ty + 54, g_apps[i].pkg_file, C_YELLOW, g_apps[i].tile_color, 1);
    }
}

static void draw_status_bar(const ui_state_t *st, int full) {
    if (full) tftlcd_fill(0, 0, 479, 42, C_BAR);
    char buf[16];
    int hh, mm, ss;
    metro_clock_get_hm(st->uptime_ms, &hh, &mm, &ss);
    char *p = m_int2(buf, hh); *p++ = ':'; p = m_int2(p, mm); *p = '\0';
    tftlcd_draw_text(16, 13, buf, C_WHITE, C_BAR, 1);

    int ringing = metro_alarm_tick(st->uptime_ms);
    tftlcd_draw_text(188, 13, ringing ? "闹钟响铃!" : g_apps[g_active_app].name,
                     ringing ? C_RED : C_CYAN, C_BAR, 1);

    tftlcd_fill(390, 15, 402, 27, st->led0 ? C_GREEN : C_BORDER);
    tftlcd_fill(416, 11, 460, 31, C_BORDER);
    tftlcd_fill(418, 13, 458, 29, C_BG);
    tftlcd_fill(419, 14, 455, 28, (st->vdda_mv >= 3100) ? C_GREEN : C_ORANGE);
}

static void draw_wp_navbar(void) {
    tftlcd_fill(0, 718, 479, 719, C_BORDER);
    tftlcd_fill(0, 720, 479, 799, C_BAR);
    tftlcd_draw_text(44,  750, "<- 返回", C_WHITE, C_BAR, 1);

    /* Center Start button highlighted when menu is open */
    uint16_t sbg = g_start_open ? C_BLUE : C_BAR;
    tftlcd_fill(160, 722, 319, 797, sbg);
    tftlcd_draw_text(204, 750, "[ 开始 ]", C_WHITE, sbg, 1);

    tftlcd_draw_text(376, 750, "蜂鸣", C_ORANGE, C_BAR, 1);
}

void metro_os_init(void) {
    g_active_app  = 0; /* Default: System Monitor */
    g_drawn_app   = -1;
    g_start_open  = 0;
    g_drawn_start = 0;
    metro_boot_splash();
}

void metro_os_record_sample(int32_t light_pct, int32_t temp_x10) {
    if (light_pct < g_lmin) g_lmin = light_pct;
    if (light_pct > g_lmax) g_lmax = light_pct;
    if (temp_x10 < g_tmin)  g_tmin = temp_x10;
    if (temp_x10 > g_tmax)  g_tmax = temp_x10;

    uint8_t lp = (uint8_t)((light_pct < 0) ? 0 : (light_pct > 100 ? 100 : light_pct));
    int32_t tc = temp_x10 / 10;
    uint8_t tp = (uint8_t)((tc < 0) ? 0 : (tc > 80 ? 80 : tc));
    if (g_hist_cnt < CHART_LEN) {
        g_light_hist[g_hist_cnt] = lp; g_temp_hist[g_hist_cnt] = tp; g_hist_cnt++;
    } else {
        for (int i = 0; i < CHART_LEN - 1; i++) {
            g_light_hist[i] = g_light_hist[i + 1]; g_temp_hist[i] = g_temp_hist[i + 1];
        }
        g_light_hist[CHART_LEN - 1] = lp; g_temp_hist[CHART_LEN - 1] = tp;
    }
}

void metro_os_render(const ui_state_t *st, int force_full) {
    int app_changed   = (g_drawn_app != g_active_app);
    int start_changed = (g_drawn_start != g_start_open);
    int full = force_full || app_changed || (start_changed && !g_start_open);

    if (full) {
        g_drawn_app = g_active_app;
        tftlcd_fill(0, 43, 479, 717, C_BG);
        draw_status_bar(st, 1);
        draw_wp_navbar();
    } else {
        draw_status_bar(st, 0);
        if (start_changed) draw_wp_navbar();
    }

    if (!g_start_open) {
        if (g_apps[g_active_app].on_render) {
            g_apps[g_active_app].on_render(st, full);
        }
    } else if (start_changed) {
        draw_start_menu_drawer();
    }
    g_drawn_start = g_start_open;
}

void metro_os_handle_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st,
                           int *force_ui, int *force_report) {
    /* Bottom Navigation Bar */
    if (!is_drag && y >= 720) {
        if (x < 160) {
            /* Back: close Start menu if open, else return to Sys Monitor */
            if (g_start_open) {
                g_start_open = 0;
                *force_ui = 1;
            } else if (g_active_app != 0) {
                metro_slide_transition(C_DARKGRAY);
                g_active_app = 0;
                *force_ui = 1;
            }
        } else if (x < 320) {
            /* Center [ 开始 ]: toggle popup Start Menu overlay! */
            g_start_open = !g_start_open;
            *force_ui = 1;
        } else {
            *force_report = 2; /* Buzzer ping */
        }
        return;
    }

    /* If Start Menu popup drawer is open */
    if (g_start_open) {
        if (is_drag) return;
        if (y < MENU_TOP || x < MENU_X0 || x > MENU_X1) {
            /* Tap outside closes Start Menu */
            g_start_open = 0;
            *force_ui = 1;
            return;
        }
        for (int i = 0; i < g_app_count; i++) {
            int col = i % 2;
            int row = i / 2;
            uint16_t tx = (uint16_t)(MENU_X0 + 18 + col * 204);
            uint16_t ty = (uint16_t)(MENU_TOP + 46 + row * 112);
            if (x >= tx && x < tx + 192 && y >= ty && y < ty + 100) {
                metro_os_launch_app(i);
                *force_ui = 1;
                return;
            }
        }
        return;
    }

    /* Forward touch to active .mapp */
    if (g_apps[g_active_app].on_touch) {
        g_apps[g_active_app].on_touch(x, y, is_drag, st, force_ui, force_report);
    }
}

void metro_os_handle_swipe(int dir, ui_state_t *st, int *force_ui) {
    (void)st;
    if (g_start_open) {
        g_start_open = 0;
        *force_ui = 1;
    } else if (g_active_app != 0 && dir > 0) {
        metro_slide_transition(C_DARKGRAY);
        g_active_app = 0;
        *force_ui = 1;
    }
}
