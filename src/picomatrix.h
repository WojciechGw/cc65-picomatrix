/*
Picomatrix for the Picocomputer 6502
------------------------------------
(c)2026 by WojciechGw

PicoMatrix is the result of my attempt to learn
the basics of graphics programming for the Picocomputer 6502.
I hope it makes you smile :)
Enjoy !

DISCLAIMER
This is a non-commercial project.
The Matrix and all related names, titles, characters, logos, images,
and other associated materials are protected by copyright, trademark,
and other applicable intellectual property laws, and remain the property
of their respective owners. They are used here for informational,
artistic, referential, or illustrative purposes only.
No ownership, affiliation, sponsorship, or endorsement is claimed or implied.
*/

#include <rp6502.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <string.h>
#include "usb_hid_keys.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>

#define OFFCODE  // unused code
#define USERNAME "65C02"
#define FONTDIR "ROM:"
// ---------------------------------------------------------------------------
// matrix.h
// ---------------------------------------------------------------------------
//
// XRAM Memory Map
// ---------------
// 0x0000 - 0x707F   0x7080 (28800 B)  PLANE_0 canvas data  (60x80 chars x 6 B) background plane
// 0x7080 - 0xE0FF   0x7080 (28800 B)  PLANE_1 canvas data  (60x80 chars x 6 B) foreground plane
// 0xE100 - 0xE4BF   0x03C0 (  960 B)  PLANE_2 canvas data  ( 2x80 chars x 6 B) messages & clock
// 0xE4C0 - 0xE4FF   0x0040 (   64 B)  (free)
// 0xE500 - 0xECFF   0x0800 ( 2048 B)  custom font 8x8 (FontLoadBMP x2 = 1)
// 0xED00 - 0xFCFF   0x1000 ( 4096 B)  custom font 8x16 (FontLoadBMP x2 = 2)
// 0xFD00 - 0xFFAF   0x02B0 (  688 B)  (free)
// 0xFFB0 - 0xFFBF   0x0010 (   16 B)  vga_mode1_config_t  PLANE_0
// 0xFFC0 - 0xFFCF   0x0010 (   16 B)  vga_mode1_config_t  PLANE_1
// 0xFFD0 - 0xFFDF   0x0010 (   16 B)  vga_mode1_config_t  PLANE_2
// 0xFFE0 - 0xFFFF   0x0020 (   32 B)  keyboard state bitmask (KEYBORD_INPUT)
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// XRAM memory map
#define CANVAS_BG         0x0000 // - 0x707F   0x7080 (28800 B)  PLANE_0 canvas data  (60x80 chars x 6 B) background plane
#define CANVAS_FG         0x7080 // - 0xE0FF   0x7080 (28800 B)  PLANE_1 canvas data  (60x80 chars x 6 B) foreground plane
#define CANVAS_OV         0xE100 // - 0xE4BF   0x03C0 (  960 B)  PLANE_2 canvas data  ( 2x80 chars x 6 B) overlay messages & clock
                       // 0xE4C0    - 0xE4FF   0x0040 (   64 B)  (free)
#define CUSTOM_FONT1      0xE500 // - 0xECFF   0x0800 ( 2048 B)  custom font 8x8 (FontLoadBMP x2 = 1)
#define CUSTOM_FONT2      0xED00 // - 0xFCFF   0x1000 ( 4096 B)  custom font 8x16 (FontLoadBMP x2 = 2)
                       // 0xFD00    - 0xFFAF   0x02B0 (  688 B)  (free)
#define CANVAS_STRUCT_BG  0xFFB0 // - 0xFFBF   0x0010 (   16 B)  vga_mode1_config_t  PLANE_0
#define CANVAS_STRUCT_FG  0xFFC0 // - 0xFFCF   0x0010 (   16 B)  vga_mode1_config_t  PLANE_1
#define CANVAS_STRUCT_OV  0xFFD0 // - 0xFFDF   0x0010 (   16 B)  vga_mode1_config_t  PLANE_2
#define KEYBOARD_INPUT    0xFFE0 // - 0xFFFF   0x0020 (   32 B)  keyboard state bitmask (KEYBORD_INPUT)
// ---------------------------------------------------------------------------

