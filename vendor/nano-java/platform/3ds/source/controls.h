#ifndef NJ_CTR_CONTROLS_H
#define NJ_CTR_CONTROLS_H

#include <stdint.h>

enum CtrButton {
    BTN_A, BTN_B, BTN_X, BTN_Y, BTN_L, BTN_R, BTN_START,
    BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT,
    BTN_PAD_UP, BTN_PAD_DOWN, BTN_PAD_LEFT, BTN_PAD_RIGHT, BTN_COUNT
};

/* A zero-initialized mapping keeps the original rotation-aware controls. */
enum CtrAction {
    MAP_DEFAULT, MAP_UP, MAP_DOWN, MAP_LEFT, MAP_RIGHT, MAP_FIRE,
    MAP_SOFT_L, MAP_SOFT_R, MAP_0, MAP_1, MAP_2, MAP_3, MAP_4, MAP_5,
    MAP_6, MAP_7, MAP_8, MAP_9, MAP_STAR, MAP_HASH, MAP_CLEAR, MAP_EXTRA,
    MAP_OFF, MAP_COUNT
};

typedef struct {
    const char *key, *label;
    uint32_t mask;
    uint8_t normal;
} CtrButtonInfo;

typedef struct {
    const char *name, *label;
    int code;
} CtrActionInfo;

extern const CtrButtonInfo ctr_buttons[BTN_COUNT];
extern const CtrActionInfo ctr_actions[MAP_COUNT];

#endif
