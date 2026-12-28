/*
 * main.c - J2ME Loader for the Nintendo 3DS.
 *
 * Lists the MIDlet suites in sdmc:/3ds/j2me/apps, shows their manifest
 * metadata, and runs the chosen MIDlet on the portable J2ME runtime.
 */
#include <3ds.h>

#include <ctype.h>
#include <dirent.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "ctr_platform.h"
#include "ui.h"
#include "../../../src/util/zip.h"
#include "../../../src/util/png.h"

#define MAX_MIDLETS 8

/* libctru otherwise assigns up to 32 MiB to linear memory. Only display
 * buffers, the camera and DSP need it; Java objects use the normal heap. */
u32 __ctru_linear_heap_size = 8u << 20;

typedef struct AppEntry {
    char path[280];
    char jad[280], jar_url[280], icon[192], first_icon[192];
    char name[64];
    char vendor[48];
    char version[20];
    int  n_midlets;
    char midlet_name[MAX_MIDLETS][48];
    char midlet_class[MAX_MIDLETS][128];
    int  hint_w, hint_h;      /* Nokia display-size hints */
} AppEntry;

static AppEntry **apps;
static int app_count, capacity;
static bool incomplete;

static int by_file(const void *p, const void *q)
{
    const AppEntry *a = *(AppEntry *const *)p, *b = *(AppEntry *const *)q;
    return strcasecmp(a->path, b->path);
}

static int by_title(const void *p, const void *q)
{
    const AppEntry *a = *(AppEntry *const *)p, *b = *(AppEntry *const *)q;
    int cmp = strcasecmp(a->name, b->name);
    return cmp ? cmp : by_file(p, q);
}

static AppEntry *find_jar(const char *file)
{
    int lo = 0, hi = app_count;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        int c = strcasecmp(file, strrchr(apps[mid]->path, '/') + 1);
        if (!c) return apps[mid];
        if (c < 0) hi = mid;
        else lo = mid + 1;
    }
    return NULL;
}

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
    if (!strcasecmp(key, "MIDlet-Jar-URL"))
        snprintf(a->jar_url, sizeof a->jar_url, "%.279s", val);
    else if (!strcasecmp(key, "MIDlet-Icon"))
        snprintf(a->icon, sizeof a->icon, "%.191s", val);
    else if (!strcasecmp(key, "MIDlet-Name"))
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
        if (n == 1 && parts[2])
            snprintf(a->first_icon, sizeof a->first_icon, "%.191s", parts[1]);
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
        while (j < len && text[j] != '\n' && text[j] != '\r')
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
        if (i < len && text[j] == '\r' && text[i] == '\n')
            i++;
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
    }
    free(mf);
    zip_close(z);
}

char *ctr_read_jad(const char *path)
{
    if (!path || !*path) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *data = malloc(65537);
    size_t n = data ? fread(data, 1, 65537, f) : 0;
    bool ok = n && n <= 65536 && !ferror(f) && !memchr(data, 0, n);
    fclose(f);
    if (!ok) {
        free(data);
        return NULL;
    }
    data[n] = 0;
    if (n >= 3 && !memcmp(data, "\xef\xbb\xbf", 3))
        memmove(data, data + 3, n - 2);
    return data;
}

