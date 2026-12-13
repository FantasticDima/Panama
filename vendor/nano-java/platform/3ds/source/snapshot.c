#include "snapshot.h"
#include <string.h>

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

static uint8_t *finish_chunk(uint8_t *chunk, uint8_t *end)
{
    put32(chunk, end - chunk - 8);
    uint32_t crc = 0xffffffff;
    for (uint8_t *p = chunk + 4; p < end; p++) {
        crc ^= *p;
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    put32(end, ~crc);
    return end + 4;
}

void snapshot_png(uint8_t *out, const uint16_t *rgb565)
{
    memcpy(out, "\x89PNG\r\n\x1a\n", 8);
    uint8_t *chunk = out + 8;
    memcpy(chunk + 4, "IHDR", 4);
    put32(chunk + 8, 320);
    put32(chunk + 12, 240);
    memcpy(chunk + 16, "\x08\x02\0\0\0", 5);
    chunk = finish_chunk(chunk, chunk + 21);
    memcpy(chunk + 4, "IDAT\x78\x01", 6);
    uint8_t *p = chunk + 10;
    uint32_t a = 1, b = 0;
    for (int y = 0; y < 240; y++) {
        *p++ = y == 239;
        /* LEN=961, NLEN=~961, little endian. */
        memcpy(p, "\xc1\x03\x3e\xfc", 4);
        p += 4;
        uint8_t *row = p;
        *p++ = 0;
        for (int x = 0; x < 320; x++) {
            uint16_t v = *rgb565++;
            *p++ = (v >> 11) * 255 / 31;
            *p++ = ((v >> 5) & 63) * 255 / 63;
            *p++ = (v & 31) * 255 / 31;
        }
        while (row < p) {
            a += *row++;
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    put32(p, (b << 16) | a);
    chunk = finish_chunk(chunk, p + 4);
    memcpy(chunk + 4, "IEND", 4);
    finish_chunk(chunk, chunk + 8);
}
