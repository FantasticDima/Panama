/* Recognize fixed-point sampling loops. Only decode
 * bytecode: no game names, array pointers or data are cached. */
typedef struct {
    const uint8_t *site;
    uint8_t count, limit, dst, index, src, palette, pos, step, shift;
    int8_t stride;
    bool indexed, reverse, valid;
} ScanLoop;

static ScanLoop scan_cache[128];

/* Accept either short or indexed Java local instructions. */
static int scan_local(const uint8_t **cursor, int op, int compact)
{
    const uint8_t *p = *cursor;
    if (*p == op) {
        *cursor += 2;
        return p[1];
    }
    if ((unsigned)(*p - compact) < 4) {
        (*cursor)++;
        return *p - compact;
    }
    return -1;
}

static bool scan_slots(const int *slots, int n, int locals)
{
    for (int i = 0; i < n; i++) {
        if ((unsigned)slots[i] >= (unsigned)locals) return false;
        for (int j = 0; j < i; j++)
            if (slots[i] == slots[j]) return false;
    }
    return true;
}

/* Clear a column in either direction: while (count >= 0) {
 * dst[index] = 0; index += stride; count--; }. */
static bool clear_column(const uint8_t *p, size_t n, unsigned locals)
{
    if (n < 22 || memcmp(p+2, "\x9b\x00\x14\x2a\x15", 5) ||
        memcmp(p+8, "\x03\x4f\x15", 3) || p[11] != p[7] ||
        p[12] < 0x1b || p[12] > 0x1d || (p[13] != 0x60 && p[13] != 0x64) ||
        p[14] != 0x36 || p[15] != p[7] || p[16] != 0x84 || p[17] != p[1] ||
        memcmp(p+18, "\xff\xa7\xff\xed", 4)) return false;
    int slots[] = {0, p[1], p[7], p[12] - 0x1a};
    return scan_slots(slots, 4, locals);
}

static int clear_run(const uint8_t *pc, Slot *lv, int budget)
{
    Object *dst = lv[0].ref;
    if (!dst || dst->cls->elem_type != 'I') return budget;
    jint count = lv[pc[1]].i;
    uint32_t index = lv[pc[7]].i, step = lv[pc[12]-0x1a].i;
    if (pc[13] == 0x64) step = 0u - step;
    while (budget > 0 && count >= 0 && index < (unsigned)ARRAY_LEN(dst)) {
        ARRAY_DATA(dst, jint)[index] = 0;
        index += step;
        count--;
        budget--;
    }
    lv[pc[7]].i = (jint)index;
    lv[pc[1]].i = count;
    return budget;
}

/* A strided resampler reuses the last palette entry when adjacent output
 * pixels map to the same input pixel. A change of column advances the
 * source by (column - previous) * pitch. Decode local numbers, not data. */
typedef struct {
    const uint8_t *site;
    int i, limit, pos, column, previous, src_index, pitch, palette, src;
    int color, dst, dst_index, stride, step, shift;
} StretchLoop;

static StretchLoop stretch_cache[16];

