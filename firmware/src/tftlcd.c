#include "tftlcd.h"
#include "font_cn.h"

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define REG16(addr) (*(volatile uint16_t *)(addr))

#define RCC_AHBENR   REG32(0x40021014UL)
#define RCC_APB2ENR  REG32(0x40021018UL)

#define GPIOB_BASE   0x40010C00UL
#define GPIOD_BASE   0x40011400UL
#define GPIOE_BASE   0x40011800UL
#define GPIOG_BASE   0x40012000UL

#define GPIO_CRL(b)  REG32((b) + 0x00)
#define GPIO_CRH(b)  REG32((b) + 0x04)
#define GPIO_BSRR(b) REG32((b) + 0x10)

/* FSMC Bank1 NE4 (BTCR[6] = BCR4, BTCR[7] = BTR4) */
#define FSMC_BCR4    REG32(0xA0000018UL)
#define FSMC_BTR4    REG32(0xA000001CUL)

/* ATK Elite V2: FSMC_NE4 + FSMC_A10 */
#define LCD_REG      REG16(0x6C0007FEUL)
#define LCD_RAM      REG16(0x6C000800UL)

/* RGB565 colors */
#define C_BG         0x0000  /* Pure black (OLED style, eliminates visible ghosting) */
#define C_HEADER     0x0190  /* Deep navy blue */
#define C_WHITE      0xFFFF
#define C_YELLOW     0xFFE0
#define C_CYAN       0x07FF
#define C_GREEN      0x07E0
#define C_ORANGE     0xFD20
#define C_GRAY       0x4208

static uint16_t g_lcd_id = 0;
static uint16_t g_width  = 240;
static uint16_t g_height = 320;
static uint16_t g_setxcmd = 0x2A;
static uint16_t g_setycmd = 0x2B;
static uint16_t g_wramcmd = 0x2C;

static void lcd_delay(volatile uint32_t n) {
    while (n--) {
        __asm volatile ("nop");
    }
}

static inline void lcd_wr_reg(uint16_t reg) {
    LCD_REG = reg;
}

static inline void lcd_wr_data(uint16_t data) {
    LCD_RAM = data;
}

static inline uint16_t lcd_rd_data(void) {
    return LCD_RAM;
}

static void lcd_write_reg(uint16_t reg, uint16_t val) {
    LCD_REG = reg;
    LCD_RAM = val;
}

static void set_pin_mode(uint32_t base, uint8_t pin, uint32_t mode) {
    if (pin < 8) {
        uint32_t shift = (uint32_t)pin * 4;
        GPIO_CRL(base) = (GPIO_CRL(base) & ~(0xFUL << shift)) | (mode << shift);
    } else {
        uint32_t shift = (uint32_t)(pin - 8) * 4;
        GPIO_CRH(base) = (GPIO_CRH(base) & ~(0xFUL << shift)) | (mode << shift);
    }
}

static void fsmc_gpio_init(void) {
    /* Enable FSMC (AHB bit 8), GPIOB/D/E/G (APB2 bits 3,5,6,8) */
    RCC_AHBENR  |= (1UL << 8);
    RCC_APB2ENR |= (1UL << 3) | (1UL << 5) | (1UL << 6) | (1UL << 8);

    /* Backlight PB0: Push-Pull 50MHz, keep OFF during init to avoid flicker/ghosting */
    set_pin_mode(GPIOB_BASE, 0, 0x3);
    GPIO_BSRR(GPIOB_BASE) = (1UL << (0 + 16)); /* Backlight OFF */

    /* GPIOD FSMC pins: PD0,1,4,5,8,9,10,14,15 -> AF Push-Pull 50MHz (0xB) */
    const uint8_t pd_pins[] = {0, 1, 4, 5, 8, 9, 10, 14, 15};
    for (uint32_t i = 0; i < sizeof(pd_pins); i++) {
        set_pin_mode(GPIOD_BASE, pd_pins[i], 0xB);
    }

    /* GPIOE FSMC pins: PE7..PE15 -> AF Push-Pull 50MHz (0xB) */
    for (uint8_t p = 7; p <= 15; p++) {
        set_pin_mode(GPIOE_BASE, p, 0xB);
    }

    /* GPIOG FSMC pins: PG0 (A10), PG12 (NE4) -> AF Push-Pull 50MHz (0xB) */
    set_pin_mode(GPIOG_BASE, 0, 0xB);
    set_pin_mode(GPIOG_BASE, 12, 0xB);

    /* FSMC Bank1 NE4: 16-bit SRAM, fast timing for 72MHz HCLK */
    FSMC_BTR4 = (1UL << 0) | (2UL << 8); /* ADDSET=1, DATAST=2 */
    FSMC_BCR4 = (1UL << 0) | (1UL << 4) | (1UL << 12); /* MBKEN | MWID=16bit | WREN */
}

