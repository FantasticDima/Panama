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

/* Directory scanned for MIDlet suites, and where save data goes. */
#define CTR_APP_DIR  "sdmc:/3ds/j2me/apps"
#define CTR_DATA_DIR "sdmc:/3ds/j2me/rms"

/* Per-game settings, stored next to the jar as "<jar>.ini". */
typedef struct CtrSettings {
    int  w, h;      /* canvas size requested by the game (default 240x320) */
    int  rotate;    /* -1 = auto (portrait canvases are turned), 0 = off, 1 = on */
    bool show_fps;
    int  volume;    /* 0-100, kept for the audio backend */
} CtrSettings;

void ctr_settings_defaults(CtrSettings *s);
void ctr_settings_load(const char *jar, CtrSettings *s);
void ctr_settings_save(const char *jar, const CtrSettings *s);

/* Starts video/audio/input and the SD card storage. Call once at boot. */
void ctr_platform_init(void);
void ctr_storage_init(void);

/* Consoles: the launcher uses the top and bottom screens, the keypad and
 * the pause menu use the bottom one while a game runs. */
void ctr_console_init(void);
void ctr_console_use_top(void);
void ctr_console_use_bottom(void);
void ctr_console_clear_bottom(void);
void ctr_console_present_bottom(void);
void ctr_console_present_top(void);
void ctr_log_tail(int lines);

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
void ctr_audio_set_volume(int volume);

/* True when the pause menu asked to leave the current MIDlet. */
extern bool ctr_quit_session;

/* Runs the MIDlet in jar_path and shuts the VM down afterwards; returns the
 * exit status (non-zero when the MIDlet failed). *failed is set in that
 * case too, after vm_shutdown. */
int  ctr_run_vm(const char *jar, const char *midlet, const CtrSettings *s,
                size_t heap, void *stack_base, bool *failed);
void ctr_stop_vm(void);

/* Fatal error screen; does not return. */
void ctr_fatal(const char *msg)
#if defined(__GNUC__)
    __attribute__((noreturn))
#endif
    ;

#endif /* NJ_CTR_PLATFORM_H */
