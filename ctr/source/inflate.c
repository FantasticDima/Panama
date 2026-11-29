/*
 * inflate.c -- minimal raw DEFLATE (RFC 1951) decoder.
 *
 * Self-contained on purpose: the 3DS build has no zlib. The decoder is the
 * classic canonical-Huffman design (count/symbol tables, as in Mark Adler's
 * "puff"), which is small, allocation-free and adequate for JAR entries.
 */
#include "inflate.h"
#include <string.h>

struct state {
    const uint8_t *in;
    size_t inLen;
    size_t pos;
    uint32_t bitBuf;
    int bitCnt;
    uint8_t *out;
    size_t outCap;
    size_t outLen;
};

struct huffman {
    short count[16];
    short symbol[288];
};

/* ---- bit reader ---------------------------------------------------------- */

static int bits(struct state *s, int need)
{
    uint32_t val = s->bitBuf;

    while (s->bitCnt < need) {
        if (s->pos >= s->inLen)
            return -3; /* truncated */
        val |= (uint32_t)s->in[s->pos++] << s->bitCnt;
        s->bitCnt += 8;
    }

    s->bitBuf = val >> need;
    s->bitCnt -= need;
    return (int)(val & ((1u << need) - 1u));
}

/* ---- canonical Huffman --------------------------------------------------- */

static int construct(struct huffman *h, const short *length, int n)
{
    int len, sym, left;
    short offs[16];

    for (len = 0; len < 16; len++)
        h->count[len] = 0;
    for (sym = 0; sym < n; sym++)
        h->count[length[sym]]++;
    if (h->count[0] == n)
        return 0; /* no codes at all */

    left = 1;
    for (len = 1; len < 16; len++) {
        left <<= 1;
        left -= h->count[len];
        if (left < 0)
            return -1; /* over-subscribed */
    }

    offs[1] = 0;
    for (len = 1; len < 15; len++)
        offs[len + 1] = (short)(offs[len] + h->count[len]);
    for (sym = 0; sym < n; sym++)
        if (length[sym] != 0)
            h->symbol[offs[length[sym]]++] = (short)sym;

    return left; /* 0 complete, >0 incomplete */
}

static int decode(struct state *s, const struct huffman *h)
{
    int len, code = 0, first = 0, index = 0;

    for (len = 1; len <= 15; len++) {
        int b = bits(s, 1);
        int count;

        if (b < 0)
            return b;
        code |= b;
        count = h->count[len];
        if (code - first < count)
            return h->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}

/* ---- block decoders ------------------------------------------------------ */

static const short lenBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const short lenExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const short distBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
    6145, 8193, 12289, 16385, 24577
};
static const short distExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

static int stored(struct state *s)
{
    unsigned len, nlen;

    /* discard remaining bits of the current byte */
    s->bitBuf = 0;
    s->bitCnt = 0;

    if (s->pos + 4 > s->inLen)
        return -3;
    len = (unsigned)s->in[s->pos] | ((unsigned)s->in[s->pos + 1] << 8);
    nlen = (unsigned)s->in[s->pos + 2] | ((unsigned)s->in[s->pos + 3] << 8);
    s->pos += 4;

    if ((len ^ 0xffffu) != nlen)
        return -1;
    if (s->pos + len > s->inLen)
        return -3;
    if (s->outLen + len > s->outCap)
        return -2;

    memcpy(s->out + s->outLen, s->in + s->pos, len);
    s->pos += len;
    s->outLen += len;
    return 0;
}

static int codes(struct state *s, const struct huffman *lencode,
                 const struct huffman *distcode)
{
    for (;;) {
        int symbol = decode(s, lencode);

        if (symbol < 0)
            return symbol;

        if (symbol < 256) {
            if (s->outLen >= s->outCap)
                return -2;
            s->out[s->outLen++] = (uint8_t)symbol;
        } else if (symbol == 256) {
            return 0;
        } else {
            int len, dist, dsym, e;

            symbol -= 257;
            if (symbol >= 29)
                return -1;
            e = lenExtra[symbol];
            len = lenBase[symbol];
            if (e) {
                int b = bits(s, e);
                if (b < 0)
                    return b;
                len += b;
            }

            dsym = decode(s, distcode);
            if (dsym < 0)
                return dsym;
            if (dsym >= 30)
                return -1;
            e = distExtra[dsym];
            dist = distBase[dsym];
            if (e) {
                int b = bits(s, e);
                if (b < 0)
                    return b;
                dist += b;
            }

            if ((size_t)dist > s->outLen)
                return -1;
            if (s->outLen + (size_t)len > s->outCap)
                return -2;
            while (len--) {
                s->out[s->outLen] = s->out[s->outLen - (size_t)dist];
                s->outLen++;
            }
        }
    }
}

