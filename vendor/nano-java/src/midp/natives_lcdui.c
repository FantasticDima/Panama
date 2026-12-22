/*
 * natives_lcdui.c - natives for javax.microedition.lcdui Graphics, Image
 * and Font, and nanojava.Screen.
 *
 * Image is { int width, height; short[] pixels; byte[] alpha; boolean
 * mutable; } and Graphics keeps its state in plain fields (see the Java
 * sources); natives read those fields directly.
 */
#include "midp.h"
#include "gfx.h"
#include "../vm/vm.h"
#include "../util/png.h"
#include "../util/inflate.h"
#ifdef NJ_3DS
#include "../../platform/3ds/source/ctr_platform.h"
#endif

#include <stdlib.h>

typedef struct {
    Field *img_width, *img_height, *img_pixels, *img_alpha;
    Field *g_target, *g_tx, *g_ty, *g_cx1, *g_cy1, *g_cx2, *g_cy2, *g_pixel, *g_stroke;
    Field *g_rgb, *g_font, *f_size, *f_style;
} Fields;

static Fields F;
static bool   fields_ready;
static bool   packed_context;

static Field *field(const char *cls, const char *name, const char *desc)
{
    Class *c = class_load(cls);
    Field *f = c ? class_find_field(c, name, desc) : NULL;
    if (!f)
        nj_fatal("lcdui field %s.%s missing", cls, name);
    return f;
}

static void init_fields(void)
{
    if (fields_ready)
        return;
    const char *I = "javax/microedition/lcdui/Image";
    const char *G = "javax/microedition/lcdui/Graphics";
    const char *FN = "javax/microedition/lcdui/Font";
    F.img_width = field(I, "width", "I");
    F.img_height = field(I, "height", "I");
    F.img_pixels = field(I, "pixels", "[S");
    F.img_alpha = field(I, "alpha", "[B");
    F.g_target = field(G, "target", "Ljavax/microedition/lcdui/Image;");
    F.g_tx = field(G, "tx", "I");
    F.g_ty = field(G, "ty", "I");
    F.g_cx1 = field(G, "cx1", "I");
    F.g_cy1 = field(G, "cy1", "I");
    F.g_cx2 = field(G, "cx2", "I");
    F.g_cy2 = field(G, "cy2", "I");
    F.g_pixel = field(G, "pixel", "I");
    F.g_rgb = field(G, "rgb", "I");
    F.g_stroke = field(G, "stroke", "I");
    F.g_font = field(G, "font", "Ljavax/microedition/lcdui/Font;");
    F.f_size = field(FN, "sizeIndex", "I");
    F.f_style = field(FN, "style", "I");
    /* Check the class library once so the rasterizer can use constant
     * offsets without assuming a particular compiler's field ordering. */
    packed_context = F.g_target->offset == 0 && F.g_tx->offset == 1 &&
        F.g_ty->offset == 2 && F.g_cx1->offset == 3 && F.g_cy1->offset == 4 &&
        F.g_cx2->offset == 5 && F.g_cy2->offset == 6 && F.g_rgb->offset == 7 &&
        F.g_pixel->offset == 8 && F.g_stroke->offset == 9 &&
        F.img_width->offset == 0 && F.img_height->offset == 1 &&
        F.img_pixels->offset == 2 && F.img_alpha->offset == 3;
    fields_ready = true;
}

static void image_surface(Object *img, Surface *s)
{
    Object *px = GET_REF(img, F.img_pixels);
    Object *al = GET_REF(img, F.img_alpha);
    s->px = ARRAY_DATA(px, uint16_t);
    s->alpha = al ? ARRAY_DATA(al, uint8_t) : NULL;
    s->w = GET_INT(img, F.img_width);
    s->h = GET_INT(img, F.img_height);
}

/* Loads the drawing context of a Graphics object. */
typedef struct {
    Surface  s;
    Clip     c;
    int      tx, ty;
    uint16_t color;
    bool     dotted;
} Ctx;

static bool ctx_of(Thread *t, Object *g, Ctx *x)
{
    if (!fields_ready) init_fields();
    if (packed_context) {
        const Slot *v = FIELDS(g);
        if (!v[0].ref) { NPE(t); return false; }
        const Slot *image = FIELDS(v[0].ref);
        x->s.px = ARRAY_DATA(image[2].ref, uint16_t);
        x->s.alpha = image[3].ref ? ARRAY_DATA(image[3].ref, uint8_t) : NULL;
        x->s.w = image[0].i;
        x->s.h = image[1].i;
        x->tx = v[1].i;
        x->ty = v[2].i;
        x->c = (Clip){v[3].i, v[4].i, v[5].i, v[6].i};
        x->color = (uint16_t)v[8].i;
        x->dotted = v[9].i != 0;
        return x->c.x1 < x->c.x2 && x->c.y1 < x->c.y2;
    }
    Object *img = GET_REF(g, F.g_target);
    if (!img) {
        NPE(t);
        return false;
    }
    image_surface(img, &x->s);
    x->c.x1 = GET_INT(g, F.g_cx1);
    x->c.y1 = GET_INT(g, F.g_cy1);
    x->c.x2 = GET_INT(g, F.g_cx2);
    x->c.y2 = GET_INT(g, F.g_cy2);
    x->tx = GET_INT(g, F.g_tx);
    x->ty = GET_INT(g, F.g_ty);
    x->color = (uint16_t)GET_INT(g, F.g_pixel);
    x->dotted = GET_INT(g, F.g_stroke) != 0;
    return x->c.x1 < x->c.x2 && x->c.y1 < x->c.y2;
}

