/* Per-game phone keys. Menu navigation always uses the physical buttons. */
#include <3ds.h>
#include <string.h>

#include "ctr_platform.h"
#include "ui.h"

const CtrButtonInfo ctr_buttons[BTN_COUNT] = {
    [BTN_A]         = {"a", "A", KEY_A, MAP_FIRE},
    [BTN_B]         = {"b", "B", KEY_B, MAP_SOFT_R},
    [BTN_X]         = {"x", "X", KEY_X, MAP_5},
    [BTN_Y]         = {"y", "Y", KEY_Y, MAP_0},
    [BTN_L]         = {"l", "L", KEY_L, MAP_STAR},
    [BTN_R]         = {"r", "R", KEY_R, MAP_HASH},
    [BTN_START]     = {"start", "START", KEY_START, MAP_SOFT_L},
    [BTN_UP]        = {"up", "Up", KEY_DUP, MAP_UP},
    [BTN_DOWN]      = {"down", "Down", KEY_DDOWN, MAP_DOWN},
    [BTN_LEFT]      = {"left", "Left", KEY_DLEFT, MAP_LEFT},
    [BTN_RIGHT]     = {"right", "Right", KEY_DRIGHT, MAP_RIGHT},
    [BTN_PAD_UP]    = {"pad_up", "Up", KEY_CPAD_UP, MAP_UP},
    [BTN_PAD_DOWN]  = {"pad_down", "Down", KEY_CPAD_DOWN, MAP_DOWN},
    [BTN_PAD_LEFT]  = {"pad_left", "Left", KEY_CPAD_LEFT, MAP_LEFT},
    [BTN_PAD_RIGHT] = {"pad_right", "Right", KEY_CPAD_RIGHT, MAP_RIGHT}
};

const CtrActionInfo ctr_actions[MAP_COUNT] = {
    [MAP_DEFAULT] = {"default", "Default", 0},
    [MAP_UP]      = {"up", "Up", -1},
    [MAP_DOWN]    = {"down", "Down", -2},
    [MAP_LEFT]    = {"left", "Left", -3},
    [MAP_RIGHT]   = {"right", "Right", -4},
    [MAP_FIRE]    = {"fire", "Fire", -5},
    [MAP_SOFT_L]  = {"soft_left", "Left soft key", -6},
    [MAP_SOFT_R]  = {"soft_right", "Right soft key", -7},
    [MAP_0] = {"0", "0", '0'}, [MAP_1] = {"1", "1", '1'},
    [MAP_2] = {"2", "2", '2'}, [MAP_3] = {"3", "3", '3'},
    [MAP_4] = {"4", "4", '4'}, [MAP_5] = {"5", "5", '5'},
    [MAP_6] = {"6", "6", '6'}, [MAP_7] = {"7", "7", '7'},
    [MAP_8] = {"8", "8", '8'}, [MAP_9] = {"9", "9", '9'},
    [MAP_STAR]  = {"*", "*", '*'},
    [MAP_HASH]  = {"#", "#", '#'},
    [MAP_CLEAR] = {"clear", "Clear (-8)", -8},
    [MAP_EXTRA] = {"-10", "Key -10", -10},
    [MAP_OFF]   = {"off", "Disabled", 0}
};

static void draw_controls(const CtrSettings *s, int cursor)
{
    UiScreen *u = ui_screen(UI_BOTTOM);
    ui_texture(u, UI_RGB(56, 56, 72), UI_BG);
    ui_dialog(u, 1, 0, 38, 30, "BUTTON MAPPING");
    ui_text_right(u, 36, 1, UI_DIM, UI_PANEL, "Per game");
    ui_text(u, 3, 3, UI_ACCENT, UI_PANEL, "BUTTONS");
    ui_text_right(u, 36, 3, UI_DIM, UI_PANEL, "PHONE KEY");
    ui_text(u, 3, 12, UI_ACCENT, UI_PANEL, "D-PAD");
    ui_text(u, 3, 18, UI_ACCENT, UI_PANEL, "CIRCLE PAD");
    for (int i = 0; i < BTN_COUNT; i++) {
        int row = 4 + i + (i >= BTN_UP ? 2 : 0) + (i >= BTN_PAD_UP ? 2 : 0);
        bool sel = i == cursor;
        uint16_t bg = sel ? UI_SEL_BG : UI_PANEL;
        uint16_t fg = sel ? UI_SEL_FG : UI_TEXT;
        if (sel) ui_select_row(u, 2, row, 36);
        ui_text(u, 4, row, fg, bg, ctr_buttons[i].label);
        int action = s->mapping[i];
        bool automatic = action == MAP_DEFAULT;
        if (automatic) action = ctr_buttons[i].normal;
        const char *label = ctr_actions[action].label;
        ui_text_right(u, 34, row, sel ? fg : automatic ? UI_DIM : UI_WHITE, bg, label);
        if (automatic) ui_text_right(u, 33 - strlen(label), row, sel ? fg : UI_DIM, bg, "Auto:");
        if (sel) {
            ui_cell(u, 12, row, UI_LARROW, fg, bg);
            ui_cell(u, 36, row, UI_RARROW, fg, bg);
        }
    }
    ui_hline(u, 2, 23, 36, UI_H, UI_FRAME, UI_PANEL);
    ui_text(u, 3, 24, UI_DIM, UI_PANEL, "Auto directions follow rotation");
    ui_text(u, 3, 25, UI_TEXT, UI_PANEL, "Left/Right change    A reset one");
    ui_text(u, 3, 26, UI_TEXT, UI_PANEL, "X sideways           Y reset all");
    ui_text(u, 3, 28, UI_ACCENT, UI_PANEL, "B save & back");
    ui_present(UI_BOTTOM);
}

void ctr_edit_controls(CtrSettings *s, bool paused)
{
    int cursor = 0;
    draw_controls(s, cursor);
    while (aptMainLoop()) {
        gspWaitForVBlank();
        if (paused) ctr_audio_pump();
        hidScanInput();
        u32 k = hidKeysDown();
        if (!k) continue;
        if (k & KEY_B) return;
        if (k & KEY_Y) {
            memset(s->mapping, MAP_DEFAULT, sizeof s->mapping);
        } else if (k & KEY_X) {
            /* Clockwise portrait canvas: A is at the top of the phone.
             * Mirror the usual face button positions onto the D-pad. */
            static const uint8_t sideways[BTN_COUNT] = {
                [BTN_A] = MAP_UP, [BTN_B] = MAP_RIGHT,
                [BTN_X] = MAP_LEFT, [BTN_Y] = MAP_DOWN,
                [BTN_UP] = MAP_5, [BTN_DOWN] = MAP_SOFT_R,
                [BTN_LEFT] = MAP_0, [BTN_RIGHT] = MAP_FIRE
            };
            memcpy(s->mapping, sideways, sizeof sideways);
        } else if (k & KEY_A) {
            s->mapping[cursor] = MAP_DEFAULT;
        } else if (k & (KEY_UP | KEY_DOWN)) {
            int step = (k & KEY_UP) ? -1 : 1;
            cursor = (cursor + step + BTN_COUNT) % BTN_COUNT;
        } else if (k & (KEY_LEFT | KEY_RIGHT)) {
            int step = (k & KEY_LEFT) ? -1 : 1;
            s->mapping[cursor] = (s->mapping[cursor] + step + MAP_COUNT) % MAP_COUNT;
        }
        draw_controls(s, cursor);
    }
}
