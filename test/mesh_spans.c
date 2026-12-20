/* Compare the span walker to the previous released rasterizer. Build the
 * reference mesh.c with -Dgfx_mesh=reference_mesh -Dgfx_vertices=reference_vertices. */
#include "gfx.h"
#include <stdio.h>
#include <string.h>

void reference_mesh(Surface *, const Clip *, const int *, const float *,
                    const int32_t *, int, uint16_t *, const uint32_t *, const float *);

static unsigned random_value(void)
{
    static unsigned state = 17;
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

int main(void)
{
    enum { W = 67, H = 49, N = W * H };
    uint16_t pixels[2][N], z[2][N];
    uint32_t tex[64];
    int32_t indices[] = {0, 1, 2};
    float effects[9] = {0};
    for (int i = 0; i < 64; i++) tex[i] = random_value() | 0xff000000u;
    for (int n = 0; n < 4096; n++) {
        int view[15] = {0, 0, W, H, 8, 8, 2, 68, 0, 227, 0, 0, 65534};
        Clip clip = {random_value()%12, random_value()%9, W-random_value()%7, H-random_value()%6};
        if (n & 1) view[6] |= 64;   /* bilinear */
        if (n & 2) view[7] = 64;    /* alpha */
        if (n & 4) view[9] = 228;   /* texture replacement */
        float vertices[3][MESH_STRIDE];
        for (int j = 0; j < 3; j++) {
            float *v = vertices[j];
            v[3] = 1 + random_value()%4;
            for (int k = 0; k < 3; k++)
                v[k] = ((int)(random_value()%385)-192) * v[3] / 128.f;
            v[4] = random_value()%5;
            v[5] = random_value()%5;
            for (int k = 6; k < 9; k++)
                v[k] = (n & 8) ? random_value()%256 : 91 + k;
            v[9] = 177;
        }
        for (int i = 0; i < N; i++) {
            pixels[0][i] = pixels[1][i] = 0x9412;
            z[0][i] = z[1][i] = random_value()%32768;
        }
        Surface before = {pixels[0], NULL, W, H}, after = {pixels[1], NULL, W, H};
        reference_mesh(&before, &clip, view, vertices[0], indices, 3, z[0], tex, effects);
        gfx_mesh(&after, &clip, view, vertices[0], indices, 3, z[1], tex, effects);
        if (memcmp(pixels[0], pixels[1], sizeof pixels[0]) || memcmp(z[0], z[1], sizeof z[0])) {
            fprintf(stderr, "color/depth mismatch on triangle %d\n", n);
            return 1;
        }
    }
    puts("PASS: 4096 clipped triangles, matching color and depth buffers");
    return 0;
}
