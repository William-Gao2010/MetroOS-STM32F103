#include <stdint.h>
#include "oled.h"
#include "tftlcd.h"
#include "touch.h"
#include "mapp.h"
#include "metro_apps.h"

/* ============================================================================
 * Minimal STM32F103ZET6 Register Definitions (ATK Elite V2 Board)
 * ============================================================================ */
#define REG32(addr) (*(volatile uint32_t *)(addr))

/* SysTick */
#define SYSTICK_CTRL REG32(0xE000E010)
#define SYSTICK_LOAD REG32(0xE000E014)
#define SYSTICK_VAL  REG32(0xE000E018)

/* RCC & FLASH */
#define FLASH_ACR    REG32(0x40022000UL)
#define RCC_BASE     0x40021000UL
#define RCC_CR       REG32(RCC_BASE + 0x00)
#define RCC_CFGR     REG32(RCC_BASE + 0x04)
#define RCC_APB2ENR  REG32(RCC_BASE + 0x18)

/* GPIO */
#define GPIOA_BASE   0x40010800UL
#define GPIOB_BASE   0x40010C00UL
#define GPIOE_BASE   0x40011800UL
#define GPIOF_BASE   0x40011C00UL

#define GPIO_CRL(b)  REG32((b) + 0x00)
#define GPIO_CRH(b)  REG32((b) + 0x04)
#define GPIO_IDR(b)  REG32((b) + 0x08)
#define GPIO_ODR(b)  REG32((b) + 0x0C)
#define GPIO_BSRR(b) REG32((b) + 0x10)

/* USART1 */
#define USART1_BASE  0x40013800UL
#define USART1_SR    REG32(USART1_BASE + 0x00)
#define USART1_DR    REG32(USART1_BASE + 0x04)
#define USART1_BRR   REG32(USART1_BASE + 0x08)
#define USART1_CR1   REG32(USART1_BASE + 0x0C)

/* ADC1 & ADC3 */
#define ADC1_BASE    0x40012400UL
#define ADC3_BASE    0x40013C00UL
#define ADC_SR(b)    REG32((b) + 0x00)
#define ADC_CR1(b)   REG32((b) + 0x04)
#define ADC_CR2(b)   REG32((b) + 0x08)
#define ADC_SMPR1(b) REG32((b) + 0x0C)
#define ADC_SMPR2(b) REG32((b) + 0x10)
#define ADC_SQR1(b)  REG32((b) + 0x2C)
#define ADC_SQR3(b)  REG32((b) + 0x34)
#define ADC_DR(b)    REG32((b) + 0x4C)

static volatile uint32_t g_ms = 0;

void SysTick_Handler(void) {
    g_ms++;
}

static void busy_delay(volatile uint32_t count) {
    while (count--) {
        __asm volatile ("nop");
    }
}

static void clock_init_72mhz(void) {
    /* Enable Prefetch Buffer & 2 Flash Wait States for 72MHz */
    FLASH_ACR = 0x12;

    /* Turn on HSE (8MHz crystal on ATK Elite V2) */
    RCC_CR |= (1UL << 16);
    uint32_t t = 0;
    while (!(RCC_CR & (1UL << 17)) && ++t < 100000) {}

    if (RCC_CR & (1UL << 17)) {
        /* HCLK=72M, PCLK2=72M, PCLK1=36M (/2), ADCPRE=/6 (12MHz), PLL=HSE*9 */
        RCC_CFGR = (4UL << 8) | (2UL << 14) | (1UL << 16) | (7UL << 18);
    } else {
        /* Fallback: HSI/2 * 16 = 64MHz */
        RCC_CFGR = (4UL << 8) | (2UL << 14) | (14UL << 18);
    }

    /* Enable PLL and wait ready */
    RCC_CR |= (1UL << 24);
    while (!(RCC_CR & (1UL << 25))) {}

    /* Switch SYSCLK to PLL */
    RCC_CFGR = (RCC_CFGR & ~3UL) | 2UL;
    while (((RCC_CFGR >> 2) & 3UL) != 2UL) {}
}