static uint16_t read_lcd_id(void) {
    /* Try 0xD3 (ILI9341 / ST7796 / ILI9806) */
    lcd_wr_reg(0xD3);
    (void)lcd_rd_data();
    (void)lcd_rd_data();
    uint16_t h = lcd_rd_data() & 0xFF;
    uint16_t l = lcd_rd_data() & 0xFF;
    uint16_t id = (uint16_t)((h << 8) | l);

    if (id == 0x9341 || id == 0x7796 || id == 0x9806) {
        return id;
    }

    /* Try 0xD4 (NT35310) */
    lcd_wr_reg(0xD4);
    (void)lcd_rd_data();
    (void)lcd_rd_data();
    h = lcd_rd_data() & 0xFF;
    l = lcd_rd_data() & 0xFF;
    id = (uint16_t)((h << 8) | l);
    if (id == 0x5310) {
        return id;
    }

    /* Try 0x04 (ST7789) */
    lcd_wr_reg(0x04);
    (void)lcd_rd_data();
    (void)lcd_rd_data();
    h = lcd_rd_data() & 0xFF;
    l = lcd_rd_data() & 0xFF;
    if (h == 0x85 && l == 0x52) {
        return 0x7789;
    }

    /* Try NT35510 (0xDA00/0xDB00/0xDC00) */
    lcd_wr_reg(0xDA00);
    (void)lcd_rd_data();
    lcd_wr_reg(0xDB00);
    h = lcd_rd_data() & 0xFF;
    lcd_wr_reg(0xDC00);
    l = lcd_rd_data() & 0xFF;
    if (h == 0x80 && l == 0x00) {
        return 0x5510;
    }

    return id;
}

static void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    if (g_lcd_id == 0x5510) {
        lcd_write_reg(0x2A00, x0 >> 8); lcd_write_reg(0x2A01, x0 & 0xFF);
        lcd_write_reg(0x2A02, x1 >> 8); lcd_write_reg(0x2A03, x1 & 0xFF);
        lcd_write_reg(0x2B00, y0 >> 8); lcd_write_reg(0x2B01, y0 & 0xFF);
        lcd_write_reg(0x2B02, y1 >> 8); lcd_write_reg(0x2B03, y1 & 0xFF);
        lcd_wr_reg(0x2C00);
    } else {
        lcd_wr_reg(g_setxcmd);
        lcd_wr_data(x0 >> 8); lcd_wr_data(x0 & 0xFF);
        lcd_wr_data(x1 >> 8); lcd_wr_data(x1 & 0xFF);
        lcd_wr_reg(g_setycmd);
        lcd_wr_data(y0 >> 8); lcd_wr_data(y0 & 0xFF);
        lcd_wr_data(y1 >> 8); lcd_wr_data(y1 & 0xFF);
        lcd_wr_reg(g_wramcmd);
    }
}

