/* Decode only instruction starts, never operands or switch tables. Keep
 * bytecode offsets stable and interior instructions executable so branches,
 * exception handlers and line numbers retain their original meaning. */
static inline jint scale_down(jint value, unsigned divisor)
{
    /* A signed Java division truncates toward zero, unlike a right shift. */
    return (value + (value < 0 ? (jint)divisor - 1 : 0)) >> __builtin_ctz(divisor);
}

#ifndef NJ_OPSTATS
static bool positive_power(unsigned d)
{
    return d && d < 32768 && !(d & (d - 1));
}

static bool scaled_delta(const uint8_t *p, size_t n)
{
    return n >= 12 && p[0] == 0x15 && p[2] == 0x15 && p[4] == 0x64 &&
           p[5] == 0x15 && p[7] == 0x68 && p[8] == 0x11 &&
           positive_power(U2(p + 9)) && p[11] == 0x6c;
}

static bool table_delta(const uint8_t *p, size_t n)
{
    return n >= 20 && p[0] == 0xb2 && p[3] >= 0x1a && p[3] <= 0x1d &&
           p[4] == 0x2e && !memcmp(p, p + 5, 4) &&
           !memcmp(p + 9, "\x04\x60\x2e\x64\x15", 5) &&
           p[15] == 0x68 && p[16] == 0x11 && positive_power(U2(p + 17)) &&
           p[19] == 0x6c;
}

/* Three coordinates interpolated between the same two table entries.
 * The first component's optional offsets are already on the stack. The
 * remaining two load theirs from locals. Leave all interior opcodes intact. */
static unsigned vector_delta(const uint8_t *p, size_t n, unsigned off)
{
    unsigned expr = off + 21;
    if (n < expr + 3) return 0;
    unsigned base = off == 6;
    unsigned accum = base && p[expr] == 0x60;
    unsigned store = expr + accum;
    unsigned loads = 2 * (base + accum);
    unsigned len = store + 2;
    if (n < len * 3 + loads * 2) return 0;
    if (accum && p[len + loads] == 0x74) loads++;
    if (n < len * 3 + loads * 2) return 0;
    for (unsigned i = 0; i < 3; i++) {
        const uint8_t *q = p + i * (len + loads);
        if (i && loads) {
            if (q[-(int)loads] != 0x15 || (accum && q[2-(int)loads] != 0x15) ||
                (loads == 5 && q[-1] != 0x74)) return 0;
        }
        /* Only the factor and destination local numbers may differ. */
        if (i && (memcmp(p, q, off + 14) ||
                  memcmp(p + off + 15, q + off + 15, store - off - 15))) return 0;
        if (q[store] != 0x36 || q[store+1] == p[3] - 0x1a) return 0;
    }
    return len * 3 + loads * 2;
}

/* centre +/- coordinate * scale / depth. The original operands stay in
 * place for branch targets, class initialization and divide-by-zero. */
static unsigned projection(const uint8_t *p, size_t n)
{
    if (n < 11) return 0;
    int a = p[3] == 0x15;
    if (!a && (unsigned)(p[3] - 0x1a) >= 4) return 0;
    if (p[4+a] != 0xb2 || p[7+a] != 0x68) return 0;
    int b = p[8+a] == 0x15;
    if (!b && (unsigned)(p[8+a] - 0x1a) >= 4) return 0;
    int len = 11 + a + b;
    if (n < (unsigned)len || p[len-2] != 0x6c ||
        (p[len-1] != 0x60 && p[len-1] != 0x64)) return 0;
    /* A projected point often has two consecutive assignments sharing
     * scale and depth. Retain the stores so a branch entering the second
     * expression, or resolution of a cold field, can run normally. */
    if (a <= b && n >= (unsigned)(len + 13 + 3*b) && p[len-1] == 0x60 &&
        (unsigned)(p[len] - 0x3b) < 4) {
        const uint8_t *q = p + len + 1;
        if (q[0] == 0xb2 && (b ? q[3] == 0x15 : (unsigned)(q[3]-0x1a) < 4) &&
            !memcmp(p + 4+a, q + 4+b, 6+b) && q[10+2*b] == 0x64 &&
            (b ? q[11+2*b] == 0x36 : (unsigned)(q[11]-0x3b) < 4) &&
            (b ? p[9+a] : p[8+a]-0x1a) != p[len]-0x3b) {
            return len + 13 + 3*b;
        }
    }
    return len;
}