static bool stretch_decode(StretchLoop *l, const uint8_t *head, const uint8_t *end, int locals)
{
    const uint8_t *p = head;
#define TAKE(op) do { if (p >= end || *p++ != (op)) return false; } while (0)
#define LOCAL(op, base) (end - p >= 2 ? scan_local(&p, op, base) : -1)
#define LOAD() LOCAL(0x15, 0x1a)
#define STORE() LOCAL(0x36, 0x3b)
    /* Preparation replaces the initial indexed iload with the loop tag. */
    if (*p == 0xfe) {
        l->i = p[1];
        p += 2;
    } else l->i = LOAD();
    l->limit = LOAD();
    TAKE(0xa2);
    if (end - p < 2 || S2(p) != end + 4 - p) return false;
    p += 2;
    l->pos = LOAD();
    TAKE(0x10);
    if (p == end) return false;
    l->shift = *p++ & 31;
    TAKE(0x7a);
    l->column = STORE();
    l->previous = LOAD();
    if (LOAD() != l->column) return false;
    TAKE(0x9f);
    if (end - p < 2) return false;
    const uint8_t *branch = p - 1;
    p += 2;
    l->src_index = LOAD();
    if (LOAD() != l->column || LOAD() != l->previous) return false;
    TAKE(0x64);
    l->pitch = LOAD();
    TAKE(0x68); TAKE(0x60);
    if (STORE() != l->src_index) return false;
    l->palette = LOCAL(0x19, 0x2a);
    l->src = LOCAL(0x19, 0x2a);
    if (LOAD() != l->src_index) return false;
    TAKE(0x33); TAKE(0x11); TAKE(0); TAKE(255); TAKE(0x7e); TAKE(0x2e);
    l->color = STORE();
    if (LOAD() != l->column || STORE() != l->previous || S2(branch + 1) != p - branch)
        return false;
    l->dst = LOCAL(0x19, 0x2a);
    l->dst_index = LOAD();
    if (LOAD() != l->color) return false;
    TAKE(0x4f);
    if (LOAD() != l->dst_index) return false;
    l->stride = LOAD();
    TAKE(0x60);
    if (STORE() != l->dst_index || LOAD() != l->pos) return false;
    l->step = LOAD();
    TAKE(0x60);
    if (STORE() != l->pos) return false;
    TAKE(0x84); TAKE(l->i); TAKE(1);
#undef STORE
#undef LOAD
#undef LOCAL
#undef TAKE
    int slots[] = {l->i, l->limit, l->pos, l->column, l->previous, l->src_index,
                   l->pitch, l->palette, l->src, l->color, l->dst, l->dst_index,
                   l->stride, l->step};
    return p == end && scan_slots(slots, sizeof slots / sizeof *slots, locals);
}

#if defined(__GNUC__)
__attribute__((noinline))
#endif
static int stretch_run(const uint8_t *head, const uint8_t *end, Slot *lv, int locals, int budget)
{
    StretchLoop *l = &stretch_cache[((uintptr_t)end >> 2) & 15];
    if (l->site != end) {
        l->site = NULL;
        if (!stretch_decode(l, head, end, locals)) return budget;
        l->site = end;
    }
    Object *dst = lv[l->dst].ref, *src = lv[l->src].ref, *pal = lv[l->palette].ref;
    if (!dst || !src || !pal || dst->cls->elem_type != 'I' ||
        src->cls->elem_type != 'B' || pal->cls->elem_type != 'I') return budget;
    jint i = lv[l->i].i, limit = lv[l->limit].i;
    uint32_t pos = lv[l->pos].i, step = lv[l->step].i, prev = lv[l->previous].i;
    uint32_t in = lv[l->src_index].i, pitch = lv[l->pitch].i;
    uint32_t out = lv[l->dst_index].i, stride = lv[l->stride].i;
    jint color = lv[l->color].i;
    int left = budget;
    while (left && i < limit && out < (unsigned)ARRAY_LEN(dst)) {
        uint32_t col = (jint)pos >> l->shift;
        if (prev != col) {
            uint32_t next = in + (col - prev) * pitch;
            if (next >= (unsigned)ARRAY_LEN(src)) break;
            unsigned idx = ARRAY_DATA(src, uint8_t)[next];
            if (idx >= (unsigned)ARRAY_LEN(pal)) break;
            color = ARRAY_DATA(pal, jint)[idx];
            in = next;
            prev = col;
        }
        ARRAY_DATA(dst, jint)[out] = color;
        out += stride;
        pos += step;
        i++;
        left--;
    }
    if (left != budget) {
        lv[l->i].i = i;
        lv[l->pos].i = pos;
        lv[l->column].i = lv[l->previous].i = prev;
        lv[l->src_index].i = in;
        lv[l->dst_index].i = out;
        lv[l->color].i = color;
    }
    return left;
}

/* while (--count >= 0) output[index++] = palette[input[pos++] & 255];
 * output is a static field. Match the back edge, not the exit target: the
 * compiler may place another branch of the decoder between them. */
typedef struct {
    int count, index, palette, src, pos;
    uint16_t field;
} PaletteLoop;

