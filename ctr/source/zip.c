/*
 * zip.c -- minimal ZIP/JAR central-directory reader.
 */
#include "zip.h"
#include "inflate.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define EOCD_SIG     0x06054b50u
#define CDH_SIG      0x02014b50u
#define LFH_SIG      0x04034b50u
#define EOCD_MIN     22u
#define TAIL_MAX     (EOCD_MIN + 0xffffu)

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int name_equal_n(const char *a, const char *b, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (b[i] == '\0')
            return 0;
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
            return 0;
    }
    return b[n] == '\0';
}

static void set_err(char *err, size_t cap, const char *msg)
{
    if (err && cap) {
        strncpy(err, msg, cap - 1);
        err[cap - 1] = '\0';
    }
}

int zip_extract(const char *path, const char *entryName,
                unsigned char **out, size_t cap, size_t *outLen,
                char *err, size_t errCap)
{
    FILE *f = NULL;
    long fileSize;
    uint8_t *tail = NULL;
    size_t tailLen = 0;
    long eocd = -1;
    uint8_t *cd = NULL;
    uint32_t cdSize, cdOff;
    uint16_t entries;
    int rc = ZIP_EFORMAT;

    if (out) *out = NULL;
    if (outLen) *outLen = 0;

    f = fopen(path, "rb");
    if (!f) {
        set_err(err, errCap, "cannot open file");
        return ZIP_EIO;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (fileSize = ftell(f)) < 0) {
        set_err(err, errCap, "cannot size file");
        rc = ZIP_EIO;
        goto done;
    }
    if (fileSize < (long)EOCD_MIN) {
        set_err(err, errCap, "file too small to be a ZIP");
        goto done;
    }

    tailLen = (size_t)fileSize < TAIL_MAX ? (size_t)fileSize : TAIL_MAX;
    tail = (uint8_t *)malloc(tailLen);
    if (!tail) {
        set_err(err, errCap, "out of memory");
        rc = ZIP_EIO;
        goto done;
    }
    if (fseek(f, fileSize - (long)tailLen, SEEK_SET) != 0 ||
        fread(tail, 1, tailLen, f) != tailLen) {
        set_err(err, errCap, "cannot read end of file");
        rc = ZIP_EIO;
        goto done;
    }

    /* scan backwards for the End Of Central Directory record */
    for (long i = (long)tailLen - (long)EOCD_MIN; i >= 0; i--) {
        if (rd32(tail + i) == EOCD_SIG) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0) {
        set_err(err, errCap, "no central directory (not a ZIP)");
        goto done;
    }

    entries = rd16(tail + eocd + 10);
    cdSize = rd32(tail + eocd + 12);
    cdOff = rd32(tail + eocd + 16);

    if (cdOff == 0xffffffffu || cdSize == 0xffffffffu) {
        set_err(err, errCap, "ZIP64 archives are not supported");
        goto done;
    }
    if ((long)cdOff + (long)cdSize > fileSize || cdSize == 0) {
        set_err(err, errCap, "central directory out of range");
        goto done;
    }

    cd = (uint8_t *)malloc(cdSize);
    if (!cd) {
        set_err(err, errCap, "out of memory");
        rc = ZIP_EIO;
        goto done;
    }
    if (fseek(f, (long)cdOff, SEEK_SET) != 0 || fread(cd, 1, cdSize, f) != cdSize) {
        set_err(err, errCap, "cannot read central directory");
        rc = ZIP_EIO;
        goto done;
    }

    {
        size_t pos = 0;

        for (uint16_t n = 0; n < entries && pos + 46 <= cdSize; n++) {
            uint16_t nameLen, extraLen, commentLen, method;
            uint32_t compSize, uncompSize, localOff;
            const char *name;

            if (rd32(cd + pos) != CDH_SIG) {
                set_err(err, errCap, "bad central directory entry");
                goto done;
            }
            method = rd16(cd + pos + 10);
            compSize = rd32(cd + pos + 20);
            uncompSize = rd32(cd + pos + 24);
            nameLen = rd16(cd + pos + 28);
            extraLen = rd16(cd + pos + 30);
            commentLen = rd16(cd + pos + 32);
            localOff = rd32(cd + pos + 42);

            if (pos + 46 + nameLen > cdSize) {
                set_err(err, errCap, "truncated central directory");
                goto done;
            }
            name = (const char *)(cd + pos + 46);

            if (nameLen == strlen(entryName) && name_equal_n(name, entryName, nameLen)) {
                uint8_t lfh[30];
                uint16_t lNameLen, lExtraLen;
                long dataOff;
                uint8_t *comp = NULL, *dest = NULL;
                size_t produced = 0;

                if (uncompSize > cap) {
                    set_err(err, errCap, "entry is larger than the allowed buffer");
                    rc = ZIP_ETOOBIG;
                    goto done;
                }
                if (fseek(f, (long)localOff, SEEK_SET) != 0 || fread(lfh, 1, 30, f) != 30 ||
                    rd32(lfh) != LFH_SIG) {
                    set_err(err, errCap, "bad local file header");
                    goto done;
                }
                lNameLen = rd16(lfh + 26);
                lExtraLen = rd16(lfh + 28);
                dataOff = (long)localOff + 30L + (long)lNameLen + (long)lExtraLen;
                if (dataOff + (long)compSize > fileSize) {
                    set_err(err, errCap, "entry data out of range");
                    goto done;
                }

                dest = (uint8_t *)malloc(uncompSize ? uncompSize : 1);
                if (!dest) {
                    set_err(err, errCap, "out of memory");
                    rc = ZIP_EIO;
                    goto done;
                }

                if (method == 0) { /* stored */
                    if (compSize != uncompSize) {
                        free(dest);
                        set_err(err, errCap, "stored entry size mismatch");
                        goto done;
                    }
                    if (fseek(f, dataOff, SEEK_SET) != 0 ||
                        fread(dest, 1, uncompSize, f) != uncompSize) {
                        free(dest);
                        set_err(err, errCap, "cannot read entry data");
                        rc = ZIP_EIO;
                        goto done;
                    }
                    produced = uncompSize;
                } else if (method == 8) { /* deflate */
                    int ir;
                    comp = (uint8_t *)malloc(compSize ? compSize : 1);
                    if (!comp) {
                        free(dest);
                        set_err(err, errCap, "out of memory");
                        rc = ZIP_EIO;
                        goto done;
                    }
                    if (fseek(f, dataOff, SEEK_SET) != 0 ||
                        fread(comp, 1, compSize, f) != compSize) {
                        free(comp); free(dest);
                        set_err(err, errCap, "cannot read entry data");
                        rc = ZIP_EIO;
                        goto done;
                    }
                    ir = inflate_raw(comp, compSize, dest, uncompSize, &produced);
                    free(comp);
                    if (ir != 0) {
                        free(dest);
                        set_err(err, errCap, "corrupt deflate stream");
                        rc = ZIP_EINFLATE;
                        goto done;
                    }
                } else {
                    free(dest);
                    set_err(err, errCap, "unsupported compression method");
                    goto done;
                }

                if (out) *out = dest; else free(dest);
                if (outLen) *outLen = produced;
                rc = ZIP_OK;
                goto done;
            }

            pos += 46u + nameLen + extraLen + commentLen;
        }

        set_err(err, errCap, "entry not found in archive");
        rc = ZIP_ENOENT;
    }

done:
    if (cd) free(cd);
    if (tail) free(tail);
    fclose(f);
    return rc;
}