#define CUSTOM_FONTS_ADDRESS CUSTOM_FONT1

#define APPSTATE_INIT     0
#define APPSTATE_INTRO    1
#define APPSTATE_MAINTASK 2
#define APPSTATE_OUTRO    3
#define APPSTATE_EXIT     4

#define CSI             "\x1b"
#define CSI_RESET       CSI "c"
#define CSI_CURSOR_SHOW CSI "[?25h"
#define CSI_CURSOR_HIDE CSI "[?25l"
#define CSI_CURSOR_AT   CSI "n20;m15H"

#define ANSI_CLS        CSI "[2J" CSI "[H"
#define ANSI_RESET      CSI "[0m"
#define ANSI_BOLD       CSI "[1m"
#define ANSI_BLUE       CSI "[34m"
#define ANSI_CYAN       CSI "[36m"
#define ANSI_GREEN      CSI "[32m"
#define ANSI_YELLOW     CSI "[33m"
#define ANSI_WHITE      CSI "[37m"
#define ANSI_MAGENTA    CSI "[35m"
#define ANSI_RED        CSI "[31m"
#define ANSI_DARK_GRAY  CSI "[90m"

#define NEWLINE         "\r\n"

/* 640x480, 1 bpp */
#define PC_FB_ADDR          0x0000u
#define PC_FB_WIDTH         640u
#define PC_FB_HEIGHT        480u
#define PC_FB_STRIDE        80u
#define PC_FB_SIZE_BYTES    38400u

#define GFX_CANVAS_CONSOLE 0
#define GFX_CANVAS_320x240 1
#define GFX_CANVAS_320x180 2
#define GFX_CANVAS_640x480 3
#define GFX_CANVAS_640x360 4

#define GFX_MODE_CONSOLE   0
#define GFX_MODE_CHARACTER 1
#define GFX_MODE_TILE      2
#define GFX_MODE_BITMAP    3
#define GFX_MODE_SPRITE    4

#define GFX_MODE_SPRITE_NORMAL 0b00000000
#define GFX_MODE_SPRITE_AFFINE 0b00000010

#define GFX_BITMAP_bpp1    0b00000000
#define GFX_BITMAP_bpp2    0b00000001
#define GFX_BITMAP_bpp4    0b00000010
#define GFX_BITMAP_bpp8    0b00000011
#define GFX_BITMAP_bpp16   0b00000100
#define GFX_BITMAP_REVERSE 0b00001000

#define GFX_CHARACTER_bpp1         0b00000000
#define GFX_CHARACTER_bpp4         0b00000010
#define GFX_CHARACTER_bpp4_REVERSE 0b00000001
#define GFX_CHARACTER_bpp8         0b00000011
#define GFX_CHARACTER_bpp16        0b00000100

#define GFX_FONT_CUSTOM 0xF000        // custom font
#define GFX_CHARACTER_FONT_PTR 0xFFFF // system font
#define GFX_CHARACTER_PAL_PTR  0xFFFF

#define GFX_PLANE_0 0
#define GFX_PLANE_1 1
#define GFX_PLANE_2 2

#define GFX_CHARACTER_FONTSIZE8x16 0b00001000
#define GFX_CHARACTER_FONTSIZE8x8  0b00000000

#define GFX_CANVAS_TYPE GFX_CANVAS_640x480
#define GFX_CANVAS_WIDTH  640
#define GFX_CANVAS_HEIGHT 480
#define GFX_CANVAS_COLUMNS (GFX_CANVAS_WIDTH / 8)
#define GFX_CANVAS_ROWS (GFX_CANVAS_HEIGHT / 8)
#define GFX_CANVAS_BYTES_PER_CHARACTER 6

