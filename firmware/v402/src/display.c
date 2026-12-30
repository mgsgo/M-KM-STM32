/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* Origin: written for this project. The ST7789 start-up sequence (reset timing,
 * SWRESET/SLPOUT/COLMOD/MADCTL/INVON/NORON/DISPON, commands sent bit-banged
 * before the pins go to SPI) follows the register-level notes of the author's
 * GMT020-02 RP2040 test program; no third-party code. The 5x7 glyph table was
 * typed in for this file. See THIRD_PARTY.md. */
/*
 * display.c - SSD1306 OLED test picture over I2C1 and ST7789V LCD test
 * picture over SPI1 (polling, no DMA, no interrupts).
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "board_pins.h"
#include "clock.h"
#include "board.h"
#include "version.h"
#include "display.h"

/* ---- rotation: both pictures are 90 degrees clockwise against the default - */
#define OLED_W 64u              /* logical size after the rotation */
#define OLED_H 128u
#define OLED_NATIVE_W 128u
#define OLED_NATIVE_PAGES 8u

#define LCD_W 320u              /* logical size after the rotation */
#define LCD_H 240u
#define LCD_MADCTL 0xA0u        /* MY|MV: landscape, same as the GMT020-02 reference */
#define LCD_SPI_BR 1u           /* SPI1 on APB2: fPCLK / 2^(BR+1) = 18 MHz */

/* ---- LCD pins ------------------------------------------------------------ */
#define LCD_SCK  5u             /* GPIOA */
#define LCD_MOSI 7u             /* GPIOA */
#define LCD_CS   4u             /* GPIOA, held low */
#define LCD_DC   0u             /* GPIOB */
#ifndef LCD_DRIVE_RST
#define LCD_DRIVE_RST 0         /* 1: hardware reset pulse on LCD_RST */
#endif
#define LCD_RST  6u            /* GPIOA: J10 pin 5 on A02 (A01 with the PA6 jumper) */

static uint8_t s_status;

/* ======================================================================
 * 5x7 font (columns, bit 0 = top row). Only the characters the test uses.
 * ==================================================================== */
struct glyph {
    char c;
    uint8_t col[5];
};

static const struct glyph s_font[] = {
    { '0', { 0x3E, 0x51, 0x49, 0x45, 0x3E } },
    { '1', { 0x00, 0x42, 0x7F, 0x40, 0x00 } },
    { '2', { 0x42, 0x61, 0x51, 0x49, 0x46 } },
    { '3', { 0x21, 0x41, 0x45, 0x4B, 0x31 } },
    { '4', { 0x18, 0x14, 0x12, 0x7F, 0x10 } },
    { '5', { 0x27, 0x45, 0x45, 0x45, 0x39 } },
    { '6', { 0x3C, 0x4A, 0x49, 0x49, 0x30 } },
    { '7', { 0x01, 0x71, 0x09, 0x05, 0x03 } },
    { '8', { 0x36, 0x49, 0x49, 0x49, 0x36 } },
    { '9', { 0x06, 0x49, 0x49, 0x29, 0x1E } },
    { 'A', { 0x7E, 0x11, 0x11, 0x11, 0x7E } },
    { 'B', { 0x7F, 0x49, 0x49, 0x49, 0x36 } },
    { 'C', { 0x3E, 0x41, 0x41, 0x41, 0x22 } },
    { 'D', { 0x7F, 0x41, 0x41, 0x22, 0x1C } },
    { 'E', { 0x7F, 0x49, 0x49, 0x49, 0x41 } },
    { 'F', { 0x7F, 0x09, 0x09, 0x09, 0x01 } },
    { 'G', { 0x3E, 0x41, 0x49, 0x49, 0x7A } },
    { 'H', { 0x7F, 0x08, 0x08, 0x08, 0x7F } },
    { 'I', { 0x00, 0x41, 0x7F, 0x41, 0x00 } },
    { 'K', { 0x7F, 0x08, 0x14, 0x22, 0x41 } },
    { 'L', { 0x7F, 0x40, 0x40, 0x40, 0x40 } },
    { 'M', { 0x7F, 0x02, 0x0C, 0x02, 0x7F } },
    { 'N', { 0x7F, 0x04, 0x08, 0x10, 0x7F } },
    { 'O', { 0x3E, 0x41, 0x41, 0x41, 0x3E } },
    { 'P', { 0x7F, 0x09, 0x09, 0x09, 0x06 } },
    { 'R', { 0x7F, 0x09, 0x19, 0x29, 0x46 } },
    { 'S', { 0x46, 0x49, 0x49, 0x49, 0x31 } },
    { 'T', { 0x01, 0x01, 0x7F, 0x01, 0x01 } },
    { 'U', { 0x3F, 0x40, 0x40, 0x40, 0x3F } },
    { 'V', { 0x1F, 0x20, 0x40, 0x20, 0x1F } },
    { 'W', { 0x3F, 0x40, 0x38, 0x40, 0x3F } },
    { 'X', { 0x63, 0x14, 0x08, 0x14, 0x63 } },
    { '.', { 0x00, 0x60, 0x60, 0x00, 0x00 } },
    { '-', { 0x08, 0x08, 0x08, 0x08, 0x08 } },
    { ':', { 0x00, 0x36, 0x36, 0x00, 0x00 } },
    { '/', { 0x20, 0x10, 0x08, 0x04, 0x02 } },
};

