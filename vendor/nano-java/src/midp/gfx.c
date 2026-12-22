/*
 * gfx.c - software rasterizer: rectangles, lines, triangles, arcs, image
 * blits with transforms and alpha.
 */
#include "gfx.h"

#include <stdlib.h>
#include <string.h>

static inline void plot(Surface *s, const Clip *c, int x, int y, uint16_t color)
{
    if (x >= c->x1 && x < c->x2 && y >= c->y1 && y < c->y2)
        s->px[y * s->w + x] = color;
}

static inline void fill_span(uint16_t *row, int n, uint16_t color)
{
#if defined(NJ_3DS) && defined(__arm__) && !defined(__thumb__)
    if (n >= 17) {
        if ((uintptr_t)row & 2) {
            *row++ = color;
            n--;
        }
        uint32_t pair = (uint32_t)color * 0x10001u;
        int blocks = n >> 4;
        __asm__ volatile(
            "mov r1, %[pair]\n\t"
            "mov r2, %[pair]\n\t"
            "mov r3, %[pair]\n\t"
            "mov r0, %[pair]\n\t"
            "1:\n\t"
            "stmia %[dst]!, {r0-r3}\n\t"
            "stmia %[dst]!, {r0-r3}\n\t"
            "subs %[blocks], %[blocks], #1\n\t"
            "bne 1b"
            : [dst] "+&r"(row), [blocks] "+&r"(blocks)
            : [pair] "r"(pair)
            : "r0","r1","r2","r3","cc","memory");
        n &= 15;
    }
#endif
    if (n >= 8) {
        uint32_t pair = (uint32_t)color * 0x10001u;
        uint32_t block[4] = { pair, pair, pair, pair };
        do {
            memcpy(row, block, sizeof block);
            row += 8;
            n -= 8;
        } while (n >= 8);
    }
    for (int i = 0; i < n; i++) row[i] = color;
}

void gfx_fill_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color)
{
    int x1 = x > c->x1 ? x : c->x1;
    int y1 = y > c->y1 ? y : c->y1;
    int x2 = x + w < c->x2 ? x + w : c->x2;
    int y2 = y + h < c->y2 ? y + h : c->y2;
    if (x1 >= x2 || y1 >= y2)
        return;
    int n = x2 - x1;
    uint16_t *row = s->px + y1 * s->w + x1;
    if (n == s->w) {
        fill_span(row, n * (y2 - y1), color);
        return;
    }
    for (int yy = y1; yy < y2; yy++)
        fill_span(s->px + yy * s->w + x1, n, color);
}

void gfx_line(Surface *s, const Clip *c, int x1, int y1, int x2, int y2, uint16_t color, bool dotted)
{
    if ((x1 < c->x1 && x2 < c->x1) || (x1 >= c->x2 && x2 >= c->x2) ||
        (y1 < c->y1 && y2 < c->y1) || (y1 >= c->y2 && y2 >= c->y2))
        return;
    if (y1 == y2 && !dotted) {
        if (x1 > x2) { int t = x1; x1 = x2; x2 = t; }
        gfx_fill_rect(s, c, x1, y1, x2 - x1 + 1, 1, color);
        return;
    }
    if (x1 == x2 && !dotted) {
        if (y1 > y2) { int t = y1; y1 = y2; y2 = t; }
        gfx_fill_rect(s, c, x1, y1, 1, y2 - y1 + 1, color);
        return;
    }
    int dx = abs(x2 - x1), sx = x1 < x2 ? 1 : -1;
    int dy = -abs(y2 - y1), sy = y1 < y2 ? 1 : -1;
    if (!dotted && x1 >= c->x1 && x1 < c->x2 && x2 >= c->x1 && x2 < c->x2 &&
        y1 >= c->y1 && y1 < c->y2 && y2 >= c->y1 && y2 < c->y2) {
        /* Both endpoints are inside. Walk the major axis with one
         * half-step error accumulator, taking ties toward the endpoint. */
        int major = dx >= -dy ? dx : -dy, minor = dx >= -dy ? -dy : dx;
        int step = dx >= -dy ? sx : sy * s->w;
        int cross = dx >= -dy ? sy * s->w : sx;
        int error = major / 2;
        uint16_t *pixel = s->px + y1 * s->w + x1;
        *pixel = color;
        for (int i = 0; i < major; i++) {
            pixel += step;
            error += minor;
            if (error >= major) {
                error -= major;
                pixel += cross;
            }
            *pixel = color;
        }
        return;
    }
    int err = dx + dy;
    for (int step = 0;; step++) {
        if (!dotted || (step & 2) == 0)
            plot(s, c, x1, y1, color);
        if (x1 == x2 && y1 == y2)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x1 += sx; }
        if (e2 <= dx) { err += dx; y1 += sy; }
    }
}

