/*
 * ui.h - character-cell user interface for the 3DS screens.
 *
 * Every panel is built as a grid of 8x8 cells and then blitted into an
 * RGB565 image with the console's CP437 bitmap font. Working on a cell grid
 * instead of printf/ANSI keeps the layout exact (no cursor surprises), makes
 * clipping trivial and lets the launcher, the keypad and the dialogs share
 * one palette.
 *
 * The screens are 50x30 cells on top (400x240) and 40x30 on the bottom
 * (320x240). The upper half of the font holds the CP437 box-drawing and
 * block glyphs, which is what gives the panels their period look.
 */
#ifndef NJ_CTR_UI_H
#define NJ_CTR_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UI_TOP    0
#define UI_BOTTOM 1

/* Palette, RGB565. Navy panels, grey frames and one yellow accent: the
 * colour scheme of a late-80s DOS program, and it keeps the eye on the
 * text instead of the chrome. */
#define UI_RGB(r, g, b) \
    ((uint16_t)((((r) & 0xf8) << 8) | (((g) & 0xfc) << 3) | ((b) >> 3)))

#define UI_BG       UI_RGB(0, 0, 0)
#define UI_PANEL    UI_RGB(0, 0, 128)
#define UI_PANEL_LO UI_RGB(0, 0, 64)
#define UI_FRAME    UI_RGB(168, 168, 168)
#define UI_TEXT     UI_RGB(192, 192, 192)
#define UI_DIM      UI_RGB(144, 144, 152)
#define UI_WHITE    UI_RGB(255, 255, 255)
#define UI_ACCENT   UI_RGB(255, 255, 85)
#define UI_SEL_BG   UI_RGB(192, 192, 192)
#define UI_SEL_FG   UI_RGB(0, 0, 0)

/* Glyphs from the CP437 half of the console font. */
enum {
    UI_RARROW  = 0x10,  /* >   */
    UI_LARROW  = 0x11,  /* <   */
    UI_UARROW  = 0x1e,  /* up  */
    UI_DARROW  = 0x1f,  /* dn  */
    UI_BLOCK   = 0xdb,  /* full block   */
    UI_SHADE   = 0xb0,  /* light shade  */
    UI_SHADE2  = 0xb1,  /* medium shade */
    UI_SHADE3  = 0xb2,  /* dark shade   */
    UI_H       = 0xc4,  /* horizontal   */
    UI_V       = 0xb3,  /* vertical     */
    UI_TL      = 0xda,  /* top left     */
    UI_TR      = 0xbf,  /* top right    */
    UI_BL      = 0xc0,  /* bottom left  */
    UI_BR      = 0xd9,  /* bottom right */
    UI_DH      = 0xcd,  /* double horizontal */
    UI_DV      = 0xba,  /* double vertical   */
    UI_DTL     = 0xc9,  /* double top left   */
    UI_DTR     = 0xbb,  /* double top right  */
    UI_DBL     = 0xc8,  /* double bottom left */
    UI_DBR     = 0xbc,  /* double bottom right */
    UI_DTEE_L  = 0xcc,  /* double vertical, horizontal to the right */
    UI_DTEE_R  = 0xb9,  /* double vertical, horizontal to the left  */
};

typedef struct UiScreen {
    int       w, h;
    uint8_t  *ch;       /* glyph per cell */
    uint16_t *fg;       /* foreground per cell */
    uint16_t *bg;       /* background per cell */
} UiScreen;

typedef struct UiHint {
    const char *key;    /* "A", "START", ... */
    const char *label;  /* "run", "settings", ... */
} UiHint;

/* Boots the renderer. Call once, after consoleInit(). */
void ui_init(void);

/* Screen 0 = top, 1 = bottom. */
UiScreen *ui_screen(int which);

/* RGB565 image the screen is rendered into, and its presentation. */
uint16_t *ui_image(int which);
size_t    ui_image_size(int which);
void      ui_render(int which);      /* cells -> image, no swap */
void      ui_present(int which);
void      ui_present_all(void);

/* Drawing. Coordinates are cells; anything outside the screen is clipped. */
void ui_clear(UiScreen *s);
void ui_fill(UiScreen *s, int x, int y, int w, int h, int glyph,
             uint16_t fg, uint16_t bg);
void ui_cell(UiScreen *s, int x, int y, int glyph, uint16_t fg, uint16_t bg);
void ui_text(UiScreen *s, int x, int y, uint16_t fg, uint16_t bg, const char *t);
void ui_textn(UiScreen *s, int x, int y, int n, uint16_t fg, uint16_t bg,
              const char *t);
void ui_text_right(UiScreen *s, int right, int y, uint16_t fg, uint16_t bg,
                   const char *t);
void ui_text_mid(UiScreen *s, int x, int w, int y, uint16_t fg, uint16_t bg,
                 const char *t);
void ui_printf(UiScreen *s, int x, int y, uint16_t fg, uint16_t bg,
               const char *fmt, ...);
void ui_hline(UiScreen *s, int x, int y, int w, int glyph, uint16_t fg,
              uint16_t bg);

/* Frames. ui_box is single line, ui_box2 double line. */
void ui_box(UiScreen *s, int x, int y, int w, int h, uint16_t fg, uint16_t bg);
void ui_box2(UiScreen *s, int x, int y, int w, int h, uint16_t fg, uint16_t bg);

/* Full-screen double frame with a title bar and a status line at the
 * bottom; the returned row is the first free row of the content area. */
int  ui_panel(UiScreen *s, const char *title, const char *right);
void ui_panel_status(UiScreen *s, const UiHint *hints, int n);

/* Single line frame with a label in the top border and optional text on the
 * right of the same border. */
void ui_box_title(UiScreen *s, int x, int y, int w, int h, const char *title,
                  const char *right);

/* A centred double-line dialog over a dithered background. */
void ui_texture(UiScreen *s, uint16_t fg, uint16_t bg);
void ui_dialog(UiScreen *s, int x, int y, int w, int h, const char *title);

/* Word wrap into at most max_lines lines. Returns the number of lines used
 * and appends "..." to the last one when the text does not fit. */
int  ui_wrap(UiScreen *s, int x, int y, int w, int max_lines, uint16_t fg,
             uint16_t bg, const char *t);

/* Draws a block of newline separated text, clipping to w columns. */
void ui_text_block(UiScreen *s, int x, int y, int w, int h, uint16_t fg,
                   uint16_t bg, const char *t);

/* "A run   X settings" with the key letters highlighted. */
void ui_hints(UiScreen *s, int x, int y, int w, uint16_t bg, uint16_t key_fg,
              uint16_t label_fg, const UiHint *hints, int n);

/* Draws a one-row selection bar and returns the row it covered. */
void ui_select_row(UiScreen *s, int x, int y, int w);

#endif /* NJ_CTR_UI_H */