#define G_BEGIN() Ctx x; if (!ctx_of(t, args[0].ref, &x)) return NATIVE_OK
#define A(n)      (args[(n)].i)

/* ------------------------------------------------------------------------ */
/* Graphics                                                                 */

static int G_setColor(Thread *t, Slot *args, Slot *ret)
{
    if (!fields_ready) init_fields();
    if (packed_context) {
        Slot *v = FIELDS(args[0].ref);
        v[7].i = A(1) & 0xffffff;
        v[8].i = gfx_pack(A(1));
        return NATIVE_OK;
    }
    SET_INT(args[0].ref, F.g_rgb, A(1) & 0xffffff);
    SET_INT(args[0].ref, F.g_pixel, gfx_pack(A(1)));
    return NATIVE_OK;
}

/* Preserve Java's wrapping coordinate arithmetic. setClip can restore an
 * empty clip, so it must not use G_BEGIN's empty-rectangle early return. */
static void apply_clip(Slot *args, Clip bounds)
{
    Object *g = args[0].ref;
    jint x = (jint)((uint32_t)A(1) + GET_INT(g, F.g_tx));
    jint y = (jint)((uint32_t)A(2) + GET_INT(g, F.g_ty));
    jint right = (jint)((uint32_t)x + A(3));
    jint bottom = (jint)((uint32_t)y + A(4));
    if (x < bounds.x1) x = bounds.x1;
    if (y < bounds.y1) y = bounds.y1;
    if (right > bounds.x2) right = bounds.x2;
    if (bottom > bounds.y2) bottom = bounds.y2;
    SET_INT(g, F.g_cx1, x);
    SET_INT(g, F.g_cy1, y);
    SET_INT(g, F.g_cx2, right < x ? x : right);
    SET_INT(g, F.g_cy2, bottom < y ? y : bottom);
}

static int G_setClip(Thread *t, Slot *args, Slot *ret)
{
    init_fields();
    Object *img = GET_REF(args[0].ref, F.g_target);
    if (!img) { NPE(t); return NATIVE_OK; }
    apply_clip(args, (Clip){0, 0, GET_INT(img, F.img_width), GET_INT(img, F.img_height)});
    return NATIVE_OK;
}

static int G_clipRect(Thread *t, Slot *args, Slot *ret)
{
    init_fields();
    Object *g = args[0].ref;
    apply_clip(args, (Clip){GET_INT(g, F.g_cx1), GET_INT(g, F.g_cy1),
                            GET_INT(g, F.g_cx2), GET_INT(g, F.g_cy2)});
    return NATIVE_OK;
}

static int G_fillRect(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_fill_rect(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3), A(4), x.color);
    return NATIVE_OK;
}

static int G_drawRect(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_rect(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3), A(4), x.color, x.dotted);
    return NATIVE_OK;
}

static int G_drawLine(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_line(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3) + x.tx, A(4) + x.ty, x.color, x.dotted);
    return NATIVE_OK;
}

static int G_drawRoundRect(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_round_rect(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3), A(4), A(5), A(6), x.color, false);
    return NATIVE_OK;
}

static int G_fillRoundRect(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_round_rect(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3), A(4), A(5), A(6), x.color, true);
    return NATIVE_OK;
}

static int G_drawArc(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_arc(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3), A(4), A(5), A(6), x.color, false);
    return NATIVE_OK;
}

static int G_fillArc(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_arc(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3), A(4), A(5), A(6), x.color, true);
    return NATIVE_OK;
}

static int G_fillTriangle(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    gfx_fill_triangle(&x.s, &x.c, A(1) + x.tx, A(2) + x.ty, A(3) + x.tx, A(4) + x.ty,
                      A(5) + x.tx, A(6) + x.ty, x.color);
    return NATIVE_OK;
}

static void font_of(Object *g, int *size, int *style)
{
    Object *f = GET_REF(g, F.g_font);
    *size = f ? GET_INT(f, F.f_size) : 1;
    *style = f ? GET_INT(f, F.f_style) : 0;
}

/* drawString0(String s, int off, int len, int x, int y): top-left */
static int G_drawString0(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    Object *s = args[1].ref;
    int     size, style;
    font_of(args[0].ref, &size, &style);
    font_draw(&x.s, &x.c, size, style, str_chars(s) + A(2), A(3), A(4) + x.tx, A(5) + x.ty, x.color);
    return NATIVE_OK;
}

/* drawChars0(char[] c, int off, int len, int x, int y): top-left */
static int G_drawChars0(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    Object *c = args[1].ref;
    int     size, style;
    font_of(args[0].ref, &size, &style);
    font_draw(&x.s, &x.c, size, style, ARRAY_DATA(c, uint16_t) + A(2), A(3), A(4) + x.tx,
              A(5) + x.ty, x.color);
    return NATIVE_OK;
}