/* Three consecutive points sharing the same two centers and scale.
 * The first pair uses compact locals, the next crosses slot 3 and the
 * last has indexed inputs. Validate every pair before combining them. */
static bool projected_triangle(const uint8_t *p, size_t n)
{
    if (n < 81) return false;
    const uint8_t *q = p + 24, *r = q + 28;
    return !memcmp(p, q, 3) && !memcmp(p, r, 3) &&
           projection(q, n - 24) == 28 && projection(r, n - 52) == 29 &&
           !memcmp(p + 4, q + 4, 3) && !memcmp(p + 4, r + 5, 3) &&
           !memcmp(p + 12, q + 13, 3) && !memcmp(p + 12, r + 14, 3);
}

/* Three short coordinates translated by a shared offset. The first
 * index uses iconst, the last bipush; the middle may use either. */
static unsigned translated_vector(const uint8_t *p, size_t n)
{
    if (n < 25 || p[7] == 0 || p[7] == p[4]) return 0;
    unsigned middle = p[9] == 0x10;
    if (n < 25 + middle) return 0;
    for (unsigned i = 1; i <= 2; i++) {
        const uint8_t *q = p + (i == 1 ? 8 : 16 + middle);
        unsigned wide = i == 2 || middle;
        if (q[0] != 0x2a || (wide ? q[1] != 0x10 || q[2] >= 128 :
                            q[1] < 3 || q[1] > 8) ||
            memcmp(q + 2 + wide, p + 2, 5) ||
            (i == 1 && (!q[7+wide] || q[7+wide] == p[4]))) return 0;
    }
    return 25 + middle;
}

/* Collapse a run of comparisons against the same local into a membership
 * test. All successes reach the byte after the final if_icmpne. The
 * original comparisons remain valid entry points for other branches. */
static unsigned membership(Method *m, const uint8_t *p, size_t n)
{
    unsigned end = 3 + U2(p+4);
    if (end < 18 || end > n || end > 255 || m->limit_map) return 0;
    unsigned mask = 0;
    for (unsigned i = 0; i < end;) {
        const uint8_t *q = p + i;
        if (end-i < 6 || q[0] != 0x15 || q[1] != p[1]) return 0;
        unsigned wide = q[2] == 0x10;
        if (end-i < 6+wide || (!wide && (unsigned)(q[2]-3) >= 6)) return 0;
        unsigned value = wide ? q[3] : q[2]-3;
        if (value >= 16) return 0;
        mask |= 1u << value;
        i += 6+wide;
        if (i == end) {
            if (p[i-3] != 0xa0) return 0;
        } else if (p[i-3] != 0x9f || U2(p+i-2) != end-i+3) return 0;
    }
    m->limit_map = (end << 16) | mask;
    return end;
}