static void ili9806_reginit(void) {
    lcd_wr_reg(0xFF); lcd_wr_data(0xFF); lcd_wr_data(0x98); lcd_wr_data(0x06);

    lcd_wr_reg(0xBC);
    lcd_wr_data(0x01); lcd_wr_data(0x0F); lcd_wr_data(0x61); lcd_wr_data(0xFF);
    lcd_wr_data(0x01); lcd_wr_data(0x01); lcd_wr_data(0x0B); lcd_wr_data(0x10);
    lcd_wr_data(0x37); lcd_wr_data(0x63); lcd_wr_data(0xFF); lcd_wr_data(0xFF);
    lcd_wr_data(0x01); lcd_wr_data(0x01); lcd_wr_data(0x00); lcd_wr_data(0x00);
    lcd_wr_data(0xFF); lcd_wr_data(0x52); lcd_wr_data(0x01); lcd_wr_data(0x00);
    lcd_wr_data(0x40);

    lcd_wr_reg(0xBD);
    lcd_wr_data(0x01); lcd_wr_data(0x23); lcd_wr_data(0x45); lcd_wr_data(0x67);
    lcd_wr_data(0x01); lcd_wr_data(0x23); lcd_wr_data(0x45); lcd_wr_data(0x67);

    lcd_wr_reg(0xBE);
    lcd_wr_data(0x00); lcd_wr_data(0x01); lcd_wr_data(0xAB); lcd_wr_data(0x60);
    lcd_wr_data(0x22); lcd_wr_data(0x22); lcd_wr_data(0x22); lcd_wr_data(0x22);
    lcd_wr_data(0x22);

    lcd_wr_reg(0xC7); lcd_wr_data(0x36);
    lcd_wr_reg(0xED); lcd_wr_data(0x7F); lcd_wr_data(0x0F);
    lcd_wr_reg(0xC0); lcd_wr_data(0x0F); lcd_wr_data(0x0B); lcd_wr_data(0x0A);
    lcd_wr_reg(0xFC); lcd_wr_data(0x08);
    lcd_wr_reg(0xDF);
    lcd_wr_data(0x00); lcd_wr_data(0x00); lcd_wr_data(0x00);
    lcd_wr_data(0x00); lcd_wr_data(0x00); lcd_wr_data(0x20);
    lcd_wr_reg(0xF3); lcd_wr_data(0x74);
    lcd_wr_reg(0xB4); lcd_wr_data(0x02); lcd_wr_data(0x02); lcd_wr_data(0x02); /* 2-dot inversion */
    lcd_wr_reg(0xF7); lcd_wr_data(0x82);
    lcd_wr_reg(0xB1); lcd_wr_data(0x00); lcd_wr_data(0x13); lcd_wr_data(0x13);
    lcd_wr_reg(0xF2); lcd_wr_data(0x80); lcd_wr_data(0x04); lcd_wr_data(0x40); lcd_wr_data(0x28);
    lcd_wr_reg(0xC1); lcd_wr_data(0x17); lcd_wr_data(0x88); lcd_wr_data(0x88); lcd_wr_data(0x20);

    lcd_wr_reg(0xE0);
    lcd_wr_data(0x00); lcd_wr_data(0x0A); lcd_wr_data(0x12); lcd_wr_data(0x10);
    lcd_wr_data(0x0E); lcd_wr_data(0x20); lcd_wr_data(0xCC); lcd_wr_data(0x07);
    lcd_wr_data(0x06); lcd_wr_data(0x0B); lcd_wr_data(0x0E); lcd_wr_data(0x0F);
    lcd_wr_data(0x0D); lcd_wr_data(0x15); lcd_wr_data(0x10); lcd_wr_data(0x00);

    lcd_wr_reg(0xE1);
    lcd_wr_data(0x00); lcd_wr_data(0x0B); lcd_wr_data(0x13); lcd_wr_data(0x0D);
    lcd_wr_data(0x0E); lcd_wr_data(0x1B); lcd_wr_data(0x71); lcd_wr_data(0x06);
    lcd_wr_data(0x06); lcd_wr_data(0x0A); lcd_wr_data(0x0F); lcd_wr_data(0x0E);
    lcd_wr_data(0x0F); lcd_wr_data(0x15); lcd_wr_data(0x0C); lcd_wr_data(0x00);

    lcd_wr_reg(0x2A); lcd_wr_data(0x00); lcd_wr_data(0x00); lcd_wr_data(0x01); lcd_wr_data(0xDF);
    lcd_wr_reg(0x2B); lcd_wr_data(0x00); lcd_wr_data(0x00); lcd_wr_data(0x03); lcd_wr_data(0x1F);
    lcd_wr_reg(0x3A); lcd_wr_data(0x55);
    lcd_wr_reg(0x36); lcd_wr_data(0x00);
    lcd_wr_reg(0x11);
    lcd_delay(200000);
    lcd_wr_reg(0x29);
    lcd_delay(40000);
    lcd_wr_reg(0x2C);
}

