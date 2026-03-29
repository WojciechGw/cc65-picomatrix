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

#include "picomatrix.h"

// keyboard related
#define KEYBOARD_BYTES 32
uint8_t keystates[KEYBOARD_BYTES] = {0};
bool handled_key = false;
#define key(code) (keystates[code >> 3] & (1 << (code & 7)))

// time related
uint32_t ticks = 0; // for PAUSE(millis)
#define PAUSE(millis) ticks=clock(); while(clock() < (ticks + millis)){}

// buffers for messages & filenames
static char msg[80] = {"                                                                                \0"};
char *filename[50] = {"                                                  "};
static uint8_t appstate = APPSTATE_INIT;
static uint8_t counter_clockupdate = 0;

static bool ThereWasLadyInRed = false;
static bool ThereWasAgent = false;

static bool LadyInRedONLINE = false;
static bool AgentONLINE = false;


static char       matrix_char  [2][MATRIX_ROWS][MATRIX_COLS];
static uint8_t    matrix_bright[2][MATRIX_ROWS][MATRIX_COLS]; /* 0=empty 1=trail 2=head */
static MatrixDrop matrix_drops [MATRIX_DROP_COUNT];

#ifdef CODEOFF
void ClearFramebuffer(unsigned char value) {
    unsigned int i;
    RIA.addr0 = PC_FB_ADDR;
    RIA.step0 = 1;
    for (i = 0u; i < PC_FB_SIZE_BYTES; ++i) {
        RIA.rw0 = value;
    }
}
#endif

int LoadBMP(const char *path, uint16_t address) {
 /*
 * LoadBMP - laduje plik BMP 1-bit 640x480 do XRAM pod wskazany adres.
 * Obsluguje oba kierunki: bottom-up (standardowy BMP, height > 0)
 * oraz top-down (height < 0, np. pliki zapisane przez SaveBMP).
 * Przyklad: LoadBMP("MSC0:/qrcode.bmp", GFX_DATA);
 */
    static uint8_t buf[80];
    uint16_t pixel_offset;
    uint8_t  top_down;
    uint16_t file_row, xram_row;
    uint8_t  b;
    int fd;

    fd = open(path, O_RDONLY);
    if (fd < 0) {
        // printf("LoadBMP: cannot open %s\n", path);
        return -1;
    }

    /* Wczytaj pierwsze 26 bajtow: file header (14) + DIB header do pola height (12) */
    if (read(fd, buf, 26) != 26 || buf[0] != 'B' || buf[1] != 'M') {
        // printf("LoadBMP: invalid BMP\n");
        close(fd);
        return -1;
    }

    /* Pixel data offset z bajtow 10-11 (zakladamy offset < 65536) */
    pixel_offset = (uint16_t)buf[10] | ((uint16_t)buf[11] << 8);

    /* Bit 7 bajtu 25 = MSB 32-bitowej wysokosci; 1 = ujemna = top-down */
    top_down = (buf[25] & 0x80) != 0;

    lseek(fd, pixel_offset, SEEK_SET);

    for (file_row = 0; file_row < PC_FB_HEIGHT; file_row++) {
        if (read(fd, buf, PC_FB_STRIDE) != PC_FB_STRIDE) break;
        xram_row = top_down ? file_row : (uint16_t)(PC_FB_HEIGHT - 1u - file_row);
        RIA.addr0 = address + xram_row * PC_FB_STRIDE;
        RIA.step0 = 1;
        for (b = 0; b < PC_FB_STRIDE; b++)
            RIA.rw0 = buf[b];
    }

    close(fd);
    // printf("LoadBMP: loaded %s\n", path);
    return 0;
}

int FontLoadBMP(char *font, uint16_t address, uint16_t x2){

    int fd = 0;
    uint16_t i = 0;

    // printf("Start reading [font8x8]%s.bmp file at xram address 0x%04X\n", font, address);

    sprintf(*filename, "%s[font8x8]%s.bmp", FONTDIR, font);
    fd = open(*filename, O_RDONLY);
    if(fd >= 0 ){
        lseek(fd,0x003E,SEEK_SET);
        for(i = 16; i > 0; i--){
            read_xram(address + (0x700 * x2) + ((i - 1) * 0x10), 0x10, fd);
            read_xram(address + (0x600 * x2) + ((i - 1) * 0x10), 0x10, fd);
            read_xram(address + (0x500 * x2) + ((i - 1) * 0x10), 0x10, fd);
            read_xram(address + (0x400 * x2) + ((i - 1) * 0x10), 0x10, fd);
            read_xram(address + (0x300 * x2) + ((i - 1) * 0x10), 0x10, fd);
            read_xram(address + (0x200 * x2) + ((i - 1) * 0x10), 0x10, fd);
            read_xram(address + (0x100 * x2) + ((i - 1) * 0x10), 0x10, fd);
            read_xram(address + (0x000 * x2) + ((i - 1) * 0x10), 0x10, fd);
        }
        close(fd);
        // printf("SUCCESS: reading %s file %i\n", *filename, fd);
        return 0;
    } else {
        // printf("ERROR: reading %s file %i\n", *filename, fd);
        return -1;
    }

}

void InitFonts(){
    
    uint16_t i = 0;

    RIA.addr0 = CUSTOM_FONTS_ADDRESS;
    RIA.step0 = 1;
    for(i = 0; i < 0x1800; i++){
        RIA.rw0 = 0;
    }
    
    FontLoadBMP("matrix",  CUSTOM_FONT1, 1);
    FontLoadBMP("rabbitatascii", CUSTOM_FONT2, 2);
}