static const uint8_t *glyph_of(char c)
{
    unsigned i;
    for (i = 0; i < sizeof s_font / sizeof s_font[0]; i++) {
        if (s_font[i].c == c)
            return s_font[i].col;
    }
    return 0;
}

/* One filled rectangle in logical coordinates (color: OLED 0/1, LCD RGB565). */
typedef void (*rect_fn)(unsigned x, unsigned y, unsigned w, unsigned h,
                        uint16_t color);

static void draw_text(rect_fn rect, unsigned x, unsigned y, const char *s,
                      unsigned scale, uint16_t color)
{
    unsigned ci = 0;

    for (; *s != '\0'; s++, ci++) {
        const uint8_t *g = glyph_of(*s);
        unsigned c, r;

        if (g == 0)
            continue;
        for (c = 0; c < 5u; c++) {
            for (r = 0; r < 7u; r++) {
                if ((g[c] >> r) & 1u)
                    rect(x + (ci * 6u + c) * scale, y + r * scale, scale,
                         scale, color);
            }
        }
    }
}

/* ======================================================================
 * I2C1 (PB6 SCL, PB7 SDA), polling master
 * ==================================================================== */
typedef struct {
    KM_REG CR1;     /* 0x00 */
    KM_REG CR2;     /* 0x04 */
    KM_REG OAR1;    /* 0x08 */
    KM_REG OAR2;    /* 0x0C */
    KM_REG DR;      /* 0x10 */
    KM_REG SR1;     /* 0x14 */
    KM_REG SR2;     /* 0x18 */
    KM_REG CCR;     /* 0x1C */
    KM_REG TRISE;   /* 0x20 */
} I2C_TypeDef;
#define I2C1 ((I2C_TypeDef *)0x40005400ul)

#define RCC_APB1ENR_I2C1EN (1ul << 21)
#define I2C_CR1_PE    (1ul << 0)
#define I2C_CR1_START (1ul << 8)
#define I2C_CR1_STOP  (1ul << 9)
#define I2C_CR1_SWRST (1ul << 15)
#define I2C_SR1_SB    (1ul << 0)
#define I2C_SR1_ADDR  (1ul << 1)
#define I2C_SR1_BTF   (1ul << 2)
#define I2C_SR1_TXE   (1ul << 7)
#define I2C_SR1_AF    (1ul << 10)
#define I2C_SR2_BUSY  (1ul << 1)
#define I2C_TIMEOUT_MS 5u

static int i2c_wait(uint32_t mask)
{
    uint32_t t0 = ms_now();

    while ((uint32_t)(ms_now() - t0) <= I2C_TIMEOUT_MS) {
        uint32_t sr1 = I2C1->SR1;
        if ((sr1 & mask) != 0u)
            return 1;
        if ((sr1 & I2C_SR1_AF) != 0u)
            return 0;
    }
    return 0;
}

static void i2c_init(void)
{
    uint32_t pclk = clock_pclk1_hz();
    uint32_t mhz = pclk / 1000000ul;

    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    gpio_config(GPIOB, 6, 0xFu);            /* AF open drain, 50 MHz */
    gpio_config(GPIOB, 7, 0xFu);
    I2C1->CR1 = I2C_CR1_SWRST;
    I2C1->CR1 = 0u;
    I2C1->CR2 = mhz;
    I2C1->CCR = (1ul << 15) | (pclk / (3ul * 400000ul));   /* fast mode 400 kHz */
    I2C1->TRISE = mhz * 300u / 1000u + 1u;
    I2C1->CR1 = I2C_CR1_PE;
}