static int fixed(struct state *s)
{
    struct huffman lencode, distcode;
    short lengths[288];
    int sym;

    for (sym = 0; sym < 144; sym++) lengths[sym] = 8;
    for (; sym < 256; sym++) lengths[sym] = 9;
    for (; sym < 280; sym++) lengths[sym] = 7;
    for (; sym < 288; sym++) lengths[sym] = 8;
    if (construct(&lencode, lengths, 288) != 0)
        return -1;

    /* distance codes are 32 five-bit symbols; 30 and 31 are invalid data */
    for (sym = 0; sym < 32; sym++) lengths[sym] = 5;
    if (construct(&distcode, lengths, 32) != 0)
        return -1;

    return codes(s, &lencode, &distcode);
}

static const short order[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static int dynamic(struct state *s)
{
    short lengths[286 + 30];
    struct huffman lencode, distcode;
    int nlen, ndist, ncode, index, err;

    nlen = bits(s, 5);
    if (nlen < 0) return nlen;
    nlen += 257;
    ndist = bits(s, 5);
    if (ndist < 0) return ndist;
    ndist += 1;
    ncode = bits(s, 4);
    if (ncode < 0) return ncode;
    ncode += 4;

    if (nlen > 286 || ndist > 30)
        return -1;

    for (index = 0; index < ncode; index++) {
        int b = bits(s, 3);
        if (b < 0) return b;
        lengths[order[index]] = (short)b;
    }
    for (; index < 19; index++)
        lengths[order[index]] = 0;

    if (construct(&lencode, lengths, 19) != 0)
        return -1;

    index = 0;
    while (index < nlen + ndist) {
        int symbol = decode(s, &lencode);
        int rep, i;

        if (symbol < 0)
            return symbol;

        if (symbol < 16) {
            lengths[index++] = (short)symbol;
            continue;
        }

        if (symbol == 16) {
            int b;
            if (index == 0)
                return -1;
            rep = lengths[index - 1];
            b = bits(s, 2);
            if (b < 0) return b;
            i = 3 + b;
        } else if (symbol == 17) {
            int b = bits(s, 3);
            if (b < 0) return b;
            rep = 0;
            i = 3 + b;
        } else {
            int b = bits(s, 7);
            if (b < 0) return b;
            rep = 0;
            i = 11 + b;
        }

        if (index + i > nlen + ndist)
            return -1;
        while (i--)
            lengths[index++] = (short)rep;
    }

    /* end-of-block code must be present */
    if (lengths[256] == 0)
        return -1;

    err = construct(&lencode, lengths, nlen);
    if (err < 0 || (err > 0 && nlen - lencode.count[0] != 1))
        return -1;

    err = construct(&distcode, lengths + nlen, ndist);
    if (err < 0 || (err > 0 && ndist - distcode.count[0] != 1))
        return -1;

    return codes(s, &lencode, &distcode);
}

/* ---- public entry point -------------------------------------------------- */

int inflate_raw(const uint8_t *in, size_t inLen, uint8_t *out, size_t outCap,
                size_t *outLen)
{
    struct state s;
    int last, type, err;

    memset(&s, 0, sizeof s);
    s.in = in;
    s.inLen = inLen;
    s.out = out;
    s.outCap = outCap;

    do {
        last = bits(&s, 1);
        if (last < 0)
            return last;
        type = bits(&s, 2);
        if (type < 0)
            return type;

        switch (type) {
        case 0: err = stored(&s); break;
        case 1: err = fixed(&s); break;
        case 2: err = dynamic(&s); break;
        default: return -1;
        }
        if (err)
            return err;
    } while (!last);

    if (outLen)
        *outLen = s.outLen;
    return 0;
}
