/* Recognize fixed-point sampling loops at their back edge. Only decode
 * bytecode: no game names, array pointers or data are cached. */
typedef struct {
    const uint8_t *site;
    uint8_t count, limit, dst, index, src, palette, pos, step, shift;
    int8_t stride;
    bool indexed, valid;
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

static bool scan_decode(ScanLoop *loop, const uint8_t *p, const uint8_t *end, int locals)
{
    /* --count >= limit, followed by a direct or palette-indexed int store.
     * The shortest possible tail is checked before each variable part. */
    if (end - p < 21 || p[0] != 0x84 || p[2] != 0xff) return false;
    int count = p[1];
    p += 3;
    if (scan_local(&p, 0x15, 0x1a) != count) return false;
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
    int n = second < 0 ? 7 : 8;
    for (int i = 0; i < n; i++) {
        if ((unsigned)slots[i] >= (unsigned)locals) return false;
        for (int j = 0; j < i; j++)
            if (slots[i] == slots[j]) return false;
    }
    loop->count = count; loop->limit = limit;
    loop->dst = dst; loop->index = index; loop->stride = stride;
    loop->pos = pos; loop->step = step; loop->shift = shift;
    loop->indexed = second >= 0;
    loop->src = second >= 0 ? second : first;
    loop->palette = first;
    return true;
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
    jint count = lv[l->count].i, limit = lv[l->limit].i;
    uint32_t pos = lv[l->pos].i, step = lv[l->step].i, index = lv[l->index].i;
    /* Stop before any failing iteration: the ordinary interpreter handles
     * its side effects, fault PC and exception. Charge one back edge per
     * completed iteration, leaving the exit condition to Java. */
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
    lv[l->index].i = (jint)index;
    lv[l->pos].i = (jint)pos;
    lv[l->count].i = count;
    return budget;
}
