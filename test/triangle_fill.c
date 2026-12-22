#include "gfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reference.h"

static int coordinate(int extent)
{
    static unsigned state = 101;
    state = state * 1664525u + 1013904223u;
    return (int)((state >> 8) % (2 * extent)) - extent;
}

int main(void)
{
    uint16_t pixels[2][80 * 64];
    Surface old = { pixels[0], NULL, 80, 64 }, current = { pixels[1], NULL, 80, 64 };
    Clip c = { 7, 3, 73, 60 };
    for (int i = 0; i < 50000; i++) {
        int extent = i % 3 ? 96 : 16384;
        int x = coordinate(extent), y = coordinate(extent);
        int a = coordinate(extent), b = coordinate(extent);
        int u = coordinate(extent), v = coordinate(extent);
        if (i % 7 == 0) b = y;
        if (i % 11 == 0) v = b;
        if (i % 17 == 0) { y = -16384; v = 16384; }
        /* Large projected edges, including negative slopes whose 16.16
         * rounding changes at heights above 32768. */
        if (i % 5 == 0) {
            y = -40000 + coordinate(30000);
            v = y + 100000 + coordinate(20000);
            if (i % 10 == 0) {
                x = 90000;
                u = -90000;
                y = -65530;
                v = 65541;
            }
        }
        memset(pixels, 0, sizeof pixels);
        reference_triangle(&old, &c, x,y,a,b,u,v, 1);
        gfx_fill_triangle(&current, &c, x,y,a,b,u,v, 1);
        if (memcmp(pixels[0], pixels[1], sizeof pixels[0])) {
            fprintf(stderr, "mismatch: (%d,%d) (%d,%d) (%d,%d)\n", x,y,a,b,u,v);
            return 1;
        }
        x = coordinate(40) + 40; y = coordinate(32) + 32;
        a = coordinate(40) + 40; b = coordinate(32) + 32;
        reference_line(&old, &c, x,y,a,b, 2, i % 7 == 0);
        gfx_line(&current, &c, x,y,a,b, 2, i % 7 == 0);
        if (memcmp(pixels[0], pixels[1], sizeof pixels[0])) {
            fprintf(stderr, "line mismatch: (%d,%d) (%d,%d)\n", x,y,a,b);
            return 1;
        }
    }
    puts("PASS: 50000 triangle fills and 50000 lines match v1.6");
    return 0;
}