/* Match against already scanned files only. Never open a descriptor URL. */
static void attach_jad(const char *name)
{
    char path[280];
    if (snprintf(path, sizeof path, "%s/%s", CTR_APP_DIR, name) >= (int)sizeof path)
        return;
    char *data = ctr_read_jad(path);
    if (!data) return;
    AppEntry meta = {0};
    parse_manifest(&meta, data, strlen(data));
    trim(meta.jar_url);
    meta.jar_url[strcspn(meta.jar_url, "?#")] = 0;
    char *url = strrchr(meta.jar_url, '/');
    url = url ? url + 1 : meta.jar_url;
    char *space;
    while ((space = strstr(url, "%20"))) {
        *space = ' ';
        memmove(space + 1, space + 3, strlen(space + 3) + 1);
    }
    AppEntry *match = *url ? find_jar(url) : NULL;
    if (!match) {
        char fallback[280];
        snprintf(fallback, sizeof fallback, "%s", name);
        strcpy(fallback + strlen(fallback) - 4, ".jar");
        match = find_jar(fallback);
    }
    if (match && !match->jad[0]) {
        strcpy(match->jad, path);
        parse_manifest(match, data, strlen(data));
    }
    free(data);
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
    while (app_count) free(apps[--app_count]);
    incomplete = false;

    DIR *d = opendir(CTR_APP_DIR);
    if (!d)
        return;

    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || !is_jar(e->d_name))
            continue;
        if (app_count == capacity) {
            int next = capacity ? capacity * 2 : 128;
            AppEntry **grown = realloc(apps, next * sizeof *apps);
            if (!grown) { incomplete = true; break; }
            apps = grown;
            capacity = next;
        }
        AppEntry *a = calloc(1, sizeof *a);
        if (!a) { incomplete = true; break; }
        if (snprintf(a->path, sizeof a->path, "%s/%s", CTR_APP_DIR, e->d_name)
            >= (int)sizeof a->path) { free(a); incomplete = true; continue; }
        base_name(e->d_name, a->name, sizeof a->name);
        snprintf(a->vendor, sizeof a->vendor, "%s", "unknown");
        snprintf(a->version, sizeof a->version, "%s", "?");
        read_manifest(a);
        apps[app_count++] = a;
    }
    if (app_count > 1) qsort(apps, app_count, sizeof *apps, by_file);
    rewinddir(d);
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        if (n > 4 && e->d_name[0] != '.' && !strcasecmp(e->d_name + n - 4, ".jad"))
            attach_jad(e->d_name);
    }
    closedir(d);

    if (app_count > 1) qsort(apps, app_count, sizeof *apps, by_title);
}

/* ------------------------------------------------------------------------ */
/* Launcher UI                                                              */

#define LIST_ROWS 11
#define LIST_W    37

static const UiHint launcher_hints[] = {
    { "A", "run" }, { "X", "setup" }, { "START", "rescan" },
    { "B", "exit" },
};

/* A small coffee cup, used on the empty screen. */
static void draw_cup(UiScreen *s, int x, int y)
{
    static const char *art[] = {
        "  ( (   ",
        "   ) )  ",
        "........",
        "|      |]",
        "\\      /",
        " `----' ",
    };

    for (int i = 0; i < 6; i++)
        ui_text(s, x, y + i, UI_ACCENT, UI_PANEL, art[i]);
}

typedef struct {
    int w, h;
    uint32_t *pixels;
} Icon;

static void icon_row(void *ctx, int y, int x, int step, const uint32_t *row, int n)
{
    Icon *icon = ctx;
    for (int i = 0; i < n; i++, x += step)
        icon->pixels[y * icon->w + x] = row[i];
}

static void draw_icon(const AppEntry *a)
{
    const char *path = a->icon[0] ? a->icon : a->first_icon;
    while (*path == '/') path++;
    if (!*path) return;
    Zip *z = zip_open_file(a->path);
    if (!z) return;
    ZipEntry *e = zip_find(z, path);
    uint32_t len;
    uint8_t *png = e && e->usize <= 262144 && e->csize <= 262144
                 ? zip_read(z, e, &len) : NULL;
    zip_close(z);
    PngInfo info;
    if (png && png_info(png, len, &info) && info.width <= 256 && info.height <= 256) {
        Icon icon = {info.width, info.height, calloc(info.width * info.height, sizeof(uint32_t))};
        if (icon.pixels && png_decode(png, len, icon_row, &icon)) {
            int side = icon.w > icon.h ? icon.w : icon.h;
            int w = (icon.w * 32 + side - 1) / side;
            int h = (icon.h * 32 + side - 1) / side;
            uint16_t *fb = ui_image(UI_TOP);
            for (int x = 0; x < w; x++)
                for (int y = 0; y < h; y++) {
                    uint32_t p = icon.pixels[(y * icon.h / h) * icon.w + x * icon.w / w];
                    if (p >> 31)
                        fb[(352 + (32-w)/2 + x)*240 + 239 - 32 - (32-h)/2 - y] =
                            UI_RGB(p >> 16, p >> 8, p & 255);
                }
        }
        free(icon.pixels);
    }
    free(png);
}

