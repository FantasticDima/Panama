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
#include "ui.h"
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

#define LIST_ROWS 22
#define LIST_W    37

static const UiHint top_hints[] = {
    { "A", "run" }, { "X", "settings" }, { "START", "rescan" },
    { "B", "exit" },
};
static const UiHint list_hints[] = {
    { "A", "run" }, { "X", "setup" }, { "START", "scan" }, { "B", "exit" },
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
        ui_panel_status(s, top_hints, 4);
        return;
    }

    ui_text(s, 2, 3, UI_ACCENT, UI_PANEL, "\x10");
    ui_wrap(s, 4, 3, 44, 2, UI_WHITE, UI_PANEL, a->name);

    ui_hline(s, 1, 6, 48, UI_H, UI_DIM, UI_PANEL);

    /* One attribute per row, with a blank line between them. A single wide
     * column reads better than two cramped ones when the values can be
     * long vendor or version strings. */
    ui_text(s, 2, 7, UI_DIM, UI_PANEL, "VENDOR");
    ui_textn(s, 12, 7, 36, UI_TEXT, UI_PANEL, a->vendor);

    ui_text(s, 2, 9, UI_DIM, UI_PANEL, "VERSION");
    ui_textn(s, 12, 9, 36, UI_TEXT, UI_PANEL, a->version);

    ui_text(s, 2, 11, UI_DIM, UI_PANEL, "SCREEN");
    if (a->hint_w)
        ui_printf(s, 12, 11, UI_TEXT, UI_PANEL, "%d x %d", a->hint_w,
                  a->hint_h);
    else
        ui_text(s, 12, 11, UI_DIM, UI_PANEL, "not declared");

    const char *base = strrchr(a->path, '/');
    ui_text(s, 2, 13, UI_DIM, UI_PANEL, "FILE");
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

    ui_panel_status(s, top_hints, 4);
}

static void draw_scrollbar(UiScreen *s, int scroll)
{
    if (app_count <= LIST_ROWS)
        return;

    const int x = 38;
    const int top = 5, track_h = LIST_ROWS - 2;

    ui_cell(s, x, top, UI_UARROW, UI_DIM, UI_PANEL);
    ui_cell(s, x, top + LIST_ROWS - 1, UI_DARROW, UI_DIM, UI_PANEL);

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

    ui_panel(s, "APPS", NULL);
    snprintf(right, sizeof right, "%d / %d", app_count ? cursor + 1 : 0,
             app_count);
    ui_text_right(s, s->w - 3, 1, UI_DIM, UI_PANEL, right);

    if (app_count == 0) {
        ui_text(s, 3, 6, UI_ACCENT, UI_PANEL, "No .jar files found.");
        ui_text(s, 3, 8, UI_TEXT, UI_PANEL, "Copy MIDlet suites to");
        ui_text(s, 3, 9, UI_WHITE, UI_PANEL, CTR_APP_DIR);
        ui_text(s, 3, 11, UI_DIM, UI_PANEL, "and press START.");
        ui_panel_status(s, list_hints, 4);
        return;
    }

    /* A file-manager style column header, like the old DOS shells. */
    ui_text(s, 2, 3, UI_DIM, UI_PANEL, "NAME");
    ui_text_right(s, 36, 3, UI_DIM, UI_PANEL, "MIDLETS");
    ui_hline(s, 1, 4, 37, UI_H, UI_DIM, UI_PANEL);

    for (int i = 0; i < LIST_ROWS && scroll + i < app_count; i++) {
        int idx = scroll + i;
        int y = 5 + i;
        bool sel = idx == cursor;
        uint16_t fg = sel ? UI_SEL_FG : UI_TEXT;
        uint16_t bg = sel ? UI_SEL_BG : UI_PANEL;
        char count[8];

        if (sel)
            ui_select_row(s, 1, y, LIST_W);
        ui_text(s, 2, y, sel ? UI_SEL_FG : UI_ACCENT, bg,
                sel ? "\x10" : " ");
        ui_textn(s, 4, y, 27, fg, bg, apps[idx].name);
        if (strlen(apps[idx].name) > 27)
            ui_text(s, 4 + 24, y, fg, bg, "...");
        snprintf(count, sizeof count, "%d", apps[idx].n_midlets);
        ui_text_right(s, 36, y, sel ? UI_SEL_FG : UI_DIM, bg, count);
    }

    draw_scrollbar(s, scroll);
    ui_panel_status(s, list_hints, 4);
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
    UiScreen *u = ui_screen(UI_BOTTOM);
    const int w = 34, h = 13;
    const int x = (u->w - w) / 2;
    const int y = (u->h - h) / 2;

    static const char *labels[3] = { "Screen size", "Rotation", "FPS counter" };
    char values[3][20];

    snprintf(values[0], sizeof values[0], "%d x %d", s->w, s->h);
    snprintf(values[1], sizeof values[1], "%s",
             s->rotate < 0 ? "auto" : s->rotate ? "on" : "off");
    snprintf(values[2], sizeof values[2], "%s", s->show_fps ? "on" : "off");

    ui_texture(u, UI_RGB(56, 56, 72), UI_BG);
    ui_dialog(u, x, y, w, h, "SETTINGS");
    ui_textn(u, x + 2, y + 3, w - 4, UI_DIM, UI_PANEL, a->name);

    for (int i = 0; i < 3; i++) {
        int ry = y + 5 + i;
        bool sel = i == cursor;
        uint16_t fg = sel ? UI_SEL_FG : UI_TEXT;
        uint16_t bg = sel ? UI_SEL_BG : UI_PANEL;
        char value[26];

        if (sel)
            ui_select_row(u, x + 1, ry, w - 2);

        snprintf(value, sizeof value, "\x11 %s \x10", values[i]);

        ui_text(u, x + 2, ry, sel ? UI_SEL_FG : UI_ACCENT, bg,
                sel ? "\x10" : " ");
        ui_text(u, x + 4, ry, fg, bg, labels[i]);
        ui_text_right(u, x + w - 3, ry, sel ? UI_SEL_FG : UI_WHITE, bg, value);
    }

    ui_hline(u, x + 1, y + 9, w - 2, UI_H, UI_DIM, UI_PANEL);
    ui_text(u, x + 2, y + 10, UI_DIM, UI_PANEL, "LEFT/RIGHT change a value.");
    ui_text(u, x + 2, y + 11, UI_DIM, UI_PANEL, "Y defaults   B save & back");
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
        char log[2048];
        UiScreen *u = ui_screen(UI_BOTTOM);
        const UiHint hint[] = { { "A", "return to the launcher" } };

        ctr_log_tail_text(log, sizeof log, 16);

        ui_panel(u, "STOPPED", "PANAMA");
        ui_text(u, 2, 4, UI_ACCENT, UI_PANEL, "The MIDlet stopped.");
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
    int drawn_cursor = -1, drawn_scroll = -1, drawn_count = -1;

    while (aptMainLoop()) {
        if (cursor != drawn_cursor || scroll != drawn_scroll ||
            app_count != drawn_count) {
            draw_details(app_count ? &apps[cursor] : NULL);
            draw_list(cursor, scroll);
            ui_present_all();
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
            if (cursor >= scroll + LIST_ROWS)
                scroll = cursor - (LIST_ROWS - 1);
        }
        if ((k & KEY_UP) && cursor > 0) {
            cursor--;
            if (cursor < scroll)
                scroll = cursor;
        }
        if ((k & KEY_R) && cursor + 10 < app_count) {
            cursor += 10;
            if (cursor >= scroll + LIST_ROWS)
                scroll = cursor - (LIST_ROWS - 1);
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
