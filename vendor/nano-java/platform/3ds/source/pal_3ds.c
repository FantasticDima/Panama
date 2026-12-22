/*
 * pal_3ds.c - Nintendo 3DS platform layer for the J2ME runtime.
 *
 * Screens:
 *   top     the phone canvas, scaled to fit 400x240. Portrait canvases are
 *           turned 90 degrees by default so they use the full height.
 *   bottom  the touch keypad, the soft key labels and the FPS counter.
 *
 * The 3DS framebuffers are RGB565 and stored transposed: pixel (x, y) is at
 * index x * 240 + (239 - y). Both facts are what libctru's console uses, so
 * text and game frames share the same pixel format.
 */
#include <3ds.h>

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "ctr_platform.h"
#include "ui.h"
#include "../../../src/pal/pal.h"
#include "../../../src/midp/lan.h"

#define TOP_W 400
#define TOP_H 240
#define FB_PIXELS (TOP_W * TOP_H)

/* ------------------------------------------------------------------------ */
/* Log                                                                      */

#define LOG_SIZE 16384

static char log_buf[LOG_SIZE];
static int  log_len;
static char log_jar[320];

void ctr_log_begin(const char *jar)
{
    log_len = 0;
    snprintf(log_jar, sizeof log_jar, "%s", jar);
}

bool ctr_log_save(const char *reason)
{
    FILE *file = fopen("sdmc:/3ds/j2me/last-error.txt", "wb");
    if (!file) return false;
    bool ok = fprintf(file, "Panama 1.8\n%s\n%s\n", log_jar, reason) >= 0 &&
              fwrite(log_buf, 1, log_len, file) == (size_t)log_len;
    return fclose(file) == 0 && ok;
}

void pal_console_write(const char *s, int len)
{
    for (int i = 0; i < len; i++) {
        if (log_len == LOG_SIZE) {
            memmove(log_buf, log_buf + LOG_SIZE / 2, LOG_SIZE / 2);
            log_len = LOG_SIZE / 2;
        }
        log_buf[log_len++] = s[i];
    }
}

/* Copies the last `lines` lines of the log into dst (NUL terminated) and
 * returns the number of lines copied. */
int ctr_log_tail_text(char *dst, size_t cap, int lines)
{
    int start = log_len;
    while (start > 0 && lines > 0) {
        start--;
        if (log_buf[start] == '\n' && start != log_len - 1)
            lines--;
    }
    if (start > 0)
        start++;

    size_t n = (size_t)(log_len - start);
    if (n >= cap)
        n = cap ? cap - 1 : 0;
    if (n)
        memcpy(dst, log_buf + start, n);
    if (cap)
        dst[n] = 0;

    int count = 0;
    for (size_t i = 0; i < n; i++)
        if (dst[i] == '\n')
            count++;
    if (n && dst[n - 1] != '\n')
        count++;
    return count;
}

/* ------------------------------------------------------------------------ */
/* Consoles                                                                 */

static PrintConsole top_console;
static PrintConsole bottom_console;

void ctr_console_init(void)
{
    consoleInit(GFX_BOTTOM, &bottom_console);
    consoleInit(GFX_TOP, &top_console);

    gfxSetDoubleBuffering(GFX_TOP, true);
    gfxSetDoubleBuffering(GFX_BOTTOM, true);

    /* The consoles draw into the same RGB565 images the cell UI renders
     * into, so log output and the panels share one buffer and one swap. */
    top_console.frameBuffer = ui_image(UI_TOP);
    bottom_console.frameBuffer = ui_image(UI_BOTTOM);

    ui_init();

    consoleSelect(&bottom_console);
    consoleClear();
    consoleSelect(&top_console);
    consoleClear();
    consoleSelect(&bottom_console);

    ui_present_all();
}

/* ------------------------------------------------------------------------ */
/* Time                                                                     */

static uint64_t paused_ms;
static bool fps_on;
static uint64_t audio_ticks, wait_ticks, video_ticks, idle_ticks;
static int game_ms, video_ms, wait_ms, audio_ms, idle_ms;

/* Accumulate raw ticks to keep division out of the per-frame hot path. */
static void reset_costs(void)
{
    audio_ticks = wait_ticks = video_ticks = idle_ticks = 0;
}

static int average_ms(uint64_t ticks, unsigned frames)
{
    uint64_t unit = (uint64_t)(SYSCLOCK_ARM11 / 1000) * frames;
    return (int)((ticks + unit/2) / unit);
}

static void measure_costs(unsigned frames, int64_t elapsed)
{
    video_ms = average_ms(video_ticks, frames);
    wait_ms = average_ms(wait_ticks, frames);
    audio_ms = average_ms(audio_ticks, frames);
    idle_ms = average_ms(idle_ticks, frames);
    int total = (int)((elapsed + frames/2) / frames);
    game_ms = total - average_ms(video_ticks + wait_ticks + audio_ticks + idle_ticks, frames);
    if (game_ms < 0) game_ms = 0;
    reset_costs();
}

static int64_t raw_ms(void)
{
    /* svcGetSystemTick counts at SYSCLOCK_ARM11 (268 MHz); divide first to
     * avoid overflowing the 64-bit tick count after a few years. */
    return (int64_t)((uint64_t)svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000u));
}