static void draw_details(const AppEntry *a)
{
    UiScreen *s = ui_screen(UI_TOP);

    ui_panel(s, "PANAMA", "J2ME LOADER");

    if (!a) {
        ui_text(s, 2, 5, UI_ACCENT, UI_PANEL, "NO APPLICATIONS");
        ui_text(s, 2, 7, UI_TEXT, UI_PANEL, "No .jar files were found.");
        ui_text(s, 2, 9, UI_TEXT, UI_PANEL, "Copy MIDlet suites to:");
        ui_text(s, 4, 10, UI_WHITE, UI_PANEL, CTR_APP_DIR);
        ui_text(s, 2, 12, UI_DIM, UI_PANEL, "Then press START to scan again.");
        draw_cup(s, 38, 5);
        ui_panel_status(s, launcher_hints, 4);
        return;
    }

    ui_wrap(s, 2, 4, 40, 2, UI_WHITE, UI_PANEL, a->name);

    /* One attribute per row, with a blank line between them. A single wide
     * column reads better than two cramped ones when the values can be
     * long vendor or version strings. */
    ui_textn(s, 2, 7, 40, UI_SEL_BG, UI_PANEL, a->vendor);

    ui_text(s, 2, 9, UI_DIM, UI_PANEL, "VERSION");
    ui_textn(s, 12, 9, 36, UI_TEXT, UI_PANEL, a->version);

    ui_text(s, 2, 11, UI_DIM, UI_PANEL, "SCREEN");
    if (a->hint_w)
        ui_printf(s, 12, 11, UI_TEXT, UI_PANEL, "%d x %d", a->hint_w,
                  a->hint_h);
    else
        ui_text(s, 12, 11, UI_DIM, UI_PANEL, "not declared");

    const char *base = strrchr(a->path, '/');
    ui_text(s, 2, 13, UI_DIM, UI_PANEL, a->jad[0] ? "JAR + JAD" : "JAR");
    ui_textn(s, 12, 13, 36, UI_TEXT, UI_PANEL, base ? base + 1 : a->path);

    /* The MIDlet list gets its own frame, so the lower half of the panel is
     * a list pane instead of empty navy. The count sits on the frame. */
    char count[16];
    snprintf(count, sizeof count, "%d", a->n_midlets);
    ui_box_title(s, 1, 15, 48, 12, "MIDLETS", count);

    int shown = a->n_midlets > 5 ? 5 : a->n_midlets;
    for (int i = 0; i < shown; i++) {
        int y = 16 + i * 2;
        const char *name = a->midlet_name[i][0] ? a->midlet_name[i]
                                                : a->midlet_class[i];
        ui_printf(s, 3, y, UI_ACCENT, UI_PANEL, "%d.", i + 1);
        ui_textn(s, 6, y, 41, UI_WHITE, UI_PANEL, name);
        ui_textn(s, 7, y + 1, 40, UI_DIM, UI_PANEL, a->midlet_class[i]);
    }

    ui_panel_status(s, launcher_hints, 4);
}

static void draw_scrollbar(UiScreen *s, int scroll)
{
    if (app_count <= LIST_ROWS)
        return;

    const int x = 38;
    const int top = 5, track_h = LIST_ROWS * 2 - 2;

    ui_cell(s, x, top, UI_UARROW, UI_DIM, UI_PANEL);
    ui_cell(s, x, top + track_h + 1, UI_DARROW, UI_DIM, UI_PANEL);

    for (int i = 0; i < track_h; i++)
        ui_cell(s, x, top + 1 + i, UI_SHADE, UI_RGB(64, 64, 80), UI_PANEL);

    int thumb = track_h * LIST_ROWS / app_count;
    if (thumb < 1)
        thumb = 1;
    if (thumb > track_h)
        thumb = track_h;

    int max_scroll = app_count - LIST_ROWS;
    int pos = max_scroll > 0 ? (track_h - thumb) * scroll / max_scroll : 0;

    for (int i = 0; i < thumb; i++)
        ui_cell(s, x, top + 1 + pos + i, UI_BLOCK, UI_TEXT, UI_PANEL);
}