/* Start + address (write). Returns 0 when nobody answers; the bus is released. */
static int i2c_begin(uint8_t addr7)
{
    I2C1->CR1 |= I2C_CR1_START;
    if (!i2c_wait(I2C_SR1_SB))
        goto fail;
    I2C1->DR = (uint32_t)(addr7 << 1);
    if (!i2c_wait(I2C_SR1_ADDR))
        goto fail;
    (void)I2C1->SR2;                        /* clears ADDR */
    return 1;
fail:
    I2C1->CR1 |= I2C_CR1_STOP;
    I2C1->SR1 &= ~I2C_SR1_AF;
    return 0;
}

static int i2c_put(uint8_t b)
{
    if (!i2c_wait(I2C_SR1_TXE))
        return 0;
    I2C1->DR = b;
    return 1;
}

static void i2c_end(void)
{
    (void)i2c_wait(I2C_SR1_BTF);
    I2C1->CR1 |= I2C_CR1_STOP;
    I2C1->SR1 &= ~I2C_SR1_AF;
}

/* ======================================================================
 * SSD1306: native 128 x 64, page buffer, picture drawn rotated 90 degrees CW
 * ==================================================================== */
static uint8_t s_oled_addr;
static uint8_t s_oled[OLED_NATIVE_PAGES][OLED_NATIVE_W];

static int oled_stream(uint8_t control, const uint8_t *d, unsigned n)
{
    unsigned i;

    if (!i2c_begin(s_oled_addr))
        return 0;
    (void)i2c_put(control);
    for (i = 0; i < n; i++) {
        if (!i2c_put(d[i]))
            break;
    }
    i2c_end();
    return i == n;
}

static void oled_rect(unsigned x, unsigned y, unsigned w, unsigned h,
                      uint16_t on)
{
    unsigned xx, yy;

    for (yy = y; yy < y + h && yy < OLED_H; yy++) {
        for (xx = x; xx < x + w && xx < OLED_W; xx++) {
            /* logical (x, y) -> native X = y, Y = 63 - x: 270 degrees CW of the
             * default scan (90 degrees CW, then 180 degrees as the board needs) */
            unsigned nx = yy;
            unsigned ny = OLED_W - 1u - xx;

            if (on)
                s_oled[ny >> 3][nx] |= (uint8_t)(1u << (ny & 7u));
            else
                s_oled[ny >> 3][nx] &= (uint8_t)~(1u << (ny & 7u));
        }
    }
}

static void oled_frame(unsigned x, unsigned y, unsigned w, unsigned h)
{
    oled_rect(x, y, w, 1, 1);
    oled_rect(x, y + h - 1u, w, 1, 1);
    oled_rect(x, y, 1, h, 1);
    oled_rect(x + w - 1u, y, 1, h, 1);
}

static int oled_probe(uint8_t addr7)
{
    s_oled_addr = addr7;
    if (!i2c_begin(addr7))
        return 0;
    i2c_end();
    return 1;
}

static void oled_test(void)
{
    static const uint8_t init[] = {
        0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14,
        0x20, 0x00,                 /* horizontal addressing */
        0xA1, 0xC8,                 /* default orientation: segment + COM remap */
        0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
    };
    static const uint8_t window[] = { 0x21, 0x00, 0x7F, 0x22, 0x00, 0x07 };
    unsigned i;

    i2c_init();
    clk_wait_ms(5);
    if (oled_probe(0x3Cu)) {
        s_status |= DISP_ST_OLED_FOUND;
    } else if (oled_probe(0x3Du)) {
        s_status |= DISP_ST_OLED_FOUND | DISP_ST_OLED_3D;
    } else {
        return;
    }

    if (!oled_stream(0x00u, init, sizeof init))
        return;

    for (i = 0; i < sizeof s_oled; i++)
        ((uint8_t *)s_oled)[i] = 0u;

    oled_frame(0, 0, OLED_W, OLED_H);
    oled_rect(2, 2, 8, 8, 1);                       /* top-left corner mark */
    draw_text(oled_rect, 14, 4, "USB-KM", 1, 1);
    draw_text(oled_rect, 14, 14, KM_FW_VERSION_TEXT, 1, 1);
    draw_text(oled_rect, 4, 30, "OLED", 1, 1);
    draw_text(oled_rect, 4, 40, "SSD1306", 1, 1);
    draw_text(oled_rect, 4, 50, "64X128", 1, 1);
    oled_rect(4, 74, 56, 1, 1);
    draw_text(oled_rect, 22, 84, "F", 5, 1);        /* shows turn and mirror */
    oled_rect(OLED_W - 10u, OLED_H - 10u, 8, 8, 1); /* bottom-right mark */

    (void)oled_stream(0x00u, window, sizeof window);
    (void)oled_stream(0x40u, &s_oled[0][0], sizeof s_oled);
}

