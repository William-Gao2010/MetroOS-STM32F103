#ifndef TFTLCD_H
#define TFTLCD_H

#include <stdint.h>

typedef struct {
    uint16_t lcd_id;
    uint32_t uptime_ms;
    int32_t  light_pct;
    uint16_t light_adc;
    int32_t  temp_x10;
    int32_t  vdda_mv;
    int      ir;
    int      key0;
    int      key1;
    int      keyup;
    int      led0;
    int      led1;
    int      led0_auto;
    int      touch_sound;
    uint16_t sample_ms;
    uint16_t touch_x;
    uint16_t touch_y;
    int      touch_active;
} ui_state_t;

uint16_t tftlcd_init(void);
void tftlcd_clear(uint16_t color);
void tftlcd_fill(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
void tftlcd_draw_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale);
void tftlcd_draw_text(uint16_t x, uint16_t y, const char *utf8, uint16_t fg, uint16_t bg, uint8_t scale);

void ui_set_page(int page);
int  ui_get_page(void);
void ui_reset_stats(void);
void ui_record_sample(int32_t light_pct, int32_t temp_x10);
void ui_render(const ui_state_t *st, int force_full);

#endif