void gfx_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color, bool dotted)
{
    if (w < 0 || h < 0)
        return;
    if (w == 0 || h == 0) {
        gfx_line(s, c, x, y, x + w, y + h, color, dotted);
        return;
    }
    gfx_line(s, c, x, y, x + w, y, color, dotted);
    gfx_line(s, c, x, y + h, x + w, y + h, color, dotted);
    gfx_line(s, c, x, y + 1, x, y + h - 1, color, dotted);
    gfx_line(s, c, x + w, y + 1, x + w, y + h - 1, color, dotted);
}

/* Carry the fractional part between rows rather than dividing per row. */
typedef struct { int x, step, error, remainder, height; } TriangleEdge;

static TriangleEdge triangle_edge(int x, int y, int end_x, int end_y, int row)
{
    int dy = end_y - y, dx = end_x - x;
    int step = 0, rem = dx;
    if (dx < 0 && dx >= -dy) {
        step = -1;
        rem += dy;
    } else if (dx < 0 || dx >= dy) {
        step = dx / dy;
        rem = dx % dy;
        if (rem < 0) { step--; rem += dy; }
    }
    int offset = row - y;
    int error = dy / 2;
    /* A negative 16.16 quotient truncates towards zero. It crosses a
     * rounding threshold up to (but excluding) one 16.16 unit earlier. */
    if (dy > 32768 && dx < 0)
        error = (int)(((int64_t)dy * 32769 - 1) >> 16);
    if (offset) {
        x += offset * step;
        if (dy <= 32768) {
            error += offset * rem;
            x += error / dy;
            error %= dy;
        } else {
            int64_t total = error + (int64_t)offset * rem;
            x += (int)(total / dy);
            error = (int)(total % dy);
        }
    }
    return (TriangleEdge){x, step, error, rem, dy};
}

static inline void edge_next(TriangleEdge *e)
{
    e->x += e->step;
    e->error += e->remainder;
    if (e->error >= e->height) {
        e->error -= e->height;
        e->x++;
    }
}

/* Scanline triangle fill with 16.16 fixed-point edges. Pixel centers on
 * each row between the edges are filled. */
