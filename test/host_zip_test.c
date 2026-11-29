/* throwaway: extract one entry with our zip.c, for cross-checking vs python */
#include <stdio.h>
#include <stdlib.h>
#include "../ctr/source/zip.h"

int main(int argc, char **argv)
{
    unsigned char *buf = NULL;
    size_t len = 0;
    char err[256];

    if (argc < 3) { fprintf(stderr, "usage: %s <jar> <entry> [outfile]\n", argv[0]); return 2; }
    size_t cap = 64u * 1024u * 1024u;
    int rc = zip_extract(argv[1], argv[2], &buf, cap, &len, err, sizeof err);
    if (rc != 0) { printf("FAIL rc=%d err=%s\n", rc, err); return 1; }
    printf("OK len=%zu\n", len);
    if (argc > 3) {
        FILE *f = fopen(argv[3], "wb");
        if (!f) { perror("fopen"); return 1; }
        fwrite(buf, 1, len, f);
        fclose(f);
    }
    free(buf);
    return 0;
}
