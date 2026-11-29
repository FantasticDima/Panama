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
 * text and game frames can share the hardware without conversions beyond
 * the J2ME 15-bit color to RGB565 one.
 */
#include <3ds.h>

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "ctr_platform.h"
#include "../../../src/pal/pal.h"

#define TOP_W 400
#define TOP_H 240
#define FB_PIXELS (TOP_W * TOP_H)

/* ------------------------------------------------------------------------ */
/* Log                                                                      */

#define LOG_SIZE 16384

static char log_buf[LOG_SIZE];
static int  log_len;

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

void ctr_log_tail(int lines)
{
    int start = log_len;
    while (start > 0 && lines > 0) {
        start--;
        if (log_buf[start] == '\n' && start != log_len - 1)
            lines--;
    }
    if (start > 0)
        start++;
    fwrite(log_buf + start, 1, (size_t)(log_len - start), stdout);
}

/* ------------------------------------------------------------------------ */
/* Consoles                                                                 */

static PrintConsole top_console;
static PrintConsole bottom_console;

/* The consoles draw here instead of into the live framebuffers. Each image
 * is copied over in one go when it is presented, so text and keypad redraws
 * never tear. Same RGB565 transposed layout as the framebuffers. */
static uint16_t top_image[400 * 240];
static uint16_t bottom_image[320 * 240];

static void image_present(gfxScreen_t screen, const uint16_t *image, size_t bytes)
{
    uint16_t *fb = (uint16_t *)gfxGetFramebuffer(screen, GFX_LEFT, NULL, NULL);
    if (!fb)
        return;
    memcpy(fb, image, bytes);
    gfxFlushBuffers();
    gfxScreenSwapBuffers(screen, true);
    gspWaitForVBlank();
}

static void top_present(void)
{
    image_present(GFX_TOP, top_image, sizeof top_image);
}

static void bottom_present(void)
{
    image_present(GFX_BOTTOM, bottom_image, sizeof bottom_image);
}

void ctr_console_init(void)
{
    consoleInit(GFX_BOTTOM, &bottom_console);
    consoleInit(GFX_TOP, &top_console);

    gfxSetDoubleBuffering(GFX_TOP, true);
    gfxSetDoubleBuffering(GFX_BOTTOM, true);
    top_console.frameBuffer = top_image;
    bottom_console.frameBuffer = bottom_image;

    consoleSelect(&bottom_console);
    consoleClear();
    bottom_present();
    consoleSelect(&top_console);
    consoleClear();
    top_present();
    consoleSelect(&bottom_console);
}

void ctr_console_use_top(void) { consoleSelect(&top_console); }
void ctr_console_use_bottom(void) { consoleSelect(&bottom_console); }
void ctr_console_clear_bottom(void) { consoleClear(); }

void ctr_console_present_bottom(void)
{
    bottom_present();
}

void ctr_console_present_top(void)
{
    top_present();
}

/* ------------------------------------------------------------------------ */
/* Time                                                                     */

static uint64_t paused_ms;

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

    ctr_audio_pump();   /* keep the NDSP queue fed while the VM sleeps */

    int64_t wait = 8;   /* ms; keeps input latency and the menu responsive */
    if (until_ms >= 0) {
        int64_t left = until_ms - pal_time_ms();
        if (left < 0)
            left = 0;
        if (left < wait)
            wait = left;
    }
    if (wait > 0)
        svcSleepThread((s64)wait * 1000000LL);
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

/* J2ME frames are 15-bit RGB555 (bits 0-4 red, 5-9 green, 10-14 blue,
 * bit 15 set), see src/midp/gfx.h. RGB565 LUT, built once. */
static uint16_t rgb_lut[32768];

static void build_lut(void)
{
    for (int p = 0; p < 32768; p++) {
        int r = p & 0x1f;
        int g = (p >> 5) & 0x1f;
        int b = (p >> 10) & 0x1f;
        int g6 = (g << 1) | (g >> 4);
        rgb_lut[p] = (uint16_t)((r << 11) | (g6 << 5) | b);
    }
}

/* ------------------------------------------------------------------------ */
/* Video                                                                    */

static CtrSettings settings;
static bool         session_active;
static int          canvas_w = 240, canvas_h = 320;
static int          rotate;
static int          out_w, out_h, ox, oy;
static int         *src_x;   /* dest column -> canvas column (or row when turned) */
static int         *src_y;   /* dest row    -> canvas row    (or column) */
static bool         fps_on;
static const char  *session_jar;

static void free_tables(void)
{
    free(src_x);
    free(src_y);
    src_x = src_y = NULL;
}