uint16_t tftlcd_init(void) {
    fsmc_gpio_init();
    lcd_delay(50000);
    g_lcd_id = read_lcd_id();

    if (g_lcd_id == 0x9806) {
        g_width = 480; g_height = 800;
        lcd_wr_reg(0x01); /* Soft reset to clear any previous controller state */
        lcd_delay(200000);
        ili9806_reginit();
        lcd_wr_reg(0x37); /* Reset vertical scroll start address to 0 */
        lcd_wr_data(0x00);
        lcd_wr_data(0x00);
        lcd_wr_reg(0x13); /* Normal display mode on */
    } else if (g_lcd_id == 0x5510) {
        g_width = 480; g_height = 800;
        lcd_write_reg(0x3A00, 0x55);
        lcd_write_reg(0x3600, 0x00);
        lcd_wr_reg(0x1100);
        lcd_delay(120000);
        lcd_wr_reg(0x2900);
    } else {
        if (g_lcd_id == 0x5310 || g_lcd_id == 0x7796) {
            g_width = 320; g_height = 480;
        } else {
            g_width = 240; g_height = 320;
        }
        /* Standard MIPI-DCS init (works for ILI9341, NT35310, ST7789, ST7796, ILI9806) */
        lcd_wr_reg(0x01); /* Soft reset */
        lcd_delay(100000);
        lcd_wr_reg(0x11); /* Sleep out */
        lcd_delay(120000);
        lcd_wr_reg(0x3A); /* Pixel format: 16-bit RGB565 */
        lcd_wr_data(0x55);
        lcd_wr_reg(0x36); /* Memory Access Control (Portrait, BGR) */
        lcd_wr_data((g_lcd_id == 0x7789) ? 0x00 : 0x08);
        lcd_wr_reg(0x29); /* Display ON */
        lcd_delay(20000);
    }

    /* White-to-black de-ghosting flush before turning backlight ON */
    tftlcd_clear(C_WHITE);
    tftlcd_clear(C_BG);
    GPIO_BSRR(GPIOB_BASE) = (1UL << 0); /* Backlight ON after full clear */
    return g_lcd_id;
}

void tftlcd_fill(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color) {
    if (x0 >= g_width || y0 >= g_height) return;
    if (x1 >= g_width) x1 = g_width - 1;
    if (y1 >= g_height) y1 = g_height - 1;
    set_window(x0, y0, x1, y1);
    uint32_t total = (uint32_t)(x1 - x0 + 1) * (uint32_t)(y1 - y0 + 1);
    while (total--) {
        LCD_RAM = color;
    }
}

void tftlcd_clear(uint16_t color) {
    tftlcd_fill(0, 0, g_width - 1, g_height - 1, color);
}

/* Reuse 5x7 ASCII font table */
static const uint8_t lcd_font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7F,0x14,0x7F,0x14}, {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00}, {0x00,0x1C,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02}, {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31}, {0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00}, {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06}, {0x32,0x49,0x79,0x41,0x3E},
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04},
    {0x40,0x40,0x40,0x40,0x40}, {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78},
    {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20}, {0x38,0x44,0x44,0x48,0x7F},
    {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00},
    {0x7F,0x10,0x28,0x44,0x00}, {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78},
    {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38}, {0x7C,0x14,0x14,0x14,0x08},
    {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C},
    {0x3C,0x40,0x30,0x40,0x3C}, {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C},
    {0x44,0x64,0x54,0x4C,0x44}
};

