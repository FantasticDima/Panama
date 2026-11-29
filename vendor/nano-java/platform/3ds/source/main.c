/*
 * main.c - J2ME Loader for the Nintendo 3DS.
 *
 * Lists the MIDlet suites in sdmc:/3ds/j2me/apps, shows their manifest
 * metadata, and runs the chosen MIDlet on the portable J2ME runtime.
 */
#include <3ds.h>

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "ctr_platform.h"
#include "../../../src/util/zip.h"

#define MAX_APPS 64
#define MAX_MIDLETS 8

typedef struct AppEntry {
    char path[280];
    char name[64];
    char vendor[48];
    char version[20];
    int  n_midlets;
    char midlet_name[MAX_MIDLETS][48];
    char midlet_class[MAX_MIDLETS][128];
    int  hint_w, hint_h;      /* Nokia display-size hints */
} AppEntry;

static AppEntry apps[MAX_APPS];
static int      app_count;

bool ctr_quit_session;

/* ------------------------------------------------------------------------ */
/* Manifest parsing                                                         */

static void trim(char *s)
{
    char *p = s;
    while (*p == ' ' || *p == '\t')
        p++;
    if (p != s)
        memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' ||
                 s[n - 1] == '\r' || s[n - 1] == '\n'))
        s[--n] = 0;
}

static void set_attr(AppEntry *a, const char *key, const char *val)
{
    if (!strcasecmp(key, "MIDlet-Name"))
        snprintf(a->name, sizeof a->name, "%.63s", val);
    else if (!strcasecmp(key, "MIDlet-Vendor"))
        snprintf(a->vendor, sizeof a->vendor, "%.47s", val);
    else if (!strcasecmp(key, "MIDlet-Version"))
        snprintf(a->version, sizeof a->version, "%.19s", val);
    else if (!strcasecmp(key, "Nokia-MIDlet-Original-Display-Size") ||
             !strcasecmp(key, "Nokia-MIDlet-Target-Display-Size")) {
        int w, h;
        if (sscanf(val, "%d , %d", &w, &h) == 2 ||
            sscanf(val, "%dx%d", &w, &h) == 2) {
            if (w >= 96 && w <= 640 && h >= 96 && h <= 640) {
                a->hint_w = w;
                a->hint_h = h;
            }
        }
    } else if (!strncasecmp(key, "MIDlet-", 7) && isdigit((unsigned char)key[7])) {
        int n = atoi(key + 7);
        if (n < 1 || n > MAX_MIDLETS)
            return;
        char buf[256];
        snprintf(buf, sizeof buf, "%s", val);

        char *parts[3] = {buf, NULL, NULL};
        char *c1 = strchr(buf, ',');
        if (c1) {
            *c1 = 0;
            parts[1] = c1 + 1;
            char *c2 = strchr(parts[1], ',');
            if (c2) {
                *c2 = 0;
                parts[2] = c2 + 1;
            }
        }
        trim(parts[0]);
        if (parts[1])
            trim(parts[1]);
        if (parts[2])
            trim(parts[2]);

        AppEntry *e = a;
        snprintf(e->midlet_name[n - 1], sizeof e->midlet_name[0], "%.47s", parts[0]);
        if (parts[2])
            snprintf(e->midlet_class[n - 1], sizeof e->midlet_class[0], "%.127s", parts[2]);
        else if (parts[1])
            snprintf(e->midlet_class[n - 1], sizeof e->midlet_class[0], "%.127s", parts[1]);
        if (n > e->n_midlets)
            e->n_midlets = n;
    }
}

static void parse_manifest(AppEntry *a, const char *text, size_t len)
{
    char key[64];
    char val[512];
    size_t vl = 0;
    bool pending = false;
    size_t i = 0;

    key[0] = 0;

    while (i < len) {
        size_t j = i;
        while (j < len && text[j] != '\n')
            j++;
        size_t n = j - i;
        if (n && text[i + n - 1] == '\r')
            n--;

        if (n == 0) {
            if (pending) {
                val[vl] = 0;
                set_attr(a, key, val);
                pending = false;
                key[0] = 0;
                vl = 0;
            }
        } else if (text[i] == ' ' && pending) {
            if (n > 1) {
                size_t add = n - 1;
                if (vl + add >= sizeof val)
                    add = sizeof val - 1 - vl;
                memcpy(val + vl, text + i + 1, add);
                vl += add;
            }
        } else {
            if (pending) {
                val[vl] = 0;
                set_attr(a, key, val);
            }
            const char *colon = memchr(text + i, ':', n);
            pending = false;
            vl = 0;
            if (colon) {
                size_t kl = (size_t)(colon - (text + i));
                if (kl >= sizeof key)
                    kl = sizeof key - 1;
                memcpy(key, text + i, kl);
                key[kl] = 0;
                trim(key);
                size_t vs = kl + 1;
                while (vs < n && (text[i + vs] == ' ' || text[i + vs] == '\t'))
                    vs++;
                vl = n - vs;
                if (vl >= sizeof val)
                    vl = sizeof val - 1;
                memcpy(val, text + i + vs, vl);
                val[vl] = 0;
                pending = true;
            }
        }
        i = j + 1;
    }
    if (pending) {
        val[vl] = 0;
        set_attr(a, key, val);
    }
}

