#include "touch.h"

#define REG32(addr) (*(volatile uint32_t *)(addr))

#define RCC_APB2ENR  REG32(0x40021018UL)
#define GPIOB_BASE   0x40010C00UL
#define GPIOF_BASE   0x40011C00UL

#define GPIO_CRL(b)  REG32((b) + 0x00)
#define GPIO_CRH(b)  REG32((b) + 0x04)
#define GPIO_IDR(b)  REG32((b) + 0x08)
#define GPIO_ODR(b)  REG32((b) + 0x0C)
#define GPIO_BSRR(b) REG32((b) + 0x10)

/* ATK Elite V2 Capacitive Touch Pins:
 * CT_SCL = PB1, CT_SDA = PF9, CT_INT = PF10, CT_RST = PF11
 */
static inline void ct_scl(int v) { GPIO_BSRR(GPIOB_BASE) = v ? (1UL << 1) : (1UL << (1 + 16)); }
static inline void ct_sda(int v) { GPIO_BSRR(GPIOF_BASE) = v ? (1UL << 9) : (1UL << (9 + 16)); }
static inline void ct_rst(int v) { GPIO_BSRR(GPIOF_BASE) = v ? (1UL << 11) : (1UL << (11 + 16)); }
static inline void ct_int_out(int v) { GPIO_BSRR(GPIOF_BASE) = v ? (1UL << 10) : (1UL << (10 + 16)); }
static inline int  ct_read_sda(void) { return (GPIO_IDR(GPIOF_BASE) & (1UL << 9)) ? 1 : 0; }

static void ct_delay(volatile uint32_t n) {
    n *= 5; /* Scale for 72MHz HCLK (~250kHz I2C) */
    while (n--) { __asm volatile ("nop"); }
}

static void ct_sda_in(void) {
    /* PF9: Input pull-up (0x8) */
    GPIO_CRH(GPIOF_BASE) = (GPIO_CRH(GPIOF_BASE) & ~(0xFUL << 4)) | (0x8UL << 4);
    GPIO_ODR(GPIOF_BASE) |= (1UL << 9);
}

static void ct_sda_out(void) {
    /* PF9: Push-pull 50MHz (0x3) */
    GPIO_CRH(GPIOF_BASE) = (GPIO_CRH(GPIOF_BASE) & ~(0xFUL << 4)) | (0x3UL << 4);
}

static void iic_start(void) {
    ct_sda_out();
    ct_sda(1); ct_scl(1); ct_delay(8);
    ct_sda(0); ct_delay(8);
    ct_scl(0);
}

static void iic_stop(void) {
    ct_sda_out();
    ct_scl(0); ct_sda(0); ct_delay(8);
    ct_scl(1); ct_delay(8);
    ct_sda(1); ct_delay(8);
}

static int iic_wait_ack(void) {
    ct_sda_in();
    ct_scl(1); ct_delay(8);
    int timeout = 0;
    while (ct_read_sda()) {
        if (++timeout > 250) {
            iic_stop();
            return 1;
        }
    }
    ct_scl(0);
    return 0;
}

static void iic_ack(void) {
    ct_scl(0); ct_sda_out();
    ct_sda(0); ct_delay(6);
    ct_scl(1); ct_delay(8);
    ct_scl(0);
}

static void iic_nack(void) {
    ct_scl(0); ct_sda_out();
    ct_sda(1); ct_delay(6);
    ct_scl(1); ct_delay(8);
    ct_scl(0);
}

static void iic_send_byte(uint8_t b) {
    ct_sda_out();
    ct_scl(0);
    for (int i = 0; i < 8; i++) {
        ct_sda((b & 0x80) ? 1 : 0);
        b <<= 1;
        ct_delay(4);
        ct_scl(1); ct_delay(8);
        ct_scl(0); ct_delay(4);
    }
}

static uint8_t iic_read_byte(int ack) {
    uint8_t v = 0;
    ct_sda_in();
    for (int i = 0; i < 8; i++) {
        ct_scl(0); ct_delay(6);
        ct_scl(1);
        v <<= 1;
        if (ct_read_sda()) v |= 1;
        ct_delay(6);
    }
    if (ack) iic_ack(); else iic_nack();
    return v;
}

static uint8_t g_wr_addr = 0x28;
static uint8_t g_rd_addr = 0x29;

