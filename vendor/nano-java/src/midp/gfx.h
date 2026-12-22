/*
 * gfx.h - software rasterizer behind javax.microedition.lcdui.Graphics.
 *
 * Pixels have five bits of precision per channel, packed for the target
 * framebuffer. Source images may carry a separate 8-bit alpha plane; drawing
 * targets (the screen and mutable images) are always opaque.
 */
#ifndef NJ_GFX_H
#define NJ_GFX_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct Surface {
    uint16_t      *px;
    const uint8_t *alpha;    /* NULL when fully opaque */
    int            w, h;
} Surface;

/* Clip rectangle in absolute surface coordinates, x2/y2 exclusive. */
typedef struct Clip {
    int x1, y1, x2, y2;
} Clip;

#if defined(NJ_3DS) || defined(NJ_RGB565)
/* Match the top framebuffer directly. Replicate green's high bit so Java
 * getRGB, alpha blending and scaling retain the same five-bit rounding. */
enum { GFX_R = 11, GFX_G = 6, GFX_B = 0 };
#else
enum { GFX_R = 0, GFX_G = 5, GFX_B = 10 };
#endif

static inline uint16_t gfx_channels(unsigned r, unsigned g, unsigned b)
{
#if defined(NJ_3DS) || defined(NJ_RGB565)
    unsigned extra = (g & 16) << 1;
#else
    unsigned extra = 0x8000;
#endif
    return (uint16_t)(extra | (r << GFX_R) | (g << GFX_G) | (b << GFX_B));
}

static inline uint16_t gfx_pack(uint32_t rgb)
{
#if defined(NJ_3DS) || defined(NJ_RGB565)
    /* Each input mask is an ARM immediate. Replicate green's top bit in
     * the spare bit so the result still round-trips as three 5-bit values. */
    return (uint16_t)(((rgb & 0xf80000) >> 8) | ((rgb & 0xf800) >> 5) |
                      ((rgb & 0x8000) >> 10) | ((rgb & 0xf8) >> 3));
#else
    return gfx_channels((rgb >> 19) & 31, (rgb >> 11) & 31, (rgb >> 3) & 31);
#endif
}

static inline uint32_t gfx_unpack(uint16_t p)
{
    uint32_t r = (p >> GFX_R) & 31, g = (p >> GFX_G) & 31, b = (p >> GFX_B) & 31;
    r = (r << 3) | (r >> 2);
    g = (g << 3) | (g >> 2);
    b = (b << 3) | (b >> 2);
    return (r << 16) | (g << 8) | b;
}

static inline uint16_t gfx_blend(uint16_t dst, uint16_t src, unsigned a)
{
    if (a >= 255) return src;
    if (a == 0) return dst;
    unsigned ia = 255 - a;
    unsigned r = (((src >> GFX_R) & 31) * a + ((dst >> GFX_R) & 31) * ia) / 255;
    unsigned g = (((src >> GFX_G) & 31) * a + ((dst >> GFX_G) & 31) * ia) / 255;
    unsigned b = (((src >> GFX_B) & 31) * a + ((dst >> GFX_B) & 31) * ia) / 255;
    return gfx_channels(r, g, b);
}

/* Sprite / drawRegion transforms (javax.microedition.lcdui.game.Sprite). */
enum {
    TRANS_NONE = 0, TRANS_MIRROR_ROT180 = 1, TRANS_MIRROR = 2, TRANS_ROT180 = 3,
    TRANS_MIRROR_ROT270 = 4, TRANS_ROT90 = 5, TRANS_ROT270 = 6, TRANS_MIRROR_ROT90 = 7
};

void gfx_fill_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color);
#define MESH_STRIDE 10
bool gfx_inverse(float *matrix);
void gfx_multiply(float *left, const float *right);
void gfx_vertices(float *out, const int32_t *style, const float *mvp, const float *model,
                  const float *normal, const float *tex, const float *lights,
                  const int16_t *xyz, const int16_t *colors, const int16_t *uv, const int16_t *normals);
void gfx_mesh(Surface *s, const Clip *clip, const int *view, const float *vertices,
              const int32_t *indices, int count, uint16_t *depth, const uint32_t *tex,
              const float *effects);
void gfx_line(Surface *s, const Clip *c, int x1, int y1, int x2, int y2, uint16_t color, bool dotted);
void gfx_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color, bool dotted);
void gfx_fill_triangle(Surface *s, const Clip *c, int x1, int y1, int x2, int y2,
                       int x3, int y3, uint16_t color);
void gfx_arc(Surface *s, const Clip *c, int x, int y, int w, int h, int start, int arc,
             uint16_t color, bool fill);
void gfx_round_rect(Surface *s, const Clip *c, int x, int y, int w, int h, int aw, int ah,
                    uint16_t color, bool fill);

/* Copies a region of src to dst at (dx, dy) applying transform and src
 * alpha. src may be dst (copyArea), in which case overlap is handled. */
void gfx_blit(Surface *dst, const Clip *c, const Surface *src, int sx, int sy, int w, int h,
              int transform, int dx, int dy);

/* Draws ARGB pixels (MIDP drawRGB). */
void gfx_draw_rgb(Surface *dst, const Clip *c, const int32_t *rgb, int offset, int scan,
                  int x, int y, int w, int h, bool alpha);

/* Text (font.c). size: 0 small, 1 medium, 2 large; style bits as in
 * javax.microedition.lcdui.Font. */
int  font_height(int size);
int  font_baseline(int size);
int  font_char_width(int size, int style, int ch);
int  font_chars_width(int size, int style, const uint16_t *s, int n);
void font_draw(Surface *s, const Clip *c, int size, int style, const uint16_t *text, int n,
               int x, int y, uint16_t color);

#endif