static void draw_list(int cursor, int scroll)
{
    UiScreen *s = ui_screen(UI_BOTTOM);
    char right[16];

    snprintf(right, sizeof right, "%d / %d", app_count ? cursor + 1 : 0,
             app_count);
    ui_panel(s, "LIBRARY", right);

    if (app_count == 0) {
        ui_text(s, 3, 6, UI_ACCENT, UI_PANEL, "No .jar files found.");
        ui_text(s, 3, 8, UI_TEXT, UI_PANEL, "Copy MIDlet suites to");
        ui_text(s, 3, 9, UI_WHITE, UI_PANEL, CTR_APP_DIR);
        ui_text(s, 3, 11, UI_DIM, UI_PANEL, "and press START.");
        ui_panel_status(s, launcher_hints, 4);
        return;
    }

    ui_text(s, 2, 3, incomplete ? UI_ACCENT : UI_DIM, UI_PANEL,
            incomplete ? "Partial scan: memory or path limit" : "L/R: 10   Left/Right: 100   Tap: A");

    for (int i = 0; i < LIST_ROWS && scroll + i < app_count; i++) {
        int idx = scroll + i;
        int y = 5 + i * 2;
        bool sel = idx == cursor;
        uint16_t fg = sel ? UI_SEL_FG : UI_TEXT;
        uint16_t bg = sel ? UI_SEL_BG : (i % 2 ? UI_PANEL_LO : UI_PANEL);

        ui_fill(s, 1, y, LIST_W, 2, ' ', fg, bg);
        ui_text(s, 2, y, sel ? UI_SEL_FG : UI_ACCENT, bg,
                sel ? "\x10" : " ");
        ui_textn(s, 4, y, 27, fg, bg, apps[idx]->name);
        if (strlen(apps[idx]->name) > 27)
            ui_text(s, 4 + 24, y, fg, bg, "...");
        ui_text_right(s, 36, y, sel ? UI_SEL_FG : UI_DIM, bg,
                      apps[idx]->jad[0] ? "JAD" : "JAR");
        if (strcmp(apps[idx]->vendor, "unknown"))
            ui_textn(s, 4, y + 1, 32, sel ? UI_PANEL_LO : UI_DIM, bg, apps[idx]->vendor);
    }

    draw_scrollbar(s, scroll);
    ui_panel_status(s, launcher_hints, 4);
}

/* Lets the user choose one MIDlet of a suite. Returns false if cancelled,
 * otherwise sets *cls (NULL means "let the runtime use the first one"). */