static unsigned palette_loop(PaletteLoop *l, const uint8_t *head, size_t n, int locals,
                             bool prepared)
{
    if (n < 30 || head[0] != 0x84 || head[2] != 0xff) return 0;
    const uint8_t *p = head + 3;
    l->count = scan_local(&p, 0x15, 0x1a);
    if (l->count != head[1] || p[0] != 0x9b ||
        (p[3] != 0xb2 && !(prepared && p[3] == 0xd1))) return 0;
    const uint8_t *exit = p;
    l->field = prepared ? cp_index(p + 4) : U2(p + 4);
    p += 6;
    l->index = scan_local(&p, 0x15, 0x1a);
    if (p[0] != 0x84 || p[1] != l->index || p[2] != 1) return 0;
    p += 3;
    l->palette = scan_local(&p, 0x19, 0x2a);
    l->src = scan_local(&p, 0x19, 0x2a);
    l->pos = scan_local(&p, 0x15, 0x1a);
    if ((size_t)(p - head) + 13 > n || p[0] != 0x84 || p[1] != l->pos || p[2] != 1 ||
        memcmp(p + 3, "\x33\x11\x00\xff\x7e\x2e\x4f", 7)) return 0;
    p += 10;
    if (S2(exit + 1) < p + 3 - exit || S2(p + 1) != head - p) return 0;
    int slots[] = {l->count, l->index, l->palette, l->src, l->pos};
    return scan_slots(slots, 5, locals) ? (unsigned)(p - head) : 0;
}

static int palette_run(const uint8_t *head, const uint8_t *end, Slot *lv, CPEntry *cp,
                       int locals, int budget)
{
    PaletteLoop l;
    if (palette_loop(&l, head, end + 3 - head, locals, true) != (unsigned)(end - head))
        return budget;
    CPEntry *e = &cp[l.field];
    if (e->resolved != CP_STATIC_SLOT) return budget;
    Object *dst = e->v.static_slot->ref, *pal = lv[l.palette].ref, *src = lv[l.src].ref;
    if (!dst || !src || !pal || dst->cls->elem_type != 'I' ||
        src->cls->elem_type != 'B' || pal->cls->elem_type != 'I') return budget;
    jint count = lv[l.count].i;
    unsigned index = lv[l.index].i, pos = lv[l.pos].i;
    if (count <= 0 || index >= (unsigned)ARRAY_LEN(dst) ||
        pos >= (unsigned)ARRAY_LEN(src)) return budget;
    unsigned n = count < budget ? count : budget;
    if (n > ARRAY_LEN(dst) - index) n = ARRAY_LEN(dst) - index;
    if (n > ARRAY_LEN(src) - pos) n = ARRAY_LEN(src) - pos;
    jint *out = ARRAY_DATA(dst, jint) + index;
    const uint8_t *bytes = ARRAY_DATA(src, uint8_t) + pos;
    const jint *colors = ARRAY_DATA(pal, jint);
    unsigned done = 0;
    if (ARRAY_LEN(pal) >= 256) {
        for (; done < n; done++) out[done] = colors[bytes[done]];
    } else {
        for (; done < n && bytes[done] < ARRAY_LEN(pal); done++)
            out[done] = colors[bytes[done]];
    }
    /* A failing iteration must still execute the two post-increments in Java. */
    lv[l.count].i = count - done;
    lv[l.index].i = index + done;
    lv[l.pos].i = pos + done;
    return budget - done;
}

