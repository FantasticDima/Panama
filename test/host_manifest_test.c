/* Host-side smoke test for the 3DS JAR reader (not part of the 3DS build). */
#include <stdio.h>
#include <string.h>
#include "../ctr/source/manifest.h"

int main(int argc, char **argv)
{
    Manifest m;
    char err[256];

    if (argc < 2) {
        fprintf(stderr, "usage: %s <file.jar>\n", argv[0]);
        return 2;
    }

    int rc = manifest_read(argv[1], &m, err, sizeof err);
    if (rc != 0) {
        printf("FAIL rc=%d err=%s\n", rc, err);
        return 1;
    }

    printf("OK\n");
    printf("name=%s\n", m.name);
    printf("vendor=%s\n", m.vendor);
    printf("version=%s\n", m.version);
    printf("profile=%s\n", m.profile);
    printf("config=%s\n", m.config);
    printf("midlets=%d\n", m.midletCount);
    for (int i = 0; i < m.midletCount; i++)
        printf("midlet%d=|%s|%s|%s|\n", i + 1, m.midlets[i].name, m.midlets[i].icon, m.midlets[i].klass);
    return 0;
}
