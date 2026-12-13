/*
 * ui.c - character-cell renderer for the 3DS screens (see ui.h).
 */
#include <3ds.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "ui.h"

#define TOP_COLS 50
#define TOP_ROWS 30
#define BOT_COLS 40
#define BOT_ROWS 30

static uint8_t  top_ch[TOP_COLS * TOP_ROWS];
static uint16_t top_fg[TOP_COLS * TOP_ROWS];
static uint16_t top_bg[TOP_COLS * TOP_ROWS];

static uint8_t  bot_ch[BOT_COLS * BOT_ROWS];
static uint16_t bot_fg[BOT_COLS * BOT_ROWS];
static uint16_t bot_bg[BOT_COLS * BOT_ROWS];

static UiScreen top_screen = { TOP_COLS, TOP_ROWS, top_ch, top_fg, top_bg };
static UiScreen bot_screen = { BOT_COLS, BOT_ROWS, bot_ch, bot_fg, bot_bg };

/* RGB565 images the cells are rendered into. The consoles draw here too,
 * so log output and the cell UI can coexist. */
static uint16_t top_image[400 * 240];
static uint16_t bot_image[320 * 240];

static const uint8_t *font;

/* ------------------------------------------------------------------------ */
/* Boot                                                                     */

void ui_init(void)
{
    font = consoleGetDefault()->font.gfx;
    ui_clear(&top_screen);
    ui_clear(&bot_screen);
}

UiScreen *ui_screen(int which)
{
    return which == UI_TOP ? &top_screen : &bot_screen;
}

uint16_t *ui_image(int which)
{
    return which == UI_TOP ? top_image : bot_image;
}

size_t ui_image_size(int which)
{
    return which == UI_TOP ? sizeof top_image : sizeof bot_image;
}

/* ------------------------------------------------------------------------ */
/* Cells                                                                    */

void ui_fill(UiScreen *s, int x, int y, int w, int h, int glyph,
             uint16_t fg, uint16_t bg)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > s->w) w = s->w - x;
    if (y + h > s->h) h = s->h - y;
    if (w <= 0 || h <= 0)
        return;

    for (int row = 0; row < h; row++) {
        int i = (y + row) * s->w + x;
        for (int col = 0; col < w; col++, i++) {
            s->ch[i] = (uint8_t)glyph;
            s->fg[i] = fg;
            s->bg[i] = bg;
        }
    }
}

void ui_cell(UiScreen *s, int x, int y, int glyph, uint16_t fg, uint16_t bg)
{
    if (x < 0 || y < 0 || x >= s->w || y >= s->h)
        return;
    int i = y * s->w + x;
    s->ch[i] = (uint8_t)glyph;
    s->fg[i] = fg;
    s->bg[i] = bg;
}

void ui_clear(UiScreen *s)
{
    ui_fill(s, 0, 0, s->w, s->h, ' ', UI_TEXT, UI_BG);
}

void ui_textn(UiScreen *s, int x, int y, int n, uint16_t fg, uint16_t bg,
              const char *t)
{
    if (!t || n <= 0)
        return;
    for (int i = 0; i < n && t[i]; i++)
        ui_cell(s, x + i, y, (unsigned char)t[i], fg, bg);
}

void ui_text(UiScreen *s, int x, int y, uint16_t fg, uint16_t bg, const char *t)
{
    if (!t)
        return;
    ui_textn(s, x, y, (int)strlen(t), fg, bg, t);
}

void ui_text_right(UiScreen *s, int right, int y, uint16_t fg, uint16_t bg,
                   const char *t)
{
    if (!t)
        return;
    ui_text(s, right - (int)strlen(t) + 1, y, fg, bg, t);
}

void ui_text_mid(UiScreen *s, int x, int w, int y, uint16_t fg, uint16_t bg,
                 const char *t)
{
    if (!t)
        return;
    int n = (int)strlen(t);
    if (n > w)
        n = w;
    ui_textn(s, x + (w - n) / 2, y, n, fg, bg, t);
}