static void read_manifest(AppEntry *a)
{
    Zip *z = zip_open_file(a->path);
    if (!z)
        return;
    uint32_t len = 0;
    uint8_t *mf = zip_read_name(z, "META-INF/MANIFEST.MF", &len);
    if (mf && len) {
        parse_manifest(a, (const char *)mf, len);
        free(mf);
    }
    zip_close(z);
}

/* ------------------------------------------------------------------------ */
/* Scanning                                                                 */

static bool is_jar(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && !strcasecmp(n + l - 4, ".jar");
}

static void base_name(const char *path, char *out, size_t cap)
{
    const char *b = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            b = p + 1;
    snprintf(out, cap, "%s", b);
    char *dot = strrchr(out, '.');
    if (dot)
        *dot = 0;
}

static void scan_apps(void)
{
    app_count = 0;

    DIR *d = opendir(CTR_APP_DIR);
    if (!d)
        return;

    struct dirent *e;
    while ((e = readdir(d)) != NULL && app_count < MAX_APPS) {
        if (e->d_name[0] == '.' || !is_jar(e->d_name))
            continue;
        AppEntry *a = &apps[app_count];
        memset(a, 0, sizeof *a);
        snprintf(a->path, sizeof a->path, "%s/%s", CTR_APP_DIR, e->d_name);
        base_name(e->d_name, a->name, sizeof a->name);
        snprintf(a->vendor, sizeof a->vendor, "%s", "unknown");
        snprintf(a->version, sizeof a->version, "%s", "?");
        read_manifest(a);
        app_count++;
    }
    closedir(d);

    for (int i = 1; i < app_count; i++) {
        AppEntry tmp = apps[i];
        int j = i - 1;
        while (j >= 0 && strcasecmp(apps[j].name, tmp.name) > 0) {
            apps[j + 1] = apps[j];
            j--;
        }
        apps[j + 1] = tmp;
    }
}

/* ------------------------------------------------------------------------ */
/* Launcher UI                                                              */

static void draw_details(const AppEntry *a)
{
    ctr_console_use_top();
    consoleClear();
    printf("\x1b[97m\x1b[1;1mJ2ME Loader\x1b[0m \x1b[37mfor Nintendo 3DS\n");
    printf("\x1b[36m==================================================\x1b[0m\n\n");
    printf("\x1b[97m%s\n", a->name);
    printf("\x1b[37mVendor   %s\n", a->vendor);
    printf("Version  %s\n", a->version);
    if (a->hint_w)
        printf("Screen   %dx%d (declared by the game)\n", a->hint_w, a->hint_h);
    printf("MIDlets  %d\n\n", a->n_midlets);
    int shown = a->n_midlets > 5 ? 5 : a->n_midlets;
    for (int i = 0; i < shown; i++)
        printf("\x1b[33m  %d. %s\x1b[37m\n     %s\n", i + 1,
               a->midlet_name[i][0] ? a->midlet_name[i] : "(unnamed)",
               a->midlet_class[i]);
    if (a->n_midlets > shown)
        printf("\x1b[37m  ... and %d more\n", a->n_midlets - shown);

    printf("\n\x1b[36mControls\x1b[37m\n");
    printf("  A fire   B soft right   START soft left\n");
    printf("  X 5   Y 0   L *   R #   SELECT menu\n");
    printf("  D-pad / circle pad: arrows, touch keypad below\n");
    printf("\n\x1b[36mX on an app:\x1b[37m screen size, rotation, FPS.\n");
    ctr_console_present_top();
}

static void draw_list(int cursor, int scroll)
{
    ctr_console_use_bottom();
    consoleClear();
    printf("\x1b[97;44m %-38s\x1b[0m\n", "Applications on the SD card");

    const int rows = 18;
    if (app_count == 0) {
        printf("\n No .jar files found.\n\n Copy MIDlet suites to:\n   %s\n",
               CTR_APP_DIR);
    } else {
        for (int i = 0; i < rows && scroll + i < app_count; i++) {
            int idx = scroll + i;
            const AppEntry *a = &apps[idx];
            printf("%s\x1b[%sm%-36.36s\x1b[0m\n",
                   idx == cursor ? "\x1b[30;47m>" : " ",
                   idx == cursor ? "30;47" : "37", a->name);
        }
    }
    printf("\x1b[29;1H\x1b[36m%d app(s)\x1b[0m\n", app_count);
    printf("\x1b[30;1H\x1b[36mA run  X settings  START rescan  B exit\x1b[0m");
    ctr_console_present_bottom();
}