/* Keep validation and anchor math in the same native call as the sprite blit. */
static int draw_image(Thread *t, Slot *args, bool region)
{
    if (!args[1].ref) { NPE(t); return NATIVE_OK; }
    Ctx x;
    bool visible = ctx_of(t, args[0].ref, &x);
    if (t->exception) return NATIVE_OK;
    Surface src;
    image_surface(args[1].ref, &src);
    int sx = region ? A(2) : 0, sy = region ? A(3) : 0;
    int w = region ? A(4) : src.w, h = region ? A(5) : src.h;
    int tr = region ? A(6) : 0, anchor = region ? A(9) : A(4);
    int hor = anchor & 13, vert = anchor & 50;
    if ((region && src.px == x.s.px) || (unsigned)tr > 7 ||
        sx < 0 || sy < 0 || w < 0 || h < 0 || w > src.w - sx || h > src.h - sy ||
        (anchor && ((anchor & ~63) || !hor || !vert || (hor & (hor-1)) || (vert & (vert-1))))) {
        vm_throw_new(t, "java/lang/IllegalArgumentException", "invalid image region or anchor");
        return NATIVE_OK;
    }
    if (!visible || !w || !h) return NATIVE_OK;
    int dw = tr >= 4 ? h : w, dh = tr >= 4 ? w : h;
    int dx = (region ? A(7) : A(2)) + (unsigned)x.tx - (hor == 8 ? dw : hor == 1 ? dw/2 : 0);
    int dy = (region ? A(8) : A(3)) + (unsigned)x.ty - (vert == 32 ? dh : vert == 2 ? dh/2 : 0);
    if (dx >= x.c.x2 || dy >= x.c.y2 || dx <= -dw || dy <= -dh) return NATIVE_OK;
    if (src.px == x.s.px)
        gfx_blit(&x.s, &x.c, &x.s, sx, sy, w, h, tr, dx, dy);
    else
        gfx_blit(&x.s, &x.c, &src, sx, sy, w, h, tr, dx, dy);
    return NATIVE_OK;
}

typedef struct {
    const uint8_t *alpha;
    int start, dx, dy;
} AlphaRegion;

/* MIDP transform bits: swap axes (4), reverse source X (2) and Y (1). */
static bool alpha_region(Slot *args, int w, int h, AlphaRegion *r)
{
    Surface s;
    image_surface(args[0].ref, &s);
    int fw = A(1), fh = A(2), frame = A(3), tr = A(4), x = A(5), y = A(6);
    bool swap = (tr & 4) != 0;
    if (fw <= 0 || fh <= 0 || fw > s.w || fh > s.h || frame < 0 || (unsigned)tr > 7 || x < 0 ||
        y < 0 || x > (swap ? fh : fw) - w || y > (swap ? fw : fh) - h)
        return false;
    int across = s.w / fw;
    if (frame / across >= s.h / fh) return false;
    int u = swap ? y : x, v = swap ? x : y;
    if (tr & 2) u = fw - 1 - u;
    if (tr & 1) v = fh - 1 - v;
    int du = (tr & 2) ? -1 : 1, dv = (tr & 1) ? -s.w : s.w;
    r->alpha = s.alpha;
    r->start = ((frame / across) * fh + v) * s.w + (frame % across) * fw + u;
    r->dx = swap ? dv : du;
    r->dy = swap ? du : dv;
    return true;
}

static int sprite_overlap(Thread *t, Slot *args, Slot *ret)
{
    AlphaRegion a, b;
    int w = A(14), h = A(15);
    ret->i = 0;
    if (!args[0].ref || !args[7].ref) {
        NPE(t);
        return NATIVE_OK;
    }
    init_fields();
    if (w <= 0 || h <= 0 || !alpha_region(args, w, h, &a) || !alpha_region(args + 7, w, h, &b))
        return NATIVE_OK;
    if (!a.alpha && !b.alpha) {
        ret->i = 1;
        return NATIVE_OK;
    }
    for (int y = 0; y < h; y++) {
        int i = a.start + y * a.dy, j = b.start + y * b.dy;
        for (int x = 0; x < w; x++, i += a.dx, j += b.dx) {
            if ((!a.alpha || a.alpha[i]) && (!b.alpha || b.alpha[j])) {
                ret->i = 1;
                return NATIVE_OK;
            }
        }
    }
    return NATIVE_OK;
}

static int G_drawImage(Thread *t, Slot *args, Slot *ret) { return draw_image(t, args, false); }
static int G_drawRegion(Thread *t, Slot *args, Slot *ret) { return draw_image(t, args, true); }

/* Resolve the atlas and clip once for the whole layer. Only the initial
 * visible row and column need division, even with a scrolled origin. */
static int paint_tiles(Thread *t, Slot *args, Slot *ret)
{
    Object *cells = args[2].ref, *animated = args[3].ref;
    if (!args[0].ref || !args[1].ref || !cells || !animated) {
        NPE(t);
        return NATIVE_OK;
    }
    G_BEGIN();
    Surface src;
    image_surface(args[1].ref, &src);
    int cols = A(4), tw = A(5), th = A(6);
    if (cols < 1 || tw < 1 || th < 1 || src.w % tw || src.h % th || ARRAY_LEN(cells) % cols)
        goto invalid;
    int rows = ARRAY_LEN(cells) / cols, across = src.w / tw, total = across * (src.h / th);
    int32_t *map = ARRAY_DATA(cells, int32_t), *frames = ARRAY_DATA(animated, int32_t);
    int64_t left = (int64_t)A(7) + x.tx, top = (int64_t)A(8) + x.ty;
    if (left >= x.c.x2 || top >= x.c.y2 || left + (int64_t)cols * tw <= x.c.x1 ||
        top + (int64_t)rows * th <= x.c.y1)
        return NATIVE_OK;
    int first = left < x.c.x1 ? (int)((x.c.x1 - left) / tw) : 0;
    int row = top < x.c.y1 ? (int)((x.c.y1 - top) / th) : 0;
    int dx = (int)(left + (int64_t)first * tw), dy = (int)(top + (int64_t)row * th);
    for (; row < rows && dy < x.c.y2; row++, dy += th) {
        int px = dx;
        const int32_t *line = map + row * cols;
        for (int col = first; col < cols && px < x.c.x2; col++, px += tw) {
            int tile = line[col];
            if (tile < 0) {
                int index = -(tile + 1);
                if (index >= ARRAY_LEN(animated)) goto invalid;
                tile = frames[index];
            }
            if (!tile) continue;
            if (tile < 1 || tile > total || src.px == x.s.px) goto invalid;
            int sy = (tile - 1) / across;
            gfx_blit(&x.s, &x.c, &src, (tile - 1 - sy * across) * tw, sy * th, tw, th, TRANS_NONE,
                     px, dy);
        }
    }
    return NATIVE_OK;
invalid:
    vm_throw_new(t, "java/lang/IllegalArgumentException", "invalid tile layer");
    return NATIVE_OK;
}