void gfx_fill_triangle(Surface *s, const Clip *c, int x1, int y1, int x2, int y2,
                       int x3, int y3, uint16_t color)
{
    if ((x1 < c->x1 && x2 < c->x1 && x3 < c->x1) ||
        (x1 >= c->x2 && x2 >= c->x2 && x3 >= c->x2))
        return;
    int t;
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y2 > y3) { t = y2; y2 = y3; y3 = t; t = x2; x2 = x3; x3 = t; }
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y1 == y3) {
        int lo = x1 < x2 ? x1 : x2, hi = x1 > x2 ? x1 : x2;
        if (x3 < lo) lo = x3;
        if (x3 > hi) hi = x3;
        gfx_fill_rect(s, c, lo, y1, hi - lo + 1, 1, color);
        return;
    }
    int ystart = y1 > c->y1 ? y1 : c->y1;
    int yend = y3 < c->y2 - 1 ? y3 : c->y2 - 1;
    if (ystart > yend) return;
    /* Bound both the accumulated error and the extra step after the
     * last visible row. Projected scenery often extends far off screen. */
    if ((unsigned)y3 - (unsigned)y1 <= (1u << 28) &&
        (unsigned)x1 + (1u << 28) < (1u << 29) &&
        (unsigned)x2 + (1u << 28) < (1u << 29) &&
        (unsigned)x3 + (1u << 28) < (1u << 29)) {
        TriangleEdge a = triangle_edge(x1, y1, x3, y3, ystart);
        for (int y = ystart; y <= yend;) {
            bool upper = y < y2 || y2 == y3;
            TriangleEdge b = upper ? triangle_edge(x1, y1, x2, y2, y)
                                   : triangle_edge(x2, y2, x3, y3, y);
            int last = upper && y2 != y3 && yend >= y2 ? y2 - 1 : yend;
            for (; y <= last; y++) {
                int l = a.x < b.x ? a.x : b.x, r = a.x > b.x ? a.x : b.x;
                if (l < c->x1) l = c->x1;
                if (r >= c->x2) r = c->x2 - 1;
                uint16_t *row = s->px + y * s->w;
                if (l <= r) fill_span(row + l, r - l + 1, color);
                edge_next(&a);
                edge_next(&b);
            }
        }
        return;
    }
    for (int y = ystart; y <= yend; y++) {
        /* Long edge 1-3 and the short edge on this half, in 16.16 fixed
         * point (multiplications: shifting negative values is undefined). */
        int64_t xa = (int64_t)x1 * 65536 + (int64_t)(x3 - x1) * 65536 * (y - y1) / (y3 - y1);
        int64_t xb;
        if (y < y2 || y2 == y3) {
            xb = y2 == y1 ? (int64_t)x2 * 65536
                          : (int64_t)x1 * 65536 + (int64_t)(x2 - x1) * 65536 * (y - y1) / (y2 - y1);
        } else {
            xb = (int64_t)x2 * 65536 + (int64_t)(x3 - x2) * 65536 * (y - y2) / (y3 - y2);
        }
        if (xa > xb) { int64_t tmp = xa; xa = xb; xb = tmp; }
        int l = (int)((xa + 0x8000) >> 16), r = (int)((xb + 0x8000) >> 16);
        gfx_fill_rect(s, c, l, y, r - l + 1, 1, color);
    }
}

/* ------------------------------------------------------------------------ */
/* Arcs                                                                     */

/* Angle in degrees [0, 360) of (dx, -dy), measured counter-clockwise from
 * the positive x axis like MIDP. Uses a cheap octant approximation that is
 * monotonic, which is all the arc clipping needs. */
static int angle_of(double dx, double dy)
{
    double ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    double a;
    if (ax == 0 && ay == 0)
        return 0;
    /* atan approximation, max error ~0.3 degrees */
    if (ax >= ay) {
        double z = ay / ax;
        a = (45.0 * z) - z * (z - 1) * (14.0 + 3.83 * z);
    } else {
        double z = ax / ay;
        a = 90.0 - ((45.0 * z) - z * (z - 1) * (14.0 + 3.83 * z));
    }
    if (dx < 0) a = 180 - a;
    if (dy < 0) a = 360 - a;
    int r = (int)(a + 0.5);
    return r >= 360 ? r - 360 : r;
}

static bool in_arc(int ang, int start, int arc)
{
    if (arc >= 360 || arc <= -360)
        return true;
    if (arc < 0) {
        start += arc;
        arc = -arc;
    }
    start %= 360;
    if (start < 0)
        start += 360;
    int d = ang - start;
    if (d < 0)
        d += 360;
    return d <= arc;
}

void gfx_arc(Surface *s, const Clip *c, int x, int y, int w, int h, int start, int arc,
             uint16_t color, bool fill)
{
    if (w < 0 || h < 0 || arc == 0)
        return;
    double rx = w / 2.0, ry = h / 2.0;
    double cx = x + rx, cy = y + ry;
    int y1 = y > c->y1 ? y : c->y1, y2 = y + h < c->y2 - 1 ? y + h : c->y2 - 1;
    int x1 = x > c->x1 ? x : c->x1, x2 = x + w < c->x2 - 1 ? x + w : c->x2 - 1;
    if (rx == 0 || ry == 0) {
        gfx_line(s, c, x, y, x + w, y + h, color, false);
        return;
    }
    for (int py = y1; py <= y2; py++) {
        double ny = (py + (fill ? 0.5 : 0.0) - cy) / ry;
        for (int px = x1; px <= x2; px++) {
            double nx = (px + (fill ? 0.5 : 0.0) - cx) / rx;
            double d = nx * nx + ny * ny;
            bool on;
            if (fill) {
                on = d <= 1.0;
            } else {
                /* Outline: inside the ellipse but a neighbour is outside. */
                double ex = 1.0 / rx, ey = 1.0 / ry;
                double tol = (ex > ey ? ex : ey) * 2.0;
                on = d <= 1.0 + tol * 0.5 && d >= 1.0 - tol;
            }
            if (on && in_arc(angle_of(nx, -ny), start, arc))
                s->px[py * s->w + px] = color;
        }
    }
}

