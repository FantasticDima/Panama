/* Decode only instruction starts, never operands or switch tables. Fusing
 * changes just the first opcode: branches into the middle still execute
 * normal JVM instructions and exception/line offsets don't need rewriting. */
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

static unsigned fuse(uint8_t *p, size_t n, unsigned locals)
{
#define FUSE(op, size) do { *p = (op); return (size); } while (0)
    if (*p == 0x15 && n >= 3) {
        if (p[2] == 0x15 && n >= 4) {
            if (n >= 5 && (p[4] == 0x60 || p[4] == 0x64 || p[4] == 0x68)) {
                if (scaled_delta(p, n)) FUSE(0xda, 12);
                if (n >= 7 && p[5] == 0x36 && p[4] != 0x68)
                    FUSE(p[4] == 0x60 ? 0xd0 : 0xd1, 7);
                FUSE(0xcb + (p[4] - 0x60) / 4, 5);
            }
            if (n >= 8 && p[4] == 0x15 && p[6] == 0x15 && !scaled_delta(p + 4, n - 4))
                FUSE(0xef, 8);
            if (!scaled_delta(p + 2, n - 2)) FUSE(0xce, 4);
        }
        if (p[2] == 0x36 && n >= 4) FUSE(0xcf, 4);
        if (p[2] == 0x10 && n >= 5) {
            if (p[4] == 0x7a) FUSE(0xd2, 5);
            if (p[4] == 0x78) FUSE(0xd3, 5);
        }
        if (p[2] == 0x60 || p[2] == 0x64 || p[2] == 0x68)
            FUSE(0xd4 + (p[2] - 0x60) / 4, 3);
    } else if (*p == 0x11 && n >= 4) {
        if (p[3] == 0x7e && p[1] < 128) FUSE(0xd7, 4);
        if (p[3] == 0x6c && positive_power(U2(p + 1))) FUSE(0xdb, 4);
    } else if (*p == 0x10 && n >= 3) {
        if (p[2] == 0x7a) FUSE(0xd8, 3);
        if (p[2] == 0x78) FUSE(0xd9, 3);
        if (p[2] == 0x60) FUSE(0xde, 3);
        if (p[2] == 0x7e) FUSE(0xdf, 3);
    } else if (*p == 0x36 && n >= 4) {
        if (p[2] == 0x36) FUSE(0xdc, 4);
        if (p[2] == 0x15 && (n < 5 || p[4] != 0x15)) FUSE(0xdd, 4);
    } else if (*p >= 0x2a && *p <= 0x2d && n >= 4 && p[1] == 0xb4) {
        FUSE(0xe0 + (*p - 0x2a), 4);
    } else if (*p == 0x2a && n >= 5) {
        if (p[1] >= 0x03 && p[1] <= 0x08 && p[2] == 0x35 && p[3] == 0x36)
            FUSE(0xe4, 5);
        if (n >= 6 && p[1] == 0x10 && p[3] == 0x35 && p[4] == 0x36)
            FUSE(0xe5, 6);
    } else if (*p == 0x59 && n >= 3 && (p[1] == 0x36 || p[1] == 0x3a)) {
        FUSE(0xe6, 3);
    } else if (*p == 0x19 && n >= 5 && p[2] == 0xb4) {
        FUSE(0xe7, 5);
    } else if (*p == 0x60 && n >= 3 && p[1] == 0x36) {
        FUSE(0xe8, 3);
    } else if (*p == 0x64 && n >= 3 && p[1] == 0x36) {
        FUSE(0xe9, 3);
    } else if (*p >= 0x1a && *p <= 0x1d && n >= 2 && p[1] >= 0x1a && p[1] <= 0x1d) {
        FUSE(0xea + (*p - 0x1a), 2);
    } else if (*p == 0x84 && n >= 6 && p[3] == 0xa7) {
        FUSE(0xee, 6);
    } else if (*p == 0x84 && n >= 24 && p[2] == 0xff) {
        for (int i = 5; i <= 7; i++) {
            if (p[i] != 0xa1) continue;
            int len = i + S2(p + i + 1) - 3;
            ScanLoop loop;
            if (len >= 21 && (unsigned)len + 3 <= n && p[len] == 0xa7 &&
                S2(p + len + 1) == -len && scan_decode(&loop, p, p + len, locals)) {
                p[len] = 0xca;
                return len + 3;
            }
        }
    }
#undef FUSE
    return 0;
}
#endif

enum { CALL_NORMAL, CALL_GETTER, CALL_MIN, CALL_MAX, CALL_ABS };

bool interp_prepare(Method *m)
{
#ifndef NJ_OPSTATS
    /* Only side-effect-free, non-synchronized methods. Match actual code,
     * not a class name: virtual overrides still go through normal lookup. */
    const uint8_t *code = m->code;
    if (!(m->access & (ACC_NATIVE | ACC_SYNCHRONIZED)) && m->ret_slots == 1) {
        if (!(m->access & ACC_STATIC) && m->arg_slots == 1 && m->code_len == 5 &&
            code[0] == 0x2a && code[1] == 0xb4 &&
            (code[4] == 0xac || code[4] == 0xae || code[4] == 0xb0))
            m->shortcut = CALL_GETTER;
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
    for (size_t i = 0; i < m->code_len;) {
        uint8_t *p = m->code + i;
        size_t n = m->code_len - i;
        unsigned op = *p;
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
        unsigned fused = fuse(p, n, m->max_locals);
        if (fused) len = fused;
#endif
        i += len;
    }
    return true;
}
