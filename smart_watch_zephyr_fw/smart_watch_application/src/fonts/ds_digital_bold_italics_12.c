/*******************************************************************************
 * Size: 12 px
 * Bpp: 1
 * Opts: 
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl/lvgl.h"
#endif

#ifndef DS_DIGITAL_BOLD_ITALICS_12
#define DS_DIGITAL_BOLD_ITALICS_12 1
#endif

#if DS_DIGITAL_BOLD_ITALICS_12

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0020 " " */
    0x0,

    /* U+0021 "!" */
    0x15, 0x3a, 0x20,

    /* U+0022 "\"" */
    0xb4,

    /* U+0023 "#" */
    0x28, 0xaf, 0xd6, 0xfd, 0x45, 0x0,

    /* U+0024 "$" */
    0x21, 0x1f, 0x8, 0x38, 0x21, 0x1f, 0x90, 0x80,

    /* U+0025 "%" */
    0x0, 0xce, 0xb5, 0x46, 0x83, 0x8a, 0xb5, 0x4c,
    0x0,

    /* U+0026 "&" */
    0x72, 0x8, 0x9d, 0x8a, 0x29, 0xbc,

    /* U+0027 "'" */
    0xc0,

    /* U+0028 "(" */
    0x72, 0x41, 0x26,

    /* U+0029 ")" */
    0x61, 0x10, 0x2, 0x26,

    /* U+002A "*" */
    0x27, 0xd5, 0xa2, 0x0,

    /* U+002B "+" */
    0x22, 0xf6, 0x0,

    /* U+002C "," */
    0x70,

    /* U+002D "-" */
    0xf0,

    /* U+002E "." */
    0x80,

    /* U+002F "/" */
    0xc, 0x21, 0x4, 0x21, 0x84, 0x20,

    /* U+0030 "0" */
    0xf4, 0x63, 0x18, 0xc6, 0x7f,

    /* U+0031 "1" */
    0x15, 0x28,

    /* U+0032 "2" */
    0x70, 0x42, 0xe8, 0x42, 0x1e,

    /* U+0033 "3" */
    0x70, 0x42, 0xe0, 0x84, 0x7f,

    /* U+0034 "4" */
    0x8c, 0x62, 0xe0, 0x8c, 0x20,

    /* U+0035 "5" */
    0xf4, 0x20, 0xe0, 0x84, 0x7f,

    /* U+0036 "6" */
    0xf4, 0x20, 0xe8, 0xc6, 0x7f,

    /* U+0037 "7" */
    0xe1, 0x10, 0x11, 0x11,

    /* U+0038 "8" */
    0xf4, 0x62, 0xe8, 0xc6, 0x7f,

    /* U+0039 "9" */
    0xf4, 0x62, 0xe0, 0x84, 0x7f,

    /* U+003A ":" */
    0x82,

    /* U+003B ";" */
    0x86,

    /* U+003C "<" */
    0x2a, 0x62,

    /* U+003D "=" */
    0xf8, 0x3c,

    /* U+003E ">" */
    0x88, 0xb8,

    /* U+003F "?" */
    0x38, 0x10, 0x4e, 0x41, 0x4, 0x0, 0x43, 0x0,

    /* U+0040 "@" */
    0x7e, 0x19, 0xe9, 0xa6, 0xe8, 0x3f,

    /* U+0041 "A" */
    0xf4, 0x62, 0xe8, 0xce, 0x20,

    /* U+0042 "B" */
    0xf4, 0x62, 0xe8, 0xc6, 0x7e,

    /* U+0043 "C" */
    0x7c, 0x21, 0x8, 0x42, 0x1e,

    /* U+0044 "D" */
    0xf4, 0x63, 0x18, 0xc6, 0x7e,

    /* U+0045 "E" */
    0xfc, 0x20, 0xe8, 0x42, 0x1e,

    /* U+0046 "F" */
    0xfc, 0x20, 0xe8, 0x42, 0x0,

    /* U+0047 "G" */
    0x7c, 0x20, 0x68, 0xc6, 0x2e,

    /* U+0048 "H" */
    0x8c, 0x62, 0xe8, 0xce, 0x20,

    /* U+0049 "I" */
    0x55, 0x28,

    /* U+004A "J" */
    0x0, 0x42, 0x10, 0x46, 0x7e,

    /* U+004B "K" */
    0x9d, 0xb8, 0xe8, 0xce, 0x20,

    /* U+004C "L" */
    0x88, 0x88, 0x8, 0x8f,

    /* U+004D "M" */
    0xf5, 0x6a, 0x4a, 0xc6, 0x61,

    /* U+004E "N" */
    0xe5, 0xe7, 0x18, 0xc6, 0x61,

    /* U+004F "O" */
    0x74, 0x63, 0x18, 0xc6, 0x7e,

    /* U+0050 "P" */
    0xf4, 0x62, 0xe8, 0x42, 0x0,

    /* U+0051 "Q" */
    0x74, 0x63, 0x8, 0xc6, 0xdf,

    /* U+0052 "R" */
    0xf4, 0x62, 0xe8, 0x52, 0xc2,

    /* U+0053 "S" */
    0x7c, 0x20, 0xe0, 0x84, 0x7e,

    /* U+0054 "T" */
    0xf9, 0x8, 0x42, 0x10, 0x80,

    /* U+0055 "U" */
    0x84, 0x63, 0x10, 0x46, 0x7e,

    /* U+0056 "V" */
    0x8c, 0x62, 0x9, 0x53, 0x0,

    /* U+0057 "W" */
    0x84, 0x63, 0x52, 0x56, 0x7f,

    /* U+0058 "X" */
    0x8e, 0xd4, 0x84, 0x3a, 0x51,

    /* U+0059 "Y" */
    0x8c, 0x62, 0xe0, 0x84, 0x7e,

    /* U+005A "Z" */
    0x78, 0x84, 0x64, 0x22, 0x1e,

    /* U+005B "[" */
    0x72, 0x41, 0x26,

    /* U+005C "\\" */
    0xc2, 0x18, 0x3, 0x8, 0x61,

    /* U+005D "]" */
    0x61, 0x10, 0x2, 0x26,

    /* U+005E "^" */
    0x63, 0xa6,

    /* U+005F "_" */
    0xfc,

    /* U+0060 "`" */
    0xd0,

    /* U+0061 "a" */
    0xf4, 0x62, 0xe8, 0xce, 0x20,

    /* U+0062 "b" */
    0xf4, 0x62, 0xe8, 0xc6, 0x7e,

    /* U+0063 "c" */
    0x7c, 0x21, 0x8, 0x42, 0x1e,

    /* U+0064 "d" */
    0xf4, 0x63, 0x18, 0xc6, 0x7e,

    /* U+0065 "e" */
    0xfc, 0x20, 0xe8, 0x42, 0x1e,

    /* U+0066 "f" */
    0xfc, 0x20, 0xe8, 0x42, 0x0,

    /* U+0067 "g" */
    0x7c, 0x20, 0x68, 0xc6, 0x2e,

    /* U+0068 "h" */
    0x8c, 0x62, 0xe8, 0xce, 0x20,

    /* U+0069 "i" */
    0x55, 0x28,

    /* U+006A "j" */
    0x0, 0x42, 0x10, 0x46, 0x7e,

    /* U+006B "k" */
    0x9d, 0xb8, 0xe8, 0xce, 0x20,

    /* U+006C "l" */
    0x88, 0x88, 0x8, 0x8f,

    /* U+006D "m" */
    0xf5, 0x6a, 0x4a, 0xc6, 0x61,

    /* U+006E "n" */
    0xe5, 0xe7, 0x18, 0xc6, 0x61,

    /* U+006F "o" */
    0x74, 0x63, 0x18, 0xc6, 0x7e,

    /* U+0070 "p" */
    0xf4, 0x62, 0xe8, 0x42, 0x0,

    /* U+0071 "q" */
    0x74, 0x63, 0x8, 0xc6, 0xdf,

    /* U+0072 "r" */
    0xf4, 0x62, 0xe8, 0x52, 0xc2,

    /* U+0073 "s" */
    0x7c, 0x20, 0xe0, 0x84, 0x7e,

    /* U+0074 "t" */
    0xf9, 0x8, 0x42, 0x10, 0x80,

    /* U+0075 "u" */
    0x84, 0x63, 0x10, 0x46, 0x7e,

    /* U+0076 "v" */
    0x8c, 0x62, 0x9, 0x53, 0x0,

    /* U+0077 "w" */
    0x84, 0x63, 0x52, 0x56, 0x7f,

    /* U+0078 "x" */
    0x8e, 0xd4, 0x84, 0x3a, 0x51,

    /* U+0079 "y" */
    0x8c, 0x62, 0xe0, 0x84, 0x7e,

    /* U+007A "z" */
    0x78, 0x84, 0x64, 0x22, 0x1e,

    /* U+007B "{" */
    0x34, 0x48, 0x44, 0x46,

    /* U+007C "|" */
    0x55, 0x5f, 0xa0,

    /* U+007D "}" */
    0x60, 0x84, 0x32, 0x10, 0x8c,

    /* U+007E "~" */
    0xf0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 45, .box_w = 1, .box_h = 1, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1, .adv_w = 55, .box_w = 2, .box_h = 10, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 4, .adv_w = 59, .box_w = 3, .box_h = 2, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 5, .adv_w = 116, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 11, .adv_w = 98, .box_w = 5, .box_h = 12, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 19, .adv_w = 134, .box_w = 7, .box_h = 10, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 28, .adv_w = 104, .box_w = 6, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 34, .adv_w = 35, .box_w = 1, .box_h = 2, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 35, .adv_w = 60, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 38, .adv_w = 60, .box_w = 4, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 42, .adv_w = 93, .box_w = 5, .box_h = 6, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 46, .adv_w = 90, .box_w = 4, .box_h = 5, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 49, .adv_w = 35, .box_w = 2, .box_h = 2, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 50, .adv_w = 90, .box_w = 4, .box_h = 1, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 51, .adv_w = 35, .box_w = 1, .box_h = 1, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 52, .adv_w = 94, .box_w = 6, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 58, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 63, .adv_w = 55, .box_w = 2, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 65, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 70, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 75, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 80, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 85, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 90, .adv_w = 98, .box_w = 4, .box_h = 8, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 94, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 99, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 104, .adv_w = 43, .box_w = 1, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 105, .adv_w = 43, .box_w = 1, .box_h = 8, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 106, .adv_w = 68, .box_w = 3, .box_h = 5, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 108, .adv_w = 90, .box_w = 5, .box_h = 3, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 110, .adv_w = 68, .box_w = 3, .box_h = 5, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 112, .adv_w = 98, .box_w = 6, .box_h = 10, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 120, .adv_w = 118, .box_w = 6, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 126, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 131, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 136, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 141, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 146, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 151, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 156, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 161, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 166, .adv_w = 55, .box_w = 2, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 168, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 173, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 178, .adv_w = 98, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 182, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 187, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 192, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 197, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 202, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 207, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 212, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 217, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 222, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 227, .adv_w = 94, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 232, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 237, .adv_w = 94, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 242, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 247, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 252, .adv_w = 60, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 255, .adv_w = 94, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 260, .adv_w = 60, .box_w = 4, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 264, .adv_w = 89, .box_w = 5, .box_h = 3, .ofs_x = 1, .ofs_y = 5},
    {.bitmap_index = 266, .adv_w = 90, .box_w = 6, .box_h = 1, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 267, .adv_w = 46, .box_w = 2, .box_h = 2, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 268, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 273, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 278, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 283, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 288, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 293, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 298, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 303, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 308, .adv_w = 55, .box_w = 2, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 310, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 315, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 320, .adv_w = 98, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 324, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 329, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 334, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 339, .adv_w = 98, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 344, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 349, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 354, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 359, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 364, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 369, .adv_w = 94, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 374, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 379, .adv_w = 94, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 384, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 389, .adv_w = 98, .box_w = 5, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 394, .adv_w = 75, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 398, .adv_w = 61, .box_w = 2, .box_h = 10, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 401, .adv_w = 75, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 406, .adv_w = 81, .box_w = 4, .box_h = 2, .ofs_x = 1, .ofs_y = 2}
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
const lv_font_t ds_digital_bold_italics_12 = {
#else
lv_font_t ds_digital_bold_italics_12 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 12,          /*The maximum line height required by the font*/
    .base_line = 2,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0)
    .underline_position = -1,
    .underline_thickness = 1,
#endif
    .dsc = &font_dsc           /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
};



#endif /*#if DS_DIGITAL_BOLD_ITALICS_12*/

