#ifndef METRO_APPS_H
#define METRO_APPS_H

#include "mapp.h"

/* Clock & Alarm background tick (returns 1 if alarm is ringing) */
int  metro_alarm_tick(uint32_t uptime_ms);
void metro_alarm_stop(void);
void metro_clock_get_hm(uint32_t uptime_ms, int *hh, int *mm, int *ss);
void metro_clock_set_hms(uint32_t uptime_ms, int hh, int mm, int ss);
void metro_clock_adjust_min(int delta);

/* 4 Modern Metro Apps (.mapp callbacks) */
void app_alarm_render(const ui_state_t *st, int full);
void app_alarm_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report);

void app_calc_render(const ui_state_t *st, int full);
void app_calc_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report);

void app_files_render(const ui_state_t *st, int full);
void app_files_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report);

void app_settings_render(const ui_state_t *st, int full);
void app_settings_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st, int *force_ui, int *force_report);

/* Hook provided by metro_os.c so File Manager can launch .mapp directly */
void metro_os_launch_app(int app_idx);

#endif