#define MATRIX_ROWS          GFX_CANVAS_ROWS
#define MATRIX_COLS          GFX_CANVAS_COLUMNS
#define MATRIX_DROP_COUNT    240
#define MATRIX_DROP_MAXLEN   50
#define MATRIX_DROP_MAXSPEED 10
#define MATRIX_TRAIL_DEPTH   10   /* number of gradient samples per drop per frame */

typedef struct {
    uint8_t col;
    int     head;    // current head row; negative = above screen
    uint8_t length;
    uint8_t speed;
    uint8_t timer;
    uint8_t active;
    uint8_t plane;
    uint8_t xdrop;
    uint16_t xdropcolor;
} MatrixDrop;

#define COLOR_FROM_RGB8(r,g,b) (((b>>3)<<11)|((g>>3)<<6)|(r>>3))
#define COLOR_FROM_RGB5(r,g,b) ((b<<11)|(g<<6)|(r))
#define COLOR_ALPHA_MASK (1u<<5)

int LoadBMP(const char *path, uint16_t address);
int FontLoadBMP(char *font, uint16_t address, uint16_t x2);
void InitFonts();
void ClearDisplayLine(uint8_t canvas_row, uint16_t canvas_address);
void ClearDisplay(uint8_t canvas_rows,  uint8_t canvas_cols, uint16_t canvas_address);
void InitDisplay();
void DrawChar(uint8_t row, uint8_t col, char ch, uint16_t fg, bool fg_alpha, uint16_t bg, bool bg_alpha, uint16_t canvas_address);
void DrawFontTable(uint8_t x, uint8_t y, uint16_t canvas_address);
void printText(const char *text, uint8_t row, uint8_t col, uint16_t fg, bool fg_alpha, uint16_t bg, bool bg_alpha, uint16_t wait, bool waitrnd, uint16_t canvas_address);
void MatrixDropInit(uint8_t planes2clear);
void MatrixUpdate();
void MatrixStillDrop(uint8_t row, uint8_t col, uint8_t length, uint16_t canvas_address);
void MatrixStillRenderer(uint16_t canvas_address, uint16_t maxdrops2render);
void MatrixIntro();
void MatrixOutro();
void ClockUpdate();
#ifdef CODEOFF
void ClearFramebuffer(unsigned char value);
void GetChar(uint8_t row, uint8_t col, char *pch, uint8_t *pAttr, uint16_t *pfg, bool *pfg_alpha, uint16_t *pbg, bool *pbg_alpha, uint16_t canvas_address);
bool BackupChars(uint8_t row, uint8_t col, uint8_t width, uint8_t height, uint8_t *pstash, uint16_t canvas_address);
bool RestoreChars(uint8_t row, uint8_t col, uint8_t width, uint8_t height, uint8_t *pstash, uint16_t canvas_address);
#endif

/* rabbit
00000000111111100000000000000
00000001111111110000000000000
00000001111111111100000000000
00000001100000011110000000000
00000001111111011111000000000
00000011111111100011111100000
00000111000001110011111111100
00000111000000001111111111111
00000011100000000111111111111
00000011111111110011110011111
00000001111111111111110001111
00000000011111011111111111111
00000000000000011111111111111
00000000000000011111111111111
00000000000000011111111111110
00000000001111111111111111000
00000001111111111011111100000
00000011111111111111111110000
00000111111111111111100011100
00000111111111111111111111100
00001111111111111111111111100
00011111111100011111111111100
00011111111110011111111111100
01101111111110000111111111000
11011111111111000011101000000
11011111111111000011101110000
11101111111110011111111011000
01110111111110111111111111000
00000111111011100011110111100
*/

/* rabbit - random digits
        1043321             
       819600133            
       8908386379           
       40     2654          
       2351161 55940        
      781618495  9310341    
     316     475  25534192  
     832       764835030564 
      139       537672423884
      9696532871 01226  9166
       978480184514627  0482
         81489 3252880957015
               4303911718227
               8248963834657
               871331509839 
          3010310518347382  
        997376311 6566701   
      0651333872624731781   
     080132677360260   647  
     468723430980500978820  
    8121913619399091699854  
   353462475   10799118384  
   25135427849 80841241182  
 44 9353487401  640052427   
86 801128059826  2045 05    
33 158692322602  563 421    
607 3375433036 5414586 85   
 014 29401965 569816934060  
     883561 595  1484 6564  
*/

