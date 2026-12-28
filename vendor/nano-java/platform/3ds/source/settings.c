/*
 * settings.c - per-game settings kept next to the jar ("<jar>.ini").
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ctr_platform.h"

void ctr_settings_defaults(CtrSettings *s)
{
    s->w = 240;
    s->h = 320;
    s->rotate = -1;      /* auto: turn portrait canvases */
    s->show_fps = false;
    s->pointer = s->stereo = false;
    s->sharp = true;
    s->sync = false;
    s->font_scale = s->image_scale = 100;
    s->room = 0;
    s->volume = 80;
    memset(s->mapping, MAP_DEFAULT, sizeof s->mapping);
}

static void ini_path(const char *jar, char *out, size_t cap)
{
    snprintf(out, cap, "%s.ini", jar);
}

static int parse_rotate(const char *v)
{
    if (!strcasecmp(v, "auto"))
        return -1;
    if (!strcasecmp(v, "on") || !strcasecmp(v, "1") || !strcasecmp(v, "yes"))
        return 1;
    return 0;
}

void ctr_settings_load(const char *jar, CtrSettings *s)
{
    ctr_settings_defaults(s);
    if (!jar)
        return;

    char path[320];
    ini_path(jar, path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f)
        return;

    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = 0;
        char *key = line;
        char *val = eq + 1;
        while (*key == ' ' || *key == '\t')
            key++;
        char *ke = key + strlen(key);
        while (ke > key && (ke[-1] == ' ' || ke[-1] == '\t'))
            *--ke = 0;
        while (*val == ' ' || *val == '\t')
            val++;
        char *ve = val + strlen(val);
        while (ve > val && (ve[-1] == ' ' || ve[-1] == '\t' ||
                            ve[-1] == '\r' || ve[-1] == '\n'))
            *--ve = 0;

        if (!strcasecmp(key, "width"))
            s->w = atoi(val);
        else if (!strcasecmp(key, "height"))
            s->h = atoi(val);
        else if (!strcasecmp(key, "rotate"))
            s->rotate = parse_rotate(val);
        else if (!strcasecmp(key, "fps"))
            s->show_fps = atoi(val) != 0;
        else if (!strcasecmp(key, "volume"))
            s->volume = atoi(val);
        else if (!strcasecmp(key, "pointer"))
            s->pointer = atoi(val) != 0;
        else if (!strcasecmp(key, "stereo"))
            s->stereo = atoi(val) != 0;
        else if (!strcasecmp(key, "sharp"))
            s->sharp = atoi(val) != 0;
        else if (!strcasecmp(key, "sync"))
            s->sync = atoi(val) != 0;
        else if (!strcasecmp(key, "font_scale"))
            s->font_scale = atoi(val);
        else if (!strcasecmp(key, "image_scale"))
            s->image_scale = atoi(val);
        else if (!strcasecmp(key, "room"))
            s->room = atoi(val);
        else if (!strncasecmp(key, "map_", 4)) {
            for (int i = 0; i < BTN_COUNT; i++) {
                if (strcasecmp(key + 4, ctr_buttons[i].key)) continue;
                for (int j = 0; j < MAP_COUNT; j++)
                    if (!strcasecmp(val, ctr_actions[j].name)) {
                        s->mapping[i] = j;
                        break;
                    }
                break;
            }
        }
    }
    fclose(f);

    if (s->w < 96 || s->w > 640)
        s->w = 240;
    if (s->h < 96 || s->h > 640)
        s->h = 320;
    if (s->volume < 0 || s->volume > 100)
        s->volume = 80;
    if (s->font_scale < 50 || s->font_scale > 200)
        s->font_scale = 100;
    if (s->image_scale < 50 || s->image_scale > 200)
        s->image_scale = 100;
    if (s->room < 0 || s->room > 99)
        s->room = 0;
}

void ctr_settings_save(const char *jar, const CtrSettings *s)
{
    if (!jar)
        return;
    char path[320];
    ini_path(jar, path, sizeof path);
    FILE *f = fopen(path, "w");
    if (!f)
        return;
    fprintf(f, "# J2ME 3DS settings for this game\n");
    fprintf(f, "# width/height: the phone screen the game draws to (240x320 is common)\n");
    fprintf(f, "# rotate: auto, on or off (portrait canvases are turned by default)\n");
    fprintf(f, "width=%d\nheight=%d\n", s->w, s->h);
    fprintf(f, "rotate=%s\n", s->rotate < 0 ? "auto" : (s->rotate ? "on" : "off"));
    fprintf(f, "fps=%d\nvolume=%d\n", s->show_fps ? 1 : 0, s->volume);
    fprintf(f, "pointer=%d\nstereo=%d\nfont_scale=%d\nimage_scale=%d\n",
            s->pointer, s->stereo, s->font_scale, s->image_scale);
    fprintf(f, "room=%d\n", s->room);
    fprintf(f, "sharp=%d\n", s->sharp);
    fprintf(f, "sync=%d\n", s->sync);
    for (int i = 0; i < BTN_COUNT; i++) {
        unsigned action = s->mapping[i];
        if (action != MAP_DEFAULT && action < MAP_COUNT)
            fprintf(f, "map_%s=%s\n", ctr_buttons[i].key, ctr_actions[action].name);
    }
    fclose(f);
}