void ClearDisplay(uint8_t canvas_rows,  uint8_t canvas_cols, uint16_t canvas_address)
{
    uint8_t r, c;

    for (r = 0; r < canvas_rows; r++) {
        for (c = 0; c < canvas_cols; c++) {
            DrawChar(r, c, ' ', COLOR_FROM_RGB8( 0, 0, 0), false, COLOR_FROM_RGB8( 0, 0, 0), false, canvas_address);
        }
    }

}

void ClearDisplayLine(uint8_t canvas_row, uint16_t canvas_address)
{
    uint8_t c;

    for (c = 0; c < 80; c++) {
        DrawChar(canvas_row, c, ' ', COLOR_FROM_RGB8( 0, 0, 0), false, COLOR_FROM_RGB8( 0, 0, 0), false, canvas_address);
    }
}

void InitDisplay()
{
    uint8_t x_offset = 0;
    uint8_t y_offset = 0;
    
    ClearDisplay(60, 80, CANVAS_BG);
    ClearDisplay(60, 80, CANVAS_FG);
    ClearDisplay(2, 80, CANVAS_OV);

    // 
    xreg(1, 0, 0, GFX_CANVAS_640x480);

    // background
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, x_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, y_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, x_pos_px, 0);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, y_pos_px, 0);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, width_chars, GFX_CANVAS_COLUMNS);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, height_chars, GFX_CANVAS_ROWS);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, xram_data_ptr, CANVAS_BG);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, xram_palette_ptr, GFX_CHARACTER_PAL_PTR);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, xram_font_ptr, GFX_CHARACTER_FONT_PTR);

    // foreground
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, x_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, y_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, x_pos_px, 1);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, y_pos_px, 0);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, width_chars, GFX_CANVAS_COLUMNS);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, height_chars, GFX_CANVAS_ROWS);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, xram_data_ptr, CANVAS_FG);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, xram_palette_ptr, GFX_CHARACTER_PAL_PTR);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, xram_font_ptr, GFX_CHARACTER_FONT_PTR);

    // overlay
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, x_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, y_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, x_pos_px, 0);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, y_pos_px, 447);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, width_chars, GFX_CANVAS_COLUMNS);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, height_chars, GFX_CANVAS_ROWS - 58);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, xram_data_ptr, CANVAS_OV);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, xram_palette_ptr, GFX_CHARACTER_PAL_PTR);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, xram_font_ptr, CUSTOM_FONT1);

    // background
    xreg(1, 0, 1, GFX_MODE_CHARACTER, GFX_CHARACTER_FONTSIZE8x8 | GFX_CHARACTER_bpp16, CANVAS_STRUCT_BG, GFX_PLANE_0, 0, 479);
    // foreground
    xreg(1, 0, 1, GFX_MODE_CHARACTER, GFX_CHARACTER_FONTSIZE8x8 | GFX_CHARACTER_bpp16, CANVAS_STRUCT_FG, GFX_PLANE_1, 0, 479);
    // overlay
    xreg(1, 0, 1, GFX_MODE_CHARACTER, GFX_CHARACTER_FONTSIZE8x8 | GFX_CHARACTER_bpp16, CANVAS_STRUCT_OV, GFX_PLANE_2, 447, 479);

}

void DrawChar(uint8_t row, uint8_t col, char ch, uint16_t fg, bool fg_alpha, uint16_t bg, bool bg_alpha, uint16_t canvas_address)
{
    if (fg_alpha) fg |= COLOR_ALPHA_MASK; else fg &= ~COLOR_ALPHA_MASK;
    if (bg_alpha) bg |= COLOR_ALPHA_MASK; else bg &= ~COLOR_ALPHA_MASK;
    RIA.addr0 = canvas_address + GFX_CANVAS_BYTES_PER_CHARACTER * (row * GFX_CANVAS_COLUMNS + col);
    RIA.step0 = 1;
    RIA.rw0 = ch;
    RIA.rw0 = 0b00000000;
    RIA.rw0 = (uint8_t)(fg & 0x00FF);
    RIA.rw0 = (uint8_t)(fg >> 8);
    RIA.rw0 = (uint8_t)(bg & 0x00FF);
    RIA.rw0 = (uint8_t)(bg >> 8);
}

#ifndef OFFCODE

void GetChar(uint8_t row, uint8_t col, char *pch, uint8_t *pAttr, uint16_t *pfg, bool *pfg_alpha, uint16_t *pbg, bool *pbg_alpha, uint16_t canvas_address)
{
    uint8_t fgL,fgM,bgL,bgM;
    uint16_t offset, raw_fg, raw_bg;

    offset = (uint16_t)(row * GFX_CANVAS_COLUMNS + col) * GFX_CANVAS_BYTES_PER_CHARACTER;
    RIA.addr0 = canvas_address + offset;
    RIA.step0 = 1;
    *pch   = RIA.rw0;
    *pAttr = RIA.rw0;
    fgL = RIA.rw0;
    fgM = RIA.rw0;
    bgL = RIA.rw0;
    bgM = RIA.rw0;
    raw_fg = (uint16_t)fgL | ((uint16_t)fgM << 8);
    raw_bg = (uint16_t)bgL | ((uint16_t)bgM << 8);
    *pfg_alpha = (raw_fg & COLOR_ALPHA_MASK) != 0;
    *pbg_alpha = (raw_bg & COLOR_ALPHA_MASK) != 0;
    *pfg = raw_fg & ~COLOR_ALPHA_MASK;
    *pbg = raw_bg & ~COLOR_ALPHA_MASK;
}