static void draw_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale) {
    if (ch < 0x20 || ch > 'z') ch = ' ';
    const uint8_t *g = lcd_font5x7[ch - 0x20];
    uint16_t cw = (uint16_t)(6 * scale);
    uint16_t ch_h = (uint16_t)(8 * scale);
    if (x + cw > g_width || y + ch_h > g_height) return;
    set_window(x, y, x + cw - 1, y + ch_h - 1);
    for (uint8_t row = 0; row < 8; row++) {
        for (uint8_t sy = 0; sy < scale; sy++) {
            for (uint8_t col = 0; col < 6; col++) {
                uint16_t pix = (col < 5 && (g[col] & (1U << row))) ? fg : bg;
                for (uint8_t sx = 0; sx < scale; sx++) {
                    LCD_RAM = pix;
                }
            }
        }
    }
}

void tftlcd_draw_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale) {
    while (*s) {
        draw_char(x, y, *s++, fg, bg, scale);
        x += (uint16_t)(6 * scale);
    }
}

static void draw_ascii8x16(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale) {
    if (ch < 0x20 || ch > 0x7E) ch = ' ';
    const uint8_t *g = g_font8x16[ch - 0x20];
    uint16_t cw = (uint16_t)(8 * scale);
    uint16_t ch_h = (uint16_t)(16 * scale);
    if (x + cw > g_width || y + ch_h > g_height) return;
    set_window(x, y, x + cw - 1, y + ch_h - 1);
    for (uint8_t row = 0; row < 16; row++) {
        uint8_t bits = g[row];
        for (uint8_t sy = 0; sy < scale; sy++) {
            for (uint8_t col = 0; col < 8; col++) {
                uint16_t pix = (bits & (0x80U >> col)) ? fg : bg;
                for (uint8_t sx = 0; sx < scale; sx++) LCD_RAM = pix;
            }
        }
    }
}

static void draw_cn16x16(uint16_t x, uint16_t y, uint32_t utf8_key, uint16_t fg, uint16_t bg, uint8_t scale) {
    const uint8_t *g = 0;
    for (int i = 0; i < CN16_COUNT; i++) {
        if (g_cn16[i].utf8 == utf8_key) {
            g = g_cn16[i].data;
            break;
        }
    }
    if (!g) return;
    uint16_t cw = (uint16_t)(16 * scale);
    uint16_t ch_h = (uint16_t)(16 * scale);
    if (x + cw > g_width || y + ch_h > g_height) return;
    set_window(x, y, x + cw - 1, y + ch_h - 1);
    for (uint8_t row = 0; row < 16; row++) {
        uint8_t b0 = g[row * 2];
        uint8_t b1 = g[row * 2 + 1];
        for (uint8_t sy = 0; sy < scale; sy++) {
            for (uint8_t col = 0; col < 8; col++) {
                uint16_t pix = (b0 & (0x80U >> col)) ? fg : bg;
                for (uint8_t sx = 0; sx < scale; sx++) LCD_RAM = pix;
            }
            for (uint8_t col = 0; col < 8; col++) {
                uint16_t pix = (b1 & (0x80U >> col)) ? fg : bg;
                for (uint8_t sx = 0; sx < scale; sx++) LCD_RAM = pix;
            }
        }
    }
}

void tftlcd_draw_text(uint16_t x, uint16_t y, const char *utf8, uint16_t fg, uint16_t bg, uint8_t scale) {
    if (scale < 1) scale = 1;
    const uint8_t *s = (const uint8_t *)utf8;
    while (*s) {
        if (*s < 0x80) {
            draw_ascii8x16(x, y, (char)*s++, fg, bg, scale);
            x += (uint16_t)(8 * scale);
        } else if ((s[0] & 0xE0) == 0xE0 && s[1] && s[2]) {
            uint32_t key = ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
            draw_cn16x16(x, y, key, fg, bg, scale);
            x += (uint16_t)(16 * scale);
            s += 3;
        } else {
            s++;
        }
    }
}

static char *cat_str(char *p, const char *s) {
    while (*s) *p++ = *s++;
    return p;
}

