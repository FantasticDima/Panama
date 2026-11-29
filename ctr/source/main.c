/*
 * main.c -- J2ME Loader for Nintendo 3DS
 *
 * Milestone 2 frontend: browse JARs on the SD card, read each MIDlet suite's
 * manifest, and present the MIDlet(s) it declares.
 *
 * The phoneME runtime is not linked in yet; this builds the application
 * shell, the JAR reader and the metadata layer that the launcher needs.
 */
#include <3ds.h>

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "manifest.h"
#include "zip.h"

#define JAR_DIR        "sdmc:/3ds/j2me/apps"
#define MAX_JARS       64
#define JAR_NAME_MAX   96
#define JAR_PATH_MAX   192

typedef struct {
    char name[JAR_NAME_MAX];
    char path[JAR_PATH_MAX];
} JarEntry;

static JarEntry jars[MAX_JARS];
static int jarCount = 0;

static int is_jar_name(const char *n)
{
    size_t l = strlen(n);

    if (l < 5)
        return 0;
    return tolower((unsigned char)n[l - 4]) == '.' &&
           tolower((unsigned char)n[l - 3]) == 'j' &&
           tolower((unsigned char)n[l - 2]) == 'a' &&
           tolower((unsigned char)n[l - 1]) == 'r';
}

static void scan_jars(void)
{
    DIR *d;
    struct dirent *e;

    jarCount = 0;
    d = opendir(JAR_DIR);
    if (!d)
        return;

    while ((e = readdir(d)) != NULL && jarCount < MAX_JARS) {
        if (e->d_name[0] == '.')
            continue;
        if (!is_jar_name(e->d_name))
            continue;
        snprintf(jars[jarCount].name, JAR_NAME_MAX, "%s", e->d_name);
        snprintf(jars[jarCount].path, JAR_PATH_MAX, "%s/%s", JAR_DIR, e->d_name);
        jarCount++;
    }
    closedir(d);

    /* simple alphabetical sort */
    for (int i = 1; i < jarCount; i++) {
        JarEntry tmp = jars[i];
        int j = i - 1;

        while (j >= 0 && strcasecmp(jars[j].name, tmp.name) > 0) {
            jars[j + 1] = jars[j];
            j--;
        }
        jars[j + 1] = tmp;
    }
}

static void draw_header(void)
{
    printf("\x1b[0;0H");
    printf("\x1b[1;37m J2ME Loader \x1b[0;33mfor Nintendo 3DS\x1b[0m\n");
    printf(" ------------------------------------------------\n");
}

static void draw_list(int cursor)
{
    consoleClear();
    draw_header();

    if (jarCount == 0) {
        printf("\n No applications found.\n\n");
        printf(" Copy .jar files to:\n");
        printf("   %s\n", JAR_DIR);
    } else {
        printf("\n");
        for (int i = 0; i < jarCount; i++)
            printf(" %c %-42.42s\n", i == cursor ? '>' : ' ', jars[i].name);
    }

    printf("\n ------------------------------------------------\n");
    printf(" A details   START rescan\n");
    printf(" B exit      %d app(s)\n", jarCount);
}

static void show_details(const JarEntry *j)
{
    Manifest m;
    char err[128];

    consoleClear();
    draw_header();
    printf("\n %s\n\n", j->name);

    if (manifest_read(j->path, &m, err, sizeof err) != ZIP_OK) {
        printf(" Could not read this JAR:\n   %s\n", err);
        printf("\n\n B back");
        return;
    }

    printf(" Name     %s\n", m.name[0] ? m.name : "(missing)");
    printf(" Vendor   %s\n", m.vendor[0] ? m.vendor : "(missing)");
    printf(" Version  %s\n", m.version[0] ? m.version : "(missing)");
    printf(" Profile  %s\n", m.profile[0] ? m.profile : "(missing)");
    printf(" Config   %s\n\n", m.config[0] ? m.config : "(missing)");

    if (m.midletCount == 0) {
        printf(" No MIDlet-N attribute: this is not\n a MIDlet suite.\n");
    } else {
        printf(" MIDlets (%d):\n", m.midletCount);
        for (int i = 0; i < m.midletCount; i++)
            printf("  %d. %s\n     %s\n", i + 1, m.midlets[i].name,
                   m.midlets[i].klass);
    }

    printf("\n\n B back   (runtime not linked yet)");
}

int main(int argc, char **argv)
{
    int cursor = 0;
    int running = 1;

    (void)argc;
    (void)argv;

    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);

    scan_jars();
    draw_list(cursor);

    while (aptMainLoop() && running) {
        hidScanInput();

        if (hidKeysDown() & KEY_B)
            break;
        if (hidKeysDown() & KEY_START) {
            scan_jars();
            if (cursor >= jarCount)
                cursor = jarCount ? jarCount - 1 : 0;
            draw_list(cursor);
        }
        if (jarCount == 0)
            continue;

        if (hidKeysDown() & KEY_DOWN) {
            cursor = (cursor + 1) % jarCount;
            draw_list(cursor);
        }
        if (hidKeysDown() & KEY_UP) {
            cursor = (cursor + jarCount - 1) % jarCount;
            draw_list(cursor);
        }
        if (hidKeysDown() & KEY_A) {
            show_details(&jars[cursor]);
            while (aptMainLoop() && !(hidKeysDown() & (KEY_B | KEY_A))) {
                hidScanInput();
                svcSleepThread(16000000LL);
            }
            draw_list(cursor);
        }
    }

    gfxExit();
    return 0;
}