static void usart1_init(void) {
    /* PA9: AF Push-Pull 50MHz (0xB), PA10: Floating Input (0x4) */
    uint32_t crh = GPIO_CRH(GPIOA_BASE);
    crh &= ~((0xFUL << 4) | (0xFUL << 8));
    crh |= (0xBUL << 4) | (0x4UL << 8);
    GPIO_CRH(GPIOA_BASE) = crh;

    /* PCLK2 = 72MHz -> 72000000 / 115200 = 625 = 0x0271 (0.0% error) */
    USART1_BRR = 0x0271;
    USART1_CR1 = (1UL << 13) | (1UL << 3) | (1UL << 2); /* UE | TE | RE */
}

static void usart1_putc(char c) {
    while (!(USART1_SR & (1UL << 7))) {}
    USART1_DR = (uint8_t)c;
}

static void usart1_puts(const char *s) {
    while (*s) {
        usart1_putc(*s++);
    }
}

static void usart1_put_int(int32_t val) {
    char buf[16];
    int i = 0;
    if (val < 0) {
        usart1_putc('-');
        val = -val;
    }
    if (val == 0) {
        usart1_putc('0');
        return;
    }
    while (val > 0 && i < 15) {
        buf[i++] = (char)('0' + (val % 10));
        val /= 10;
    }
    while (i > 0) {
        usart1_putc(buf[--i]);
    }
}

static void adc_init_unit(uint32_t base, int enable_temp_vref) {
    ADC_CR1(base) = 0;
    ADC_CR2(base) = (1UL << 20) | (7UL << 17); /* EXTTRIG | SWSTART */
    if (enable_temp_vref) {
        ADC_CR2(base) |= (1UL << 23); /* TSVREFE */
    }
    ADC_SQR1(base) = 0; /* 1 conversion */

    /* Max sample time (239.5 cycles) for stable readings */
    ADC_SMPR1(base) = 0x00FFFFFFUL;
    ADC_SMPR2(base) = 0x3FFFFFFFUL;

    /* Power on ADC */
    ADC_CR2(base) |= (1UL << 0);
    busy_delay(2000);

    /* Reset calibration & calibrate (with safety timeout) */
    ADC_CR2(base) |= (1UL << 3);
    for (volatile uint32_t t = 0; t < 100000 && (ADC_CR2(base) & (1UL << 3)); t++) {}
    ADC_CR2(base) |= (1UL << 2);
    for (volatile uint32_t t = 0; t < 100000 && (ADC_CR2(base) & (1UL << 2)); t++) {}
}

static uint16_t adc_read(uint32_t base, uint8_t ch) {
    uint32_t sum = 0;
    for (int i = 0; i < 8; i++) {
        ADC_SQR3(base) = ch & 0x1FUL;
        ADC_SR(base) &= ~(1UL << 1);
        ADC_CR2(base) |= (1UL << 22) | (1UL << 0); /* SWSTART | ADON */
        while (!(ADC_SR(base) & (1UL << 1))) {}
        sum += (ADC_DR(base) & 0x0FFFUL);
    }
    return (uint16_t)(sum >> 3);
}

