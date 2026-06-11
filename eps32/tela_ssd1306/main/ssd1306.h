#ifndef SSD1306_H
#define SSD1306_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/i2c_master.h"
#include "fonts.h"
#define SSD1306_WIDTH   128
#define SSD1306_HEIGHT   64

#define SSD1306_I2C_ADDR 0x3C

typedef enum {
    Black = 0x00,
    White = 0x01
} SSD1306_COLOR;


extern uint8_t SSD1306_Buffer[SSD1306_WIDTH * SSD1306_HEIGHT / 8];

bool ssd1306_init(void);

void ssd1306_fill(SSD1306_COLOR color);
void ssd1306_update_screen(void);

void ssd1306_draw_pixel(uint8_t x,
                        uint8_t y,
                        SSD1306_COLOR color);

void ssd1306_set_cursor(uint8_t x,
                        uint8_t y);

char ssd1306_write_char(
    char ch,
    FontDef Font,
    SSD1306_COLOR color);

char ssd1306_write_string(
    const char *str,
    FontDef Font,
    SSD1306_COLOR color);
#endif