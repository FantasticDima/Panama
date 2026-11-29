/*
 * inflate.h -- minimal raw DEFLATE (RFC 1951) decoder for J2ME-3DS.
 *
 * Only what is needed to decompress JAR entries (MANIFEST.MF, icons, and,
 * later, MIDlet resources). No zlib dependency, because the 3DS portlibs
 * in this project do not include it.
 */
#ifndef J2ME3DS_INFLATE_H
#define J2ME3DS_INFLATE_H

#include <stddef.h>
#include <stdint.h>

/*
 * Decode one raw DEFLATE stream (no zlib/gzip wrapper).
 *
 * out/outCap : destination buffer and its capacity.
 * outLen     : receives the number of bytes written.
 *
 * Returns 0 on success, negative on error:
 *   -1 invalid stream, -2 output overflow, -3 truncated input.
 */
int inflate_raw(const uint8_t *in, size_t inLen, uint8_t *out, size_t outCap, size_t *outLen);

#endif /* J2ME3DS_INFLATE_H */
