/*
 * ctr_platform.h - shared declarations of the Nintendo 3DS platform layer.
 *
 * The portable runtime only needs src/pal/pal.h; these are the extras the
 * 3DS front end (launcher, keypad, pause menu) uses.
 */
#ifndef NJ_CTR_PLATFORM_H
#define NJ_CTR_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "controls.h"

/* Directory scanned for MIDlet suites, and where save data goes. */
#define CTR_APP_DIR  "sdmc:/3ds/j2me/apps"
#define CTR_DATA_DIR "sdmc:/3ds/j2me/rms"

/* Per-game settings, stored next to the jar as "<jar>.ini". */
typedef struct CtrSettings {
    int  w, h;      /* canvas size requested by the game (default 240x320) */
    int  rotate;    /* -1 = auto (portrait canvases are turned), 0 = off, 1 = on */
    bool show_fps;
    bool pointer, stereo, sharp, sync;
    int font_scale, image_scale;
    int room;
    int  volume;    /* 0-100, kept for the audio backend */
    uint8_t mapping[BTN_COUNT];
} CtrSettings;

void ctr_settings_defaults(CtrSettings *s);
void ctr_settings_load(const char *jar, CtrSettings *s);
void ctr_settings_save(const char *jar, const CtrSettings *s);
void ctr_edit_controls(CtrSettings *s, bool paused);
char *ctr_read_jad(const char *path);
int ctr_font_scale(void);
int ctr_image_scale(void);
bool ctr_snapshot(uint8_t *png);
int ctr_axis(int axis);

/* Starts video/audio/input and the SD card storage. Call once at boot. */
void ctr_platform_init(void);
void ctr_storage_init(void);

/* Sets up the two screens: the libctru consoles (used for the runtime log)
 * and the character-cell UI the launcher and the in-game panels draw with. */
void ctr_console_init(void);
/* Copies the last `lines` lines of the runtime log into dst (NUL
 * terminated) and returns the number of lines copied. */
int ctr_log_tail_text(char *dst, size_t cap, int lines);
void ctr_log_begin(const char *jar);
bool ctr_log_save(const char *reason);

/* Screen/audio lifetime of one MIDlet session. */
void ctr_session_start(const CtrSettings *s, const char *jar);
void ctr_session_end(void);
void ctr_session_apply(const CtrSettings *s);

/* Sets the soft key labels shown above the touch keypad. */
void ctr_keypad_set_labels(const char *left, const char *right);
void ctr_keypad_reset(void);

/* Runs the pause menu (the VM is not scheduled meanwhile). */
void ctr_menu_run(CtrSettings *s, const char *jar);

/* Sound: the synthesizer runs in software and streams to NDSP. init()
 * fails quietly (pal_audio_available() then reports false). pump() must be
 * called regularly from the game loop. */
void ctr_audio_init(void);
void ctr_audio_pump(void);
void ctr_audio_silence(void);
void ctr_audio_exit(void);
void ctr_audio_set_volume(int volume);

/* True when the pause menu asked to leave the current MIDlet. */
extern bool ctr_quit_session;

/* Runs the MIDlet in jar_path and shuts the VM down afterwards; returns the
 * exit status (non-zero when the MIDlet failed). *failed is set in that
 * case too, after vm_shutdown. */
int  ctr_run_vm(const char *jar, const char *jad, const char *midlet, const CtrSettings *s,
                size_t heap, void *stack_base, bool *failed);
void ctr_stop_vm(void);
bool ctr_save_threads(const char *jar, const char *timing);

/* Fatal error screen; does not return. */
void ctr_fatal(const char *msg)
#if defined(__GNUC__)
    __attribute__((noreturn))
#endif
    ;

#endif /* NJ_CTR_PLATFORM_H */