bool BackupChars(uint8_t row, uint8_t col, uint8_t width, uint8_t height, uint8_t *pstash, uint16_t canvas_address)
{
    if (pstash != NULL) {
        uint8_t * pbyte = pstash;
        uint16_t r, c;
        for (r = row; r < row + height; r++) {
            for (c = col; c < col + width; c++) {
                RIA.addr0 = canvas_address + GFX_CANVAS_BYTES_PER_CHARACTER * ( r * GFX_CANVAS_COLUMNS + c);
                RIA.step0 = 1;
                *(pbyte++) = RIA.rw0; // glyph code
                *(pbyte++) = RIA.rw0; // attributes
                *(pbyte++) = RIA.rw0; // fg LSB
                *(pbyte++) = RIA.rw0; // fg MSB
                *(pbyte++) = RIA.rw0; // bg LSB
                *(pbyte++) = RIA.rw0; // bg MSB
            }
        }
        return true;
    }
    return false;
}

bool RestoreChars(uint8_t row, uint8_t col, uint8_t width, uint8_t height, uint8_t *pstash, uint16_t canvas_address)
{
    if (pstash != NULL) {
        uint8_t * pbyte = pstash;
        uint16_t r, c;
        for (r = row; r < row + height; r++) {
            for (c = col; c < col + width; c++) {
                RIA.addr0 = canvas_address + GFX_CANVAS_BYTES_PER_CHARACTER * ( r * GFX_CANVAS_COLUMNS + c);
                RIA.step0 = 1;
                RIA.rw0 = *(pbyte++); // glyph code
                RIA.rw0 = *(pbyte++); // attributes
                RIA.rw0 = *(pbyte++); // fg LSB
                RIA.rw0 = *(pbyte++); // fg MSB
                RIA.rw0 = *(pbyte++); // bg LSB
                RIA.rw0 = *(pbyte++); // bg MSB
            }
        }
        return true;
    }
    return false;
}
#endif

void DrawFontTable(uint8_t x, uint8_t y, uint16_t canvas_address){

    uint8_t i = 0;
    uint8_t j = 0;

    for(j = 0; j < 16; j++){
        DrawChar(y + 1 + j, x     , (char)(j < 10 ? 48 + j : 65 + j - 10), COLOR_FROM_RGB8(128, 0, 0), true, COLOR_FROM_RGB8(40, 0, 0), true, canvas_address);
        DrawChar(y + 1 + j, x + 17, (char)(j < 10 ? 48 + j : 65 + j - 10), COLOR_FROM_RGB8(128, 0, 0), true, COLOR_FROM_RGB8(40, 0, 0), true, canvas_address);
        for(i = 0; i < 16; i++){
            DrawChar(y        , x + i + 1, (char)(i < 10 ? 48 + i : 65 + i - 10), COLOR_FROM_RGB8(128, 0, 0), true, COLOR_FROM_RGB8(80, 0, 0), true, canvas_address);
            DrawChar(y + 17   , x + i + 1, (char)(i < 10 ? 48 + i : 65 + i - 10), COLOR_FROM_RGB8(128, 0, 0), true, COLOR_FROM_RGB8(80, 0, 0), true, canvas_address);
            DrawChar(y + 1 + j, x + i + 1, (char)(j * 16 + i), COLOR_FROM_RGB8(200, 0, 0), true, COLOR_FROM_RGB8(30, 0, 0), true, canvas_address);
        }
    }

}

void printText(const char *text, uint8_t row, uint8_t col, uint16_t fg, bool fg_alpha, uint16_t bg, bool bg_alpha, uint16_t wait, bool waitrnd, uint16_t canvas_address)
{

    uint8_t i;

    if (row >= GFX_CANVAS_ROWS || col >= GFX_CANVAS_COLUMNS) return;

    strncpy(msg, text, sizeof(msg) - 1);
    msg[sizeof(msg) - 1] = '\0';

    for (i = 0; msg[i] && (col + i) < GFX_CANVAS_COLUMNS; i++) {
        DrawChar(row, col + i, (uint8_t)msg[i], fg, fg_alpha, bg, bg_alpha, canvas_address);
        if(wait != 0) PAUSE((waitrnd ? wait + (rand() % 10) : wait));
    }

}

static char matrix_rand_char(void) {
    return (char)(0xD0 | (rand() % 0x0F));
}

static void matrix_init_drop(MatrixDrop *d) {
    d->col    = (uint8_t)(4 + (rand() % (MATRIX_COLS - 4)));
    d->head   = -(rand() % MATRIX_ROWS);
    d->length = (uint8_t)(10 + rand() % (MATRIX_DROP_MAXLEN - 4));
    d->speed  = (uint8_t)(1 + rand() % (MATRIX_DROP_MAXSPEED - 2));
    d->timer  = 0;
    d->active = 1;
    d->plane  = (uint8_t)(rand() % 2);
    d->xdrop  = 0;
    d->xdropcolor  = 0;
}