void gfx_round_rect(Surface *s, const Clip *c, int x, int y, int w, int h, int aw, int ah,
                    uint16_t color, bool fill)
{
    if (w < 0 || h < 0)
        return;
    if (aw < 0) aw = -aw;
    if (ah < 0) ah = -ah;
    if (aw > w) aw = w;
    if (ah > h) ah = h;
    int rw = aw / 2, rh = ah / 2;
    if (fill) {
        gfx_fill_rect(s, c, x + rw, y, w - 2 * rw, h, color);
        gfx_fill_rect(s, c, x, y + rh, rw, h - 2 * rh, color);
        gfx_fill_rect(s, c, x + w - rw, y + rh, rw, h - 2 * rh, color);
        gfx_arc(s, c, x, y, aw, ah, 90, 90, color, true);
        gfx_arc(s, c, x + w - aw, y, aw, ah, 0, 90, color, true);
        gfx_arc(s, c, x, y + h - ah, aw, ah, 180, 90, color, true);
        gfx_arc(s, c, x + w - aw, y + h - ah, aw, ah, 270, 90, color, true);
    } else {
        gfx_line(s, c, x + rw, y, x + w - rw, y, color, false);
        gfx_line(s, c, x + rw, y + h, x + w - rw, y + h, color, false);
        gfx_line(s, c, x, y + rh, x, y + h - rh, color, false);
        gfx_line(s, c, x + w, y + rh, x + w, y + h - rh, color, false);
        gfx_arc(s, c, x, y, aw, ah, 90, 90, color, false);
        gfx_arc(s, c, x + w - aw, y, aw, ah, 0, 90, color, false);
        gfx_arc(s, c, x, y + h - ah, aw, ah, 180, 90, color, false);
        gfx_arc(s, c, x + w - aw, y + h - ah, aw, ah, 270, 90, color, false);
    }
}

/* ------------------------------------------------------------------------ */
/* Blits                                                                    */

/* A scrolling tilemap issues thousands of tiny row copies. Keep common
 * atlas widths inline; the generic overlapping copy still uses memmove. */
static void copy_rows(uint16_t *restrict dst, int pitch, const uint16_t *restrict src,
                      int stride, int width, int height)
{
    for (int y = 0; y < height; y++) {
        uint16_t *out = dst + y * pitch;
        const uint16_t *in = src + y * stride;
        if (width == 8) memcpy(out, in, 8 * sizeof *in);
        else if (width == 16) memcpy(out, in, 16 * sizeof *in);
        else {
            /* The ARM libc falls back to byte copies when row alignments
             * differ. Fixed blocks let the compiler use unaligned words. */
            int x = 0;
            for (; x <= width - 16; x += 16)
                memcpy(out + x, in + x, 16 * sizeof *in);
            if (width - x >= 8) {
                memcpy(out + x, in + x, 8 * sizeof *in);
                x += 8;
            }
            for (; x < width; x++) out[x] = in[x];
        }
    }
}