static void gpio_init(void) {
    /* Enable GPIOA, GPIOB, GPIOE, GPIOF, ADC1, ADC3, USART1 */
    RCC_APB2ENR |= (1UL << 2) | (1UL << 3) | (1UL << 6) | (1UL << 7)
                 | (1UL << 9) | (1UL << 14) | (1UL << 15);

    /* LED0: PB5 push-pull 2MHz (active low) */
    GPIO_CRL(GPIOB_BASE) = (GPIO_CRL(GPIOB_BASE) & ~(0xFUL << 20)) | (0x2UL << 20);
    GPIO_BSRR(GPIOB_BASE) = (1UL << 5); /* OFF */

    /* LED1: PE5 push-pull 2MHz (active low) */
    GPIO_CRL(GPIOE_BASE) = (GPIO_CRL(GPIOE_BASE) & ~(0xFUL << 20)) | (0x2UL << 20);
    GPIO_BSRR(GPIOE_BASE) = (1UL << 5); /* OFF */

    /* BEEP: PB8 push-pull 2MHz (active high) */
    GPIO_CRH(GPIOB_BASE) = (GPIO_CRH(GPIOB_BASE) & ~(0xFUL << 0)) | (0x2UL << 0);
    GPIO_BSRR(GPIOB_BASE) = (1UL << (8 + 16)); /* OFF */

    /* KEY0 (PE4), KEY1 (PE3): input pull-up */
    GPIO_CRL(GPIOE_BASE) = (GPIO_CRL(GPIOE_BASE) & ~((0xFUL << 12) | (0xFUL << 16)))
                         | (0x8UL << 12) | (0x8UL << 16);
    GPIO_ODR(GPIOE_BASE) |= (1UL << 3) | (1UL << 4);

    /* KEY_UP (PA0): input pull-down */
    GPIO_CRL(GPIOA_BASE) = (GPIO_CRL(GPIOA_BASE) & ~(0xFUL << 0)) | (0x8UL << 0);
    GPIO_ODR(GPIOA_BASE) &= ~(1UL << 0);

    /* IR Receiver REMOTE_IN (PB9): input pull-up */
    GPIO_CRH(GPIOB_BASE) = (GPIO_CRH(GPIOB_BASE) & ~(0xFUL << 4)) | (0x8UL << 4);
    GPIO_ODR(GPIOB_BASE) |= (1UL << 9);

    /* Light Sensor LS1 (PF8 / ADC3_IN6): analog input (0x0) */
    GPIO_CRH(GPIOF_BASE) &= ~(0xFUL << 0);
}

static void beep_pulse(uint32_t loops) {
    GPIO_BSRR(GPIOB_BASE) = (1UL << 8);
    busy_delay(loops);
    GPIO_BSRR(GPIOB_BASE) = (1UL << (8 + 16));
}

