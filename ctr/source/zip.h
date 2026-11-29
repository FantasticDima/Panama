/*
 * zip.h -- read individual entries out of a JAR (ZIP) file.
 *
 * Only the subset J2ME requires: locate the central directory, find one
 * entry by name, decompress it (stored or deflate).
 */
#ifndef J2ME3DS_ZIP_H
#define J2ME3DS_ZIP_H

#include <stddef.h>
#include <stdint.h>

/* Return codes */
#define ZIP_OK          0
#define ZIP_ENOENT     -1   /* entry not present */
#define ZIP_EIO        -2   /* file could not be read */
#define ZIP_EFORMAT    -3   /* not a valid ZIP / unsupported (zip64) */
#define ZIP_ETOOBIG    -4   /* entry larger than caller's cap */
#define ZIP_EINFLATE   -5   /* corrupt deflate stream */

/*
 * Extract `entryName` from the archive at `path`.
 *
 * On success returns ZIP_OK and hands back a malloc()ed buffer in *out
 * (caller frees). *outLen receives the decompressed size.
 * On failure returns a negative code and writes a message into err.
 */
int zip_extract(const char *path, const char *entryName,
                unsigned char **out, size_t cap, size_t *outLen,
                char *err, size_t errCap);

#endif /* J2ME3DS_ZIP_H */