void ui_printf(UiScreen *s, int x, int y, uint16_t fg, uint16_t bg,
               const char *fmt, ...)
{
    char buf[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    ui_text(s, x, y, fg, bg, buf);
}

void ui_hline(UiScreen *s, int x, int y, int w, int glyph, uint16_t fg,
              uint16_t bg)
{
    ui_fill(s, x, y, w, 1, glyph, fg, bg);
}

/* ------------------------------------------------------------------------ */
/* Frames                                                                   */

void ui_box(UiScreen *s, int x, int y, int w, int h, uint16_t fg, uint16_t bg)
{
    if (w < 2 || h < 2)
        return;
    ui_fill(s, x + 1, y + 1, w - 2, h - 2, ' ', UI_TEXT, bg);
    ui_hline(s, x + 1, y, w - 2, UI_H, fg, bg);
    ui_hline(s, x + 1, y + h - 1, w - 2, UI_H, fg, bg);
    for (int i = 1; i < h - 1; i++) {
        ui_cell(s, x, y + i, UI_V, fg, bg);
        ui_cell(s, x + w - 1, y + i, UI_V, fg, bg);
    }
    ui_cell(s, x, y, UI_TL, fg, bg);
    ui_cell(s, x + w - 1, y, UI_TR, fg, bg);
    ui_cell(s, x, y + h - 1, UI_BL, fg, bg);
    ui_cell(s, x + w - 1, y + h - 1, UI_BR, fg, bg);
}

void ui_box2(UiScreen *s, int x, int y, int w, int h, uint16_t fg, uint16_t bg)
{
    if (w < 2 || h < 2)
        return;
    ui_fill(s, x + 1, y + 1, w - 2, h - 2, ' ', UI_TEXT, bg);
    ui_hline(s, x + 1, y, w - 2, UI_DH, fg, bg);
    ui_hline(s, x + 1, y + h - 1, w - 2, UI_DH, fg, bg);
    for (int i = 1; i < h - 1; i++) {
        ui_cell(s, x, y + i, UI_DV, fg, bg);
        ui_cell(s, x + w - 1, y + i, UI_DV, fg, bg);
    }
    ui_cell(s, x, y, UI_DTL, fg, bg);
    ui_cell(s, x + w - 1, y, UI_DTR, fg, bg);
    ui_cell(s, x, y + h - 1, UI_DBL, fg, bg);
    ui_cell(s, x + w - 1, y + h - 1, UI_DBR, fg, bg);
}

/* Single line frame with a label in the top border, the way DOS tools title
 * their list panes. */
void ui_box_title(UiScreen *s, int x, int y, int w, int h, const char *title,
                  const char *right)
{
    ui_box(s, x, y, w, h, UI_FRAME, UI_PANEL);

    if (title && w > 8) {
        char buf[64];
        int n = (int)strlen(title);
        if (n > w - 8)
            n = w - 8;
        snprintf(buf, sizeof buf, " %.*s ", n, title);
        ui_text(s, x + 2, y, UI_TEXT, UI_PANEL, buf);
    }
    if (right && w > 8)
        ui_text_right(s, x + w - 4, y, UI_DIM, UI_PANEL, right);
}

/* Divider between two double verticals. */
static void ui_sep(UiScreen *s, int x, int y, int w, uint16_t fg, uint16_t bg)
{
    if (w < 2)
        return;
    ui_cell(s, x, y, UI_DTEE_L, fg, bg);
    ui_hline(s, x + 1, y, w - 2, UI_H, fg, bg);
    ui_cell(s, x + w - 1, y, UI_DTEE_R, fg, bg);
}

int ui_panel(UiScreen *s, const char *title, const char *right)
{
    ui_clear(s);
    ui_fill(s, 0, 0, s->w, s->h, ' ', UI_TEXT, UI_PANEL);
    ui_fill(s, 0, 0, s->w, 3, ' ', UI_TEXT, UI_PANEL_LO);
    if (title)
        ui_text(s, 2, 1, UI_SEL_BG, UI_PANEL_LO, title);
    if (right)
        ui_text_right(s, s->w - 3, 1, UI_DIM, UI_PANEL_LO, right);
    ui_hline(s, 1, s->h - 3, s->w - 2, UI_H, UI_FRAME, UI_PANEL);
    return 3;
}

void ui_hints(UiScreen *s, int x, int y, int w, uint16_t bg, uint16_t key_fg,
              uint16_t label_fg, const UiHint *hints, int n)
{
    int cx = x;
    int end = x + w;

    for (int i = 0; i < n; i++) {
        int kl = (int)strlen(hints[i].key);
        int ll = (int)strlen(hints[i].label);
        int need = kl + 1 + ll;

        if (cx + need > end) {
            /* No room for the label: show the key on its own. */
            if (cx + kl <= end)
                ui_textn(s, cx, y, end - cx, key_fg, bg, hints[i].key);
            break;
        }
        ui_text(s, cx, y, key_fg, bg, hints[i].key);
        cx += kl;
        ui_textn(s, cx, y, 1, label_fg, bg, " ");
        cx += 1;
        ui_text(s, cx, y, label_fg, bg, hints[i].label);
        cx += ll;
        if (i + 1 < n)
            cx += 2;
    }
}

void ui_panel_status(UiScreen *s, const UiHint *hints, int n)
{
    int y = s->h - 2;
    ui_fill(s, 1, y, s->w - 2, 1, ' ', UI_TEXT, UI_PANEL);
    ui_hints(s, 2, y, s->w - 4, UI_PANEL, UI_ACCENT, UI_TEXT, hints, n);
}

void ui_texture(UiScreen *s, uint16_t fg, uint16_t bg)
{
    ui_fill(s, 0, 0, s->w, s->h, UI_SHADE, fg, bg);
}

void ui_dialog(UiScreen *s, int x, int y, int w, int h, const char *title)
{
    ui_box2(s, x, y, w, h, UI_FRAME, UI_PANEL);
    if (title)
        ui_text(s, x + 2, y + 1, UI_ACCENT, UI_PANEL, title);
    ui_sep(s, x, y + 2, w, UI_FRAME, UI_PANEL);
}

void ui_select_row(UiScreen *s, int x, int y, int w)
{
    ui_fill(s, x, y, w, 1, ' ', UI_SEL_FG, UI_SEL_BG);
}

/* ------------------------------------------------------------------------ */
/* Text flow                                                                */

int ui_wrap(UiScreen *s, int x, int y, int w, int max_lines, uint16_t fg,
            uint16_t bg, const char *t)
{
    int lines = 0;
    const char *p = t;

    if (!t || w < 1)
        return 0;

    while (*p && lines < max_lines) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;

        int len = 0, space = -1;
        while (p[len] && len < w) {
            if (p[len] == ' ')
                space = len;
            len++;
        }

        int take = len;
        if (p[len] == ' ')
            take = len;                 /* the word ends exactly at the edge */
        else if (p[len] && space > 0)
            take = space;               /* break at the last space */

        ui_textn(s, x, y + lines, take, fg, bg, p);
        lines++;

        p += take;
        while (*p == ' ')
            p++;
    }

    if (*p && lines == max_lines && w >= 3) {
        ui_textn(s, x + w - 3, y + lines - 1, 3, fg, bg, "...");
    }
    return lines;
}