int64_t pal_time_ms(void)
{
    return raw_ms() - (int64_t)paused_ms;
}

int64_t pal_epoch_ms(void)
{
    return (int64_t)osGetTime();
}

static void push_event(int type, int a, int b);

void pal_wait(int64_t until_ms)
{
    if (!aptMainLoop()) {
        push_event(EV_QUIT, 0, 0);
        return;
    }

    uint64_t before = fps_on ? svcGetSystemTick() : 0;
    ctr_audio_pump();   /* keep the NDSP queue fed while the VM sleeps */
    if (fps_on) audio_ticks += svcGetSystemTick() - before;

    int64_t wait = 8;   /* ms; keeps input latency and the menu responsive */
    if (until_ms >= 0) {
        int64_t left = until_ms - pal_time_ms();
        if (left < 0)
            left = 0;
        if (left < wait)
            wait = left;
    }
    if (wait > 0) {
        before = fps_on ? svcGetSystemTick() : 0;
        svcSleepThread((s64)wait * 1000000LL);
        if (fps_on) idle_ticks += svcGetSystemTick() - before;
    }
}

/* ------------------------------------------------------------------------ */
/* Storage                                                                  */

static bool storage_ok;
static char data_dir[64];

static void make_dir(const char *p)
{
    mkdir(p, 0777);
}

void ctr_storage_init(void)
{
    make_dir("sdmc:/3ds");
    make_dir("sdmc:/3ds/j2me");
    make_dir(CTR_APP_DIR);
    make_dir(CTR_DATA_DIR);
    DIR *d = opendir(CTR_DATA_DIR);
    storage_ok = d != NULL;
    if (d)
        closedir(d);
    snprintf(data_dir, sizeof data_dir, "%s", CTR_DATA_DIR);
}

const char *pal_data_dir(void)
{
    return storage_ok ? data_dir : NULL;
}

/* ------------------------------------------------------------------------ */
/* Pixel conversion                                                         */

/* ------------------------------------------------------------------------ */
/* Video                                                                    */

static CtrSettings settings;
static bool         session_active;
static int          canvas_w = 240, canvas_h = 320;
static int          rotate;
static int          out_w, out_h, ox, oy;
/* Destination dimensions are bounded by the physical screen. No allocation
 * or teardown is needed on rotate, FPS toggle or game switch. */
static uint16_t     src_x[TOP_W], src_y[TOP_H];
static bool         bottom_dirty, shrink;
static uint16_t     tap_x[TOP_W], tap_y[TOP_H];
static int          fps_value;
static int64_t      fps_start;
static unsigned     fps_frames;
static const char  *session_jar;
static int mirror_w, mirror_h, mirror_x, mirror_y;
static int mirror_col[320], mirror_row[TOP_H];
static int axes[4];
static int wifi_status;
static void reset_input(void);

int ctr_font_scale(void) { return settings.font_scale; }
int ctr_image_scale(void) { return settings.image_scale; }

/* Let the game calculate its next frame while GSP presents the last one.
 * The old front buffer isn't safe to write until the swap completes. */
static void wait_for_swap(void)
{
    if (gspIsPresentPending(GSP_SCREEN_TOP)) gspWaitForVBlank0();
    if (gspIsPresentPending(GSP_SCREEN_BOTTOM)) gspWaitForVBlank1();
}