/* copyArea0(int sx, int sy, int w, int h, int dx, int dy): untranslated
 * absolute source, translated destination handled in Java. */
static int G_copyArea0(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    int sx = A(1) + x.tx, sy = A(2) + x.ty, w = A(3), h = A(4);
    if (sx < 0 || sy < 0 || w < 0 || h < 0 || sx + w > x.s.w || sy + h > x.s.h) {
        vm_throw_new(t, "java/lang/IllegalArgumentException", "copyArea out of bounds");
        return NATIVE_OK;
    }
    gfx_blit(&x.s, &x.c, &x.s, sx, sy, w, h, TRANS_NONE, A(5) + x.tx, A(6) + x.ty);
    return NATIVE_OK;
}

/* Nokia DirectGraphics: walk the clipped destination in display order.
 * The source stride may be negative; never materialize a rotated image. */
static int draw_block(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    Object *ints = args[1].ref, *pixels = ints ? ints : args[2].ref;
    int off = A(3), scan = A(4), w = A(7), h = A(8), tr = A(9), format = A(10);
    bool alpha = A(11) != 0, swap = (tr & 4) != 0;
    if (!pixels || w <= 0 || h <= 0) return NATIVE_OK;
    int64_t end = off + (int64_t)(h - 1) * scan;
    if (off < 0 || end < 0 || off > ARRAY_LEN(pixels) - w || end > ARRAY_LEN(pixels) - w) {
        vm_throw_new(t, "java/lang/ArrayIndexOutOfBoundsException", NULL);
        return NATIVE_OK;
    }
    int64_t left = (int64_t)A(5) + x.tx, top = (int64_t)A(6) + x.ty;
    int64_t right = left + (swap ? h : w), bottom = top + (swap ? w : h);
    if (left >= x.c.x2 || top >= x.c.y2 || right <= x.c.x1 || bottom <= x.c.y1) return NATIVE_OK;
    int x1 = left < x.c.x1 ? x.c.x1 : (int)left;
    int y1 = top < x.c.y1 ? x.c.y1 : (int)top;
    int x2 = right > x.c.x2 ? x.c.x2 : (int)right;
    int y2 = bottom > x.c.y2 ? x.c.y2 : (int)bottom;
    int dx = (int)(x1 - left), dy = (int)(y1 - top);
    int u = swap ? dy : dx, v = swap ? dx : dy;
    if (tr & 2) u = w - 1 - u;
    if (tr & 1) v = h - 1 - v;
    unsigned du = (tr & 2) ? -1u : 1u, dv = (tr & 1) ? 0u - scan : (unsigned)scan;
    unsigned row = off + v * scan + u, step = swap ? dv : du;
    for (int y = y1; y < y2; y++, row += swap ? du : dv) {
        uint16_t *out = x.s.px + y * x.s.w + x1;
        unsigned i = row;
        for (int col = x1; col < x2; col++, i += step, out++) {
            unsigned a = 255;
            uint16_t color;
            if (ints) {
                uint32_t p = ARRAY_DATA(pixels, uint32_t)[i];
                if (alpha) a = p >> 24;
                color = gfx_pack(p);
            } else {
                unsigned p = ARRAY_DATA(pixels, uint16_t)[i];
                if (format == 4444 || format == 444) {
                    if (alpha) a = (p >> 12) * 17;
                    color = gfx_pack(((p & 0xf00) << 8 | (p & 0xf0) << 4 | (p & 15)) * 17);
                } else {
                    if (alpha && !(p & 0x8000)) continue;
                    if (format == 565) p = ((p >> 1) & 0x7fe0) | (p & 31);
                    color = gfx_channels((p >> 10) & 31, (p >> 5) & 31, p & 31);
                }
            }
            if (a == 255)
                *out = color;
            else if (a)
                *out = gfx_blend(*out, color, a);
        }
    }
    return NATIVE_OK;
}

/* drawRGB0(int[] rgb, int offset, int scan, int x, int y, int w, int h,
 *          boolean alpha) */
static int G_drawRGB0(Thread *t, Slot *args, Slot *ret)
{
    G_BEGIN();
    Object *rgb = args[1].ref;
    int     off = A(2), scan = A(3), w = A(6), h = A(7);
    if (!rgb) {
        NPE(t);
        return NATIVE_OK;
    }
    if (w <= 0 || h <= 0)
        return NATIVE_OK;
    int64_t first = (int64_t)off + (scan < 0 ? (int64_t)(h - 1) * scan : 0);
    int64_t last = (int64_t)off + (scan < 0 ? 0 : (int64_t)(h - 1) * scan) + w - 1;
    if (first < 0 || last >= ARRAY_LEN(rgb)) {
        vm_throw_new(t, "java/lang/ArrayIndexOutOfBoundsException", NULL);
        return NATIVE_OK;
    }
    gfx_draw_rgb(&x.s, &x.c, ARRAY_DATA(rgb, int32_t), off, scan, A(4) + x.tx, A(5) + x.ty,
                 w, h, A(8) != 0);
    return NATIVE_OK;
}

/* ------------------------------------------------------------------------ */
/* Image                                                                    */

