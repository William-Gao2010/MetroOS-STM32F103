#ifndef TOUCH_H
#define TOUCH_H

#include <stdint.h>

typedef struct {
    uint8_t pressed;
    uint16_t x;
    uint16_t y;
} touch_point_t;

int touch_init(void);
void touch_scan(touch_point_t *pt);

#endif
