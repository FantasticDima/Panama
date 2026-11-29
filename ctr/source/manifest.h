/*
 * manifest.h -- MIDlet metadata as declared in META-INF/MANIFEST.MF.
 */
#ifndef J2ME3DS_MANIFEST_H
#define J2ME3DS_MANIFEST_H

#include <stddef.h>

#define MF_MAX_MIDLETS 8

typedef struct {
    char name[96];
    char icon[96];
    char klass[160];
} MfMidlet;

typedef struct {
    char name[96];
    char vendor[96];
    char version[32];
    char profile[64];
    char config[64];
    int midletCount;
    MfMidlet midlets[MF_MAX_MIDLETS];
} Manifest;

/*
 * Read and parse the manifest of a JAR.
 * Returns 0 on success, or a negative ZIP_* / -1 code on failure.
 */
int manifest_read(const char *jarPath, Manifest *m, char *err, size_t errCap);

#endif /* J2ME3DS_MANIFEST_H */