int main(void) {
    clock_init_72mhz();

    /* SysTick 1ms @ 72MHz (polling mode) */
    SYSTICK_LOAD = 72000 - 1;
    SYSTICK_VAL  = 0;
    SYSTICK_CTRL = 0x05; /* ENABLE | CLKSOURCE */

    gpio_init();
    usart1_init();
    oled_init();
    uint16_t lcd_id = tftlcd_init();
    int touch_ok = touch_init();
    metro_os_init();
    oled_show_str(0, 2, "STM32F103 SENSORS");
    oled_show_str(3, 8, "Initializing...");
    usart1_puts("\r\n{\"event\":\"boot\",\"board\":\"ATK-STM32F103-Elite-V2\",\"mcu\":\"STM32F103ZET6\",\"lcd_id\":");
    usart1_put_int(lcd_id);
    usart1_puts(",\"touch\":");
    usart1_put_int(touch_ok);
    usart1_puts("}\r\n");

    adc_init_unit(ADC1_BASE, 1);
    adc_init_unit(ADC3_BASE, 0);

    uint32_t last_report = 0;
    uint32_t last_touch_poll = 0;
    int ir_hit = 0;

    ui_state_t st;
    st.lcd_id = lcd_id;
    st.uptime_ms = 0;
    st.light_pct = 0;
    st.light_adc = 0;
    st.temp_x10 = 250;
    st.vdda_mv = 3300;
    st.ir = 0; st.key0 = 0; st.key1 = 0; st.keyup = 0;
    st.led0 = 0; st.led1 = 0;
    st.led0_auto = 1;
    st.touch_sound = 1;
    st.sample_ms = 500;
    st.touch_x = 0; st.touch_y = 0; st.touch_active = 0;

    /* Smartphone-style Touch Down / Drag / Up state machine */
    int t_down = 0;
    uint16_t t_start_x = 0, t_start_y = 0;
    uint16_t t_last_x = 0,  t_last_y = 0;
    uint32_t t_release_cnt = 0;

    while (1) {
        if (SYSTICK_CTRL & (1UL << 16)) {
            g_ms++;
        }

        if ((GPIO_IDR(GPIOB_BASE) & (1UL << 9)) == 0) {
            ir_hit = 1;
        }

        int force_report = 0;
        int force_ui = 0;

        /* Poll capacitive touch every 15ms for smooth MetroOS + Paint drag */
        if (touch_ok && (uint32_t)(g_ms - last_touch_poll) >= 15) {
            last_touch_poll = g_ms;
            touch_point_t pt;
            touch_scan(&pt);

            if (pt.pressed) {
                t_release_cnt = 0;
                st.touch_x = pt.x;
                st.touch_y = pt.y;
                st.touch_active = 1;
                if (!t_down) {
                    t_down = 1;
                    t_start_x = pt.x;
                    t_start_y = pt.y;
                } else {
                    /* Forward live drag events (e.g. paint.mapp canvas) */
                    metro_os_handle_touch(pt.x, pt.y, 1, &st, &force_ui, &force_report);
                }
                t_last_x = pt.x;
                t_last_y = pt.y;
            } else if (t_down) {
                if (++t_release_cnt >= 2) {
                    t_down = 0;
                    t_release_cnt = 0;
                    st.touch_active = 0;

                    int32_t dx = (int32_t)t_last_x - (int32_t)t_start_x;
                    int32_t dy = (int32_t)t_last_y - (int32_t)t_start_y;
                    int32_t adx = (dx < 0) ? -dx : dx;
                    int32_t ady = (dy < 0) ? -dy : dy;

                    if (adx >= 80 && adx > ady && t_start_y < 718) {
                        metro_os_handle_swipe((dx > 0) ? 1 : -1, &st, &force_ui);
                        if (force_ui && st.touch_sound) beep_pulse(60000);
                    } else {
                        metro_os_handle_touch(t_last_x, t_last_y, 0, &st, &force_ui, &force_report);
                        if (force_report == 2) {
                            beep_pulse(250000);
                            force_report = 0;
                        } else if (force_ui && st.touch_sound) {
                            beep_pulse(60000);
                        }
                        /* Sync hardware LEDs if modified by Control app */
                        GPIO_BSRR(GPIOE_BASE) = st.led1 ? (1UL << (5 + 16)) : (1UL << 5);
                        if (!st.led0_auto) {
                            st.led0 = 0;
                            GPIO_BSRR(GPIOB_BASE) = (1UL << 5);
                        }
                    }
                }
            }
        }

        /* Handle incoming serial commands:
         * '1': toggle LED1, 'b': beep, '?': immediate report
         * 'A0'..'A7': remote launch .mapp app
         * 'THHMMSS': sync real-time clock from PC host
         */
        static int rx_mode = 0; /* 0:idle, 1:expect app digit, 2..7: expect HHMMSS */
        static char rx_time[6];
        if (USART1_SR & (1UL << 5)) {
            char cmd = (char)(USART1_DR & 0xFF);
            if (rx_mode == 1) {
                if (cmd >= '0' && cmd <= '7') {
                    metro_os_launch_app(cmd - '0');
                    force_ui = 1;
                }
                rx_mode = 0;
            } else if (rx_mode >= 2 && rx_mode <= 7) {
                if (cmd >= '0' && cmd <= '9') {
                    rx_time[rx_mode - 2] = cmd;
                    rx_mode++;
                    if (rx_mode == 8) {
                        int hh = (rx_time[0] - '0') * 10 + (rx_time[1] - '0');
                        int mm = (rx_time[2] - '0') * 10 + (rx_time[3] - '0');
                        int ss = (rx_time[4] - '0') * 10 + (rx_time[5] - '0');
                        metro_clock_set_hms(g_ms, hh, mm, ss);
                        force_ui = 1;
                        rx_mode = 0;
                    }
                } else {
                    rx_mode = 0;
                }
            } else {
                if (cmd == '1') {
                    st.led1 = !st.led1;
                    GPIO_BSRR(GPIOE_BASE) = st.led1 ? (1UL << (5 + 16)) : (1UL << 5);
                    force_ui = 1; force_report = 1;
                } else if (cmd == 'b' || cmd == 'B') {
                    beep_pulse(180000);
                } else if (cmd == '?') {
                    force_report = 1;
                } else if (cmd == 'A') {
                    rx_mode = 1;
                } else if (cmd == 'T') {
                    rx_mode = 2;
                }
            }
        }

        if (force_report || (uint32_t)(g_ms - last_report) >= st.sample_ms) {
            last_report = g_ms;
            st.uptime_ms = g_ms;

            if (st.led0_auto) {
                st.led0 = !st.led0;
                GPIO_BSRR(GPIOB_BASE) = st.led0 ? (1UL << (5 + 16)) : (1UL << 5);
            }

            st.light_adc = adc_read(ADC3_BASE, 6);
            int32_t light_pct = ((4095 - (int32_t)st.light_adc) * 100) / 4095;
            if (light_pct < 0) light_pct = 0;
            if (light_pct > 100) light_pct = 100;
            st.light_pct = light_pct;

            uint16_t vref_adc = adc_read(ADC1_BASE, 17);
            uint16_t temp_adc = adc_read(ADC1_BASE, 16);

            st.vdda_mv = (vref_adc > 100) ? ((1200L * 4095L) / vref_adc) : 3300;
            int32_t vsense_mv = ((int32_t)temp_adc * st.vdda_mv) / 4095;
            st.temp_x10 = ((1430 - vsense_mv) * 100) / 43 + 250;

            st.key0  = ((GPIO_IDR(GPIOE_BASE) & (1UL << 4)) == 0) ? 1 : 0;
            st.key1  = ((GPIO_IDR(GPIOE_BASE) & (1UL << 3)) == 0) ? 1 : 0;
            st.keyup = ((GPIO_IDR(GPIOA_BASE) & (1UL << 0)) != 0) ? 1 : 0;
            st.ir    = ir_hit;

            /* Physical hardware keys act like smartphone side buttons */
            if (st.key0) {
                if (metro_alarm_tick(st.uptime_ms)) {
                    metro_alarm_stop();
                } else {
                    st.led1 = !st.led1;
                    GPIO_BSRR(GPIOE_BASE) = st.led1 ? (1UL << (5 + 16)) : (1UL << 5);
                }
            }
            if (st.key1) {
                metro_os_launch_app(0);
            }
            if (metro_alarm_tick(st.uptime_ms)) {
                beep_pulse(120000); /* Real intermittent alarm buzzer */
            }

            metro_os_record_sample(st.light_pct, st.temp_x10);

            usart1_puts("{\"uptime_ms\":");
            usart1_put_int((int32_t)st.uptime_ms);
            usart1_puts(",\"light_adc\":");
            usart1_put_int(st.light_adc);
            usart1_puts(",\"light_pct\":");
            usart1_put_int(st.light_pct);
            usart1_puts(",\"temp_c\":");
            usart1_put_int(st.temp_x10 / 10);
            usart1_putc('.');
            int32_t frac = st.temp_x10 % 10;
            if (frac < 0) frac = -frac;
            usart1_put_int(frac);
            usart1_puts(",\"vdda_mv\":");
            usart1_put_int(st.vdda_mv);
            usart1_puts(",\"key0\":");
            usart1_put_int(st.key0);
            usart1_puts(",\"key1\":");
            usart1_put_int(st.key1);
            usart1_puts(",\"keyup\":");
            usart1_put_int(st.keyup);
            usart1_puts(",\"ir\":");
            usart1_put_int(st.ir);
            usart1_puts(",\"led0\":");
            usart1_put_int(st.led0);
            usart1_puts(",\"led1\":");
            usart1_put_int(st.led1);
            usart1_puts("}\r\n");

            oled_show_sensor_screen(st.light_pct, st.light_adc, st.temp_x10, st.vdda_mv,
                                    st.ir, st.key0, st.key1, st.keyup, st.led0, st.led1);
            metro_os_render(&st, 0);
            ir_hit = 0;
        } else if (force_ui) {
            st.uptime_ms = g_ms;
            metro_os_render(&st, 0);
        }
    }
}