void gfx_blit(Surface *dst, const Clip *c, const Surface *src, int sx, int sy, int w, int h,
              int transform, int dx, int dy)
{
    bool swap = transform >= 4;   /* the ROT90/ROT270 family swaps axes */
    int  dw = swap ? h : w, dh = swap ? w : h;

    /* Where destination (0,0) reads from, and the source step per
     * destination x and y, in source pixels. */
    int u0, v0, ux, vx, uy, vy;
    switch (transform) {
    default:
    case TRANS_NONE:          u0 = 0;     v0 = 0;     ux = 1;  vx = 0;  uy = 0;  vy = 1;  break;
    case TRANS_MIRROR:        u0 = w - 1; v0 = 0;     ux = -1; vx = 0;  uy = 0;  vy = 1;  break;
    case TRANS_MIRROR_ROT180: u0 = 0;     v0 = h - 1; ux = 1;  vx = 0;  uy = 0;  vy = -1; break;
    case TRANS_ROT180:        u0 = w - 1; v0 = h - 1; ux = -1; vx = 0;  uy = 0;  vy = -1; break;
    case TRANS_ROT90:         u0 = 0;     v0 = h - 1; ux = 0;  vx = -1; uy = 1;  vy = 0;  break;
    case TRANS_ROT270:        u0 = w - 1; v0 = 0;     ux = 0;  vx = 1;  uy = -1; vy = 0;  break;
    case TRANS_MIRROR_ROT90:  u0 = w - 1; v0 = h - 1; ux = 0;  vx = -1; uy = -1; vy = 0;  break;
    case TRANS_MIRROR_ROT270: u0 = 0;     v0 = 0;     ux = 0;  vx = 1;  uy = 1;  vy = 0;  break;
    }

    int x1 = dx > c->x1 ? dx : c->x1;
    int y1 = dy > c->y1 ? dy : c->y1;
    int x2 = dx + dw < c->x2 ? dx + dw : c->x2;
    int y2 = dy + dh < c->y2 ? dy + dh : c->y2;
    if (x1 >= x2 || y1 >= y2)
        return;

    /* Fast path: untransformed opaque copy, row by row (memmove handles
     * copyArea overlap). */
    if (transform == TRANS_NONE && !src->alpha) {
        int n = x2 - x1;
        if (n == dst->w && n == src->w) {
            memmove(dst->px + y1 * n, src->px + (sy + y1 - dy) * n,
                    (size_t)n * (y2 - y1) * 2);
            return;
        }
        if (src->px != dst->px) {
            copy_rows(dst->px + y1 * dst->w + x1, dst->w,
                      src->px + (sy + y1 - dy) * src->w + sx + (x1 - dx), src->w,
                      n, y2 - y1);
        } else if (dy < sy) {
            for (int y = y1; y < y2; y++)
                memmove(dst->px + y * dst->w + x1,
                        src->px + (sy + y - dy) * src->w + sx + (x1 - dx), (size_t)n * 2);
        } else {
            for (int y = y2 - 1; y >= y1; y--)
                memmove(dst->px + y * dst->w + x1,
                        src->px + (sy + y - dy) * src->w + sx + (x1 - dx), (size_t)n * 2);
        }
        return;
    }

    /* Transformed copies from a surface onto itself go through a copy. */
    uint16_t *tmp = NULL;
    const uint16_t *spx = src->px;
    int sstride = src->w;
    if (src == dst) {
        tmp = malloc((size_t)w * h * 2);
        if (!tmp)
            return;
        for (int y = 0; y < h; y++)
            memcpy(tmp + y * w, src->px + (sy + y) * src->w + sx, (size_t)w * 2);
        spx = tmp;
        sstride = w;
        sx = sy = 0;
    }

    int step = ux + vx * sstride;
    const uint8_t *alpha = tmp ? NULL : src->alpha;
    for (int y = y1; y < y2; y++) {
        int ddx = x1 - dx, ddy = y - dy;
        int u = u0 + ux * ddx + uy * ddy;
        int v = v0 + vx * ddx + vy * ddy;
        uint16_t *out = dst->px + y * dst->w + x1;
        int si = (sy + v) * sstride + sx + u;
        if (!alpha) {
            int x = x1;
            if (step == -1) {
                /* Reverse pairs in registers. Clipping can leave either
                 * endpoint only halfword-aligned. */
                for (; x <= x2 - 8; x += 8, si -= 8, out += 8) {
                    uint32_t words[4];
                    memcpy(words, spx + si - 7, sizeof words);
                    for (int j = 0; j < 4; j++) {
                        uint32_t v = words[3 - j];
                        v = (v << 16) | (v >> 16);
                        memcpy(out + 2*j, &v, sizeof v);
                    }
                }
            }
            for (; x < x2; x++, si += step)
                *out++ = spx[si];
        } else {
            int x = x1;
            /* Most masked sprites have long transparent margins and opaque
             * interiors. Load four mask bytes safely even for clipped rows. */
            if (step == 1) {
                for (; x <= x2 - 4; x += 4, si += 4, out += 4) {
                    uint32_t mask;
                    memcpy(&mask, alpha + si, sizeof mask);
                    if (!mask) continue;
                    if (mask == UINT32_MAX) {
                        memcpy(out, spx + si, 4 * sizeof *out);
                        continue;
                    }
                    /* A binary mask has no transitions within a byte.
                     * Skip the blend arithmetic for sprite silhouettes. */
                    if (!((mask ^ (mask >> 1)) & 0x7f7f7f7fu)) {
                        if (alpha[si])   out[0] = spx[si];
                        if (alpha[si+1]) out[1] = spx[si+1];
                        if (alpha[si+2]) out[2] = spx[si+2];
                        if (alpha[si+3]) out[3] = spx[si+3];
                        continue;
                    }
                    for (int k = 0; k < 4; k++)
                        out[k] = gfx_blend(out[k], spx[si+k], alpha[si+k]);
                }
            } else if (step == -1) {
                for (; x <= x2 - 4; x += 4, si -= 4, out += 4) {
                    uint32_t mask;
                    memcpy(&mask, alpha + si - 3, sizeof mask);
                    if (!mask) continue;
                    if (mask == UINT32_MAX) {
                        uint32_t pair[2];
                        memcpy(pair, spx + si - 3, sizeof pair);
                        uint32_t a = (pair[1] >> 16) | (pair[1] << 16);
                        uint32_t b = (pair[0] >> 16) | (pair[0] << 16);
                        memcpy(out, &a, sizeof a);
                        memcpy(out + 2, &b, sizeof b);
                        continue;
                    }
                    for (int k = 0; k < 4; k++)
                        out[k] = gfx_blend(out[k], spx[si-k], alpha[si-k]);
                }
            }
            for (; x < x2; x++, si += step, out++) {
                unsigned a = alpha[si];
                if (a == 255) *out = spx[si];
                else if (a) *out = gfx_blend(*out, spx[si], a);
            }
        }
    }
    free(tmp);
}

