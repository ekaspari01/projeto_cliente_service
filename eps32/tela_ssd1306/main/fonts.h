#ifndef FONTS_H
#define FONTS_H

#include <stdint.h>

typedef struct
{
    uint8_t Width;
    uint8_t Height;
    const uint16_t *data;
} FontDef;

typedef struct
{
    uint16_t Length;
    uint16_t Height;
} FONTS_SIZE_t;

extern FontDef Font_7x10;
extern FontDef Font_11x18;
extern FontDef Font_16x26;

char* FONTS_GetStringSize(
    char* str,
    FONTS_SIZE_t* SizeStruct,
    FontDef* Font);

#endif