/* Lets the user choose one MIDlet of a suite. Returns false if cancelled,
 * otherwise sets *cls (NULL means "let the runtime use the first one"). */
static bool choose_midlet(const AppEntry *a, const char **cls)
{
    int cursor = 0;
    for (;;) {
        ctr_console_use_bottom();
        consoleClear();
        printf("\x1b[97;44m %-38s\x1b[0m\n\n", "Choose a MIDlet");
        for (int i = 0; i < a->n_midlets; i++)
            printf("%s %-34.34s\n", i == cursor ? "\x1b[30;47m>" : " ",
                   a->midlet_name[i][0] ? a->midlet_name[i] : a->midlet_class[i]);
        printf("\n\x1b[36mA start   B cancel\x1b[0m");
        ctr_console_present_bottom();

        gspWaitForVBlank();
        hidScanInput();
        u32 k = hidKeysDown();
        if (k & KEY_B)
            return false;
        if (k & KEY_A) {
            *cls = a->midlet_class[cursor][0] ? a->midlet_class[cursor] : NULL;
            return true;
        }
        if ((k & KEY_DOWN) && cursor + 1 < a->n_midlets)
            cursor++;
        if ((k & KEY_UP) && cursor > 0)
            cursor--;
    }
}

/* ------------------------------------------------------------------------ */
/* Running a MIDlet                                                         */

static int run_midlet(const char *jar, const char *midlet, const CtrSettings *s,
                      void *stack_base)
{
    ctr_quit_session = false;

    uint32_t free_mem = osGetMemRegionFree(MEMREGION_APPLICATION);
    size_t reserve = 12u << 20;
    size_t heap = free_mem > reserve + (10u << 20) ? free_mem - reserve : (10u << 20);
    if (heap > (48u << 20))
        heap = 48u << 20;

    bool failed = false;
    ctr_run_vm(jar, midlet, s, heap, stack_base, &failed);
    return failed ? 1 : 0;
}