static unsigned fuse(uint8_t *p, size_t n, Method *m)
{
    unsigned locals = m->max_locals;
    const Class *cls = m->cls;
#define FUSE(op, size) do { *p = (op); return (size); } while (0)
    if (*p == 0xb2 && n >= 5) {
        if (n >= 10 && p[3] == 0x11 && p[6] == 0x7e &&
            (p[7] == 0x99 || p[7] == 0x9a))
            FUSE(0xf1, 10);
        /* Static lookup tables: (a[i] - a[i+1]) * scale / divisor.
         * Keep both array accesses intact for the exceptional path. */
        if (p[3] >= 0x1a && p[3] <= 0x1d && p[4] == 0x2e) {
            /* a[i] - (a[i] - a[i+1]) * scale / divisor, optionally
             * adding a base already on the operand stack. */
            int base = n > 5 && p[5] == 0x60;
            int off = 5 + base;
            if (n >= (unsigned)off + 21 && !memcmp(p, p + off, 5) &&
                table_delta(p + off, n - off) && p[off+20] == 0x64) {
                unsigned len = vector_delta(p, n, off);
                if (len) FUSE(0xf0, len);
                FUSE(0xf9, off + 21);
            }
            FUSE(0xf1, 5);
        }
        if (n >= 12 && p[3] == 0x15 && p[5] == 0x32 && p[6] == 0x59 &&
            p[7] == 0x3a && p[9] == 0xc6) FUSE(0xf2, 12);
        if (n >= 6 && p[3] == 0x15 && (p[5] == 0x2e || p[5] == 0x35))
            FUSE(0xf2, 6);
        unsigned len = projection(p, n);
        /* Unlike the other compact static lookups, byte 4 is getstatic. */
        if (len == 24 && projected_triangle(p, n)) FUSE(0xf1, 81);
        if (len) FUSE(len >= 24 ? 0xf5 : 0xf4, len);
    } else if (*p == 0x15 && n >= 3) {
        if (p[2] == 0x9b && clear_column(p, n, locals)) FUSE(0xfe, 22);
        /* Keep constant comparisons short enough to beat two dispatches. */
        if (n >= 5 && (p[2] == 0x99 || p[2] == 0x9a || p[2] == 0x9b))
            FUSE(p[2] == 0x99 ? 0xd2 : 0xd3, 5);
        if (n >= 7 && p[2] >= 3 && p[2] <= 8 && p[3] == 0x7e && p[4] == 0x99)
            FUSE(0xd2, 7);
        if (n >= 8 && p[2] == 0x10 && p[4] == 0x7e && p[5] == 0x99)
            FUSE(0xd2, 8);
        if (n >= 9 && p[2] == 0x11 && p[5] == 0x7e && p[6] == 0x99)
            FUSE(0xd2, 9);
        if (p[2] == 0x32 || p[2] == 0x33 || p[2] == 0x35 || p[2] == 0x2e)
            FUSE(0xdb, 3);
        if (n >= 6 && p[2] >= 0x02 && p[2] <= 0x08 &&
            (p[3] == 0x9f || p[3] == 0xa0)) {
            unsigned len = p[3] == 0x9f ? membership(m, p, n) : 0;
            if (len) FUSE(0xff, len);
            FUSE(0xec, 6);
        }
        if (n >= 7 && p[2] == 0x10 && p[4] == 0xa2) FUSE(0xff, 7);
        if (n >= 7 && p[2] == 0x10 && (p[4] == 0x9f || p[4] == 0xa0))
            FUSE(0xfd, 7);
        if (p[2] == 0x15 && n >= 4) {
            if (n >= 7 && p[4] == 0xa2) {
                int len = S2(p + 5) + 1;
                StretchLoop loop;
                if (len >= 48 && (unsigned)len + 3 <= n && p[len] == 0xa7 &&
                    S2(p + len + 1) == -len && stretch_decode(&loop, p, p + len, locals)) {
                    p[0] = 0xfe;
                    return len + 3;
                }
            }
            if (n >= 7 && p[4] == 0xa2) FUSE(0xfc, 7);
            if (n >= 5 && (p[4] == 0x60 || p[4] == 0x64 || p[4] == 0x68)) {
                if (scaled_delta(p, n)) FUSE(0xda, 12);
                if (n >= 7 && p[5] == 0x36 && p[4] != 0x68)
                    FUSE(0xd0, 7);
                FUSE(0xcb + (p[4] - 0x60) / 4, 5);
            }
            if (n >= 8 && p[4] == 0x15 && p[6] == 0x15 && !scaled_delta(p + 4, n - 4))
                FUSE(0xef, 8);
            if (!scaled_delta(p + 2, n - 2)) FUSE(0xce, 4);
        }
        if (p[2] == 0x36 && n >= 4) {
            if (n >= 12 && p[4] == 0x15 && p[6] == 0x36 &&
                p[8] == 0x15 && p[10] == 0x36) FUSE(0xdd, 12);
            FUSE(0xcf, 4);
        }
        if (p[2] == 0x60 || p[2] == 0x64 || p[2] == 0x68)
            FUSE(0xd4 + (p[2] - 0x60) / 4, 3);
    } else if (*p == 0x1d && locals >= 5 && n >= 37 &&
               !memcmp(p+1, "\x9e\x00\x24\x15\x04\x1a\x1d\x7e\x1c\x68"
                            "\x1b\x1d\x7e\x11\x01\x00\x1c\x64\x68\x60"
                            "\x10\x08\x7a\x1d\x7e\x80\x36\x04\x1d\x10"
                            "\x08\x7a\x3e\xa7\xff\xde", 36)) {
        /* Blend masked channels, moving the mask down one byte per pass. */
        FUSE(0xea, 37);
    } else if (*p == 0x1c && n >= 6 && p[1] == 0x36 && p[3] == 0x1d && p[4] == 0x36) {
        /* Copy two parameters into working locals. */
        FUSE(0xea, 6);
    } else if (*p == 0x1b && n >= 7 && p[1] == 0x11 && p[4] == 0xa4) {
        FUSE(0xf8, 7);
    } else if (*p == 0x1b && n >= 6 && p[1] == 0x10 && (p[3] == 0xa2 || p[3] == 0xa3)) {
        FUSE(0xf8, 6);
    } else if (*p == 0x12 && n >= 3 && p[2] == 0x7e && p[1] < cls->cp_count &&
               cls->cp[p[1]].tag == CONSTANT_Integer) {
        FUSE(0xe2, 3);
    } else if (*p == 0x7e && n >= 4 && p[1] == 0x99) {
        FUSE(0xe3, 4);
    } else if (*p == 0x03 && n >= 3 && p[1] == 0x36) {
        FUSE(0xe4, 3);
    } else if (*p == 0x11 && n >= 4) {
        if (n >= 7 && p[1] < 128 && p[3] == 0x7e &&
            (p[4] == 0x99 || p[4] == 0x9a)) FUSE(0xe3, 7);
        if (p[3] == 0x7e && p[1] < 128) FUSE(0xd7, 4);
    } else if (*p == 0x10 && n >= 3) {
        if (p[2] == 0x7a) FUSE(0xd8, 3);
        if (p[2] == 0x78) FUSE(0xd9, 3);
        if (p[2] == 0x7e) FUSE(0xdf, 3);
    } else if (*p == 0x36 && n >= 4) {
        /* Inlined calls often spill four arguments in reverse order. */
        if (n >= 8 && p[2] == 0x36 && p[4] == 0x36 && p[6] == 0x36 &&
            p[1] == p[3]+1 && p[3] == p[5]+1 && p[5] == p[7]+1)
            FUSE(0xde, 8);
        if (p[2] == 0x36) FUSE(0xdc, 4);
        if (p[2] == 0x15 && (n < 5 || p[4] != 0x15)) FUSE(0xdd, 4);
    } else if (*p >= 0x2a && *p <= 0x2b && n >= 4 && p[1] == 0xb4) {
        FUSE(0xe0 + (*p - 0x2a), 4);
    } else if (*p == 0x2a && n >= 5) {
        /* Forward a receiver and six arguments in local-slot order. */
        if (locals >= 7 && n >= 10 && (p[1] == 0x1b || p[1] == 0x2b) &&
            !memcmp(p+2, "\x1c\x1d\x15\x04\x15\x05\x15\x06", 8))
            FUSE(0xde, 10);
        /* Signed short coordinates translated by a local offset. */
        if (n >= 8 && p[1] >= 0x03 && p[1] <= 0x08 && p[2] == 0x35 &&
            p[3] == 0x15 && p[5] == 0x60 && p[6] == 0x36) {
            unsigned len = translated_vector(p, n);
            if (len) FUSE(0xfb, len);
            FUSE(0xfa, 8);
        }
        if (n >= 9 && p[1] == 0x10 && p[3] == 0x35 && p[4] == 0x15 &&
            p[6] == 0x60 && p[7] == 0x36)
            FUSE(0xfa, 9);
        if (p[1] >= 0x03 && p[1] <= 0x08 && p[2] == 0x35 && p[3] == 0x36)
            FUSE(0xe5, 5);
        if (n >= 6 && p[1] >= 3 && p[1] <= 8 && p[2] == 0x35 &&
            p[3] == 0x59 && p[4] == 0x36) FUSE(0xe5, 6);
        if (n >= 6 && p[1] == 0x10 && p[3] == 0x35 && p[4] == 0x36)
            FUSE(0xe5, 6);
        if (p[1] >= 3 && p[1] <= 8 && p[2] == 0x35)
            FUSE(0xfd, 3);
    } else if (*p == 0x59 && n >= 3 && (p[1] == 0x36 || p[1] == 0x3a)) {
        FUSE(0xe6, 3);
    } else if (*p == 0x19 && n >= 5) {
        /* Read an indexed field without pushing the intermediate array. */
        /* 0xb4 in byte 1 denotes the existing aload_1/getfield form. */
        if (n >= 8 && p[1] != 0xb4 && p[2] == 0xb4 && p[5] == 0x15) {
            if (n >= 12 && !memcmp(p+7, "\x33\x11\x00\xff\x7e", 5))
                FUSE(0xe1, 12);
            if (p[7] == 0x35 || p[7] == 0x2e || p[7] == 0x32)
                FUSE(0xe1, 8);
        }
        if (p[2] == 0xb4) FUSE(0xe7, 5);
        if (n >= 10 && p[2] == 0x15 && p[4] == 0x32 && p[5] == 0x59 &&
            p[6] >= 0x4b && p[6] <= 0x4e && p[7] == 0xc6)
            FUSE(0xed, 10);
        /* Inlined array access with receiver and index copied to locals. */
        if (n >= 15 && p[2] == 0x15 && p[4] == 0x36 && p[6] == 0x59 &&
            p[7] == 0x3a && p[9] == 0xb4 && p[12] == 0x15 && p[14] == 0x35)
            FUSE(0xed, 15);
    } else if (*p == 0x60 && n >= 3 && p[1] == 0x36) {
        FUSE(0xe8, 3);
    } else if (*p == 0x64 && n >= 3 && p[1] == 0x36) {
        FUSE(0xe9, 3);
    } else if (*p >= 0x1a && *p <= 0x1b && n >= 2 && p[1] >= 0x1a && p[1] <= 0x1d) {
        FUSE(0xea + (*p - 0x1a), 2);
    } else if (*p == 0x84 && n >= 6 && p[3] == 0xa7) {
        FUSE(0xee, 6);
    } else if (*p == 0x84 && n >= 24 && p[2] == 0xff) {
        PaletteLoop palette;
        unsigned back = palette_loop(&palette, p, n, locals, false);
        if (back && p[back] == 0xa7) {
            p[back] = 0xf3;
            return back + 3;
        }
        for (int i = 4; i <= 7; i++) {
            if (p[i] != 0xa1 && p[i] != 0x9b) continue;
            int len = i + S2(p + i + 1) - 3;
            ScanLoop loop;
            if (len >= 21 && len <= 255 && (unsigned)len + 3 <= n && p[len] == 0xa7 &&
                S2(p + len + 1) == -len && scan_decode(&loop, p, p + len, locals)) {
                /* The first instruction is always iinc count,-1. Use its
                 * constant operand to reach the end on a cache miss. */
                p[0] = 0xca;
                p[2] = (uint8_t)len;
                return len + 3;
            }
        }
    }
#undef FUSE
    return 0;
}
#endif