static bool alloc_pixels(Thread *t, Object *img, int w, int h, bool alpha)
{
    init_fields();
    Array *px = vm_new_prim_array(t, 'S', w * h);
    if (!px)
        return false;
    SET_REF(img, F.img_pixels, (Object *)px);
    SET_INT(img, F.img_width, w);
    SET_INT(img, F.img_height, h);
    SET_REF(img, F.img_alpha, NULL);
    if (alpha) {
        Array *al = vm_new_prim_array(t, 'B', w * h);
        if (!al)
            return false;
        SET_REF(img, F.img_alpha, (Object *)al);
    }
    return true;
}

typedef struct {
    uint16_t *px;
    uint8_t  *alpha;
    int       w, h, src_w, src_h;
    bool      translucent;
} DecodeCtx;

static void png_row(void *vctx, int y, int x0, int step, const uint32_t *argb, int n)
{
    DecodeCtx *d = vctx;
    /* Expand source pixels into disjoint destination spans, including Adam7 passes. */
    int top = y, bottom = y + 1;
    if (d->h != d->src_h) {
        top = (y * d->h + d->src_h - 1) / d->src_h;
        bottom = ((y + 1) * d->h + d->src_h - 1) / d->src_h;
    }
    for (int i = 0; i < n; i++) {
        int x = x0 + i * step, left = x, right = x + 1;
        if (d->w != d->src_w) {
            left = (x * d->w + d->src_w - 1) / d->src_w;
            right = ((x + 1) * d->w + d->src_w - 1) / d->src_w;
        }
        uint32_t p = argb[i];
        for (int dy = top; dy < bottom; dy++)
            for (int dx = left; dx < right; dx++) {
                int idx = dy * d->w + dx;
                d->px[idx] = gfx_pack(p);
                if (d->alpha) {
                    d->alpha[idx] = (uint8_t)(p >> 24);
                    if ((p >> 24) != 255)
                        d->translucent = true;
                }
            }
    }
}

/* static boolean decode(Image img, byte[] data, int off, int len) */
static int Image_decode(Thread *t, Slot *args, Slot *ret)
{
    Object *img = args[0].ref, *data = args[1].ref;
    int     off = A(2), len = A(3);
    if (!data) {
        NPE(t);
        return NATIVE_OK;
    }
    if (off < 0 || len < 0 || off > ARRAY_LEN(data) - len) {
        vm_throw_new(t, "java/lang/ArrayIndexOutOfBoundsException", NULL);
        return NATIVE_OK;
    }
    const uint8_t *bytes = ARRAY_DATA(data, uint8_t) + off;
    PngInfo        info;
    if (!png_info(bytes, (uint32_t)len, &info))
        return NATIVE_OK;
    int scale = 100;
#ifdef NJ_3DS
    scale = ctr_image_scale();
#endif
    int w = (info.width * scale + 50) / 100;
    int h = (info.height * scale + 50) / 100;
    if (!alloc_pixels(t, img, w, h, info.has_alpha))
        return NATIVE_OK;
    DecodeCtx d;
    d.px = ARRAY_DATA(GET_REF(img, F.img_pixels), uint16_t);
    d.alpha = info.has_alpha ? ARRAY_DATA(GET_REF(img, F.img_alpha), uint8_t) : NULL;
    d.w = w;
    d.h = h;
    d.src_w = info.width;
    d.src_h = info.height;
    d.translucent = false;
    if (!png_decode(bytes, (uint32_t)len, png_row, &d))
        return NATIVE_OK;
    if (info.has_alpha && !d.translucent)
        SET_REF(img, F.img_alpha, NULL);   /* tRNS present but unused */
    ret->i = 1;
    return NATIVE_OK;
}

/* static void initRGB(Image img, int[] rgb, int w, int h, boolean alpha) */
static int Image_initRGB(Thread *t, Slot *args, Slot *ret)
{
    Object *img = args[0].ref, *rgb = args[1].ref;
    int     w = A(2), h = A(3);
    bool    alpha = A(4) != 0;
    if (!rgb) {
        NPE(t);
        return NATIVE_OK;
    }
    if ((int64_t)w * h > ARRAY_LEN(rgb)) {
        vm_throw_new(t, "java/lang/ArrayIndexOutOfBoundsException", NULL);
        return NATIVE_OK;
    }
    const int32_t *src = ARRAY_DATA(rgb, int32_t);
    /* A request to honor alpha needn't allocate a mask or force every
     * later blit through the masked path when the image is fully opaque. */
    if (alpha) {
        int i = 0;
        while (i < w * h && (uint32_t)src[i] >= 0xff000000u) i++;
        alpha = i != w * h;
    }
    if (!alloc_pixels(t, img, w, h, alpha))
        return NATIVE_OK;
    uint16_t      *px = ARRAY_DATA(GET_REF(img, F.img_pixels), uint16_t);
    uint8_t       *al = alpha ? ARRAY_DATA(GET_REF(img, F.img_alpha), uint8_t) : NULL;
    for (int i = 0; i < w * h; i++) {
        px[i] = gfx_pack((uint32_t)src[i]);
        if (al)
            al[i] = (uint8_t)((uint32_t)src[i] >> 24);
    }
    return NATIVE_OK;
}

/* static void initBlank(Image img, int w, int h): white, opaque */
static int Image_initBlank(Thread *t, Slot *args, Slot *ret)
{
    Object *img = args[0].ref;
    if (!alloc_pixels(t, img, A(1), A(2), false))
        return NATIVE_OK;
    uint16_t *px = ARRAY_DATA(GET_REF(img, F.img_pixels), uint16_t);
    for (int i = 0; i < A(1) * A(2); i++)
        px[i] = 0xFFFF;
    return NATIVE_OK;
}

/* static void initRegion(Image dst, Image src, int x, int y, int w, int h,
 *                        int transform) */