/* ======================================================================
 * ST7789V on SPI1
 * ==================================================================== */
static uint8_t s_spi_on;

static void lcd_dc(int high)
{
    if (high)
        GPIOB->BSRR = 1ul << LCD_DC;
    else
        GPIOB->BRR = 1ul << LCD_DC;
}

static void lcd_delay(void)
{
    volatile unsigned n;
    for (n = 0; n < 120u; n++) {
    }
}

static void lcd_bitbang(uint8_t b)
{
    int i;

    for (i = 7; i >= 0; i--) {
        GPIOA->BRR = 1ul << LCD_SCK;
        if ((b >> i) & 1u)
            GPIOA->BSRR = 1ul << LCD_MOSI;
        else
            GPIOA->BRR = 1ul << LCD_MOSI;
        lcd_delay();
        GPIOA->BSRR = 1ul << LCD_SCK;
        lcd_delay();
    }
    GPIOA->BRR = 1ul << LCD_SCK;
}

static void spi_wait_idle(void)
{
    while ((SPI1->SR & SPI_SR_BSY) != 0u) {
    }
}

static void lcd_byte(uint8_t b)
{
    if (s_spi_on) {
        while ((SPI1->SR & SPI_SR_TXE) == 0u) {
        }
        SPI1->DR = b;
    } else {
        lcd_bitbang(b);
    }
}

static void lcd_cmd(uint8_t c)
{
    if (s_spi_on)
        spi_wait_idle();
    lcd_dc(0);
    lcd_byte(c);
    if (s_spi_on)
        spi_wait_idle();
    lcd_dc(1);
}

static void lcd_data(uint8_t d)
{
    lcd_byte(d);
}

static void lcd_window(unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    lcd_cmd(0x2A);
    lcd_data((uint8_t)(x0 >> 8)); lcd_data((uint8_t)x0);
    lcd_data((uint8_t)(x1 >> 8)); lcd_data((uint8_t)x1);
    lcd_cmd(0x2B);
    lcd_data((uint8_t)(y0 >> 8)); lcd_data((uint8_t)y0);
    lcd_data((uint8_t)(y1 >> 8)); lcd_data((uint8_t)y1);
    lcd_cmd(0x2C);
}

static void lcd_rect(unsigned x, unsigned y, unsigned w, unsigned h,
                     uint16_t color)
{
    uint32_t n;
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)color;

    if (w == 0u || h == 0u || x >= LCD_W || y >= LCD_H)
        return;
    if (x + w > LCD_W)
        w = LCD_W - x;
    if (y + h > LCD_H)
        h = LCD_H - y;
    lcd_window(x, y, x + w - 1u, y + h - 1u);
    for (n = (uint32_t)w * h; n != 0u; n--) {
        lcd_byte(hi);
        lcd_byte(lo);
    }
    spi_wait_idle();
}

#define RGB565(r, g, b) \
    ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))
#define COL_BLACK   0x0000u
#define COL_WHITE   0xFFFFu
#define COL_RED     RGB565(255, 0, 0)
#define COL_GREEN   RGB565(0, 255, 0)
#define COL_BLUE    RGB565(0, 0, 255)
#define COL_YELLOW  RGB565(255, 255, 0)
#define COL_CYAN    RGB565(0, 255, 255)
#define COL_MAGENTA RGB565(255, 0, 255)