enum { CALL_NORMAL, CALL_GETTER, CALL_MIN, CALL_MAX, CALL_ABS, CALL_DIFFERENCE,
       CALL_LERP, CALL_GUARDED_GETTER, CALL_LIMITS, CALL_TABLE_DEFAULT, CALL_FORWARD };

#ifndef NJ_OPSTATS
/* A disjunction of (key == constant && value <op> limit) tests.
 * Earlier successes jump to true, the last failure jumps to false.
 * Distinct keys allow a single comparison once a key matches. */
static bool limit_tests(Method *m)
{
    const uint8_t *code = m->code;
    unsigned n = m->code_len;
    if (n < 15 || n > 83) return false;
    unsigned tail = n % 11;
    if (tail == 4) {
        if (memcmp(code+n-4, "\x04\xac\x03\xac", 4)) return false;
    } else if (tail != 6 || memcmp(code+n-6, "\x04\xa7\x00\x04\x03\xac", 6)) return false;
    unsigned map = 0;
    for (unsigned i = 0; i < n-tail; i += 11) {
        const uint8_t *p = code+i;
        bool last = i+11+tail == n;
        if (p[0] != 0x1a || p[1] < 2 || p[1] > 8 || p[2] != 0xa0 ||
            U2(p+3) != (last ? 7+tail : 9) || p[5] != 0x1b || p[6] != 0x10 ||
            p[8] < 0x9f || p[8] > 0xa4 || U2(p+9) != (last ? 1+tail : n-i-tail-8))
            return false;
        unsigned shift = 3 * (p[1] - 2);
        if ((map >> shift) & 7) return false;
        map |= (i / 11 + 1) << shift;
    }
    m->limit_map = map;
    return true;
}
#endif