void MatrixDropInit(uint8_t planes) {
    uint8_t i;
    uint8_t xdroptype,xdrop;
    uint8_t r,g,b;
    
    #define XDROPTYPE_LADYINRED 1
    #define XDROPTYPE_AGENT 2
    xdrop = (uint8_t)(rand() % MATRIX_DROP_COUNT);
    xdroptype = (uint8_t)(1 + (rand() % 2));

    if(xdroptype == XDROPTYPE_LADYINRED) {
        r = 220u;
        g = 0u;
        b = 0u;
        ThereWasLadyInRed = true;
    }
    if(xdroptype == XDROPTYPE_AGENT) {
        r = 0u;
        g = 0u;
        b = 200u;
        ThereWasAgent = true;
    }

    memset(matrix_char,   ' ', sizeof(matrix_char));
    memset(matrix_bright,  0,  sizeof(matrix_bright));
    for (i = 0; i < MATRIX_DROP_COUNT; i++) {
        matrix_init_drop(&matrix_drops[i]);
        matrix_drops[i].head = -(rand() % (MATRIX_ROWS * 5));
        matrix_drops[i].xdrop = (bool)(i == xdrop);
        matrix_drops[i].xdropcolor = (uint16_t)(COLOR_FROM_RGB8(r,g,b) | COLOR_ALPHA_MASK);
    }
    if(planes & 0x00000001) ClearDisplay(MATRIX_ROWS, MATRIX_COLS, CANVAS_BG);
    if(planes & 0x00000010) ClearDisplay(MATRIX_ROWS, MATRIX_COLS, CANVAS_FG);
}