static bool ini_exists(const char *jar)
{
    char path[320];
    snprintf(path, sizeof path, "%s.ini", jar);
    FILE *f = fopen(path, "r");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------------ */
/* Settings editor                                                          */

/* Common phone screen sizes, in the order the editor cycles through them. */
static const struct { int w, h; } size_presets[] = {
    {128, 128}, {128, 160}, {176, 208}, {176, 220}, {208, 208},
    {240, 260}, {240, 320}, {320, 240}, {352, 416}, {360, 640},
    {480, 640}, {640, 480},
};
#define N_SIZES ((int)(sizeof size_presets / sizeof size_presets[0]))

static int find_size(int w, int h)
{
    for (int i = 0; i < N_SIZES; i++)
        if (size_presets[i].w == w && size_presets[i].h == h)
            return i;
    return -1;
}

static int cycle_rotate(int r, int dir)
{
    if (dir > 0)
        return r < 0 ? 1 : r ? 0 : -1;
    return r < 0 ? 0 : r ? -1 : 1;
}

static void draw_settings(const AppEntry *a, const CtrSettings *s, int cursor)
{
    ctr_console_use_bottom();
    consoleClear();
    printf("\x1b[97;44m %-38s\x1b[0m\n\n", "Game settings");
    printf("%.39s\n\n", a->name);

    const char *rotate = s->rotate < 0 ? "auto" : s->rotate ? "on" : "off";
    printf("%s Screen size  %3dx%-3d\x1b[0m\n",
           cursor == 0 ? "\x1b[30;47m>" : " ", s->w, s->h);
    printf("%s Rotate       %s\x1b[0m\n",
           cursor == 1 ? "\x1b[30;47m>" : " ", rotate);
    printf("%s FPS counter  %s\x1b[0m\n",
           cursor == 2 ? "\x1b[30;47m>" : " ", s->show_fps ? "on" : "off");
    printf("\n");
    printf("  Left / right changes the value.\n");
    printf("  The rotation default turns portrait\n");
    printf("  games sideways to fill the top screen.\n");
    printf("\n  B  back (changes are kept)\n");
    printf("  Y  restore the defaults\n");
    ctr_console_present_bottom();
}

static void edit_settings(AppEntry *a)
{
    CtrSettings s;
    if (ini_exists(a->path)) {
        ctr_settings_load(a->path, &s);
    } else {
        ctr_settings_defaults(&s);
        if (a->hint_w) {
            s.w = a->hint_w;
            s.h = a->hint_h;
        }
    }

    int cursor = 0;
    for (;;) {
        draw_settings(a, &s, cursor);
        gspWaitForVBlank();
        hidScanInput();
        u32 k = hidKeysDown();

        if (k & (KEY_B | KEY_A))
            break;
        if (k & KEY_Y) {
            ctr_settings_defaults(&s);
            if (a->hint_w) {
                s.w = a->hint_w;
                s.h = a->hint_h;
            }
        }
        if ((k & KEY_UP) && cursor > 0)
            cursor--;
        if ((k & KEY_DOWN) && cursor < 2)
            cursor++;

        if (k & (KEY_LEFT | KEY_RIGHT)) {
            int dir = (k & KEY_RIGHT) ? 1 : -1;
            if (cursor == 0) {
                int i = find_size(s.w, s.h);
                if (i < 0)
                    i = dir > 0 ? 0 : N_SIZES - 1;
                else
                    i = (i + dir + N_SIZES) % N_SIZES;
                s.w = size_presets[i].w;
                s.h = size_presets[i].h;
            } else if (cursor == 1) {
                s.rotate = cycle_rotate(s.rotate, dir);
            } else {
                s.show_fps = !s.show_fps;
            }
        }
    }

    ctr_settings_save(a->path, &s);
}

static void launch(const AppEntry *a, void *stack_base)
{
    const char *midlet = NULL;
    if (a->n_midlets > 1 && !choose_midlet(a, &midlet))
        return;

    CtrSettings s;
    if (ini_exists(a->path)) {
        ctr_settings_load(a->path, &s);
    } else {
        ctr_settings_defaults(&s);
        if (a->hint_w) {
            s.w = a->hint_w;
            s.h = a->hint_h;
        }
        ctr_settings_save(a->path, &s);
    }

    int rc = run_midlet(a->path, midlet, &s, stack_base);
    if (rc) {
        ctr_console_use_bottom();
        consoleClear();
        printf("\x1b[97;41m The MIDlet stopped \x1b[0m\n\n");
        ctr_log_tail(14);
        printf("\nPress A to return to the launcher.");
        ctr_console_present_bottom();
        for (;;) {
            gspWaitForVBlank();
            hidScanInput();
            if (hidKeysDown() & KEY_A)
                break;
            if (!aptMainLoop())
                break;
        }
    }
}

/* ------------------------------------------------------------------------ */
/* Entry point                                                              */

int main(int argc, char **argv)
{
    int stack_base;

    (void)argc;
    (void)argv;

    ctr_platform_init();
    scan_apps();

    int cursor = 0, scroll = 0;
    int drawn_cursor = -1, drawn_scroll = -1, drawn_count = -1;

    while (aptMainLoop()) {
        if (cursor != drawn_cursor || scroll != drawn_scroll ||
            app_count != drawn_count) {
            AppEntry none;
            memset(&none, 0, sizeof none);
            snprintf(none.name, sizeof none.name, "No applications");
            draw_details(app_count ? &apps[cursor] : &none);
            draw_list(cursor, scroll);
            drawn_cursor = cursor;
            drawn_scroll = scroll;
            drawn_count = app_count;
        }

        gspWaitForVBlank();
        hidScanInput();
        u32 k = hidKeysDown();

        if (k & KEY_B)
            break;
        if (k & KEY_START) {
            scan_apps();
            if (cursor >= app_count)
                cursor = app_count ? app_count - 1 : 0;
            if (scroll > cursor)
                scroll = cursor;
            continue;
        }
        if (app_count == 0)
            continue;
        if ((k & KEY_DOWN) && cursor + 1 < app_count) {
            cursor++;
            if (cursor >= scroll + 18)
                scroll = cursor - 17;
        }
        if ((k & KEY_UP) && cursor > 0) {
            cursor--;
            if (cursor < scroll)
                scroll = cursor;
        }
        if ((k & KEY_R) && cursor + 10 < app_count) {
            cursor += 10;
            if (cursor >= scroll + 18)
                scroll = cursor - 17;
        }
        if ((k & KEY_L) && cursor >= 10) {
            cursor -= 10;
            if (cursor < scroll)
                scroll = cursor;
        }
        if (k & KEY_X) {
            edit_settings(&apps[cursor]);
            drawn_cursor = -1;
            continue;
        }
        if (k & KEY_A) {
            launch(&apps[cursor], &stack_base);
            drawn_cursor = -1;   /* the game may have changed the settings */
        }
    }

    gfxExit();
    return 0;
}
