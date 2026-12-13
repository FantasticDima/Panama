#ifndef PANAMA_SNAPSHOT_H
#define PANAMA_SNAPSHOT_H

#include <stdint.h>

/* Signature + IHDR + IDAT (zlib, one stored block per row) + IEND. */
#define SNAPSHOT_SIZE (57 + 6 + 240 * (5 + 1 + 320 * 3))
void snapshot_png(uint8_t *out, const uint16_t *rgb565);

#endif