void MatrixUpdate() {
    uint8_t p, r, c;
    uint8_t i;
    int prev_head, tail;
    uint16_t plane_addr;
    uint8_t xr5, xg5, xb5;    /* xdrop color channels (5-bit each) */
    uint16_t head_color, tail_color, trail_color;

    /* randomly mutate a few trail chars per frame */
    for (p = 0; p < 2; p++) {
        plane_addr = ((uint16_t)p * CANVAS_FG);
        for (i = 0; i < 10; i++) {
            r = (uint8_t)(rand() % MATRIX_ROWS);
            c = (uint8_t)(rand() % MATRIX_COLS);
            if (matrix_bright[p][r][c] == 1) {
                matrix_char[p][r][c] = matrix_rand_char();
                DrawChar(r, c, matrix_char[p][r][c], COLOR_FROM_RGB8(0, 80, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, plane_addr);
            }
        }
    }

    for (i = 0; i < MATRIX_DROP_COUNT; i++) {
        MatrixDrop *d = &matrix_drops[i];
        if (!d->active) { matrix_init_drop(d); continue; }

        d->timer++;
        if (d->timer < d->speed) continue;
        d->timer = 0;

        plane_addr = ((uint16_t)d->plane * CANVAS_FG);

        /* pre-extract xdrop color channels (format: b=15:11, g=10:6, alpha=5, r=4:0) */
        if (d->xdrop) {
            xr5 = d->xdropcolor & 0x1F;
            xg5 = (d->xdropcolor >> 6) & 0x1F;
            xb5 = (d->xdropcolor >> 11) & 0x1F;
        }

        /* old head becomes trail - state update only */
        prev_head = d->head - 1;
        if (prev_head >= 0 && prev_head < MATRIX_ROWS)
            matrix_bright[d->plane][(uint8_t)prev_head][d->col] = 1;

        /* tail: on PLANE_0 leave dim remnant; on PLANE_1 erase */
        tail = d->head - (int)d->length;
        if (tail >= 0 && tail < MATRIX_ROWS) {
            matrix_bright[d->plane][(uint8_t)tail][d->col] = 0;
            if (d->plane == 0) {
                tail_color = d->xdrop
                    ? (((uint16_t)(xb5/10)<<11) | ((uint16_t)(xg5/10)<<6) | (xr5/10))
                    : COLOR_FROM_RGB8(0, 20, 0);
                DrawChar((uint8_t)tail, d->col, matrix_char[d->plane][(uint8_t)tail][d->col],
                         tail_color, true, COLOR_FROM_RGB8(0, 0, 0), false, plane_addr);
            } else {
                DrawChar((uint8_t)tail, d->col, ' ',
                         COLOR_FROM_RGB8(0, 0, 0), false, COLOR_FROM_RGB8(0, 0, 0), false, plane_addr);
            }
        }

        /* draw new head */
        if (d->head >= 0 && d->head < MATRIX_ROWS) {
            matrix_char  [d->plane][(uint8_t)d->head][d->col] = matrix_rand_char();
            matrix_bright[d->plane][(uint8_t)d->head][d->col] = 2;
            head_color = COLOR_FROM_RGB8((d->plane == 0 ? 128u : 220u), (d->plane == 0 ? 160u : 255u), (d->plane == 0 ? 128u : 220u));
            /*
            head_color = d->xdrop
                ? (d->xdropcolor & ~COLOR_ALPHA_MASK)
                : COLOR_FROM_RGB8((d->plane == 0 ? 128u : 220u), (d->plane == 0 ? 160u : 255u), (d->plane == 0 ? 128u : 220u));
            
            */

            if(d->xdrop == XDROPTYPE_LADYINRED) LadyInRedONLINE = true;
            if(d->xdrop == XDROPTYPE_AGENT) AgentONLINE = true;

            DrawChar((uint8_t)d->head, d->col, matrix_char[d->plane][(uint8_t)d->head][d->col],
                     head_color, true, COLOR_FROM_RGB8(0, 0, 0), false, plane_addr);
        } else {
            if(d->xdrop == XDROPTYPE_LADYINRED) LadyInRedONLINE = false;
            if(d->xdrop == XDROPTYPE_AGENT) AgentONLINE = false;
        }

        /* gradient trail: fades from xdropcolor (closest to head) to black */
        {
            uint8_t g;
            int gr;
            uint8_t step = (d->length > 1)
                ? (uint8_t)((d->length - 1) / (MATRIX_TRAIL_DEPTH - 1))
                : 1;
            if (step < 1) step = 1;
            for (g = 0; g < MATRIX_TRAIL_DEPTH; g++) {
                gr = d->head - 1 - (int)(g * step);
                if (gr < 0 || gr >= MATRIX_ROWS) continue;
                if (matrix_bright[d->plane][(uint8_t)gr][d->col] != 1) continue;
                if (d->xdrop) {
                    uint8_t fn = MATRIX_TRAIL_DEPTH - 1 - g;
                    uint8_t fd = MATRIX_TRAIL_DEPTH - 1;
                    trail_color = ((uint16_t)((uint16_t)xb5*fn/fd) << 11)
                                | ((uint16_t)((uint16_t)xg5*fn/fd) << 6)
                                | (uint8_t)  ((uint16_t)xr5*fn/fd);
                } else {
                    trail_color = COLOR_FROM_RGB8(0, (uint8_t)(255u - g*(255u/(MATRIX_TRAIL_DEPTH-1))), 0);
                }
                DrawChar((uint8_t)gr, d->col,
                         matrix_char[d->plane][(uint8_t)gr][d->col],
                         trail_color, true, COLOR_FROM_RGB8(0, 0, 0), false, plane_addr);
            }
        }

        d->head++;

        /* drop scrolled off screen */
        if (d->head - (int)d->length > MATRIX_ROWS) {
            d->active = 0;
        }
    }
}

void MatrixStillDrop(uint8_t row, uint8_t col, uint8_t length, uint16_t canvas_address)
{
    uint8_t sy;
    for(sy = 1; sy <= length; sy++){
        if (row + sy >= MATRIX_ROWS) break;
        DrawChar(row + sy, col, 0xD0 | (rand() % 0x0F), COLOR_FROM_RGB8( 0, (sy * 25u) - 5u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, canvas_address);
    }
    // head
    if (row + length < MATRIX_ROWS)
        DrawChar(row + length, col, 0xD0 | (rand() % 0x0F), COLOR_FROM_RGB8( 100u, 180u, 100u), true, COLOR_FROM_RGB8(0, 0, 0), false, canvas_address);
}

void MatrixStillRenderer(uint16_t canvas_address, uint16_t maxdrops2render){
    uint16_t i;
    uint16_t address;
    address = ((rand() % 2) != 0 ? canvas_address : 0x7080);
    for(i = 0; i < (10 + (rand() % 200u)); i++) MatrixStillDrop(rand() % 4, rand() % 79, 6 + (rand() % 34), canvas_address);
    for(i = 0; i < (10 + (rand() % maxdrops2render)); i++) MatrixStillDrop(rand() % 40, rand() % 79, 6 + (rand() % 34), canvas_address);
}

void MatrixIntro(){

    uint8_t line = 1;
    // bursztyn CC 98 00
    uint8_t r = 0x00;
    uint8_t g = 0xF0;
    uint8_t b = 0x00;
    uint8_t delay = 10;

    appstate = APPSTATE_INTRO;

    // gfx reprogramming
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, xram_font_ptr, CUSTOM_FONT2);
    xreg(1, 0, 1, GFX_MODE_CHARACTER, GFX_CHARACTER_FONTSIZE8x16 | GFX_CHARACTER_bpp16, CANVAS_STRUCT_BG, GFX_PLANE_0, 0, 479);

    #ifdef CODEOFF
    printText("01234567890123456789012345678901234567890123456789012345678901234567890123456789", 0, 0, COLOR_FROM_RGB8(80u, 80u, 80u), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_BG);
    DrawFontTable(31,8,CANVAS_BG);
    ClearDisplay(80,60,CANVAS_BG);
    PAUSE(2000);
    #endif

    PAUSE(150);
    printText(" Wake up, " USERNAME " ...", line, 0, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), true, delay, false, CANVAS_BG);
    PAUSE(200);
    ClearDisplayLine(line, CANVAS_BG);
    PAUSE(120);
    printText(" The PicoMatrix has you...", line, 0, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), true, delay, false, CANVAS_BG);
    PAUSE(200);
    ClearDisplayLine(line, CANVAS_BG);
    PAUSE(130);
    printText(" Follow the green rabbit.", line, 0, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), true, delay, false, CANVAS_BG);
    PAUSE(200);
    ClearDisplayLine(line, CANVAS_BG);
    PAUSE(120);
    printText(" Knock, knock, " USERNAME ".", line, 0, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), true, delay / 2, false, CANVAS_BG);
    PAUSE(300);

    ClearDisplayLine(line, CANVAS_BG);
    
    //#define RABBIT_BIG
    
    {
        uint8_t rabbitjump = 0;
        #define RABBIT_START_COL 1
        #define RABBIT_BOTTOM_ROW 25

        printText("\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D\x0D",
                    RABBIT_BOTTOM_ROW, RABBIT_START_COL - 1 , COLOR_FROM_RGB8(60u, 60u, 60u), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);

        #ifdef RABBIT_BIG
        // the big green rabbit
        printText("  \x87\x88\x89\x8A "         , 10, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("  \x97\x98\x99\x9A "         , 11, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("  \xA7\xA8\xA9\xAA\xAB"      , 12, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("  \xB7\xB8\xB9\xBA\xBB"      , 13, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("\x80\x81\x82\x83\x84\x85\x86", 14, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("\x90\x91\x92\x93\x94\x95\x96", 15, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("\xA0\xA1\xA2\xA3\xA4\xA5\xA6", 16, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("\xB0\xB1\xB2\xB3\xB4\xB5\xB6", 17, 36, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        #else
        
        // the small green rabbit
        // step 1
        printText("\xC0\xC1\xC2\xC3\xC4", RABBIT_BOTTOM_ROW - 4, RABBIT_START_COL, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("\xD0\xD1\xD2\xD3\xD4", RABBIT_BOTTOM_ROW - 3, RABBIT_START_COL, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("\xE0\xE1\xE2\xE3\xE4", RABBIT_BOTTOM_ROW - 2, RABBIT_START_COL, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        printText("\xF0\xF1\xF2\xF3\xF4", RABBIT_BOTTOM_ROW - 1, RABBIT_START_COL, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
        PAUSE(80);

        for(rabbitjump = 0; rabbitjump < ((GFX_CANVAS_COLUMNS / 2) - 6); rabbitjump += 2){

            // step 2
            printText(" \xC5\xC6\xC7\xC8\xC9", RABBIT_BOTTOM_ROW - 4, RABBIT_START_COL + rabbitjump, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText(" \xD5\xD6\xD7\xD8\xD9", RABBIT_BOTTOM_ROW - 3, RABBIT_START_COL + rabbitjump, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText(" \xE5\xE6\xE7\xE8\xE9", RABBIT_BOTTOM_ROW - 2, RABBIT_START_COL + rabbitjump, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText(" \xF5\xF6\xF7\xF8\xF9", RABBIT_BOTTOM_ROW - 1, RABBIT_START_COL + rabbitjump, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            PAUSE(10);

            // step 3
            printText(" \xCA\xCB\xCC\xCD\xCE", RABBIT_BOTTOM_ROW - 4, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText(" \xDA\xDB\xDC\xDD\xDE", RABBIT_BOTTOM_ROW - 3, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText(" \xEA\xEB\xEC\xED\xEE", RABBIT_BOTTOM_ROW - 2, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText(" \xFA\xFB\xFC\xFD\xFE", RABBIT_BOTTOM_ROW - 1, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            PAUSE(12);

            // step 4
            printText("  \xC4\xC0\xC1\xC2\xC3", RABBIT_BOTTOM_ROW - 4, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText("  \xD4\xD0\xD1\xD2\xD3", RABBIT_BOTTOM_ROW - 3, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText("  \xE4\xE0\xE1\xE2\xE3", RABBIT_BOTTOM_ROW - 2, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            printText("  \xF4\xF0\xF1\xF2\xF3", RABBIT_BOTTOM_ROW - 1, RABBIT_START_COL + rabbitjump + 1, COLOR_FROM_RGB8(r, g, b), true, COLOR_FROM_RGB8(0, 0, 0), false, 0, false, CANVAS_BG);
            PAUSE(20 + (rand() % 50));
        }
    }
    #endif
    PAUSE(200);

    printText("The Agent is out there somewhere... Watch out.", 27, 17, COLOR_FROM_RGB8(0, 0, 220u), true, COLOR_FROM_RGB8(0, 0, 0), true, delay / 2, false, CANVAS_BG);
    PAUSE(180);
    ClearDisplayLine(27, CANVAS_BG);

    printText("Keep an eye out for the Lady in Red...", 27, 21, COLOR_FROM_RGB8(220u, 0, 0), true, COLOR_FROM_RGB8(0, 0, 0), true, delay / 2, false, CANVAS_BG);
    PAUSE(180);
    ClearDisplayLine(27, CANVAS_BG);

    ClearDisplay(60, 80, CANVAS_BG);

    // gfx reprogramming
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, xram_font_ptr, CUSTOM_FONT1);
    xreg(1, 0, 1, GFX_MODE_CHARACTER, GFX_CHARACTER_FONTSIZE8x8 | GFX_CHARACTER_bpp16, CANVAS_STRUCT_BG, GFX_PLANE_0, 0, 479);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode1_config_t, xram_font_ptr, CUSTOM_FONT1);
    xram0_struct_set(CANVAS_STRUCT_FG, vga_mode1_config_t, xram_font_ptr, CUSTOM_FONT1);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, xram_font_ptr, CUSTOM_FONT1);

    printText("\xEF SysOp : Welcome " USERNAME,
               0, 0, COLOR_FROM_RGB8(204u, 98u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_OV);
    PAUSE(200);
    ClearDisplayLine(0, CANVAS_OV);

    printText("\xEF SysOp : Accessing the PicoMatrix. Please wait...",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_OV);
    PAUSE(200);
    ClearDisplayLine(0, CANVAS_OV);

    printText("\xEF SysOp : Secured connection established. Please wait...",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_OV);
    PAUSE(150);
    ClearDisplayLine(0, CANVAS_OV);

    printText("\xEF SysOp : Loading current system state. Please wait...",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_OV);
    PAUSE(150);

    MatrixStillRenderer(CANVAS_BG, 1024u);
    MatrixStillRenderer(CANVAS_BG, 1024u);
    MatrixStillRenderer(CANVAS_BG, 1024u);
    MatrixStillRenderer(CANVAS_BG, 1024u);

    ClearDisplayLine(0, CANVAS_OV);
    PAUSE(50);

    printText("\xEF SysOp > The PicoMatrix : CURRENT STATE LOADED \xEF\xEF\xEF ",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), false, COLOR_FROM_RGB8(204u, 90u, 0), true, 1, false, CANVAS_OV);
    PAUSE(150);

    printText("\xEF SysOp > The PicoMatrix : STAND BY  \xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF ",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), false, COLOR_FROM_RGB8(204u, 90u, 0), true, 1, false, CANVAS_OV);
    PAUSE(150);

    printText("\xEF SysOp > The PicoMatrix : LIVE VIEW \xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF ",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), false, COLOR_FROM_RGB8(204u, 90u, 0), true, 1, false, CANVAS_OV);
    printText("\xEF press [ESC] to disconnect ",
              1, 0, COLOR_FROM_RGB8(204u, 98u, 0), true, COLOR_FROM_RGB8(204u, 90u, 0), false, 1, false, CANVAS_OV);

    MatrixDropInit(0b00000000);

}

void MatrixOutro(){

    appstate = APPSTATE_OUTRO;

    ClearDisplayLine(0, CANVAS_OV);
    ClearDisplayLine(1, CANVAS_OV);
    printText("\xEF SysOp > The PicoMatrix : DISCONNECTING \xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF\xEF ",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), false, COLOR_FROM_RGB8(204u, 90u, 0), true, 1, false, 0xE100);
    PAUSE(100);

    ClearDisplay(60, 80, CANVAS_FG);
    ClearDisplay(60, 80, CANVAS_BG);
    
    ClearDisplayLine(0, CANVAS_OV);
    ClearDisplayLine(1, CANVAS_OV);
    printText("\xEF SysOp : Connection to the PicoMatrix terminated...",
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_OV);
    PAUSE(150);
    ClearDisplayLine(0, CANVAS_OV);
    printText("\xEF SysOp : Bye bye! Have a nice day " USERNAME "...", 
              0, 0, COLOR_FROM_RGB8(204u, 98u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_OV);
    PAUSE(150);
    ClearDisplay(2, 80, CANVAS_OV);
    // pc_fb_clear(0x00u);

    // screen reprogramming
    xreg(1, 0, 0, GFX_CANVAS_640x480);

    // bitmap display plane
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, x_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, y_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, x_pos_px, 0);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, y_pos_px, 0);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, width_px, 640);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, height_px, 480);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, xram_data_ptr, 0x0000);
    xram0_struct_set(CANVAS_STRUCT_BG, vga_mode3_config_t, xram_palette_ptr, 0xFFFF);
    
    // overlay
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, x_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, y_wrap, false);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, x_pos_px, 0);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, y_pos_px, 455);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, width_chars, GFX_CANVAS_COLUMNS);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, height_chars, GFX_CANVAS_ROWS - 58);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, xram_data_ptr, CANVAS_OV);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, xram_palette_ptr, GFX_CHARACTER_PAL_PTR);
    xram0_struct_set(CANVAS_STRUCT_OV, vga_mode1_config_t, xram_font_ptr, CUSTOM_FONT1);

    // overlay
    xreg(1, 0, 1, GFX_MODE_CHARACTER, GFX_CHARACTER_FONTSIZE8x8 | GFX_CHARACTER_bpp16, CANVAS_STRUCT_OV, GFX_PLANE_0, 455, 479);

    if(ThereWasLadyInRed && !ThereWasAgent) LoadBMP("ROM:qrcode_for_lir.bmp", 0x0000u);
    if(!ThereWasLadyInRed && ThereWasAgent) LoadBMP("ROM:qrcode_for_ag.bmp", 0x0000u);
    if(ThereWasLadyInRed && ThereWasAgent) LoadBMP("ROM:qrcode_for_lirag.bmp", 0x0000u);
    if(!ThereWasLadyInRed && !ThereWasAgent) LoadBMP("ROM:qrcode_for.bmp", 0x0000u);
    xreg(1, 0, 1, GFX_MODE_BITMAP, GFX_BITMAP_bpp1, CANVAS_STRUCT_BG, GFX_PLANE_2);
    PAUSE(100);

    printText("Press [ESC] to exit", 1, 31, COLOR_FROM_RGB8(0, 255u, 0), true, COLOR_FROM_RGB8(0, 0, 0), false, 1, false, CANVAS_OV);

}

void ClockUpdate(){

    if(counter_clockupdate < 5)
    {
        ++counter_clockupdate;
    } else {
        uint8_t clockGup = 108u + (rand() % 50u);
        uint8_t clockGdown = 108u + (rand() % 30u);
        int year,month,day,hour,mins,secs;
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        year = tm->tm_year + 1900;
        month = tm->tm_mon + 1;
        day = tm->tm_mday;
        hour = tm->tm_hour;
        mins = tm->tm_min;
        secs = tm->tm_sec;
        // LED clock 2 rows
        msg[0] = ' ';
        msg[1] = 0x80 + (hour / 10);
        msg[2] = 0x80 + (hour % 10);
        msg[3] = 0xF3;
        msg[4] = 0x80 + (mins / 10);
        msg[5] = 0x80 + (mins % 10);
        msg[6] = ' ';
        msg[7] = 0;
        printText(msg, 0, 72, COLOR_FROM_RGB8(204u, clockGup, 0), true, COLOR_FROM_RGB8(0, 10u, 0), false, 0, false, CANVAS_OV);
        msg[0] = ' ';
        msg[1] = 0x90 + (hour / 10);
        msg[2] = 0x90 + (hour % 10);
        msg[3] = 0xF3;
        msg[4] = 0x90 + (mins / 10);
        msg[5] = 0x90 + (mins % 10);
        msg[6] = ' ';
        msg[7] = 0;
        printText(msg, 1, 72, COLOR_FROM_RGB8(204u, clockGdown, 0), true, COLOR_FROM_RGB8(0, 12u, 0), false, 0, false, CANVAS_OV);

        // Lady in Red & Agent indicator
        if(LadyInRedONLINE){
            printText("\xEF", 0, 49, COLOR_FROM_RGB8(255u, 0, 0), true, COLOR_FROM_RGB8(204u, 90u, 0), true, 0, false, CANVAS_OV);
        } else {
            printText("\xEF", 0, 49, COLOR_FROM_RGB8(204u, 98u, 0), false, COLOR_FROM_RGB8(204u, 90u, 0), true, 0, false, CANVAS_OV);
        }
        if(AgentONLINE){
            printText("\xEF", 0, 50, COLOR_FROM_RGB8(0, 0, 255u), true, COLOR_FROM_RGB8(204u, 90u, 0), true, 0, false, CANVAS_OV);
        } else {
            printText("\xEF", 0, 50, COLOR_FROM_RGB8(204u, 98u, 0), false, COLOR_FROM_RGB8(204u, 90u, 0), true, 0, false, CANVAS_OV);
        }

        counter_clockupdate = 0;
    }
}

void main(){

    uint8_t new_key, new_keys, keylast;
    uint16_t i,j,v;
    
    _randomize();

    appstate = APPSTATE_INIT;

    InitFonts();
    InitDisplay();

    MatrixIntro();
    
    appstate = APPSTATE_MAINTASK;
    
    xreg_ria_keyboard(KEYBOARD_INPUT);

    v = RIA.vsync;
    while(1){
       
        if (RIA.vsync == v)
           continue;
        v = RIA.vsync;

        RIA.addr1 = KEYBOARD_INPUT;
            RIA.step1 = 0;
        // fill the keystates bitmask array
        for (i = 0; i < KEYBOARD_BYTES; i++) {
            RIA.addr1 = KEYBOARD_INPUT + i;
            new_keys = RIA.rw1;
            // check for change in any and all keys
            for (j = 0; j < 8; j++) {
                new_key = (new_keys & (1<<j));
                if ((((i<<3)+j)>3) && (new_key != (keystates[i] & (1<<j)))) {
                    keylast = ((i<<3)+j);
                    // printf( "key %d %s\n", keylast, (new_key ? "pressed" : "released"));
                }
            }
            keystates[i] = new_keys;
        }
        if (!(keystates[0] & 1) && !new_key) {
            if (!handled_key) { // handle only once per single keypress
                if (key(KEY_ESC)) {
                    if(appstate == APPSTATE_MAINTASK) {
                        MatrixOutro();
                        appstate = APPSTATE_EXIT;
                        continue;
                    } else if(appstate == APPSTATE_EXIT) {
                        printf(CSI_RESET);
                        
                        if(ThereWasLadyInRed && !ThereWasAgent) printf(NEWLINE "There was " ANSI_RED "the Lady in Red" ANSI_RESET "... Have you seen her?" NEWLINE);
                        if(!ThereWasLadyInRed && ThereWasAgent) printf(NEWLINE "There was " ANSI_BLUE "the Agent" ANSI_RESET "... Have you seen him?" NEWLINE);
                        if(ThereWasLadyInRed && ThereWasAgent) printf(NEWLINE "There were " ANSI_RED "the Lady in Red" ANSI_RESET " and " ANSI_BLUE "the Agent" ANSI_RESET ". Have you seen them?" NEWLINE);

                        printf(NEWLINE "DISCLAIMER" NEWLINE 
                               "This is a non-commercial project." NEWLINE
                               "The Matrix and all related names, titles, characters, logos, images, and other" NEWLINE 
                               "associated materials are protected by copyright, trademark, and other" NEWLINE
                               "applicable intellectual property laws, and remain the property of their" NEWLINE
                               "respective owners. They are used here for informational, artistic, referential," NEWLINE
                               "or illustrative purposes only. No ownership, affiliation, sponsorship," NEWLINE
                               "or endorsement is claimed or implied." NEWLINE);

                        printf( NEWLINE
                                ANSI_GREEN "The PicoMatrix releases you " USERNAME " ;)" ANSI_RESET NEWLINE NEWLINE
                                "Bye bye!" NEWLINE NEWLINE);
                        return;
                    }
                #ifdef CODEOFF
                } else if(key(KEY_F1)){
                    DrawFontTable(60u, 40u, CANVAS_BG);
                } else if(key(KEY_F12)){
                    MatrixStillRenderer(CANVAS_BG, 2048u);
                    MatrixDropInit(0b00000000);
                #endif
                }
                handled_key = true;
            }
        } else { // no keys down
            handled_key = false;
        }
        
        if(appstate == APPSTATE_MAINTASK) {
            MatrixUpdate();
            ClockUpdate();
        }
    }

}