static int Image_initRegion(Thread *t, Slot *args, Slot *ret)
{
    Object *dst = args[0].ref, *srcimg = args[1].ref;
    int     x = A(2), y = A(3), w = A(4), h = A(5), tr = A(6);
    init_fields();
    bool    has_alpha = GET_REF(srcimg, F.img_alpha) != NULL;
    int     dw = tr >= 4 ? h : w, dh = tr >= 4 ? w : h;
    if (!alloc_pixels(t, dst, dw, dh, has_alpha))
        return NATIVE_OK;
    Surface src, out;
    image_surface(srcimg, &src);
    image_surface(dst, &out);
    Clip all = {0, 0, dw, dh};
    /* Copy without blending: alpha is carried over separately. */
    Surface opaque = src;
    opaque.alpha = NULL;
    gfx_blit(&out, &all, &opaque, x, y, w, h, tr, 0, 0);
    if (has_alpha) {
        /* Transform just the selected mask, without expanding the whole
         * atlas and the result to temporary 16-bit surfaces. */
        uint8_t *al = ARRAY_DATA(GET_REF(dst, F.img_alpha), uint8_t);
        int start = (y + ((tr & 1) ? h - 1 : 0)) * src.w + x + ((tr & 2) ? w - 1 : 0);
        int u = (tr & 2) ? -1 : 1, v = (tr & 1) ? -src.w : src.w;
        int step = tr >= 4 ? v : u, pitch = tr >= 4 ? u : v;
        unsigned mask = 255;
        for (int j = 0; j < dh; j++) {
            int k = start + j * pitch;
            for (int i = 0; i < dw; i++, k += step) {
                uint8_t a = src.alpha[k];
                *al++ = a;
                mask &= a;
            }
        }
        if (mask == 255) SET_REF(dst, F.img_alpha, NULL);
    }
    return NATIVE_OK;
}

/* getRGB(int[] out, int offset, int scan, int x, int y, int w, int h) */
static int Image_getRGB(Thread *t, Slot *args, Slot *ret)
{
    init_fields();
    Object *img = args[0].ref, *out = args[1].ref;
    int     off = A(2), scan = A(3), x = A(4), y = A(5), w = A(6), h = A(7);
    if (!out) {
        NPE(t);
        return NATIVE_OK;
    }
    Surface s;
    image_surface(img, &s);
    if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > s.w || y + h > s.h) {
        vm_throw_new(t, "java/lang/IllegalArgumentException", "area exceeds image bounds");
        return NATIVE_OK;
    }
    if (w == 0 || h == 0)
        return NATIVE_OK;
    if ((scan >= 0 && scan < w) || (scan < 0 && -scan < w)) {
        vm_throw_new(t, "java/lang/IllegalArgumentException", "scanlength");
        return NATIVE_OK;
    }
    int64_t first = (int64_t)off + (scan < 0 ? (int64_t)(h - 1) * scan : 0);
    int64_t last = (int64_t)off + (scan < 0 ? 0 : (int64_t)(h - 1) * scan) + w - 1;
    if (off < 0 || first < 0 || last >= ARRAY_LEN(out)) {
        vm_throw_new(t, "java/lang/ArrayIndexOutOfBoundsException", NULL);
        return NATIVE_OK;
    }
    int32_t *o = ARRAY_DATA(out, int32_t);
    for (int yy = 0; yy < h; yy++) {
        for (int xx = 0; xx < w; xx++) {
            int      si = (y + yy) * s.w + x + xx;
            uint32_t a = s.alpha ? s.alpha[si] : 255;
            o[off + yy * scan + xx] = (int32_t)((a << 24) | gfx_unpack(s.px[si]));
        }
    }
    return NATIVE_OK;
}

/* ------------------------------------------------------------------------ */
/* Font                                                                     */

static int Font_charWidth0(Thread *t, Slot *args, Slot *ret)
{
    ret->i = font_char_width(A(0), A(1), A(2));
    return NATIVE_OK;
}

static int Font_stringWidth0(Thread *t, Slot *args, Slot *ret)
{
    Object *s = args[2].ref;
    ret->i = font_chars_width(A(0), A(1), str_chars(s) + A(3), A(4));
    return NATIVE_OK;
}

static int Font_charsWidth0(Thread *t, Slot *args, Slot *ret)
{
    Object *c = args[2].ref;
    ret->i = font_chars_width(A(0), A(1), ARRAY_DATA(c, uint16_t) + A(3), A(4));
    return NATIVE_OK;
}

static int Font_height0(Thread *t, Slot *args, Slot *ret)
{
    ret->i = font_height(A(0));
    return NATIVE_OK;
}

static int Font_baseline0(Thread *t, Slot *args, Slot *ret)
{
    ret->i = font_baseline(A(0));
    return NATIVE_OK;
}

/* ------------------------------------------------------------------------ */
/* nanojava.Screen                                                          */

static int Screen_width(Thread *t, Slot *args, Slot *ret)
{
    int w, h;
    pal_screen_size(&w, &h);
    ret->i = w;
    return NATIVE_OK;
}

static int Screen_height(Thread *t, Slot *args, Slot *ret)
{
    int w, h;
    pal_screen_size(&w, &h);
    ret->i = h;
    return NATIVE_OK;
}

/* static void present(Image img) */
static int Screen_present(Thread *t, Slot *args, Slot *ret)
{
    init_fields();
    Surface s;
    if (!args[0].ref) {
        NPE(t);
        return NATIVE_OK;
    }
    image_surface(args[0].ref, &s);
    pal_present(s.px, s.w, s.h);
    /* Native drawing doesn't consume the bytecode budget. A repaint loop
     * can otherwise present dozens of frames between input polls. */
    return NATIVE_YIELD;
}