static char *cat_int(char *p, int32_t v) {
    char tmp[12];
    int i = 0;
    if (v < 0) { *p++ = '-'; v = -v; }
    if (v == 0) { *p++ = '0'; return p; }
    while (v > 0 && i < 11) { tmp[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) *p++ = tmp[--i];
    return p;
}

static char *cat_hex16(char *p, uint16_t v) {
    const char hex[] = "0123456789ABCDEF";
    *p++ = '0'; *p++ = 'x';
    *p++ = hex[(v >> 12) & 0xF];
    *p++ = hex[(v >> 8) & 0xF];
    *p++ = hex[(v >> 4) & 0xF];
    *p++ = hex[v & 0xF];
    return p;
}

void tftlcd_show_sensors_legacy(uint16_t lcd_id, int32_t light_pct, uint16_t light_adc,
                         int32_t temp_x10, int32_t vdda_mv,
                         int ir, int k0, int k1, int ku,
                         int led0, int led1) {
    static int header_drawn = 0;
    char buf[32];
    char *p;

    uint8_t sc = (g_width >= 480) ? 3 : 2;
    uint16_t dy = (g_width >= 480) ? 60 : 36;

    if (!header_drawn) {
        header_drawn = 1;
        tftlcd_fill(0, 0, g_width - 1, (g_width >= 480) ? 64 : 36, C_HEADER);
        tftlcd_draw_str(16, (g_width >= 480) ? 20 : 10, "STM32F103 SENSORS", C_WHITE, C_HEADER, sc);
    }

    uint16_t y = (g_width >= 480) ? 90 : 52;

    /* Light */
    p = cat_str(buf, "LIGHT: ");
    p = cat_int(p, light_pct);
    p = cat_str(p, "% (");
    p = cat_int(p, light_adc);
    p = cat_str(p, ")   ");
    *p = '\0';
    tftlcd_draw_str(16, y, buf, C_YELLOW, C_BG, sc);

    /* Light Progress Bar */
    uint16_t bar_y = y + (uint16_t)(10 * sc);
    uint16_t bar_w = g_width - 32;
    uint16_t fill_w = (uint16_t)((bar_w * (uint32_t)light_pct) / 100);
    if (fill_w > 0) tftlcd_fill(16, bar_y, 16 + fill_w - 1, bar_y + 18, C_YELLOW);
    if (fill_w < bar_w) tftlcd_fill(16 + fill_w, bar_y, 16 + bar_w - 1, bar_y + 18, C_GRAY);

    y += dy + 24;

    /* Temp */
    p = cat_str(buf, "TEMP : ");
    p = cat_int(p, temp_x10 / 10);
    *p++ = '.';
    int32_t frac = temp_x10 % 10;
    if (frac < 0) frac = -frac;
    p = cat_int(p, frac);
    p = cat_str(p, " C    ");
    *p = '\0';
    tftlcd_draw_str(16, y, buf, C_CYAN, C_BG, sc);

    y += dy;

    /* VDDA */
    p = cat_str(buf, "VDDA : ");
    p = cat_int(p, vdda_mv);
    p = cat_str(p, " mV  ");
    *p = '\0';
    tftlcd_draw_str(16, y, buf, C_GREEN, C_BG, sc);

    y += dy;

    /* IR & Keys */
    p = cat_str(buf, "IR:"); p = cat_int(p, ir);
    p = cat_str(buf, " K0:"); p = cat_int(p, k0);
    p = cat_str(buf, " K1:"); p = cat_int(p, k1);
    p = cat_str(buf, " UP:"); p = cat_int(p, ku);
    *p = '\0';
    tftlcd_draw_str(16, y, buf, C_ORANGE, C_BG, sc);

    y += dy;

    /* LEDs */
    p = cat_str(buf, "LED0:"); p = cat_int(p, led0);
    p = cat_str(buf, "  LED1:"); p = cat_int(p, led1);
    p = cat_str(p, "   ");
    *p = '\0';
    tftlcd_draw_str(16, y, buf, C_WHITE, C_BG, sc);

    y += dy + 20;

    /* Footer: LCD ID */
    p = cat_str(buf, "LCD:"); p = cat_hex16(p, lcd_id);
    p = cat_str(p, " 480x800 COM4 LIVE");
    *p = '\0';
    tftlcd_draw_str(16, y, buf, C_CYAN, C_BG, (g_width >= 480) ? 2 : 1);
}