/*
#ifndef PANDA_ASCII_H
#define PANDA_ASCII_H

// ASCII-art panda - czarne pola = losowa cyfra 0-9, biale = spacja
// 32 columns x 32 rows (oryginalne dane 28x29 wycentrowane)
static const char panda_ascii_random[32][32] = {
    "                                ",
    "          1043321               ",
    "         819600133              ",
    "         8908386379             ",
    "         40     2654            ",
    "         2351161 55940          ",
    "        781618495  9310341      ",
    "       316     475  25534192    ",
    "       832       764835030564   ",
    "        139       537672423884  ",
    "        9696532871 01226  9166  ",
    "         978480184514627  0482  ",
    "           81489 3252880957015  ",
    "                 4303911718227  ",
    "                 8248963834657  ",
    "                 871331509839   ",
    "            3010310518347382    ",
    "          997376311 6566701     ",
    "        0651333872624731781     ",
    "       080132677360260   647    ",
    "       468723430980500978820    ",
    "      8121913619399091699854    ",
    "     353462475   10799118384    ",
    "     25135427849 80841241182    ",
    "   44 9353487401  640052427     ",
    "  86 801128059826  2045 05      ",
    "  33 158692322602  563 421      ",
    "  607 3375433036 5414586 85     ",
    "   014 29401965 569816934060    ",
    "       883561 595  1484 6564    ",
    "                                "
};

// ASCII-art panda - czarne pola = '1', biale = '0'
// 32 columns x 32 rows (oryginalne dane 28x29 wycentrowane)
static const char panda_ascii_binary[32][32] = {
    "00000000000000000000000000000000",
    "00000000001111111000000000000000",
    "00000000011111111100000000000000",
    "00000000011111111110000000000000",
    "00000000011000001111000000000000",
    "00000000011111110111110000000000",
    "00000000111111111001111111000000",
    "00000001110000011100111111110000",
    "00000001110000000111111111111000",
    "00000000111000000011111111111100",
    "00000000111111111101111100111100",
    "00000000011111111111111100111100",
    "00000000000111110111111111111100",
    "00000000000000000111111111111100",
    "00000000000000000111111111111100",
    "00000000000000000111111111111000",
    "00000000000011111111111111110000",
    "00000000001111111110111111100000",
    "00000000111111111111111111100000",
    "00000001111111111111110001110000",
    "00000001111111111111111111110000",
    "00000011111111111111111111110000",
    "00000111111111000111111111110000",
    "00000111111111110111111111110000",
    "00011011111111110011111111100000",
    "00110111111111111001111011000000",
    "00110111111111111001110111000000",
    "00111011111111110111111101100000",
    "00011101111111101111111111110000",
    "00000001111110111001111011110000",
    "00000000000000000000000000000000"
};

// ASCII-art panda - inwersja: czarne pola = '0', biale = '1'
// 32 columns x 32 rows (oryginalne dane 28x29 wycentrowane)
static const char panda_ascii_binary_inv[32][32] = {
    "11111111111111111111111111111111",
    "11111111110000000111111111111111",
    "11111111100000000011111111111111",
    "11111111100000000001111111111111",
    "11111111100111110000111111111111",
    "11111111100000001000001111111111",
    "11111111000000000110000000111111",
    "11111110001111100011000000001111",
    "11111110001111111000000000000111",
    "11111111000111111100000000000011",
    "11111111000000000010000011000011",
    "11111111100000000000000011000011",
    "11111111111000001000000000000011",
    "11111111111111111000000000000011",
    "11111111111111111000000000000011",
    "11111111111111111000000000000111",
    "11111111111100000000000000001111",
    "11111111110000000001000000011111",
    "11111111000000000000000000011111",
    "11111110000000000000001110001111",
    "11111110000000000000000000001111",
    "11111100000000000000000000001111",
    "11111000000000111000000000001111",
    "11111000000000001000000000001111",
    "11100100000000001100000000011111",
    "11001000000000000110000100111111",
    "11001000000000000110001000111111",
    "11000100000000001000000010011111",
    "11100010000000010000000000001111",
    "11111110000001000110000100001111",
    "11111111111111111111111111111111"
};

#endif // PANDA_ASCII_H
*/