static int gt_wr_reg(uint16_t reg, const uint8_t *buf, uint8_t len) {
    iic_start();
    iic_send_byte(g_wr_addr);
    if (iic_wait_ack()) return 1;
    iic_send_byte((uint8_t)(reg >> 8));
    if (iic_wait_ack()) return 1;
    iic_send_byte((uint8_t)(reg & 0xFF));
    if (iic_wait_ack()) return 1;
    for (uint8_t i = 0; i < len; i++) {
        iic_send_byte(buf[i]);
        if (iic_wait_ack()) return 1;
    }
    iic_stop();
    return 0;
}

static int gt_rd_reg(uint16_t reg, uint8_t *buf, uint8_t len) {
    iic_start();
    iic_send_byte(g_wr_addr);
    if (iic_wait_ack()) return 1;
    iic_send_byte((uint8_t)(reg >> 8));
    if (iic_wait_ack()) return 1;
    iic_send_byte((uint8_t)(reg & 0xFF));
    if (iic_wait_ack()) return 1;
    iic_start();
    iic_send_byte(g_rd_addr);
    if (iic_wait_ack()) return 1;
    for (uint8_t i = 0; i < len; i++) {
        buf[i] = iic_read_byte(i < (len - 1));
    }
    iic_stop();
    return 0;
}

int touch_init(void) {
    /* Enable GPIOB (bit 3) & GPIOF (bit 7) */
    RCC_APB2ENR |= (1UL << 3) | (1UL << 7);

    /* PB1 (SCL): Push-pull 50MHz */
    GPIO_CRL(GPIOB_BASE) = (GPIO_CRL(GPIOB_BASE) & ~(0xFUL << 4)) | (0x3UL << 4);
    /* PF9 (SDA), PF10 (INT), PF11 (RST): Push-pull 50MHz */
    GPIO_CRH(GPIOF_BASE) = (GPIO_CRH(GPIOF_BASE) & ~((0xFUL << 4) | (0xFUL << 8) | (0xFUL << 12)))
                         | (0x3UL << 4) | (0x3UL << 8) | (0x3UL << 12);

    ct_scl(1);
    ct_sda(1);

    /* Reset GT9xxx with INT=1 -> selects I2C addr 0x28/0x29 */
    ct_int_out(1);
    ct_rst(0);
    ct_delay(20000);
    ct_rst(1);
    ct_delay(20000);

    /* Switch PF10 (INT) to floating/pull-down input */
    GPIO_CRH(GPIOF_BASE) = (GPIO_CRH(GPIOF_BASE) & ~(0xFUL << 8)) | (0x4UL << 8);
    ct_delay(60000);

    uint8_t id[4] = {0};
    g_wr_addr = 0x28; g_rd_addr = 0x29;
    if (gt_rd_reg(0x8140, id, 4) == 0 && id[0] >= '0' && id[0] <= '9') {
        uint8_t zero = 0;
        gt_wr_reg(0x814E, &zero, 1);
        return 1;
    }

    /* Fallback I2C address 0xBA/0xBB */
    g_wr_addr = 0xBA; g_rd_addr = 0xBB;
    if (gt_rd_reg(0x8140, id, 4) == 0 && id[0] >= '0' && id[0] <= '9') {
        uint8_t zero = 0;
        gt_wr_reg(0x814E, &zero, 1);
        return 1;
    }

    return 0;
}

void touch_scan(touch_point_t *pt) {
    uint8_t mode = 0;
    pt->pressed = 0;
    if (gt_rd_reg(0x814E, &mode, 1) != 0) {
        return;
    }
    if ((mode & 0x80) == 0) {
        return;
    }
    uint8_t zero = 0;
    gt_wr_reg(0x814E, &zero, 1);

    uint8_t num = mode & 0x0F;
    if (num >= 1 && num <= 5) {
        uint8_t buf[4] = {0};
        if (gt_rd_reg(0x8150, buf, 4) == 0) {
            pt->x = (uint16_t)(((uint16_t)buf[1] << 8) | buf[0]);
            pt->y = (uint16_t)(((uint16_t)buf[3] << 8) | buf[2]);
            if (pt->x < 480 && pt->y < 800) {
                pt->pressed = 1;
            }
        }
    }
}