static bool scan_decode(ScanLoop *loop, const uint8_t *p, const uint8_t *end, int locals)
{
    /* --count >= limit, followed by a direct or palette-indexed int store.
     * The shortest possible tail is checked before each variable part. */
    if (end - p < 21 || !((p[0] == 0x84 && p[2] == 0xff) ||
                          (p[0] == 0xca && p[2] == end - p))) return false;
    int count = p[1];
    p += 3;
    if (scan_local(&p, 0x15, 0x1a) != count) return false;
    /* Mirrored rows: while (--count >= 0) dst[--index] = src[pos++].
     * Keep Java's store order even when both arrays are the same. */
    if (*p == 0x9b && S2(p + 1) == end + 3 - p) {
        p += 3;
        int dst = scan_local(&p, 0x19, 0x2a);
        if (end - p < 11 || *p != 0x84 || p[2] != 0xff) return false;
        int index = p[1];
        p += 3;
        if (scan_local(&p, 0x15, 0x1a) != index) return false;
        int src = scan_local(&p, 0x19, 0x2a);
        int pos = scan_local(&p, 0x15, 0x1a);
        if (end - p != 5 || p[0] != 0x84 || p[1] != pos || p[2] != 1 ||
            p[3] != 0x2e || p[4] != 0x4f) return false;
        int slots[] = {count, dst, index, src, pos};
        if (!scan_slots(slots, 5, locals)) return false;
        loop->count = count; loop->dst = dst; loop->index = index;
        loop->src = loop->palette = src; loop->pos = pos;
        loop->stride = -1; loop->shift = 0;
        loop->indexed = false; loop->reverse = true;
        return true;
    }
    int limit = scan_local(&p, 0x15, 0x1a);
    if (*p != 0xa1 || S2(p + 1) != end + 3 - p) return false;
    p += 3;
    int dst = scan_local(&p, 0x19, 0x2a);
    if (*p != 0x84) return false;
    int index = p[1], stride = (jbyte)p[2];
    p += 3;
    if (scan_local(&p, 0x15, 0x1a) != index || end - p < 9) return false;
    int first = scan_local(&p, 0x19, 0x2a);
    int second = scan_local(&p, 0x19, 0x2a);
    int pos = scan_local(&p, 0x15, 0x1a);
    if (end - p < 8 || p[0] != 0x10 || p[2] != 0x7a) return false;
    int shift = p[1] & 31;
    p += 3;
    if (second >= 0) {
        if (end - p < 11 || p[0] != 0x33 || p[1] != 0x11 ||
            U2(p + 2) != 255 || p[4] != 0x7e) return false;
        p += 5;
    }
    if (*p++ != 0x2e || *p++ != 0x4f || scan_local(&p, 0x15, 0x1a) != pos) return false;
    int step = scan_local(&p, 0x15, 0x1a);
    if (*p++ != 0x60 || scan_local(&p, 0x36, 0x3b) != pos || p != end) return false;
    int slots[] = {count, index, pos, limit, step, dst, first, second};
    if (!scan_slots(slots, second < 0 ? 7 : 8, locals)) return false;
    loop->reverse = false;
    loop->count = count; loop->limit = limit;
    loop->dst = dst; loop->index = index; loop->stride = stride;
    loop->pos = pos; loop->step = step; loop->shift = shift;
    loop->indexed = second >= 0;
    loop->src = second >= 0 ? second : first;
    loop->palette = first;
    return true;
}

/* Keep the indexed inner loop small enough for ARM11 to hold the row,
 * palette, bounds and fixed-point increments in registers. Source and
 * destination can alias, so always read the next index after the store. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static uint32_t indexed_row(jint *out, int stride, const uint8_t *bytes,
                            const jint *colors, unsigned size, uint32_t pos,
                            uint32_t step, unsigned shift, uint32_t n)
{
    uint32_t k = 0;
    /* A constant shift folds into ARM's byte load. Check each group
     * before writing, then use the scalar path for the first bad group. */
    if (shift == 12 && stride == -1) {
        for (; n - k >= 4; k += 4) {
            unsigned a = bytes[pos >> 12], b = bytes[(pos + step) >> 12];
            unsigned c = bytes[(pos + 2*step) >> 12], d = bytes[(pos + 3*step) >> 12];
            /* OR bounds every index and is exact for power-of-two
             * palettes. Only ambiguous groups need individual checks. */
            if ((a | b | c | d) >= size &&
                (a >= size || b >= size || c >= size || d >= size)) break;
            jint *p = out - k;
            p[0] = colors[a];
            p[-1] = colors[b];
            p[-2] = colors[c];
            p[-3] = colors[d];
            pos += 4 * step;
        }
    }
    for (; k < n; k++, pos += step) {
        unsigned color = bytes[pos >> shift];
        if (color >= size) return k;
        out[(int)k * stride] = colors[color];
    }
    return n;
}

