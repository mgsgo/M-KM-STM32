/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * display.h - boot-time test of the carrier board displays (MASTER only):
 * 0.96" I2C OLED (SSD1306, J9) and 2.0" SPI LCD (ST7789V, J10).
 *
 * Orientation as the carrier board needs it (confirmed on the A01 board):
 * the OLED is drawn as 64 x 128 (portrait, 270 degrees clockwise against its
 * default scan), the LCD as 320 x 240 (landscape, MADCTL 0xA0 = the GMT020-02
 * reference picture).
 *
 * Pins (A02 carrier, A01 with the PA6 jumper): OLED PB6 SCL / PB7 SDA (I2C1).
 * LCD PA5 SCK, PA7 MOSI, PA4 CS (held low), PB0 DC. J10 pin 5 (RST of the LCD, PA6)
 * is not driven: the module is reset by SWRESET alone (LCD_DRIVE_RST 1 adds a pulse).
 * PB1 is never driven. The LCD pins are the XVC JTAG pins (PA6 = TDO), so the
 * display gives them back before XVC is enabled (display_release()).
 */
#ifndef APP_DISPLAY_H
#define APP_DISPLAY_H

#include <stdint.h>

#define DISP_ST_OLED_FOUND  0x01u   /* SSD1306 answered on the I2C bus */
#define DISP_ST_OLED_3D     0x02u   /* ... at address 0x3D instead of 0x3C */
#define DISP_ST_LCD_DRAWN   0x04u   /* LCD init and test picture sent (write only) */
#define DISP_ST_RELEASED    0x80u   /* pins handed over to XVC */

/* Blocking, about 1 s: init both displays and draw the test pictures. */
void display_test(void);

/* Float PA4..PA7, PB0 and reset SPI1 so XVC can use J10. The LCD keeps
 * its picture. No effect when the LCD was not drawn. */
void display_release(void);

/* DISP_ST_* bits. */
uint8_t display_status(void);

#endif /* APP_DISPLAY_H */