/* Draws a block of newline separated text, word wrapped to w columns and
 * clipped to h rows. Control characters are shown as dots so a stray byte
 * in a log line cannot draw a random glyph. */
void ui_text_block(UiScreen *s, int x, int y, int w, int h, uint16_t fg,
                   uint16_t bg, const char *t)
{
    char line[256];
    int row = 0;

    if (!t || w < 1)
        return;

    while (*t && row < h) {
        int n = 0;

        while (t[n] && t[n] != '\n' && n < (int)sizeof line - 1) {
            unsigned char c = (unsigned char)t[n];
            line[n] = c == '\t' ? ' ' : (c < 0x20 || c == 0x7f) ? '.' : (char)c;
            n++;
        }
        line[n] = 0;

        const char *next = t + n;
        if (*next == '\n')
            next++;

        if (n == 0) {
            row++;
            t = next;
            continue;
        }

        int off = 0;
        while (off < n && row < h) {
            int take = n - off;

            if (take > w) {
                take = w;
                for (int i = take; i > 0; i--) {
                    if (line[off + i - 1] == ' ') {
                        take = i - 1;
                        break;
                    }
                }
            }

            ui_textn(s, x, y + row, take, fg, bg, line + off);
            row++;
            off += take;
            while (off < n && line[off] == ' ')
                off++;
        }

        t = next;
    }
}

/* ------------------------------------------------------------------------ */
/* Rendering                                                                */

static void render_screen(const UiScreen *s, uint16_t *img)
{
    for (int cy = 0; cy < s->h; cy++) {
        for (int cx = 0; cx < s->w; cx++) {
            int i = cy * s->w + cx;
            const uint8_t *g = font + 8 * s->ch[i];
            uint16_t fg = s->fg[i];
            uint16_t bg = s->bg[i];
            uint16_t *base = img + (cx * 8) * 240 + (239 - cy * 8);

            for (int r = 0; r < 8; r++) {
                uint8_t bits = g[r];
                uint16_t *q = base - r;
                if (bits == 0x00) {
                    for (int k = 0; k < 8; k++)
                        q[k * 240] = bg;
                } else if (bits == 0xff) {
                    for (int k = 0; k < 8; k++)
                        q[k * 240] = fg;
                } else {
                    for (int k = 0; k < 8; k++)
                        q[k * 240] = (bits & (0x80 >> k)) ? fg : bg;
                }
            }
        }
    }
}

void ui_render(int which)
{
    render_screen(which == UI_TOP ? &top_screen : &bot_screen,
                  which == UI_TOP ? top_image : bot_image);
}

void ui_present(int which)
{
    uint16_t *img = ui_image(which);
    gfxScreen_t scr = which == UI_TOP ? GFX_TOP : GFX_BOTTOM;

    ui_render(which);

    uint16_t *fb = (uint16_t *)gfxGetFramebuffer(scr, GFX_LEFT, NULL, NULL);
    if (fb)
        memcpy(fb, img, ui_image_size(which));
    gfxFlushBuffers();
    gfxScreenSwapBuffers(scr, true);
    gspWaitForVBlank();
}

void ui_present_all(void)
{
    uint16_t *t = (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    uint16_t *b = (uint16_t *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);

    /* Caller can composite artwork after ui_render. */

    if (t)
        memcpy(t, top_image, sizeof top_image);
    if (b)
        memcpy(b, bot_image, sizeof bot_image);

    gfxFlushBuffers();
    gfxScreenSwapBuffers(GFX_TOP, true);
    gfxScreenSwapBuffers(GFX_BOTTOM, true);
    gspWaitForVBlank();
}
