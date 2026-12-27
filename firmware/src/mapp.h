#ifndef MAPP_H
#define MAPP_H

#include <stdint.h>
#include "tftlcd.h"

/* ============================================================================
 * Custom Application Format: .mapp (Metro App Package v1.0)
 * Magic: 'M','A','P','P' (0x4D415050)
 * ============================================================================ */
#define MAPP_MAGIC        0x4D415050UL
#define MAPP_VERSION_1_0  0x0100

/* Metro Tile Sizes */
#define TILE_1X1  1   /* 216 x 136 */
#define TILE_2X1  2   /* 448 x 136 */

typedef struct {
    uint32_t magic;          /* Must be MAPP_MAGIC ('MAPP') */
    uint16_t version;        /* Format version (0x0100 = v1.0) */
    uint16_t app_id;         /* Unique App ID */
    const char *name;        /* Display name on Metro Tile */
    const char *pkg_file;    /* Package filename (e.g. "sensors.mapp") */
    uint16_t tile_color;     /* RGB565 Metro tile accent color */
    uint8_t  tile_size;      /* TILE_1X1 or TILE_2X1 */
    uint8_t  reserved;

    /* App Lifecycle Callbacks */
    void (*on_tile_update)(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                           uint16_t bg, const ui_state_t *st);
    void (*on_render)(const ui_state_t *st, int full);
    void (*on_touch)(uint16_t x, uint16_t y, int is_drag, ui_state_t *st,
                     int *force_ui, int *force_report);
} mapp_package_t;

void metro_os_init(void);
void metro_os_record_sample(int32_t light_pct, int32_t temp_x10);
void metro_os_render(const ui_state_t *st, int force_full);
void metro_os_handle_touch(uint16_t x, uint16_t y, int is_drag, ui_state_t *st,
                           int *force_ui, int *force_report);
void metro_os_handle_swipe(int dir, ui_state_t *st, int *force_ui);

#endif
