/*
 * manifest.c -- parse MIDlet attributes out of a JAR manifest.
 */
#include "manifest.h"
#include "zip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MF_MAX_SIZE (256 * 1024)
#define MF_KEY_MAX  96
#define MF_VAL_MAX  1024

static void copy_trim(char *dst, size_t cap, const char *src, size_t len)
{
    while (len && (*src == ' ' || *src == '\t')) {
        src++;
        len--;
    }
    while (len && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                   src[len - 1] == '\r' || src[len - 1] == '\n'))
        len--;
    if (len >= cap)
        len = cap - 1;
    if (len)
        memcpy(dst, src, len);
    dst[len] = '\0';
}

static void put(char *dst, size_t cap, const char *val)
{
    copy_trim(dst, cap, val, strlen(val));
}

static void parse_midlet_entry(MfMidlet *md, const char *val)
{
    const char *c1 = strchr(val, ',');
    const char *c2;

    memset(md, 0, sizeof *md);
    if (!c1) {
        put(md->name, sizeof md->name, val);
        return;
    }
    copy_trim(md->name, sizeof md->name, val, (size_t)(c1 - val));

    c2 = strchr(c1 + 1, ',');
    if (!c2) {
        put(md->klass, sizeof md->klass, c1 + 1);
        return;
    }
    copy_trim(md->icon, sizeof md->icon, c1 + 1, (size_t)(c2 - (c1 + 1)));
    put(md->klass, sizeof md->klass, c2 + 1);
}

static void commit(Manifest *m, const char *key, const char *val)
{
    if (!strcmp(key, "MIDlet-Name")) {
        put(m->name, sizeof m->name, val);
    } else if (!strcmp(key, "MIDlet-Vendor")) {
        put(m->vendor, sizeof m->vendor, val);
    } else if (!strcmp(key, "MIDlet-Version")) {
        put(m->version, sizeof m->version, val);
    } else if (!strcmp(key, "MicroEdition-Profile")) {
        put(m->profile, sizeof m->profile, val);
    } else if (!strcmp(key, "MicroEdition-Configuration")) {
        put(m->config, sizeof m->config, val);
    } else if (!strncmp(key, "MIDlet-", 7)) {
        int n = atoi(key + 7);

        if (n >= 1 && n <= MF_MAX_MIDLETS) {
            parse_midlet_entry(&m->midlets[n - 1], val);
            if (n > m->midletCount)
                m->midletCount = n;
        }
    }
}

int manifest_read(const char *jarPath, Manifest *m, char *err, size_t errCap)
{
    unsigned char *buf = NULL;
    size_t len = 0, i = 0;
    char key[MF_KEY_MAX];
    char val[MF_VAL_MAX];
    size_t vl = 0;
    int rc;

    memset(m, 0, sizeof *m);
    key[0] = '\0';
    val[0] = '\0';

    rc = zip_extract(jarPath, "META-INF/MANIFEST.MF", &buf, MF_MAX_SIZE, &len,
                     err, errCap);
    if (rc != ZIP_OK)
        return rc;

    while (i < len) {
        size_t j = i, lineLen;

        while (j < len && buf[j] != '\n')
            j++;
        lineLen = j - i;
        if (lineLen && buf[i + lineLen - 1] == '\r')
            lineLen--;

        if (lineLen == 0) {
            if (key[0]) {
                val[vl] = '\0';
                commit(m, key, val);
                key[0] = '\0';
                vl = 0;
            }
        } else if (buf[i] == ' ') {
            /* continuation of the previous value */
            if (key[0] && lineLen > 1) {
                size_t add = lineLen - 1;
                if (vl + add >= sizeof val)
                    add = sizeof val - 1 - vl;
                memcpy(val + vl, buf + i + 1, add);
                vl += add;
                val[vl] = '\0';
            }
        } else {
            const unsigned char *colon = memchr(buf + i, ':', lineLen);
            size_t kl, vs;

            if (key[0]) {
                val[vl] = '\0';
                commit(m, key, val);
            }
            if (!colon) {
                key[0] = '\0';
                vl = 0;
                i = j + 1;
                continue;
            }
            kl = (size_t)(colon - (buf + i));
            if (kl >= sizeof key)
                kl = sizeof key - 1;
            memcpy(key, buf + i, kl);
            key[kl] = '\0';

            vs = kl + 1;
            while (vs < lineLen && (buf[i + vs] == ' ' || buf[i + vs] == '\t'))
                vs++;
            vl = lineLen - vs;
            if (vl >= sizeof val)
                vl = sizeof val - 1;
            memcpy(val, buf + i + vs, vl);
            val[vl] = '\0';
        }
        i = j + 1;
    }

    if (key[0]) {
        val[vl] = '\0';
        commit(m, key, val);
    }

    free(buf);
    return ZIP_OK;
}