static void lcd_test(void)
{
    static const uint8_t madctl = LCD_MADCTL;
    static const uint16_t bars[6] = {
        COL_RED, COL_GREEN, COL_BLUE, COL_YELLOW, COL_CYAN, COL_MAGENTA
    };
    unsigned i;

    /* pins: CS low and held, SCK/MOSI as plain outputs for the init commands */
    GPIOA->BRR = (1ul << LCD_CS) | (1ul << LCD_SCK) | (1ul << LCD_MOSI);
    gpio_config(GPIOA, LCD_CS, KM_GPIO_CFG_OUT_PP_2MHZ);
    gpio_config(GPIOA, LCD_SCK, KM_GPIO_CFG_OUT_PP_2MHZ);
    gpio_config(GPIOA, LCD_MOSI, KM_GPIO_CFG_OUT_PP_2MHZ);
    GPIOB->BSRR = 1ul << LCD_DC;
    gpio_config(GPIOB, LCD_DC, KM_GPIO_CFG_OUT_PP_2MHZ);
    s_spi_on = 0u;

#if LCD_DRIVE_RST
    GPIOA->BSRR = 1ul << LCD_RST;
    gpio_config(GPIOA, LCD_RST, KM_GPIO_CFG_OUT_PP_2MHZ);
    clk_wait_ms(5);                         /* RST high, low, high */
    GPIOA->BRR = 1ul << LCD_RST;
    clk_wait_ms(20);
    GPIOA->BSRR = 1ul << LCD_RST;
    clk_wait_ms(150);
#else
    clk_wait_ms(150);                       /* RST not driven: SWRESET only */
#endif

    lcd_cmd(0x01); clk_wait_ms(150);        /* SWRESET */
    lcd_cmd(0x11); clk_wait_ms(120);        /* SLPOUT */
    lcd_cmd(0x3A); lcd_data(0x55);          /* COLMOD: 16 bit/pixel */
    lcd_cmd(0x36); lcd_data(madctl);        /* MADCTL: rotated 90 degrees CW */
    lcd_cmd(0x21);                          /* INVON (IPS) */
    lcd_cmd(0x13);                          /* NORON */
    lcd_cmd(0x29); clk_wait_ms(20);         /* DISPON */

    /* pixels: pins to SPI1 (mode 0, MSB first, 8 bit, software NSS) */
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI |
                (LCD_SPI_BR << SPI_CR1_BR_Pos);
    SPI1->CR1 |= SPI_CR1_SPE;
    gpio_config(GPIOA, LCD_SCK, KM_GPIO_CFG_AF_PP_50MHZ);
    gpio_config(GPIOA, LCD_MOSI, KM_GPIO_CFG_AF_PP_50MHZ);
    s_spi_on = 1u;

    lcd_rect(0, 0, LCD_W, LCD_H, COL_BLACK);
    lcd_rect(0, 0, LCD_W, 2, COL_WHITE);                 /* border */
    lcd_rect(0, LCD_H - 2u, LCD_W, 2, COL_WHITE);
    lcd_rect(0, 0, 2, LCD_H, COL_WHITE);
    lcd_rect(LCD_W - 2u, 0, 2, LCD_H, COL_WHITE);
    lcd_rect(4, 4, 24, 24, COL_RED);                      /* corners: R G B W */
    lcd_rect(LCD_W - 28u, 4, 24, 24, COL_GREEN);
    lcd_rect(4, LCD_H - 28u, 24, 24, COL_BLUE);
    lcd_rect(LCD_W - 28u, LCD_H - 28u, 24, 24, COL_WHITE);
    draw_text(lcd_rect, 40, 30, "USB-KM", 5, COL_WHITE);
    draw_text(lcd_rect, 40, 72, KM_FW_VERSION_TEXT, 5, COL_YELLOW);
    draw_text(lcd_rect, 40, 122, "LCD ST7789", 3, COL_CYAN);
    draw_text(lcd_rect, 40, 150, "320X240", 3, COL_CYAN);
    draw_text(lcd_rect, 250, 100, "F", 8, COL_WHITE);     /* shows turn and mirror */
    for (i = 0; i < 6u; i++)
        lcd_rect(40u + i * 30u, 185, 30, 45, bars[i]);
}

/* ======================================================================
 * public
 * ==================================================================== */
void display_test(void)
{
    s_status = 0u;
    oled_test();
    lcd_test();
    s_status |= DISP_ST_LCD_DRAWN;
}

void display_release(void)
{
    if ((s_status & (DISP_ST_LCD_DRAWN | DISP_ST_RELEASED)) != DISP_ST_LCD_DRAWN)
        return;
    spi_wait_idle();
    SPI1->CR1 = 0u;
    RCC->APB2RSTR |= RCC_APB2RSTR_SPI1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_SPI1RST;
    s_spi_on = 0u;
    gpio_config(GPIOA, LCD_CS, KM_GPIO_CFG_IN_FLOAT);
    gpio_config(GPIOA, LCD_SCK, KM_GPIO_CFG_IN_FLOAT);
    gpio_config(GPIOA, LCD_RST, KM_GPIO_CFG_IN_FLOAT);   /* PA6 = TDO for XVC */
    gpio_config(GPIOA, LCD_MOSI, KM_GPIO_CFG_IN_FLOAT);
    gpio_config(GPIOB, LCD_DC, KM_GPIO_CFG_IN_FLOAT);
    s_status |= DISP_ST_RELEASED;
}

uint8_t display_status(void)
{
    return s_status;
}