/* static void softLabels(String left, String right) */
static int Screen_softLabels(Thread *t, Slot *args, Slot *ret)
{
    char l[32], r[32];
    pal_soft_labels(args[0].ref ? str_to_utf8(args[0].ref, l, sizeof l) : NULL,
                    args[1].ref ? str_to_utf8(args[1].ref, r, sizeof r) : NULL);
    return NATIVE_OK;
}

static uint32_t adler32_bytes(const uint8_t *p, int length)
{
    uint32_t a=1, b=0;
    while (length>0) {
        int n=length>4096 ? 4096 : length;
        length-=n;
        while (n--) { a+=*p++; b+=a; }
        a%=65521;
        b%=65521;
    }
    return (b<<16)|a;
}

static int M3G_section(Thread *t, Slot *args, Slot *ret)
{
    Object *file=args[0].ref, *output=args[3].ref;
    int start=A(1), length=A(2);
    ret->i=0;
    if (!file || start<0 || length<13 || start>ARRAY_LEN(file)-length) return NATIVE_OK;
    const uint8_t *p=ARRAY_DATA(file,uint8_t)+start, *sum=p+length-4;
    uint32_t expected=sum[0] | (sum[1]<<8) | (sum[2]<<16) | ((uint32_t)sum[3]<<24);
    if (adler32_bytes(p,length-4)!=expected) return NATIVE_OK;
    if (output) {
        if (length<19 || output==file) return NATIVE_OK;
        int n=ARRAY_LEN(output);
        uint8_t *dest=ARRAY_DATA(output,uint8_t);
        if (nj_zlib_inflate(dest,n,p+9,length-17)!=n) return NATIVE_OK;
        uint32_t zsum=((uint32_t)sum[-4]<<24) | (sum[-3]<<16) | (sum[-2]<<8) | sum[-1];
        if (adler32_bytes(dest,n)!=zsum) return NATIVE_OK;
    }
    ret->i=1;
    return NATIVE_OK;
}

static int M3G_multiply(Thread *t, Slot *args, Slot *ret)
{
    Object *left = args[0].ref, *right = args[1].ref;
    if (!left || !right) { NPE(t); return NATIVE_OK; }
    if (ARRAY_LEN(left) < 16 || ARRAY_LEN(right) < 16)
        vm_throw_new(t, "java/lang/IllegalArgumentException", "short matrix");
    else
        gfx_multiply(ARRAY_DATA(left, float), ARRAY_DATA(right, float));
    return NATIVE_OK;
}

static int M3G_inverse(Thread *t, Slot *args, Slot *ret)
{
    Object *matrix = args[0].ref;
    if (!matrix) { NPE(t); return NATIVE_OK; }
    if (ARRAY_LEN(matrix) < 16)
        vm_throw_new(t, "java/lang/IllegalArgumentException", "short matrix");
    else if (!gfx_inverse(ARRAY_DATA(matrix, float)))
        vm_throw_new(t, "java/lang/ArithmeticException", NULL);
    return NATIVE_OK;
}

static int M3G_transform(Thread *t, Slot *args, Slot *ret)
{
    for (int i=0;i<8;i++) if (!args[i].ref) goto invalid;
    if (ARRAY_LEN(args[1].ref)<10) goto invalid;
    const int32_t *style=ARRAY_DATA(args[1].ref,int32_t);
    int n=style[9], color=style[1], uv=style[2];
    if (n<1 || n>65535 || (color && color!=3 && color!=4) || (uv && uv!=2 && uv!=3) ||
        style[3]<-1 || style[3]>8 || ARRAY_LEN(args[0].ref)<n*MESH_STRIDE ||
        ARRAY_LEN(args[6].ref)<16*style[3] || ARRAY_LEN(args[7].ref)<3*n) goto invalid;
    for (int i=2;i<=5;i++) if (ARRAY_LEN(args[i].ref)<16) goto invalid;
    Object *c=args[8].ref, *u=args[9].ref, *a=args[10].ref;
    if ((color && (!c || ARRAY_LEN(c)<n*color)) || (uv && (!u || ARRAY_LEN(u)<n*uv)) ||
        (a && ARRAY_LEN(a)<3*n)) goto invalid;
    gfx_vertices(ARRAY_DATA(args[0].ref,float),style,ARRAY_DATA(args[2].ref,float),
                 ARRAY_DATA(args[3].ref,float),ARRAY_DATA(args[4].ref,float),
                 ARRAY_DATA(args[5].ref,float),ARRAY_DATA(args[6].ref,float),
                 ARRAY_DATA(args[7].ref,int16_t),color ? ARRAY_DATA(c,int16_t) : NULL,
                 uv ? ARRAY_DATA(u,int16_t) : NULL,a ? ARRAY_DATA(a,int16_t) : NULL);
    return NATIVE_OK;
invalid:
    vm_throw_new(t,"java/lang/IllegalArgumentException","invalid vertex data");
    return NATIVE_OK;
}

