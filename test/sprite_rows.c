/* Cross-check the 3DS mask, reversed row and odd-alignment fast paths. */
#include "gfx.h"
#include <stdio.h>
#include <string.h>

static unsigned seed = 41;
static unsigned next(void) {
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

static uint16_t blend(uint16_t d, uint16_t s, unsigned a) {
    if (!a) return d;
    if (a == 255) return s;
#define CHANNEL(bit) ((((s >> bit) & 31) * a + ((d >> bit) & 31) * (255-a)) / 255)
    return gfx_channels(CHANNEL(GFX_R), CHANNEL(GFX_G), CHANNEL(GFX_B));
#undef CHANNEL
}

int main(void) {
    enum { W = 93, H = 23 };
    uint16_t src[W*H], dst[W*H], expected[W*H];
    uint8_t alpha[W*H];
    Surface out = {dst, NULL, W, H};
    Clip c = {2, 1, W-1, H-1};
    for (int n = 0; n < 8000; n++) {
        int w = 1 + next() % (W-3), h = 1 + next() % (H-2);
        int dx = (int)(next() % 35) - 13, dy = (int)(next() % 12) - 4;
        int reverse = n & 1;
        Surface in = {src, (n & 2) ? alpha : NULL, W, H};
        for (int i = 0; i < W*H; i++) {
            src[i] = gfx_pack(next());
            dst[i] = expected[i] = gfx_pack(next());
            alpha[i] = n & 4 ? (n & 8 ? (next() & 15) * 17 : next())
                             : (i / 13 % 2 ? 255 : 0);
            if ((n & 22) == 22) {
                /* Independent run boundaries exercise shared blends and
                 * groups crossing a change of source, opacity or background. */
                src[i] = gfx_pack(0x51327u * (i / 17));
                dst[i] = expected[i] = gfx_pack(0x27139u * (i / 23));
                alpha[i] = (uint8_t)(1 + (i / 19 + n) % 254);
            }
        }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (dx+x < c.x1 || dx+x >= c.x2 || dy+y < c.y1 || dy+y >= c.y2) continue;
            int i = (y+1)*W + 3 + (reverse ? w-1-x : x), j = (dy+y)*W + dx+x;
            expected[j] = blend(dst[j], src[i], in.alpha ? alpha[i] : 255);
        }
        gfx_blit(&out, &c, &in, 3, 1, w, h, reverse ? TRANS_MIRROR : TRANS_NONE, dx, dy);
        if (memcmp(dst, expected, sizeof dst)) {
            fprintf(stderr, "sprite mismatch: case %d\n", n);
            return 1;
        }
    }
    puts("PASS: 8000 clipped opaque, mirrored and alpha sprites");
    return 0;
}
