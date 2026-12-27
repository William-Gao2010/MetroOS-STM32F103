#ifndef OLED_H
#define OLED_H

#include <stdint.h>

void oled_init(void);
void oled_clear(void);
void oled_show_str(uint8_t page, uint8_t col, const char *str);
void oled_show_sensor_screen(int32_t light_pct, uint16_t light_adc,
                             int32_t temp_x10, int32_t vdda_mv,
                             int ir, int k0, int k1, int ku,
                             int led0, int led1);

#endif