/* Keep this uncommon path out of the dispatch loop's register allocation. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static int scan_run(const uint8_t *head, const uint8_t *end, Slot *lv, int locals, int budget)
{
    ScanLoop *l = &scan_cache[((uintptr_t)end >> 2) & 127];
    if (l->site != end) {
        l->site = end;
        l->valid = scan_decode(l, head, end, locals);
    }
    if (!l->valid) return budget;
    Object *dst = lv[l->dst].ref, *src = lv[l->src].ref, *pal = lv[l->palette].ref;
    if (!dst || !src || !pal || dst->cls->elem_type != 'I' ||
        src->cls->elem_type != (l->indexed ? 'B' : 'I') ||
        pal->cls->elem_type != 'I') return budget;
    jint count = lv[l->count].i, limit = l->reverse ? 0 : lv[l->limit].i;
    uint32_t pos = lv[l->pos].i, step = l->reverse ? 1 : lv[l->step].i, index = lv[l->index].i;
    if (count <= limit || budget <= 0) return budget;
    uint32_t n = (uint32_t)count - (uint32_t)limit;
    if (n > (uint32_t)budget) n = (uint32_t)budget;
    /* A monotone run can be checked at its endpoints. Compute the last
     * position without Java wraparound; if it would wrap, use the checked
     * path below. A full byte palette covers every possible source value. */
    uint32_t first = index + l->stride;
    int64_t last = (int64_t)first + (int64_t)l->stride * (n - 1);
    int64_t end_pos = (int64_t)(jint)pos + (int64_t)(jint)step * (n - 1);
    if (first < (uint32_t)ARRAY_LEN(dst) && last >= 0 && last < ARRAY_LEN(dst) &&
        pos <= INT32_MAX && end_pos >= 0 && end_pos <= INT32_MAX &&
        (pos >> l->shift) < (uint32_t)ARRAY_LEN(src) &&
        (end_pos >> l->shift) < ARRAY_LEN(src)) {
        jint *out = ARRAY_DATA(dst, jint);
        const jint *colors = ARRAY_DATA(pal, jint);
        const uint8_t *bytes = ARRAY_DATA(src, uint8_t);
        int stride = l->stride, shift = l->shift;
        if (l->indexed && ARRAY_LEN(pal) < 256) {
            /* Small sprite palettes still benefit from validating the row
             * once. Stop before a bad color so Java sees both increments. */
            n = indexed_row(out + first, stride, bytes, colors, ARRAY_LEN(pal),
                            pos, step, shift, n);
            index += n * stride;
            pos += n * step;
        } else if (l->indexed) {
            for (uint32_t k = 0; k < n; k++, pos += step)
                out[index += stride] = colors[bytes[pos >> shift]];
        } else {
            for (uint32_t k = 0; k < n; k++, pos += step)
                out[index += stride] = colors[pos >> shift];
        }
        count -= (jint)n;
        budget -= (int)n;
    } else {
        /* Charge one back edge per completed iteration, leaving the
         * exit condition and any failing iteration to Java. */
        while (budget > 0 && count > limit) {
            uint32_t i = index + l->stride;
            uint32_t j = (jint)pos >> l->shift;
            if (i >= (uint32_t)ARRAY_LEN(dst) || j >= (uint32_t)ARRAY_LEN(src)) break;
            if (l->indexed) {
                j = ARRAY_DATA(src, uint8_t)[j];
                if (j >= (uint32_t)ARRAY_LEN(pal)) break;
            }
            ARRAY_DATA(dst, jint)[i] = ARRAY_DATA(pal, jint)[j];
            index = i;
            pos += step;
            count--;
            budget--;
        }
    }
    lv[l->index].i = (jint)index;
    lv[l->pos].i = (jint)pos;
    /* A completed row still executes --count before leaving the loop.
     * At INT_MIN the decrement wraps, so Java must continue instead. */
    if (count == limit && count != INT32_MIN) {
        lv[l->count].i = count - 1;
        return ~budget;
    }
    lv[l->count].i = count;
    return budget;
}