/* DrawRGB already has the source channels in separate bytes. Blend them
 * directly rather than packing and then immediately unpacking the source. */
static inline uint16_t blend_argb(uint16_t dst, uint32_t src, unsigned a)
{
    unsigned ia = 255 - a;
    unsigned r = (((src >> 19) & 31) * a + ((dst >> GFX_R) & 31) * ia) / 255;
    unsigned g = (((src >> 11) & 31) * a + ((dst >> GFX_G) & 31) * ia) / 255;
    unsigned b = (((src >> 3) & 31) * a + ((dst >> GFX_B) & 31) * ia) / 255;
    return gfx_channels(r, g, b);
}

void gfx_draw_rgb(Surface *dst, const Clip *c, const int32_t *rgb, int offset, int scan,
                  int x, int y, int w, int h, bool alpha)
{
    int x1 = x > c->x1 ? x : c->x1;
    int y1 = y > c->y1 ? y : c->y1;
    int x2 = x + w < c->x2 ? x + w : c->x2;
    int y2 = y + h < c->y2 ? y + h : c->y2;
    if (x1 >= x2 || y1 >= y2) return;
    for (int yy = y1; yy < y2; yy++) {
        const int32_t *row = rgb + offset + (yy - y) * scan + (x1 - x);
        uint16_t      *out = dst->px + yy * dst->w + x1;
        if (!alpha) {
            for (int i = 0; i < x2 - x1; i++) out[i] = gfx_pack(row[i]);
            continue;
        }
        /* Software-scaled sprites often repeat the same ARGB value for
         * several pixels. Reuse a blend only while both inputs match. */
        const int32_t *end = row + (x2 - x1);
        while (row < end) {
            int32_t pixel = *row++;
            unsigned a = (uint32_t)pixel >> 24;
            if (!a) {
                const int32_t *start = row - 1;
                /* Transparent padding may contain arbitrary RGB values. */
                while (end - row >= 4 &&
                       !((row[0] | row[1] | row[2] | row[3]) & 0xff000000u))
                    row += 4;
                while (row < end && !((uint32_t)*row >> 24)) row++;
                out += row - start;
            } else if (a == 255) {
                uint16_t color = gfx_pack(pixel);
                *out++ = color;
                while (row < end && *row == pixel) {
                    *out++ = color;
                    row++;
                }
            } else {
                uint16_t background = *out;
                uint16_t result = blend_argb(background, pixel, a);
                *out++ = result;
                while (row < end && *row == pixel && *out == background) {
                    *out++ = result;
                    row++;
                }
            }
        }
    }
}