static void clear_top(void)
{
    wait_for_swap();
    uint16_t *fb = (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    if (!fb)
        return;
    for (int i = 0; i < FB_PIXELS; i++)
        fb[i] = 0;
    gfxFlushBuffers();
}

void ctr_session_apply(const CtrSettings *s)
{
    settings = *s;
    fps_on = s->show_fps;
    fps_start = -1;
    fps_value = fps_frames = 0;
    reset_costs();
    game_ms = video_ms = wait_ms = audio_ms = idle_ms = 0;
    rotate = s->rotate < 0 ? (canvas_h > canvas_w) : s->rotate;

    int dest_w = rotate ? canvas_h : canvas_w;
    int dest_h = rotate ? canvas_w : canvas_h;

    /* Largest rectangle with the canvas aspect ratio inside 400x240. */
    shrink = s->sharp && (dest_w > TOP_W || dest_h > TOP_H);
    if (s->sharp && !shrink) {
        int scale = TOP_W / dest_w;
        if (TOP_H / dest_h < scale) scale = TOP_H / dest_h;
        out_w = dest_w * scale;
        out_h = dest_h * scale;
    } else if ((int64_t)dest_w * TOP_H > (int64_t)dest_h * TOP_W) {
        out_w = TOP_W;
        out_h = dest_h * TOP_W / dest_w;
    } else {
        out_h = TOP_H;
        out_w = dest_w * TOP_H / dest_h;
    }
    if (out_w < 1) out_w = 1;
    if (out_h < 1) out_h = 1;
    ox = (TOP_W - out_w) / 2;
    oy = (TOP_H - out_h) / 2;
    mirror_w = out_w > 320 ? 320 : out_w;
    mirror_h = out_h * mirror_w / out_w;
    if ((fps_on || settings.room) && mirror_h > 224) {
        mirror_h = 224;
        mirror_w = out_w * mirror_h / out_h;
        if (!mirror_w) mirror_w = 1;
    }
    if (!mirror_h) mirror_h = 1;
    mirror_x = (320 - mirror_w) / 2;
    mirror_y = (240 - mirror_h) / 2;
    for (int x = 0; x < mirror_w; x++)
        mirror_col[x] = (ox + x * out_w / mirror_w) * TOP_H + TOP_H - 1 - oy;
    for (int y = 0; y < mirror_h; y++)
        mirror_row[y] = y * out_h / mirror_h;

    for (int dx = 0; dx < out_w; dx++) {
        src_x[dx] = (4 * dx + (shrink ? 1 : 2)) * dest_w / (4 * out_w);
        tap_x[dx] = (4 * dx + 3) * dest_w / (4 * out_w);
    }
    for (int dy = 0; dy < out_h; dy++) {
        src_y[dy] = (4 * dy + (shrink ? 1 : 2)) * dest_h / (4 * out_h);
        tap_y[dy] = (4 * dy + 3) * dest_h / (4 * out_h);
    }

    clear_top();
}

void ctr_session_start(const CtrSettings *s, const char *jar)
{
    session_jar = jar;
    session_active = true;
    canvas_w = s->w > 0 ? s->w : 240;
    canvas_h = s->h > 0 ? s->h : 320;
    ctr_audio_set_volume(s->volume);
    gfxSet3D(s->stereo);
    wifi_status = lan_status();
    reset_input();
    ctr_session_apply(s);
    ctr_keypad_reset();
}

void ctr_session_end(void)
{
    if (!session_active) return;
    session_active = false;
    session_jar = NULL;
    ctr_audio_silence();
    wait_for_swap();
    gfxSet3D(false);
    out_w = out_h = 0;
}

void pal_screen_size(int *w, int *h)
{
    *w = canvas_w;
    *h = canvas_h;
}

static void keypad_draw(void);
static void draw_status(UiScreen *s, int row);

/* Average five significant bits per channel, then restore green bit 0. */
static inline uint16_t box4(unsigned a, unsigned b, unsigned c, unsigned d)
{
    unsigned rb = (a & 0xf81f) + (b & 0xf81f) + (c & 0xf81f) + (d & 0xf81f);
    unsigned green = (a & 0x7c0) + (b & 0x7c0) + (c & 0x7c0) + (d & 0x7c0);
    unsigned g = ((green + 128) >> 2) & 0x7c0;
    return (((rb + 0x1002) >> 2) & 0xf81f) | g | ((g >> 5) & 32);
}

static void reverse_screen(uint16_t *dst, const uint16_t *src, int count)
{
#if defined(__arm__) && !defined(__thumb__)
    /* A 240-wide frame is a multiple of 20 pixels. Reverse the register
     * order and the two pixels in each word without a staging buffer. */
    if (!(((uintptr_t)dst | (uintptr_t)src) & 3) && count > 0 && count % 20 == 0) {
        const uint16_t *end = src + count;
        __asm__ volatile(
            "1:\n\t"
            ".rept 2\n\t"
            "ldmia %[src]!, {r0-r4}\n\t"
            "ror r5, r4, #16\n\t"
            "ror r6, r3, #16\n\t"
            "ror r7, r2, #16\n\t"
            "ror r8, r1, #16\n\t"
            "ror r9, r0, #16\n\t"
            "stmdb %[dst]!, {r5-r9}\n\t"
            ".endr\n\t"
            "cmp %[src], %[end]\n\t"
            "bne 1b"
            : [src] "+&r"(src), [dst] "+&r"(dst)
            : [end] "r"(end)
            : "r0","r1","r2","r3","r4","r5","r6","r7","r8","r9","cc","memory");
        return;
    }
#endif
    while (count-- > 0) *--dst = *src++;
}

void pal_present(const uint16_t *px, int w, int h)
{
    if (!session_active || out_w == 0 || w < 1 || h < 1)
        return;

    /* A few MIDlets change their canvas after start-up (setFullScreen, a
     * different Display size, ...). Follow them instead of dropping the
     * frames: the scaler tables are rebuilt for the new size. */
    if (w != canvas_w || h != canvas_h) {
        if (w > 640 || h > 640)
            return;
        canvas_w = w;
        canvas_h = h;
        ctr_session_apply(&settings);
    }

    uint64_t begin = fps_on ? svcGetSystemTick() : 0;
    ctr_audio_pump();
    uint64_t mixed = fps_on ? svcGetSystemTick() : 0;
    wait_for_swap();
    uint64_t ready = fps_on ? svcGetSystemTick() : 0;
    uint16_t *fb = (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    if (!fb)
        return;

    /* Clear only letterbox bars. The active area is overwritten below. */
    memset(fb, 0, ox * TOP_H * sizeof *fb);
    memset(fb + (ox + out_w) * TOP_H, 0, (TOP_W - ox - out_w) * TOP_H * sizeof *fb);
    if (out_h != TOP_H) for (int x = ox; x < ox + out_w; x++) {
        memset(fb + x * TOP_H, 0, (TOP_H - out_h - oy) * sizeof *fb);
        memset(fb + (x + 1) * TOP_H - oy, 0, oy * sizeof *fb);
    }
    if (rotate && w == TOP_H && h == out_w && out_h == TOP_H) {
        /* For a native 240-wide portrait canvas the entire active area is
         * one reversed linear stream in the column-major top framebuffer. */
        reverse_screen(fb + (ox + out_w) * TOP_H, px, w*h);
    } else if (shrink) {
        int step = rotate ? 1 : w;
        for (int x = 0; x < out_w; x++) {
            const uint16_t *a = px + (rotate ? (h - 1 - src_x[x]) * w : src_x[x]);
            const uint16_t *b = px + (rotate ? (h - 1 - tap_x[x]) * w : tap_x[x]);
            uint16_t *dst = fb + (ox + x + 1) * TOP_H - oy - 1;
            for (int y = 0; y < out_h; y++) {
                int j = src_y[y] * step, k = tap_y[y] * step;
                dst[-y] = box4(a[j], b[j], a[k], b[k]);
            }
        }
    } else if (!rotate) {
        for (int dy = 0; dy < out_h; dy++) {
            const uint16_t *src = px + src_y[dy] * w;
            int y = oy + dy;
            uint16_t *dst = fb + ox * TOP_H + (TOP_H - 1 - y);
            for (int dx = 0; dx < out_w; dx++)
                dst[dx * TOP_H] = src[src_x[dx]];
        }
    } else {
        /* Turn the canvas 90 degrees clockwise so portrait screens fill the
         * height: dest (dx, dy) shows canvas (cx = dy, cy = canvas_h - 1 - dx).
         * The canvas is row-major, so its index is cy * canvas_w + cx. */
        for (int dx = 0; dx < out_w; dx++) {
            const uint16_t *src = px + (h - 1 - src_x[dx]) * w;
            uint16_t *dst = fb + (ox + dx + 1) * TOP_H - 1 - oy;
            if (out_h == w) {
                for (int dy = 0; dy < out_h; dy++)
                    dst[-dy] = src[dy];
            } else {
                for (int dy = 0; dy < out_h; dy++)
                    dst[-dy] = src[src_y[dy]];
            }
        }
    }

    /* Sample the last complete frame window. */
    if (fps_on) {
        audio_ticks += mixed - begin;
        wait_ticks += ready - mixed;
        video_ticks += svcGetSystemTick() - ready;
        int64_t now = pal_time_ms();
        if (fps_start < 0 || now < fps_start) {
            fps_start = now;
            fps_frames = 0;
            reset_costs();
        } else {
            fps_frames++;
        }
        if (now - fps_start >= 1000) {
            int64_t elapsed = now - fps_start;
            fps_value = (int)((fps_frames * 1000LL + elapsed / 2) / elapsed);
            measure_costs(fps_frames, elapsed);
            fps_frames = 0;
            fps_start = now;
            keypad_draw();
        }
        ready = svcGetSystemTick();
    }

    if (wifi_status != lan_status()) {
        wifi_status = lan_status();
        keypad_draw();
    }
    uint16_t *bfb = (uint16_t *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    if (bfb && settings.pointer && mirror_w == 320 && mirror_h == TOP_H && out_w == 320) {
        /* No status strip or resampling: both screens use the same layout. */
        memcpy(bfb, fb + ox * TOP_H, 320 * TOP_H * sizeof *bfb);
    } else if (bfb && settings.pointer) {
        memset(bfb, 0, 320 * 240 * sizeof *bfb);
        if (fps_on || settings.room) {
            if (bottom_dirty) {
                UiScreen *s = ui_screen(UI_BOTTOM);
                ui_clear(s);
                draw_status(s, 0);
                ui_render(UI_BOTTOM);
            }
            for (int x = 0; x < 320; x++)
                memcpy(bfb + x * 240 + 232, ui_image(UI_BOTTOM) + x * 240 + 232,
                       8 * sizeof *bfb);
        }
        for (int x = 0; x < mirror_w; x++) {
            const uint16_t *col = fb + mirror_col[x];
            uint16_t *dst = bfb + (mirror_x + x) * 240 + 239 - mirror_y;
            for (int y = 0; y < mirror_h; y++)
                dst[-y] = col[-mirror_row[y]];
        }
    } else if (bfb && bottom_dirty) {
        ui_render(UI_BOTTOM);
        memcpy(bfb, ui_image(UI_BOTTOM), ui_image_size(UI_BOTTOM));
    }

    /* A flat MIDP canvas at slider-controlled depth, with a fixed black surround. */
    if (settings.stereo) {
        uint16_t *right = (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_RIGHT, NULL, NULL);
        if (right && right != fb) {
            int shift = (int)(osGet3DSliderState() * 6.0f);
            if (shift < 0 || shift > 6) shift = 0;
            size_t gap = shift * TOP_H * sizeof *fb;
            memcpy(right, (char *)fb + gap, FB_PIXELS * sizeof *fb - gap);
            memset(right + (TOP_W - shift) * TOP_H, 0, gap);
            GSPGPU_FlushDataCache(right, FB_PIXELS * sizeof *fb);
        }
    }

    GSPGPU_FlushDataCache(fb, FB_PIXELS * sizeof *fb);
    gfxScreenSwapBuffers(GFX_TOP, true);
    if (bfb && (settings.pointer || bottom_dirty)) {
        GSPGPU_FlushDataCache(bfb, 320 * 240 * sizeof *bfb);
        gfxScreenSwapBuffers(GFX_BOTTOM, true);
        bottom_dirty = false;
    }
    if (fps_on) video_ticks += svcGetSystemTick() - ready;
    if (settings.sync) {
        begin = fps_on ? svcGetSystemTick() : 0;
        gspWaitForVBlank();
        if (fps_on) wait_ticks += svcGetSystemTick() - begin;
    }
}

void pal_soft_labels(const char *left, const char *right)
{
    ctr_keypad_set_labels(left, right);
}

/* ------------------------------------------------------------------------ */
/* Touch keypad (bottom screen)                                             */

/* Three columns of 12x5 cells with an eight pixel gutter, four rows 48
 * pixels apart. The pixel pitch is what the touch handler uses. */
#define KP_X0   8
#define KP_Y0   32
#define KP_CW   104
#define KP_CH   48
#define KP_W    96
#define KP_H    40
#define KP_COLS 3
#define KP_ROWS 4

static const int keypad_codes[KP_ROWS][KP_COLS] = {
    {49, 50, 51},      /* 1 2 3 */
    {52, 53, 54},      /* 4 5 6 */
    {55, 56, 57},      /* 7 8 9 */
    {42, 48, 35},      /* * 0 # */
};
static const char keypad_text[KP_ROWS][KP_COLS] = {
    {'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}
};
static const char *keypad_letters[KP_ROWS][KP_COLS] = {
    {NULL,   "ABC",  "DEF"},
    {"GHI",  "JKL",  "MNO"},
    {"PQRS", "TUV",  "WXYZ"},
    {NULL,   NULL,   NULL},
};

static char soft_left[24], soft_right[24];
static int  touch_code;            /* key held through the touch screen */
static int  show_touch_cell = -1;  /* cell highlighted while touched */
static int  touch_soft;            /* 1 = left label, 2 = right label */

static void draw_status(UiScreen *s, int row)
{
    if (settings.room)
        ui_printf(s, 1, row, wifi_status == 2 ? UI_SEL_BG : UI_ACCENT, UI_BG,
                  "Room %02d  %s", settings.room,
                  wifi_status == 2 ? "Connected" : wifi_status ? "Waiting" : "No Wi-Fi");
    if (fps_on) {
        char fb[16];
        snprintf(fb, sizeof fb, "%3d FPS", fps_value);
        ui_text_right(s, 38, row, UI_ACCENT, UI_BG, fb);
    }
}

static void keypad_draw(void)
{
    if (!session_active)
        return;
    bottom_dirty = true;

    UiScreen *s = ui_screen(UI_BOTTOM);
    ui_clear(s);

    /* Soft key bar: two labels in one frame, split in the middle. */
    ui_box(s, 0, 0, 40, 3, UI_FRAME, UI_PANEL);
    ui_cell(s, 20, 0, 0xc2, UI_FRAME, UI_PANEL);
    ui_cell(s, 20, 1, UI_V, UI_FRAME, UI_PANEL);
    ui_cell(s, 20, 2, 0xc1, UI_FRAME, UI_PANEL);

    bool lh = touch_soft == 1;
    bool rh = touch_soft == 2;
    uint16_t lbg = lh ? UI_SEL_BG : UI_PANEL;
    uint16_t rbg = rh ? UI_SEL_BG : UI_PANEL;

    if (lh)
        ui_fill(s, 1, 1, 19, 1, ' ', UI_SEL_FG, UI_SEL_BG);
    if (rh)
        ui_fill(s, 21, 1, 18, 1, ' ', UI_SEL_FG, UI_SEL_BG);

    /* Labels are centred in their half, the way a phone shows them. */
    ui_text_mid(s, 1, 19, 1, lh ? UI_SEL_FG : UI_WHITE, lbg,
                soft_left[0] ? soft_left : "-");
    ui_text_mid(s, 21, 18, 1, rh ? UI_SEL_FG : UI_WHITE, rbg,
                soft_right[0] ? soft_right : "-");

    /* The twelve keys, laid out like a phone pad. */
    for (int r = 0; r < KP_ROWS; r++) {
        for (int c = 0; c < KP_COLS; c++) {
            int x = (KP_X0 + c * KP_CW) / 8;
            int y = (KP_Y0 + r * KP_CH) / 8;
            bool held = show_touch_cell == r * KP_COLS + c;
            uint16_t bg = held ? UI_SEL_BG : UI_PANEL;
            uint16_t fg = held ? UI_SEL_FG : UI_FRAME;
            char digit[2] = { keypad_text[r][c], 0 };

            ui_box(s, x, y, 12, 5, fg, bg);
            ui_text_mid(s, x + 1, 10,
                        keypad_letters[r][c] ? y + 1 : y + 2,
                        held ? UI_SEL_FG : UI_WHITE, bg, digit);
            if (keypad_letters[r][c])
                ui_text_mid(s, x + 1, 10, y + 3, held ? UI_SEL_FG : UI_TEXT,
                            bg, keypad_letters[r][c]);
        }
    }

    /* FPS sits in the gap above the pad, so the legend below it has a clear
     * row of its own and nothing touches the screen edge. */
    draw_status(s, 3);
    ui_text(s, 1, 28, UI_DIM, UI_BG, "X=5  Y=0  L=*  R=#");
    ui_text(s, 28, 28, UI_ACCENT, UI_BG, "SELECT");
    ui_text(s, 35, 28, UI_DIM, UI_BG, "menu");
}

void ctr_keypad_set_labels(const char *left, const char *right)
{
    if (!strncmp(soft_left, left ? left : "", sizeof soft_left - 1) &&
        !strncmp(soft_right, right ? right : "", sizeof soft_right - 1))
        return;
    snprintf(soft_left, sizeof soft_left, "%s", left ? left : "");
    snprintf(soft_right, sizeof soft_right, "%s", right ? right : "");
    keypad_draw();
}

void ctr_keypad_reset(void)
{
    soft_left[0] = soft_right[0] = 0;
    touch_code = 0;
    touch_soft = 0;
    show_touch_cell = -1;
    keypad_draw();
}

/* Returns the MIDP key code at (x, y), or 0. */
static int keypad_hit(int x, int y)
{
    int ry = y - KP_Y0;
    int rx = x - KP_X0;

    if (ry < 0 || ry >= KP_ROWS * KP_CH || rx < 0)
        return 0;
    if (ry % KP_CH >= KP_H || rx % KP_CW >= KP_W)
        return 0;                       /* the gutter between the keys */
    return keypad_codes[ry / KP_CH][rx / KP_CW];
}

/* ------------------------------------------------------------------------ */
/* Input                                                                    */

#define QUEUE 64
static NjEvent queue[QUEUE];
static int     q_head, q_tail;

static void push_event(int type, int a, int b)
{
    int next = (q_tail + 1) % QUEUE;
    if (next == q_head)
        return;
    queue[q_tail].type = type;
    queue[q_tail].a = a;
    queue[q_tail].b = b;
    q_tail = next;
}

static u32  prev_held;
static bool pad_dir[4];        /* up, down, left, right */
static bool touching;
static bool touch_consumed;
static uint64_t last_poll_ms;
static bool pointing;
static int pointer_x, pointer_y;

static void reset_input(void)
{
    q_head = q_tail = 0;
    prev_held = hidKeysHeld();
    touching = touch_consumed = (prev_held & KEY_TOUCH) != 0;
    pointing = false;
    memset(axes, 0, sizeof axes);
    memset(pad_dir, 0, sizeof pad_dir);
}

static void pointer_release(void)
{
    if (pointing)
        push_event(EV_POINTER_UP, pointer_x, pointer_y);
    pointing = false;
}

static void pointer_move(int x, int y)
{
    if (!out_w || !out_h) return;
    x -= mirror_x;
    y -= mirror_y;
    if (!pointing && (x < 0 || x >= mirror_w || y < 0 || y >= mirror_h)) {
        touch_consumed = true;
        return;
    }
    if (x < 0) x = 0;
    if (x >= mirror_w) x = mirror_w - 1;
    if (y < 0) y = 0;
    if (y >= mirror_h) y = mirror_h - 1;
    int sx = src_x[x * out_w / mirror_w];
    int sy = src_y[y * out_h / mirror_h];
    int cx = rotate ? sy : sx;
    int cy = rotate ? canvas_h - 1 - sx : sy;
    if (!pointing || cx != pointer_x || cy != pointer_y)
        push_event(pointing ? EV_POINTER_DRAG : EV_POINTER_DOWN, cx, cy);
    pointing = true;
    pointer_x = cx;
    pointer_y = cy;
}

static const struct {
    u32 mask;
    int code;
} physical_keys[] = {
    {KEY_DUP,    -1},
    {KEY_DDOWN,  -2},
    {KEY_DLEFT,  -3},
    {KEY_DRIGHT, -4},
    {KEY_A,      -5},
    {KEY_B,      -7},
    {KEY_START,  -6},
    {KEY_X,      53},
    {KEY_Y,      48},
    {KEY_L,      42},
    {KEY_R,      35},
    {KEY_ZL,     -8},
    {KEY_ZR,    -10},
};
#define N_PHYSICAL ((int)(sizeof physical_keys / sizeof physical_keys[0]))

/* When the canvas is turned the D-pad follows the picture: pressing right
 * moves towards the top of the canvas, and so on. */
static int turn_key(int code)
{
    if (!rotate)
        return code;
    switch (code) {
    case -1: return -3;   /* screen up    = canvas left  */
    case -2: return -4;   /* screen down  = canvas right */
    case -3: return -2;   /* screen left  = canvas down  */
    case -4: return -1;   /* screen right = canvas up    */
    default: return code;
    }
}

static void release_all(void)
{
    pointer_release();
    for (int i = 0; i < N_PHYSICAL; i++)
        if (prev_held & physical_keys[i].mask)
            push_event(EV_KEY_UP, turn_key(physical_keys[i].code), 0);
    for (int d = 0; d < 4; d++) {
        if (pad_dir[d])
            push_event(EV_KEY_UP, turn_key(-1 - d), 0);
        pad_dir[d] = false;
    }
    if (touch_code) {
        push_event(EV_KEY_UP, touch_code, 0);
        touch_code = 0;
    }
    touch_soft = 0;
    show_touch_cell = -1;
}

static void menu_draw(const CtrSettings *s, bool rotated)
{
    UiScreen *u = ui_screen(UI_BOTTOM);
    const int w = 34, h = s->show_fps ? 22 : 16;
    const int x = (u->w - w) / 2;
    const int y = (u->h - h) / 2;

    ui_texture(u, UI_RGB(56, 56, 72), UI_BG);
    ui_dialog(u, x, y, w, h, "PAUSED");

    ui_text(u, x + 2, y + 3, UI_ACCENT, UI_PANEL, "A");
    ui_text(u, x + 6, y + 3, UI_TEXT, UI_PANEL, "Resume");
    ui_text(u, x + 2, y + 5, UI_ACCENT, UI_PANEL, "X");
    ui_text(u, x + 6, y + 5, UI_TEXT, UI_PANEL, "Screen rotation");
    ui_text_right(u, x + w - 3, y + 5, rotated ? UI_WHITE : UI_DIM, UI_PANEL,
                  rotated ? "on" : "off");
    ui_text(u, x + 2, y + 7, UI_ACCENT, UI_PANEL, "Y");
    ui_text(u, x + 6, y + 7, UI_TEXT, UI_PANEL, "FPS counter");
    ui_text_right(u, x + w - 3, y + 7, s->show_fps ? UI_WHITE : UI_DIM,
                  UI_PANEL, s->show_fps ? "on" : "off");
    ui_text(u, x + 2, y + 9, UI_ACCENT, UI_PANEL, "B");
    ui_text(u, x + 6, y + 9, UI_TEXT, UI_PANEL, "Quit to launcher");

    ui_text(u, x + 2, y + 11, UI_ACCENT, UI_PANEL, "L");
    ui_text(u, x + 6, y + 11, UI_TEXT, UI_PANEL, "Touch screen");
    ui_text_right(u, x + w - 3, y + 11, UI_SEL_BG, UI_PANEL,
                  s->pointer ? "pointer" : "keypad");
    ui_hline(u, x + 1, y + 12, w - 2, UI_H, UI_DIM, UI_PANEL);
    ui_printf(u, x + 2, y + 13, UI_DIM, UI_PANEL, "%dx%d  %s", s->w, s->h,
              s->rotate < 0 ? "auto rotate" : "rotate fixed");
    if (s->show_fps) {
        ui_printf(u, x+2, y+15, UI_ACCENT, UI_PANEL, "%d FPS   ms/frame", fps_value);
        ui_printf(u, x+2, y+16, UI_TEXT, UI_PANEL, "Game %d  Video %d  DSP %d",
                  game_ms, video_ms, audio_ms);
        ui_printf(u, x+2, y+17, UI_TEXT, UI_PANEL, "Sync %d  Idle %d", wait_ms, idle_ms);
        ui_text(u, x+2, y+19, UI_ACCENT, UI_PANEL, "R   Save thread report");
    }
}

void ctr_menu_run(CtrSettings *s, const char *jar)
{
    wait_for_swap();
    uint64_t start = (uint64_t)raw_ms();
    bool rotated = (s->rotate < 0 ? (canvas_h > canvas_w) : s->rotate) != 0;
    release_all();

    menu_draw(s, rotated);
    ui_present(UI_BOTTOM);

    for (;;) {
        if (!aptMainLoop()) {
            ctr_quit_session = true;
            ctr_stop_vm();
            return;
        }
        gspWaitForVBlank();
        ctr_audio_pump();
        hidScanInput();
        u32 k = hidKeysDown();
        if (k & (KEY_A | KEY_SELECT))
            break;
        if ((k & KEY_R) && s->show_fps) {
            char timing[128];
            snprintf(timing, sizeof timing, "%d FPS; ms/frame: Game %d Video %d DSP %d Sync %d Idle %d",
                     fps_value, game_ms, video_ms, audio_ms, wait_ms, idle_ms);
            bool ok = ctr_save_threads(jar, timing);
            menu_draw(s, rotated);
            UiScreen *u = ui_screen(UI_BOTTOM);
            ui_text(u, (u->w - 34) / 2 + 2, (u->h - 22) / 2 + 19, UI_ACCENT, UI_PANEL,
                    ok ? "R   Saved threads.txt   " : "R   Could not save file ");
            ui_present(UI_BOTTOM);
        }
        if (k & KEY_L) {
            s->pointer = !s->pointer;
            ctr_settings_save(jar, s);
            menu_draw(s, rotated);
            ui_present(UI_BOTTOM);
        }
        if (k & KEY_X) {
            s->rotate = rotated ? 0 : 1;
            rotated = !rotated;
            ctr_session_apply(s);
            if (jar)
                ctr_settings_save(jar, s);
            menu_draw(s, rotated);
            ui_present(UI_BOTTOM);
        }
        if (k & KEY_Y) {
            s->show_fps = !s->show_fps;
            ctr_session_apply(s);
            fps_value = 0;
            if (jar)
                ctr_settings_save(jar, s);
            menu_draw(s, rotated);
            ui_present(UI_BOTTOM);
        }
        if (k & KEY_B) {
            paused_ms += (uint64_t)raw_ms() - start;
            ctr_stop_vm();
            ctr_quit_session = true;
            return;
        }
    }

    paused_ms += (uint64_t)raw_ms() - start;
    prev_held = hidKeysHeld();
    touching = (prev_held & KEY_TOUCH) != 0;
    touch_consumed = true;
    keypad_draw();
    push_event(EV_REFRESH, 0, 0);
}

int ctr_axis(int axis)
{
    return axis >= 0 && axis < 4 ? axes[axis] : 0;
}

static void poll_hardware(void)
{
    uint64_t now = (uint64_t)raw_ms();
    if (now == last_poll_ms)
        return;
    last_poll_ms = now;

    /* A busy game can run many VM slices without sleeping or presenting.
     * Refill completed DSP buffers here too, before the 62 ms ring drains. */
    uint64_t before = fps_on ? svcGetSystemTick() : 0;
    ctr_audio_pump();
    if (fps_on) audio_ticks += svcGetSystemTick() - before;

    if (!aptMainLoop()) {
        push_event(EV_QUIT, 0, 0);
        return;
    }

    hidScanInput();
    u32 held = hidKeysHeld();
    u32 down = held & ~prev_held;
    u32 up = prev_held & ~held;
    if (wifi_status != lan_status()) {
        wifi_status = lan_status();
        keypad_draw();
        push_event(EV_REFRESH, 0, 0);
    }

    /* SELECT opens the pause menu (it is not mapped to a phone key). */
    if (down & KEY_SELECT) {
        ctr_menu_run(&settings, session_jar);
        prev_held = hidKeysHeld();
        return;
    }

    for (int i = 0; i < N_PHYSICAL; i++) {
        if (down & physical_keys[i].mask)
            push_event(EV_KEY_DOWN, turn_key(physical_keys[i].code), 0);
        if (up & physical_keys[i].mask)
            push_event(EV_KEY_UP, turn_key(physical_keys[i].code), 0);
    }

    /* Circle pad and C-stick act as the D-pad. */
    circlePosition cp = {0, 0}, cs = {0, 0};
    hidCircleRead(&cp);
    hidCstickRead(&cs);
    axes[0] = cp.dx;
    axes[1] = cp.dy;
    axes[2] = cs.dx;
    axes[3] = cs.dy;
    int dx = cp.dx + cs.dx;
    int dy = cp.dy + cs.dy;
    bool want[4] = { dy > 55, dy < -55, dx < -55, dx > 55 };
    for (int d = 0; d < 4; d++) {
        if (want[d] != pad_dir[d]) {
            pad_dir[d] = want[d];
            push_event(want[d] ? EV_KEY_DOWN : EV_KEY_UP, turn_key(-1 - d), 0);
        }
    }

    /* Touch keypad. */
    if (held & KEY_TOUCH) {
        if (!touch_consumed) {
            touchPosition tp;
            hidTouchRead(&tp);
            if (settings.pointer) {
                pointer_move(tp.px, tp.py);
            } else if (!touching) {
                touching = true;
                int code = keypad_hit(tp.px, tp.py);
                if (code) {
                    touch_code = code;
                    int c = (tp.px - KP_X0) / KP_CW;
                    int r = (tp.py - KP_Y0) / KP_CH;
                    show_touch_cell = r * KP_COLS + c;
                    push_event(EV_KEY_DOWN, code, 0);
                    keypad_draw();
                } else if (tp.py < KP_Y0) {
                    touch_code = tp.px < 160 ? -6 : -7;
                    touch_soft = tp.px < 160 ? 1 : 2;
                    push_event(EV_KEY_DOWN, touch_code, 0);
                    keypad_draw();
                } else {
                    touch_consumed = true;
                }
            }
        }
    } else {
        /* Stylus lifted: release the key and accept a new touch next time. */
        pointer_release();
        touching = false;
        touch_consumed = false;
        if (touch_code || touch_soft) {
            if (touch_code)
                push_event(EV_KEY_UP, touch_code, 0);
            touch_code = 0;
            touch_soft = 0;
            show_touch_cell = -1;
            keypad_draw();
        }
    }

    prev_held = held;
}

bool pal_poll_event(NjEvent *ev)
{
    if (session_active && q_head == q_tail)
        poll_hardware();
    if (ctr_quit_session) return false;
    if (q_head == q_tail)
        return false;
    *ev = queue[q_head];
    q_head = (q_head + 1) % QUEUE;
    return true;
}

/* ------------------------------------------------------------------------ */
/* Errors                                                                   */

void ctr_fatal(const char *msg)
{
    ctr_log_save(msg);
    wait_for_swap();
    char log[2048];
    UiScreen *u = ui_screen(UI_BOTTOM);
    const UiHint hint[] = { { "START", "exit" } };

    ctr_log_tail_text(log, sizeof log, 14);

    ui_panel(u, "STOPPED", "PANAMA");
    ui_text(u, 2, 4, UI_ACCENT, UI_PANEL, "The runtime stopped.");
    ui_text_block(u, 2, 6, u->w - 4, 16, UI_TEXT, UI_PANEL, log);
    ui_textn(u, 2, 23, u->w - 4, UI_WHITE, UI_PANEL, msg);
    ui_panel_status(u, hint, 1);
    ui_present(UI_BOTTOM);

    for (;;) {
        gspWaitForVBlank();
        hidScanInput();
        if (hidKeysDown() & KEY_START)
            break;
    }
    gfxExit();
    exit(1);
}

void pal_fatal(const char *msg)
{
    ctr_fatal(msg);
}

/* ------------------------------------------------------------------------ */
/* Init                                                                     */

void ctr_platform_init(void)
{
    gfxInitDefault();
    gfxSetWide(false);      /* the UI is laid out for 400x240 */
    ctr_console_init();
    ctr_storage_init();
    ctr_audio_init();
}
