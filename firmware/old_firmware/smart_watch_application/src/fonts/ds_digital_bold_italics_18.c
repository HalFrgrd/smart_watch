/*******************************************************************************
 * Size: 18 px
 * Bpp: 1
 * Opts: 
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl/lvgl.h"
#endif

#ifndef DS_DIGITAL_BOLD_ITALICS_18
#define DS_DIGITAL_BOLD_ITALICS_18 1
#endif

#if DS_DIGITAL_BOLD_ITALICS_18

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0020 " " */
    0x0,

    /* U+0021 "!" */
    0x17, 0xd3, 0xfe, 0x28,

    /* U+0022 "\"" */
    0xbb, 0xa0,

    /* U+0023 "#" */
    0x0, 0x6, 0xc1, 0x31, 0xf6, 0x7f, 0x8c, 0x86,
    0xf9, 0x36, 0x36, 0xd, 0x80, 0x0,

    /* U+0024 "$" */
    0x8, 0x8, 0x8, 0x1f, 0x3f, 0x40, 0x40, 0x40,
    0x3c, 0x3c, 0x3, 0x2, 0x2, 0xfe, 0xfc, 0x30,
    0x30, 0x10,

    /* U+0025 "%" */
    0x0, 0x48, 0x66, 0x1a, 0x6c, 0x9e, 0x39, 0x86,
    0x40, 0x64, 0x19, 0xd, 0xb3, 0x6d, 0x8c, 0x43,
    0x10, 0x0,

    /* U+0026 "&" */
    0x1e, 0x1f, 0x10, 0x8, 0x24, 0x31, 0xe4, 0xf3,
    0x86, 0xc2, 0x61, 0xf, 0x87, 0x80,

    /* U+0027 "'" */
    0xe0,

    /* U+0028 "(" */
    0x3b, 0x91, 0x8c, 0x0, 0x18, 0xc6, 0x18, 0xe0,

    /* U+0029 ")" */
    0x30, 0x40, 0xc3, 0xc, 0x0, 0x2, 0x18, 0x62,
    0x18,

    /* U+002A "*" */
    0x0, 0x18, 0x5b, 0x6e, 0x3c, 0x66, 0xfe, 0x18,
    0x10,

    /* U+002B "+" */
    0x0, 0x30, 0x63, 0x36, 0xe2, 0x4, 0x8,

    /* U+002C "," */
    0xe8,

    /* U+002D "-" */
    0x7e, 0xfc,

    /* U+002E "." */
    0xf0,

    /* U+002F "/" */
    0x0, 0x1, 0x81, 0x81, 0xc0, 0xc0, 0x40, 0x0,
    0x60, 0x60, 0x30, 0x30, 0x10, 0x8, 0x0, 0x0,

    /* U+0030 "0" */
    0x3e, 0x7f, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0xbe, 0x7e,

    /* U+0031 "1" */
    0x1f, 0xc3, 0xfc,

    /* U+0032 "2" */
    0x3e, 0x3f, 0x3, 0x3, 0x3, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0xbc, 0x7e,

    /* U+0033 "3" */
    0x3e, 0x3f, 0x3, 0x3, 0x3, 0x3c, 0x3c, 0x3,
    0x3, 0x2, 0x3e, 0x7e,

    /* U+0034 "4" */
    0x1, 0x6, 0x1c, 0x38, 0x6f, 0x1e, 0x3, 0x6,
    0x8, 0x10, 0x0,

    /* U+0035 "5" */
    0x3e, 0x7e, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0x3,
    0x3, 0x2, 0x3e, 0x7e,

    /* U+0036 "6" */
    0x3e, 0x7e, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xbe, 0x7e,

    /* U+0037 "7" */
    0x7c, 0xfc, 0x18, 0x30, 0x60, 0x0, 0x3, 0x6,
    0x8, 0x10, 0x0,

    /* U+0038 "8" */
    0x3e, 0x7f, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xbe, 0x7e,

    /* U+0039 "9" */
    0x3e, 0x7f, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0x3,
    0x3, 0x2, 0x3e, 0x7e,

    /* U+003A ":" */
    0x6c, 0x0, 0x0, 0xd8,

    /* U+003B ";" */
    0x6c, 0x0, 0x0, 0x1b, 0x60,

    /* U+003C "<" */
    0x8, 0xcc, 0xce, 0x38, 0xe3,

    /* U+003D "=" */
    0x7e, 0xfc, 0x3, 0xf7, 0xe0,

    /* U+003E ">" */
    0x43, 0xc, 0x73, 0xbb, 0x98,

    /* U+003F "?" */
    0x7e, 0x3e, 0x3, 0x3, 0x3, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0xc0, 0x80, 0x0, 0xc0, 0x80,

    /* U+0040 "@" */
    0x1f, 0x8f, 0xd4, 0xd, 0x1c, 0x47, 0x6, 0x31,
    0x8f, 0x1e, 0xc7, 0xb0, 0x3, 0xf8, 0xfe,

    /* U+0041 "A" */
    0x3e, 0x7f, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+0042 "B" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc3,
    0xc2, 0xc2, 0xbe, 0x7c,

    /* U+0043 "C" */
    0x1f, 0x3e, 0x40, 0x40, 0x40, 0x0, 0x0, 0xc0,
    0xc0, 0xc0, 0x3c, 0x3e,

    /* U+0044 "D" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0xbe, 0x7c,

    /* U+0045 "E" */
    0x3f, 0x7e, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0xbc, 0x7e,

    /* U+0046 "F" */
    0x3f, 0x7e, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0x80, 0x0,

    /* U+0047 "G" */
    0x1f, 0x3e, 0x40, 0x40, 0x40, 0xc, 0xc, 0xc3,
    0xc3, 0xc2, 0x3a, 0x3c,

    /* U+0048 "H" */
    0x81, 0x41, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+0049 "I" */
    0x1f, 0xc3, 0xfc,

    /* U+004A "J" */
    0x1, 0x3, 0x3, 0x3, 0x3, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x3e, 0x3c,

    /* U+004B "K" */
    0x82, 0x46, 0x4c, 0x58, 0x50, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+004C "L" */
    0x40, 0x81, 0x2, 0x4, 0x0, 0x0, 0x60, 0xc1,
    0x82, 0xf3, 0xf0,

    /* U+004D "M" */
    0x3e, 0x7f, 0x4b, 0x5b, 0x5b, 0x58, 0x18, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+004E "N" */
    0xb1, 0x59, 0x4f, 0x47, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x82, 0x0,

    /* U+004F "O" */
    0x1e, 0x3e, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x3e, 0x3c,

    /* U+0050 "P" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0xc0, 0x80,

    /* U+0051 "Q" */
    0x1e, 0x3e, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xce, 0xcc, 0x36, 0x32,

    /* U+0052 "R" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xd0,
    0xd8, 0xdc, 0xce, 0x6,

    /* U+0053 "S" */
    0x1f, 0x3f, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0x3,
    0x2, 0x2, 0xfe, 0xfc,

    /* U+0054 "T" */
    0x7f, 0x3f, 0x80, 0x3, 0x1, 0x80, 0x40, 0x0,
    0x30, 0x18, 0xc, 0x6, 0x2, 0x0,

    /* U+0055 "U" */
    0x41, 0x43, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x3e, 0x3c,

    /* U+0056 "V" */
    0x41, 0x43, 0x43, 0x43, 0x43, 0x0, 0x46, 0xc6,
    0xcc, 0xd8, 0xf0, 0x80,

    /* U+0057 "W" */
    0x41, 0x43, 0x43, 0x43, 0x43, 0x18, 0x18, 0xdb,
    0xda, 0xc2, 0xbe, 0x7e,

    /* U+0058 "X" */
    0x41, 0x63, 0x67, 0x36, 0x34, 0x18, 0x18, 0x3c,
    0x6c, 0x66, 0xc6, 0x82,

    /* U+0059 "Y" */
    0x83, 0x6, 0x1c, 0x38, 0x6f, 0x1e, 0x3, 0x4,
    0xb, 0xf7, 0xc0,

    /* U+005A "Z" */
    0x7f, 0x3f, 0x2, 0x6, 0xc, 0xc, 0x10, 0x30,
    0x60, 0x40, 0xfc, 0xfe,

    /* U+005B "[" */
    0x7b, 0x91, 0x8c, 0x0, 0x18, 0xc6, 0x38, 0xe0,

    /* U+005C "\\" */
    0x80, 0x60, 0x60, 0x30, 0x30, 0x10, 0x0, 0xc,
    0xc, 0x6, 0x6, 0x3, 0x2, 0x0,

    /* U+005D "]" */
    0x38, 0x50, 0xc3, 0xc, 0x0, 0x2, 0x18, 0x62,
    0x9c,

    /* U+005E "^" */
    0x0, 0x30, 0xf3, 0x3c, 0x20,

    /* U+005F "_" */
    0xff, 0xff,

    /* U+0060 "`" */
    0xf4,

    /* U+0061 "a" */
    0x3e, 0x7f, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+0062 "b" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc3,
    0xc2, 0xc2, 0xbe, 0x7c,

    /* U+0063 "c" */
    0x1f, 0x3e, 0x40, 0x40, 0x40, 0x0, 0x0, 0xc0,
    0xc0, 0xc0, 0x3c, 0x3e,

    /* U+0064 "d" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0xbe, 0x7c,

    /* U+0065 "e" */
    0x3f, 0x7e, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0xbc, 0x7e,

    /* U+0066 "f" */
    0x3f, 0x7e, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0x80, 0x0,

    /* U+0067 "g" */
    0x1f, 0x3e, 0x40, 0x40, 0x40, 0xc, 0xc, 0xc3,
    0xc3, 0xc2, 0x3a, 0x3c,

    /* U+0068 "h" */
    0x81, 0x41, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+0069 "i" */
    0x1f, 0xc3, 0xfc,

    /* U+006A "j" */
    0x1, 0x3, 0x3, 0x3, 0x3, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x3e, 0x3c,

    /* U+006B "k" */
    0x82, 0x46, 0x4c, 0x58, 0x50, 0x3c, 0x3c, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+006C "l" */
    0x40, 0x81, 0x2, 0x4, 0x0, 0x0, 0x60, 0xc1,
    0x82, 0xf3, 0xf0,

    /* U+006D "m" */
    0x3e, 0x7f, 0x4b, 0x5b, 0x5b, 0x58, 0x18, 0xc3,
    0xc3, 0xc2, 0xc2, 0x82,

    /* U+006E "n" */
    0xb1, 0x59, 0x4f, 0x47, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x82, 0x0,

    /* U+006F "o" */
    0x1e, 0x3e, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x3e, 0x3c,

    /* U+0070 "p" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xc0,
    0xc0, 0xc0, 0xc0, 0x80,

    /* U+0071 "q" */
    0x1e, 0x3e, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xce, 0xcc, 0x36, 0x32,

    /* U+0072 "r" */
    0x3e, 0x7e, 0x43, 0x43, 0x43, 0x3c, 0x3c, 0xd0,
    0xd8, 0xdc, 0xce, 0x6,

    /* U+0073 "s" */
    0x1f, 0x3f, 0x40, 0x40, 0x40, 0x3c, 0x3c, 0x3,
    0x2, 0x2, 0xfe, 0xfc,

    /* U+0074 "t" */
    0x7f, 0x3f, 0x80, 0x3, 0x1, 0x80, 0x40, 0x0,
    0x30, 0x18, 0xc, 0x6, 0x2, 0x0,

    /* U+0075 "u" */
    0x41, 0x43, 0x43, 0x43, 0x43, 0x0, 0x0, 0xc3,
    0xc2, 0xc2, 0x3e, 0x3c,

    /* U+0076 "v" */
    0x41, 0x43, 0x43, 0x43, 0x43, 0x0, 0x46, 0xc6,
    0xcc, 0xd8, 0xf0, 0x80,

    /* U+0077 "w" */
    0x41, 0x43, 0x43, 0x43, 0x43, 0x18, 0x18, 0xdb,
    0xda, 0xc2, 0xbe, 0x7e,

    /* U+0078 "x" */
    0x41, 0x63, 0x67, 0x36, 0x34, 0x18, 0x18, 0x3c,
    0x6c, 0x66, 0xc6, 0x82,

    /* U+0079 "y" */
    0x83, 0x6, 0x1c, 0x38, 0x6f, 0x1e, 0x3, 0x4,
    0xb, 0xf7, 0xc0,

    /* U+007A "z" */
    0x7f, 0x3f, 0x2, 0x6, 0xc, 0xc, 0x10, 0x30,
    0x60, 0x40, 0xfc, 0xfe,

    /* U+007B "{" */
    0xc, 0x10, 0xc1, 0x83, 0x18, 0x30, 0x10, 0x60,
    0xc0, 0x60, 0xc0,

    /* U+007C "|" */
    0x6d, 0x24, 0xb6, 0xdb, 0x6d, 0xa0,

    /* U+007D "}" */
    0x30, 0x20, 0x30, 0x60, 0xc1, 0xc1, 0x84, 0x18,
    0x30, 0x83, 0x0,

    /* U+007E "~" */
    0x7f, 0xf8, 0x0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 68, .box_w = 1, .box_h = 1, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1, .adv_w = 82, .box_w = 2, .box_h = 15, .ofs_x = 2, .ofs_y = -2},
    {.bitmap_index = 5, .adv_w = 89, .box_w = 4, .box_h = 3, .ofs_x = 2, .ofs_y = 9},
    {.bitmap_index = 7, .adv_w = 174, .box_w = 10, .box_h = 11, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 21, .adv_w = 147, .box_w = 8, .box_h = 18, .ofs_x = 1, .ofs_y = -3},
    {.bitmap_index = 39, .adv_w = 201, .box_w = 10, .box_h = 14, .ofs_x = 2, .ofs_y = -1},
    {.bitmap_index = 57, .adv_w = 157, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 71, .adv_w = 52, .box_w = 1, .box_h = 3, .ofs_x = 2, .ofs_y = 9},
    {.bitmap_index = 72, .adv_w = 90, .box_w = 5, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 80, .adv_w = 90, .box_w = 6, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 89, .adv_w = 140, .box_w = 8, .box_h = 9, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 98, .adv_w = 135, .box_w = 7, .box_h = 8, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 105, .adv_w = 52, .box_w = 2, .box_h = 3, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 106, .adv_w = 135, .box_w = 7, .box_h = 2, .ofs_x = 1, .ofs_y = 5},
    {.bitmap_index = 108, .adv_w = 52, .box_w = 2, .box_h = 2, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 109, .adv_w = 141, .box_w = 9, .box_h = 14, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 125, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 137, .adv_w = 82, .box_w = 2, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 140, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 152, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 164, .adv_w = 147, .box_w = 7, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 175, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 187, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 199, .adv_w = 147, .box_w = 7, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 210, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 222, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 234, .adv_w = 64, .box_w = 3, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 238, .adv_w = 64, .box_w = 3, .box_h = 12, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 243, .adv_w = 103, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 248, .adv_w = 135, .box_w = 7, .box_h = 5, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 253, .adv_w = 103, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 258, .adv_w = 147, .box_w = 8, .box_h = 15, .ofs_x = 1, .ofs_y = -3},
    {.bitmap_index = 273, .adv_w = 177, .box_w = 10, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 288, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 300, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 312, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 324, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 336, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 348, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 360, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 372, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 384, .adv_w = 82, .box_w = 2, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 387, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 399, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 411, .adv_w = 147, .box_w = 7, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 422, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 434, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 446, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 458, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 470, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 482, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 494, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 506, .adv_w = 147, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 520, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 532, .adv_w = 141, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 544, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 556, .adv_w = 141, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 568, .adv_w = 147, .box_w = 7, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 579, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 591, .adv_w = 90, .box_w = 5, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 599, .adv_w = 141, .box_w = 8, .box_h = 14, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 613, .adv_w = 90, .box_w = 6, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 622, .adv_w = 134, .box_w = 7, .box_h = 5, .ofs_x = 1, .ofs_y = 7},
    {.bitmap_index = 627, .adv_w = 136, .box_w = 8, .box_h = 2, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 629, .adv_w = 70, .box_w = 2, .box_h = 3, .ofs_x = 2, .ofs_y = 9},
    {.bitmap_index = 630, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 642, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 654, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 666, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 678, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 690, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 702, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 714, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 726, .adv_w = 82, .box_w = 2, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 729, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 741, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 753, .adv_w = 147, .box_w = 7, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 764, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 776, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 788, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 800, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 812, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 824, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 836, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 848, .adv_w = 147, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 862, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 874, .adv_w = 141, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 886, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 898, .adv_w = 141, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 910, .adv_w = 147, .box_w = 7, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 921, .adv_w = 147, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 933, .adv_w = 113, .box_w = 7, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 944, .adv_w = 91, .box_w = 3, .box_h = 15, .ofs_x = 2, .ofs_y = -3},
    {.bitmap_index = 950, .adv_w = 113, .box_w = 7, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 961, .adv_w = 122, .box_w = 6, .box_h = 3, .ofs_x = 1, .ofs_y = 4}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/



/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 32, .range_length = 95, .glyph_id_start = 1,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LV_VERSION_CHECK(8, 0, 0)
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 1,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LV_VERSION_CHECK(8, 0, 0)
    .cache = &cache
#endif
};


/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LV_VERSION_CHECK(8, 0, 0)
const lv_font_t ds_digital_bold_italics_18 = {
#else
lv_font_t ds_digital_bold_italics_18 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 18,          /*The maximum line height required by the font*/
    .base_line = 3,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0)
    .underline_position = -2,
    .underline_thickness = 1,
#endif
    .dsc = &font_dsc           /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
};



#endif /*#if DS_DIGITAL_BOLD_ITALICS_18*/