static bool choose_midlet(const AppEntry *a, const char **cls)
{
    int cursor = 0;

    for (;;) {
        UiScreen *u = ui_screen(UI_BOTTOM);
        const int w = 34;
        const int h = a->n_midlets + 7;
        const int x = (u->w - w) / 2;
        const int y = (u->h - h) / 2;
        const UiHint hint[] = { { "A", "start" }, { "B", "cancel" } };

        ui_texture(u, UI_RGB(56, 56, 72), UI_BG);
        ui_dialog(u, x, y, w, h, "SELECT MIDLET");

        for (int i = 0; i < a->n_midlets; i++) {
            int ry = y + 3 + i;
            bool sel = i == cursor;
            uint16_t fg = sel ? UI_SEL_FG : UI_TEXT;
            uint16_t bg = sel ? UI_SEL_BG : UI_PANEL;

            if (sel)
                ui_select_row(u, x + 1, ry, w - 2);
            ui_text(u, x + 2, ry, sel ? UI_SEL_FG : UI_ACCENT, bg,
                    sel ? "\x10" : " ");
            ui_textn(u, x + 4, ry, w - 6, fg, bg,
                     a->midlet_name[i][0] ? a->midlet_name[i]
                                          : a->midlet_class[i]);
        }

        ui_hline(u, x + 1, y + h - 3, w - 2, UI_H, UI_DIM, UI_PANEL);
        ui_hints(u, x + 2, y + h - 2, w - 4, UI_PANEL, UI_ACCENT, UI_TEXT,
                 hint, 2);
        ui_present(UI_BOTTOM);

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

static int run_midlet(const AppEntry *app, const char *midlet, const CtrSettings *s,
                      void *stack_base)
{
    ctr_quit_session = false;
    ctr_log_begin(app->path);

    /* The process heaps have already been reserved from the application
     * region. Measure space inside malloc's arena, not unassigned pages. */
    size_t capacity = envGetHeapSize();
    size_t reserve = mallinfo().uordblks + (12u << 20);
    size_t heap = capacity > reserve + (10u << 20) ? capacity - reserve : (10u << 20);
    heap &= ~((1u << 20) - 1);
    if (heap > (48u << 20))
        heap = 48u << 20;

    bool failed = false;
    ctr_run_vm(app->path, app->jad, midlet, s, heap, stack_base, &failed);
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
    UiScreen *u = ui_screen(UI_BOTTOM);
    const int w = 36, h = 28;
    const int x = (u->w - w) / 2;
    const int y = (u->h - h) / 2;

    static const char *labels[] = { "Screen size", "Rotation", "FPS counter",
        "Touch screen", "3D depth", "Font size", "PNG size", "Volume", "Wi-Fi room", "Scaling",
        "Frame pacing" };
    char values[11][20];

    snprintf(values[0], sizeof values[0], "%d x %d", s->w, s->h);
    snprintf(values[1], sizeof values[1], "%s",
             s->rotate < 0 ? "auto" : s->rotate ? "on" : "off");
    snprintf(values[2], sizeof values[2], "%s", s->show_fps ? "on" : "off");
    strcpy(values[3], s->pointer ? "pointer" : "keypad");
    strcpy(values[4], s->stereo ? "slider" : "off");
    snprintf(values[5], sizeof values[5], "%d%%", s->font_scale);
    snprintf(values[6], sizeof values[6], "%d%%", s->image_scale);
    snprintf(values[7], sizeof values[7], "%d%%", s->volume);
    if (s->room) snprintf(values[8], sizeof values[8], "%02d", s->room);
    else strcpy(values[8], "off");
    strcpy(values[9], s->sharp ? "sharp" : "fit");
    strcpy(values[10], s->sync ? "classic" : "auto");

    ui_texture(u, UI_RGB(56, 56, 72), UI_BG);
    ui_dialog(u, x, y, w, h, "SETTINGS");
    ui_textn(u, x + 2, y + 4, w - 4, UI_DIM, UI_PANEL, a->name);

    for (int i = 0; i < 11; i++) {
        int ry = y + 5 + i * 2;
        bool sel = i == cursor;
        uint16_t fg = sel ? UI_SEL_FG : UI_TEXT;
        uint16_t bg = sel ? UI_SEL_BG : UI_PANEL;
        char value[26];

        if (sel)
            ui_select_row(u, x + 1, ry, w - 2);

        snprintf(value, sizeof value, "\x11 %.19s \x10", values[i]);

        ui_text(u, x + 2, ry, sel ? UI_SEL_FG : UI_ACCENT, bg,
                sel ? "\x10" : " ");
        ui_text(u, x + 4, ry, fg, bg, labels[i]);
        ui_text_right(u, x + w - 3, ry, sel ? UI_SEL_FG : UI_WHITE, bg, value);
    }

    ui_text(u, x + 2, y + 26, UI_DIM, UI_PANEL, "X controls  Y defaults  B save");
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
        ui_present(UI_BOTTOM);
        gspWaitForVBlank();
        hidScanInput();
        u32 k = hidKeysDown();

        if (k & (KEY_B | KEY_A))
            break;
        if (k & KEY_X) {
            ctr_edit_controls(&s, false);
            continue;
        }
        if (k & KEY_Y) {
            ctr_settings_defaults(&s);
            if (a->hint_w) {
                s.w = a->hint_w;
                s.h = a->hint_h;
            }
        }
        if ((k & KEY_UP) && cursor > 0)
            cursor--;
        if ((k & KEY_DOWN) && cursor < 10)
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
            } else if (cursor == 2) {
                s.show_fps = !s.show_fps;
            } else if (cursor == 3) {
                s.pointer = !s.pointer;
            } else if (cursor == 4) {
                s.stereo = !s.stereo;
            } else if (cursor == 5 || cursor == 6) {
                int *scale = cursor == 5 ? &s.font_scale : &s.image_scale;
                *scale += dir * 25;
                if (*scale > 200) *scale = 50;
                if (*scale < 50) *scale = 200;
            } else if (cursor == 7) {
                s.volume += dir * 10;
                if (s.volume > 100) s.volume = 0;
                if (s.volume < 0) s.volume = 100;
            } else if (cursor == 8) {
                s.room = (s.room + dir + 100) % 100;
            } else if (cursor == 9) {
                s.sharp = !s.sharp;
            } else {
                s.sync = !s.sync;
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

    int rc = run_midlet(a, midlet, &s, stack_base);
    if (rc) {
        char log[2048];
        UiScreen *u = ui_screen(UI_BOTTOM);
        const UiHint hint[] = { { "A", "return to the launcher" } };

        ctr_log_tail_text(log, sizeof log, 16);

        ui_panel(u, "STOPPED", "PANAMA");
        bool saved = ctr_log_save("MIDlet stopped");
        ui_text(u, 2, 4, UI_ACCENT, UI_PANEL,
                saved ? "Log: /3ds/j2me/last-error.txt" : "The MIDlet stopped.");
        ui_text_block(u, 2, 6, u->w - 4, 19, UI_TEXT, UI_PANEL, log);
        ui_panel_status(u, hint, 1);
        ui_present(UI_BOTTOM);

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
    bool returning = false;
    int drawn_cursor = -1, drawn_scroll = -1, drawn_count = -1;

    while (aptMainLoop()) {
        if (cursor != drawn_cursor || scroll != drawn_scroll ||
            app_count != drawn_count) {
            draw_details(app_count ? apps[cursor] : NULL);
            draw_list(cursor, scroll);
            ui_render(UI_TOP);
            ui_render(UI_BOTTOM);
            if (app_count) draw_icon(apps[cursor]);
            ui_present_all();
            drawn_cursor = cursor;
            drawn_scroll = scroll;
            drawn_count = app_count;
        }

        gspWaitForVBlank();
        hidScanInput();
        u32 k = hidKeysDown();

        /* A game can also exit via its own right soft key. Require a release
         * before B can close the launcher, including on the error screen path. */
        if (returning) {
            k &= ~KEY_B;
            returning = (hidKeysHeld() & KEY_B) != 0;
        }
        if (k & KEY_B)
            break;
        if (k & KEY_START) {
            scan_apps();
            drawn_cursor = -1;
            if (cursor >= app_count)
                cursor = app_count ? app_count - 1 : 0;
            if (scroll > cursor)
                scroll = cursor;
            if (scroll > app_count - LIST_ROWS)
                scroll = app_count > LIST_ROWS ? app_count - LIST_ROWS : 0;
            continue;
        }
        if (app_count == 0)
            continue;
        if (k & KEY_TOUCH) {
            touchPosition tp;
            hidTouchRead(&tp);
            if (tp.py >= 40 && tp.py < 216 && tp.px < 304) {
                int idx = scroll + (tp.py - 40) / 16;
                if (idx == cursor) k |= KEY_A;
                else if (idx < app_count) cursor = idx;
            }
        }
        if ((k & KEY_DOWN) && cursor + 1 < app_count) {
            cursor++;
            if (cursor >= scroll + LIST_ROWS)
                scroll = cursor - (LIST_ROWS - 1);
        }
        if ((k & KEY_UP) && cursor > 0) {
            cursor--;
            if (cursor < scroll)
                scroll = cursor;
        }
        if (k & (KEY_R | KEY_RIGHT)) {
            cursor += (k & KEY_RIGHT) ? 100 : 10;
            if (cursor >= app_count) cursor = app_count - 1;
            if (cursor >= scroll + LIST_ROWS)
                scroll = cursor - (LIST_ROWS - 1);
        }
        if (k & (KEY_L | KEY_LEFT)) {
            cursor -= (k & KEY_LEFT) ? 100 : 10;
            if (cursor < 0) cursor = 0;
            if (cursor < scroll)
                scroll = cursor;
        }
        if (k & KEY_X) {
            edit_settings(apps[cursor]);
            drawn_cursor = -1;
            continue;
        }
        if (k & KEY_A) {
            launch(apps[cursor], &stack_base);
            returning = true;
            drawn_cursor = -1;   /* the game may have changed the settings */
        }
    }

    while (app_count) free(apps[--app_count]);
    free(apps);
    ctr_audio_exit();
    gfxExit();
    return 0;
}