bool interp_prepare(Method *m)
{
#ifndef NJ_OPSTATS
    /* Only side-effect-free, non-synchronized methods. Match actual code,
     * not a class name: virtual overrides still go through normal lookup. */
    const uint8_t *code = m->code;
    /* Static void wrapper forwarding an object and its int arguments to
     * a single virtual call. Keep the unmodified invoke for cold targets. */
    if ((m->access & (ACC_STATIC | ACC_NATIVE | ACC_SYNCHRONIZED)) == ACC_STATIC &&
        !m->ret_slots && (m->arg_slots == 5 || m->arg_slots == 7) &&
        m->code_len == 2u * m->arg_slots && m->max_stack >= m->arg_slots &&
        !memcmp(code, "\x2a\x1b\x1c\x1d\x15\x04\x15\x05\x15\x06", m->code_len-4) &&
        code[m->code_len-4] == 0xb6 && code[m->code_len-1] == 0xb1)
        m->shortcut = CALL_FORWARD;
    if (!(m->access & (ACC_NATIVE | ACC_SYNCHRONIZED)) && m->ret_slots == 1) {
        /* int v = table[row][col]; return v != sentinel ? v : table[row][fallback]; */
        if ((m->access & ACC_STATIC) && !m->arg_slots && m->code_len == 26 &&
            code[0] == 0xb2 && code[3] == 0x10 && code[4] < 128 &&
            code[5] == 0x32 && (unsigned)(code[6]-3) < 6 &&
            !memcmp(code+7, "\x2e\x59\x3b\x10", 4) &&
            !memcmp(code+12, "\x9f\x00\x05\x1a\xac", 5) &&
            !memcmp(code, code+17, 6) && (unsigned)(code[23]-3) < 6 &&
            code[24] == 0x2e && code[25] == 0xac)
            m->shortcut = CALL_TABLE_DEFAULT;
        if ((m->access & ACC_STATIC) && m->arg_slots == 2 && limit_tests(m)) {
            m->shortcut = CALL_LIMITS;
            return true; /* all instructions validated, retain original comparisons */
        }
        /* if (override != null) return cached; return arg.getValue(); */
        if ((m->access & ACC_STATIC) && m->arg_slots == 1 && m->code_len == 15 &&
            code[0] == 0xb2 && !memcmp(code + 3, "\xc6\x00\x07\xb2", 4) &&
            !memcmp(code + 9, "\xac\x2a\xb6", 3) && code[14] == 0xac)
            m->shortcut = CALL_GUARDED_GETTER;
        if (!(m->access & ACC_STATIC) && m->arg_slots == 1 && m->code_len == 5 &&
            code[0] == 0x2a && code[1] == 0xb4 &&
            (code[4] == 0xac || code[4] == 0xae || code[4] == 0xb0))
            m->shortcut = CALL_GETTER;
        if (!(m->access & ACC_STATIC) && m->arg_slots == 1 && m->code_len == 10 &&
            code[0] == 0x2a && code[1] == 0xb4 && code[4] == 0x2a && code[5] == 0xb4 &&
            code[8] == 0x64 && code[9] == 0xac)
            m->shortcut = CALL_DIFFERENCE;
        if ((m->access & ACC_STATIC) && m->arg_slots >= 4 && m->code_len == 10 &&
            !memcmp(code, "\x1a\x1b\x1a\x64\x1c\x68\x1d\x6c\x60\xac", 10))
            m->shortcut = CALL_LERP;
        if ((m->access & ACC_STATIC) && m->code_len == 11) {
            if (m->arg_slots == 1 && !memcmp(code, "\x1a\x9c\x00\x08\x1a\x74\xa7\x00\x04\x1a\xac", 11))
                m->shortcut = CALL_ABS;
            if (m->arg_slots == 2 && code[0] == 0x1a && code[1] == 0x1b &&
                !memcmp(code + 3, "\x00\x07\x1a\xa7\x00\x04\x1b\xac", 8)) {
                if (code[2] == 0xa1) m->shortcut = CALL_MAX;
                if (code[2] == 0xa3) m->shortcut = CALL_MIN;
            }
        }
    }
#endif
    static const uint8_t sizes[202] = {
        [0x10]=2, [0x11]=3, [0x12]=2, [0x13]=3, [0x14]=3,
        [0x15]=2, [0x16]=2, [0x17]=2, [0x18]=2, [0x19]=2,
        [0x36]=2, [0x37]=2, [0x38]=2, [0x39]=2, [0x3a]=2, [0x84]=3,
        [0x99]=3, [0x9a]=3, [0x9b]=3, [0x9c]=3, [0x9d]=3, [0x9e]=3,
        [0x9f]=3, [0xa0]=3, [0xa1]=3, [0xa2]=3, [0xa3]=3, [0xa4]=3,
        [0xa5]=3, [0xa6]=3, [0xa7]=3, [0xa8]=3, [0xa9]=2,
        [0xb2]=3, [0xb3]=3, [0xb4]=3, [0xb5]=3, [0xb6]=3, [0xb7]=3,
        [0xb8]=3, [0xb9]=5, [0xba]=5, [0xbb]=3, [0xbc]=2, [0xbd]=3,
        [0xc0]=3, [0xc1]=3, [0xc5]=4, [0xc6]=3, [0xc7]=3, [0xc8]=5, [0xc9]=5
    };
    size_t fused_end = 0;
    for (size_t i = 0; i < m->code_len;) {
        uint8_t *p = m->code + i;
        size_t n = m->code_len - i;
        unsigned op = *p;
        /* The palette recognizer marks its trailing goto in advance. */
        if (op == 0xf3 && i + 3 == fused_end) op = 0xa7;
        if (op >= sizeof sizes) return false; /* private opcodes aren't classfile input */
        size_t len = sizes[op] ? sizes[op] : 1;
        if (op == 0xaa || op == 0xab) {
            size_t pad = 4 - (i & 3);
            len = pad + (op == 0xaa ? 12 : 8);
            if (len > n) return false;
            int64_t entries = op == 0xaa ? (int64_t)S4(p + pad + 8) - S4(p + pad + 4) + 1
                                         : S4(p + pad + 4);
            unsigned width = op == 0xaa ? 4 : 8;
            if (entries < 0 || (uint64_t)entries > (n - len) / width) return false;
            len += (size_t)entries * width;
        } else if (op == 0xc4) {
            len = p[1] == 0x84 ? 6 : 4;
        }
        if (len > n) return false;
#ifndef NJ_OPSTATS
        if (i >= fused_end) fused_end = i + fuse(p, n, m);
#endif
        /* Walk interior instructions too. Decode after recognition so
         * repeated operands in a pattern are compared in classfile order. */
        if (op >= 0xb2 && op <= 0xb9) {
            uint16_t index = U2(p + 1);
            memcpy(p + 1, &index, sizeof index);
        }
        i += len;
    }
    return true;
}