/*
// ASCII-art panda - czarne pola = losowa cyfra 0-9, biale = spacja
// 28 columns x 29 rows
static const char panda_ascii_random[29][29] = {
    "        1043321             ",
    "       819600133            ",
    "       8908386379           ",
    "       40     2654          ",
    "       2351161 55940        ",
    "      781618495  9310341    ",
    "     316     475  25534192  ",
    "     832       764835030564 ",
    "      139       537672423884",
    "      9696532871 01226  9166",
    "       978480184514627  0482",
    "         81489 3252880957015",
    "               4303911718227",
    "               8248963834657",
    "               871331509839 ",
    "          3010310518347382  ",
    "        997376311 6566701   ",
    "      0651333872624731781   ",
    "     080132677360260   647  ",
    "     468723430980500978820  ",
    "    8121913619399091699854  ",
    "   353462475   10799118384  ",
    "   25135427849 80841241182  ",
    " 44 9353487401  640052427   ",
    "86 801128059826  2045 05    ",
    "33 158692322602  563 421    ",
    "607 3375433036 5414586 85   ",
    " 014 29401965 569816934060  ",
    "     883561 595  1484 6564  "
};

// ASCII-art panda - czarne pola = '1', biale = '0'
// 28 columns x 29 rows
static const char panda_ascii_binary[29][29] = {
    "0000000011111110000000000000",
    "0000000111111111000000000000",
    "0000000111111111100000000000",
    "0000000110000011110000000000",
    "0000000111111101111100000000",
    "0000001111111110011111110000",
    "0000011100000111001111111100",
    "0000011100000001111111111110",
    "0000001110000000111111111111",
    "0000001111111111011111001111",
    "0000000111111111111111001111",
    "0000000001111101111111111111",
    "0000000000000001111111111111",
    "0000000000000001111111111111",
    "0000000000000001111111111110",
    "0000000000111111111111111100",
    "0000000011111111101111111000",
    "0000001111111111111111111000",
    "0000011111111111111100011100",
    "0000011111111111111111111100",
    "0000111111111111111111111100",
    "0001111111110001111111111100",
    "0001111111111101111111111100",
    "0110111111111100111111111000",
    "1101111111111110011110110000",
    "1101111111111110011101110000",
    "1110111111111101111111011000",
    "0111011111111011111111111100",
    "0000011111101110011110111100"
};

// ASCII-art panda - inwersja: czarne pola = '0', biale = '1'
// 28 columns x 29 rows

static const char panda_ascii_binary_inv[29][29] = {
    "1111111100000001111111111111",
    "1111111000000000111111111111",
    "1111111000000000011111111111",
    "1111111001111100001111111111",
    "1111111000000010000011111111",
    "1111110000000001100000001111",
    "1111100011111000110000000011",
    "1111100011111110000000000001",
    "1111110001111111000000000000",
    "1111110000000000100000110000",
    "1111111000000000000000110000",
    "1111111110000010000000000000",
    "1111111111111110000000000000",
    "1111111111111110000000000000",
    "1111111111111110000000000001",
    "1111111111000000000000000011",
    "1111111100000000010000000111",
    "1111110000000000000000000111",
    "1111100000000000000011100011",
    "1111100000000000000000000011",
    "1111000000000000000000000011",
    "1110000000001110000000000011",
    "1110000000000010000000000011",
    "1001000000000011000000000111",
    "0010000000000001100001001111",
    "0010000000000001100010001111",
    "0001000000000010000000100111",
    "1000100000000100000000000011",
    "1111100000010001100001000011"
};
*/