static void clear_top(void)
{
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
    rotate = s->rotate < 0 ? (canvas_h > canvas_w) : s->rotate;

    int dest_w = rotate ? canvas_h : canvas_w;
    int dest_h = rotate ? canvas_w : canvas_h;

    /* Largest rectangle with the canvas aspect ratio inside 400x240. */
    if ((int64_t)dest_w * TOP_H > (int64_t)dest_h * TOP_W) {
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

    free_tables();
    src_x = malloc(sizeof(int) * (size_t)out_w);
    src_y = malloc(sizeof(int) * (size_t)out_h);
    if (!src_x || !src_y) {
        free_tables();
        out_w = out_h = 0;
        return;
    }

    for (int dx = 0; dx < out_w; dx++)
        src_x[dx] = dx * dest_w / out_w;
    for (int dy = 0; dy < out_h; dy++)
        src_y[dy] = dy * dest_h / out_h;

    clear_top();
}

void ctr_session_start(const CtrSettings *s, const char *jar)
{
    session_jar = jar;
    session_active = true;
    canvas_w = s->w > 0 ? s->w : 240;
    canvas_h = s->h > 0 ? s->h : 320;
    ctr_audio_set_volume(s->volume);
    ctr_session_apply(s);
    ctr_keypad_reset();
}

void ctr_session_end(void)
{
    session_active = false;
    ctr_audio_silence();
    free_tables();
    clear_top();
}

void pal_screen_size(int *w, int *h)
{
    *w = canvas_w;
    *h = canvas_h;
}

static void keypad_draw(void);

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
        if (out_w == 0)
            return;
    }

    ctr_audio_pump();

    uint16_t *fb = (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    if (!fb)
        return;

    for (int i = 0; i < FB_PIXELS; i++)
        fb[i] = 0;

    if (!rotate) {
        for (int dy = 0; dy < out_h; dy++) {
            const uint16_t *src = px + src_y[dy] * w;
            int y = oy + dy;
            uint16_t *dst = fb + ox * TOP_H + (TOP_H - 1 - y);
            for (int dx = 0; dx < out_w; dx++)
                dst[dx * TOP_H] = rgb_lut[src[src_x[dx]] & 0x7fff];
        }
    } else {
        /* Turn the canvas 90 degrees clockwise so portrait screens fill the
         * height: dest (dx, dy) shows canvas (cx = dy, cy = canvas_h - 1 - dx).
         * The canvas is row-major, so its index is cx * canvas_w + cy. */
        for (int dy = 0; dy < out_h; dy++) {
            int cx = src_y[dy];
            int y = oy + dy;
            uint16_t *dst = fb + ox * TOP_H + (TOP_H - 1 - y);
            for (int dx = 0; dx < out_w; dx++)
                dst[dx * TOP_H] = rgb_lut[px[(canvas_h - 1 - src_x[dx]) * canvas_w +
                                           cx] & 0x7fff];
        }
    }

    if (fps_on) {
        static uint64_t win_start;
        static int      frames;
        frames++;
        int64_t now = pal_time_ms();
        if ((uint64_t)now - win_start >= 1000) {
            ctr_console_use_bottom();
            printf("\x1b[1;32H%3d fps", frames);
            frames = 0;
            win_start = (uint64_t)now;
        }
    }

    /* Keep the bottom screen (soft keys, keypad, FPS) in sync. Its console
     * renders into bottom_image, so one memcpy is all it needs. */
    uint16_t *bfb = (uint16_t *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    if (bfb)
        memcpy(bfb, bottom_image, sizeof bottom_image);

    gfxFlushBuffers();
    gfxScreenSwapBuffers(GFX_TOP, true);
    gfxScreenSwapBuffers(GFX_BOTTOM, true);
    gspWaitForVBlank();
}

void pal_soft_labels(const char *left, const char *right)
{
    ctr_keypad_set_labels(left, right);
}

/* ------------------------------------------------------------------------ */
/* Touch keypad (bottom screen)                                             */

/* Grid geometry, in screen pixels. Three columns of 104x32 cells. */
#define KP_X0 8
#define KP_Y0 32
#define KP_CW 104
#define KP_CH 32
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

static char soft_left[24], soft_right[24];
static int  touch_code;            /* key held through the touch screen */
static int  show_touch_cell = -1;  /* cell highlighted while touched */

static void keypad_draw(void)
{
    if (!session_active)
        return;

    char bar[41];
    char left_txt[24], right_txt[24];
    snprintf(left_txt, sizeof left_txt, "L: %.18s", soft_left[0] ? soft_left : "-");
    snprintf(right_txt, sizeof right_txt, "R: %.18s", soft_right[0] ? soft_right : "-");
    if (strlen(left_txt) > 18)
        left_txt[18] = 0;
    if (strlen(right_txt) > 18)
        right_txt[18] = 0;
    memset(bar, ' ', 40);
    bar[40] = 0;
    memcpy(bar + 1, left_txt, strlen(left_txt));
    memcpy(bar + 40 - strlen(right_txt), right_txt, strlen(right_txt));

    ctr_console_use_bottom();
    consoleClear();
    printf("\x1b[97mJ2ME 3DS");
    if (fps_on)
        printf("\x1b[1;32H  0 fps");
    printf("\x1b[2;1H\x1b[97;44m%s\x1b[0m", bar);

    /* The cells line up with the touch grid: KP_X0 = 8 px = one text
     * column, KP_Y0 = 32 px = four text rows, one cell = 13x4 characters. */
    for (int r = 0; r < KP_ROWS; r++) {
        int row = 5 + r * 4;
        for (int c = 0; c < KP_COLS; c++) {
            int col = 2 + c * 13;
            bool held = show_touch_cell == r * KP_COLS + c;
            for (int line = 0; line < 4; line++) {
                printf("\x1b[%d;%dH%s", row + line, col,
                       held ? "\x1b[30;47m" : "\x1b[97;44m");
                for (int i = 0; i < 13; i++)
                    putchar(' ');
            }
            printf("\x1b[%d;%dH%s%c", row + 1, col + 6,
                   held ? "\x1b[30;47m" : "\x1b[97;44m", keypad_text[r][c]);
        }
    }

    printf("\x1b[0m\x1b[21;1HA fire   B soft right   START soft left");
    printf("\x1b[22;1HX 5   Y 0   L *   R #   touch keypad");
    printf("\x1b[23;1HD-pad / circle pad: arrows");
    printf("\x1b[24;1HSELECT: menu");
    bottom_present();
}

void ctr_keypad_set_labels(const char *left, const char *right)
{
    snprintf(soft_left, sizeof soft_left, "%s", left ? left : "");
    snprintf(soft_right, sizeof soft_right, "%s", right ? right : "");
    keypad_draw();
}

void ctr_keypad_reset(void)
{
    soft_left[0] = soft_right[0] = 0;
    touch_code = 0;
    show_touch_cell = -1;
    keypad_draw();
}

/* Returns the MIDP key code at (x, y), or 0. */
static int keypad_hit(int x, int y)
{
    if (y >= KP_Y0 && y < KP_Y0 + KP_ROWS * KP_CH) {
        int c = (x - KP_X0) / KP_CW;
        int r = (y - KP_Y0) / KP_CH;
        if (c >= 0 && c < KP_COLS && r >= 0 && r < KP_ROWS)
            return keypad_codes[r][c];
    }
    return 0;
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
    show_touch_cell = -1;
}

static void menu_draw(const CtrSettings *s, bool rotated)
{
    consoleClear();
    printf("\x1b[97m  Paused\n\n");
    printf("  A        resume\n");
    printf("  X        screen rotation: %s\n", rotated ? "on" : "off");
    printf("  Y        FPS counter: %s\n", s->show_fps ? "on" : "off");
    printf("  B        quit to the launcher\n\n");
    printf("  %dx%d canvas, %s\n", s->w, s->h,
           s->rotate < 0 ? "auto rotation" : "rotation fixed");
    printf("\n  SELECT also resumes.");
    bottom_present();
}

void ctr_menu_run(CtrSettings *s, const char *jar)
{
    uint64_t start = (uint64_t)raw_ms();
    bool rotated = (s->rotate < 0 ? (canvas_h > canvas_w) : s->rotate) != 0;
    release_all();

    ctr_console_use_bottom();
    menu_draw(s, rotated);

    for (;;) {
        gspWaitForVBlank();
        ctr_audio_pump();
        hidScanInput();
        u32 k = hidKeysDown();
        if (k & (KEY_A | KEY_SELECT))
            break;
        if (k & KEY_X) {
            s->rotate = rotated ? 0 : 1;
            rotated = !rotated;
            ctr_session_apply(s);
            if (jar)
                ctr_settings_save(jar, s);
            menu_draw(s, rotated);
        }
        if (k & KEY_Y) {
            s->show_fps = !s->show_fps;
            fps_on = s->show_fps;
            if (jar)
                ctr_settings_save(jar, s);
            menu_draw(s, rotated);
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
}

static void poll_hardware(void)
{
    uint64_t now = (uint64_t)raw_ms();
    if (now == last_poll_ms)
        return;
    last_poll_ms = now;

    if (!aptMainLoop()) {
        push_event(EV_QUIT, 0, 0);
        return;
    }

    hidScanInput();
    u32 held = hidKeysHeld();
    u32 down = held & ~prev_held;
    u32 up = prev_held & ~held;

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
    int dx = cp.dx + cs.dx;
    int dy = cp.dy + cs.dy;
    bool want[4] = { dy < -55, dy > 55, dx < -55, dx > 55 };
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
            if (!touching) {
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
                    push_event(EV_KEY_DOWN, touch_code, 0);
                    keypad_draw();
                } else {
                    touch_consumed = true;
                }
            }
        }
    } else {
        /* Stylus lifted: release the key and accept a new touch next time. */
        touching = false;
        touch_consumed = false;
        if (touch_code) {
            push_event(EV_KEY_UP, touch_code, 0);
            touch_code = 0;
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
    ctr_console_use_bottom();
    consoleClear();
    printf("\x1b[97;41m J2ME 3DS stopped \x1b[0m\n\n");
    ctr_log_tail(12);
    printf("\n%s\n\nPress START to exit.", msg);
    bottom_present();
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
    build_lut();
    ctr_console_init();
    ctr_storage_init();
    ctr_audio_init();
}