static int M3G_raster(Thread *t, Slot *args, Slot *ret)
{
    Object *vp=args[1].ref, *v=args[2].ref, *ib=args[3].ref;
    Object *depth=args[4].ref, *tex=args[5].ref;
    if (!args[0].ref || !vp || !v || !ib) { NPE(t); return NATIVE_OK; }
    G_BEGIN();
    int view[15];
    if (ARRAY_LEN(vp) < 15 || ARRAY_LEN(ib)%3 || !args[6].ref || ARRAY_LEN(args[6].ref)<9)
        goto invalid;
    memcpy(view, ARRAY_DATA(vp,int32_t), sizeof view);
    view[0] += (unsigned)x.tx;
    view[1] += (unsigned)x.ty;
    if (view[2]<1 || view[2]>640 || view[3]<1 || view[3]>640 ||
        (unsigned)view[11]>65534 || (unsigned)view[12]>65534 ||
        (depth && ARRAY_LEN(depth)<view[2]*view[3]) ||
        (tex && (view[4]<1 || view[4]>1024 || view[5]<1 || view[5]>1024 ||
                 ARRAY_LEN(tex)<view[4]*view[5]))) goto invalid;
    if (view[0]>=x.s.w || view[1]>=x.s.h || view[0]<=-view[2] || view[1]<=-view[3])
        return NATIVE_OK;
    int32_t *idx=ARRAY_DATA(ib,int32_t);
    for (int i=0;i<ARRAY_LEN(ib);i++)
        if ((unsigned)idx[i]>=(unsigned)ARRAY_LEN(v)/MESH_STRIDE) goto invalid;
    gfx_mesh(&x.s,&x.c,view,ARRAY_DATA(v,float),idx,ARRAY_LEN(ib),
             depth ? ARRAY_DATA(depth,uint16_t) : NULL,tex ? ARRAY_DATA(tex,uint32_t) : NULL,
             ARRAY_DATA(args[6].ref,float));
    return NATIVE_OK;
invalid:
    vm_throw_new(t,"java/lang/IllegalArgumentException","invalid mesh");
    return NATIVE_OK;
}

#define G "javax/microedition/lcdui/Graphics"
#define IMG "javax/microedition/lcdui/Image"
#define FONT "javax/microedition/lcdui/Font"

static const NativeEntry lcdui_natives[] = {
    {"javax/microedition/m3g/Transform", "multiply", "([F[F)V", M3G_multiply},
    {"javax/microedition/m3g/Transform", "inverse", "([F)V", M3G_inverse},
    {"com/nokia/mid/ui/DirectGraphicsImpl", "drawBlock", "(L" G ";[I[SIIIIIIIIZ)V", draw_block},
    {"javax/microedition/lcdui/game/Sprite", "overlap",
     "(L" IMG ";IIIIIIL" IMG ";IIIIIIII)Z", sprite_overlap},
    {"javax/microedition/lcdui/game/TiledLayer", "paintTiles",
     "(Ljavax/microedition/lcdui/Graphics;Ljavax/microedition/lcdui/Image;[I[IIIIII)V", paint_tiles},
    {"javax/microedition/m3g/Loader", "section", "([BII[B)Z", M3G_section},
    {"javax/microedition/m3g/Graphics3D", "transform", "([F[I[F[F[F[F[F[S[S[S[S)V", M3G_transform},
    {"javax/microedition/m3g/Graphics3D", "raster", "(Ljavax/microedition/lcdui/Graphics;[I[F[I[S[I[F)V", M3G_raster},
    {G, "setColor", "(I)V", G_setColor},
    {G, "setClip", "(IIII)V", G_setClip},
    {G, "clipRect", "(IIII)V", G_clipRect},
    {G, "fillRect", NULL, G_fillRect},
    {G, "drawRect", NULL, G_drawRect},
    {G, "drawLine", NULL, G_drawLine},
    {G, "drawRoundRect", NULL, G_drawRoundRect},
    {G, "fillRoundRect", NULL, G_fillRoundRect},
    {G, "drawArc", NULL, G_drawArc},
    {G, "fillArc", NULL, G_fillArc},
    {G, "fillTriangle", NULL, G_fillTriangle},
    {G, "drawString0", NULL, G_drawString0},
    {G, "drawChars0", NULL, G_drawChars0},
    {G, "drawRegion", "(Ljavax/microedition/lcdui/Image;IIIIIIII)V", G_drawRegion},
    {G, "drawImage", "(Ljavax/microedition/lcdui/Image;III)V", G_drawImage},
    {G, "copyArea0", NULL, G_copyArea0},
    {G, "drawRGB0", NULL, G_drawRGB0},
    {IMG, "decode", NULL, Image_decode},
    {IMG, "initRGB", NULL, Image_initRGB},
    {IMG, "initBlank", NULL, Image_initBlank},
    {IMG, "initRegion", NULL, Image_initRegion},
    {IMG, "getRGB", NULL, Image_getRGB},
    {FONT, "charWidth0", NULL, Font_charWidth0},
    {FONT, "stringWidth0", NULL, Font_stringWidth0},
    {FONT, "charsWidth0", NULL, Font_charsWidth0},
    {FONT, "height0", NULL, Font_height0},
    {FONT, "baseline0", NULL, Font_baseline0},
    {"nanojava/Screen", "width", NULL, Screen_width},
    {"nanojava/Screen", "height", NULL, Screen_height},
    {"nanojava/Screen", "present", NULL, Screen_present},
    {"nanojava/Screen", "softLabels", NULL, Screen_softLabels},
    {NULL, NULL, NULL, NULL}
};

/* These primitives only read Java objects and draw into existing storage.
 * Field discovery and null targets need an ordinary frame for exceptions. */
static bool draw_leaf(Method *target, Slot *args)
{
    NativeFn fn = target->native;
    if (!(fn == G_fillTriangle && target->arg_slots == 7) &&
        !((fn == G_fillRect || fn == G_drawLine) && target->arg_slots == 5))
        return false;
    if (!fields_ready || !GET_REF(args[0].ref, F.g_target)) return false;
    fn(NULL, args, NULL);
    return true;
}

void midp_lcdui_init(void)
{
    fields_ready = false;
    vm.try_leaf = draw_leaf;
    native_register(lcdui_natives);
}
