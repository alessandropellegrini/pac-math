#include "input.h"
#include <stdlib.h>
#include <gccore.h>
#include <wiiuse/wpad.h>

#define STICK_DEADZONE 32

static bool g_sideways_mode[MAX_PLAYERS] = { true, true };

void input_init(void) {
    PAD_Init();
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_0, WPAD_FMT_BTNS_ACC_IR);
    WPAD_SetDataFormat(WPAD_CHAN_1, WPAD_FMT_BTNS_ACC_IR);
}

static Dir stick_to_dir(int dx, int dy, int deadzone) {
    if (abs(dx) < deadzone && abs(dy) < deadzone) {
        return DIR_NONE;
    }
    if (abs(dx) >= abs(dy)) {
        return (dx > 0) ? DIR_RIGHT : DIR_LEFT;
    }
    return (dy > 0) ? DIR_UP : DIR_DOWN;
}

static Dir wpad_js_to_dir(const struct joystick_t *js) {
    if (js->pos.x == 0 && js->pos.y == 0) {
        return DIR_NONE;
    }
    if (js->mag < 0.35f) {
        return DIR_NONE;
    }
    float ang = js->ang;
    if (ang >= 315.0f || ang < 45.0f) {
        return DIR_UP;
    } else if (ang >= 45.0f && ang < 135.0f) {
        return DIR_RIGHT;
    } else if (ang >= 135.0f && ang < 225.0f) {
        return DIR_DOWN;
    }
    return DIR_LEFT;
}

static void poll_player(int idx, u32 gc_connected, InputState *out) {
    out->dir = DIR_NONE;
    out->confirm_pressed = false;
    out->pause_pressed = false;
    out->home_pressed = false;
    out->menu_left = false;
    out->menu_right = false;
    out->menu_up = false;
    out->menu_down = false;
    out->using_nunchuk = false;
    out->using_sideways = false;
    out->using_classic = false;
    out->using_gc = false;

    s32 wchan = (idx == 0) ? WPAD_CHAN_0 : WPAD_CHAN_1;
    u32 exp_type = WPAD_EXP_NONE;
    s32 probe_res = WPAD_Probe(wchan, &exp_type);
    u32 wheld = WPAD_ButtonsHeld(wchan);
    u32 wdown = WPAD_ButtonsDown(wchan);

    if (probe_res == WPAD_ERR_NONE) {
        if (wdown & WPAD_BUTTON_HOME) out->home_pressed = true;
        if (wdown & WPAD_BUTTON_PLUS) out->pause_pressed = true;

        if (exp_type == WPAD_EXP_NUNCHUK) {
            out->using_nunchuk = true;

            struct expansion_t exp;
            WPAD_Expansion(wchan, &exp);
            if (exp.type == WPAD_EXP_NUNCHUK) {
                Dir sd = wpad_js_to_dir(&exp.nunchuk.js);
                if (sd != DIR_NONE) out->dir = sd;
            }

            if (wheld & WPAD_BUTTON_UP)         out->dir = DIR_UP;
            else if (wheld & WPAD_BUTTON_DOWN)  out->dir = DIR_DOWN;
            else if (wheld & WPAD_BUTTON_LEFT)  out->dir = DIR_LEFT;
            else if (wheld & WPAD_BUTTON_RIGHT) out->dir = DIR_RIGHT;

            if (wdown & WPAD_BUTTON_LEFT)  out->menu_left = true;
            if (wdown & WPAD_BUTTON_RIGHT) out->menu_right = true;
            if (wdown & WPAD_BUTTON_UP)    out->menu_up = true;
            if (wdown & WPAD_BUTTON_DOWN)  out->menu_down = true;

            if (wdown & (WPAD_BUTTON_A | WPAD_NUNCHUK_BUTTON_Z | WPAD_NUNCHUK_BUTTON_C)) {
                out->confirm_pressed = true;
            }
        } else if (exp_type == WPAD_EXP_CLASSIC) {
            out->using_classic = true;

            struct expansion_t exp;
            WPAD_Expansion(wchan, &exp);
            if (exp.type == WPAD_EXP_CLASSIC) {
                Dir sd = wpad_js_to_dir(&exp.classic.ljs);
                if (sd != DIR_NONE) out->dir = sd;
            }

            if (wheld & WPAD_CLASSIC_BUTTON_UP)         out->dir = DIR_UP;
            else if (wheld & WPAD_CLASSIC_BUTTON_DOWN)  out->dir = DIR_DOWN;
            else if (wheld & WPAD_CLASSIC_BUTTON_LEFT)  out->dir = DIR_LEFT;
            else if (wheld & WPAD_CLASSIC_BUTTON_RIGHT) out->dir = DIR_RIGHT;

            if (wdown & WPAD_CLASSIC_BUTTON_LEFT)  out->menu_left = true;
            if (wdown & WPAD_CLASSIC_BUTTON_RIGHT) out->menu_right = true;
            if (wdown & WPAD_CLASSIC_BUTTON_UP)    out->menu_up = true;
            if (wdown & WPAD_CLASSIC_BUTTON_DOWN)  out->menu_down = true;

            if (wdown & WPAD_CLASSIC_BUTTON_A)    out->confirm_pressed = true;
            if (wdown & WPAD_CLASSIC_BUTTON_PLUS) out->pause_pressed = true;
            if (wdown & WPAD_CLASSIC_BUTTON_HOME) out->home_pressed = true;
        } else {
            /* Press MINUS to toggle sideways (NES) vs vertical Wiimote D-pad */
            if (wdown & WPAD_BUTTON_MINUS) {
                g_sideways_mode[idx] = !g_sideways_mode[idx];
            }
            out->using_sideways = g_sideways_mode[idx];

            if (g_sideways_mode[idx]) {
                if (wheld & WPAD_BUTTON_RIGHT)     out->dir = DIR_UP;
                else if (wheld & WPAD_BUTTON_LEFT) out->dir = DIR_DOWN;
                else if (wheld & WPAD_BUTTON_UP)   out->dir = DIR_LEFT;
                else if (wheld & WPAD_BUTTON_DOWN) out->dir = DIR_RIGHT;

                if (wdown & WPAD_BUTTON_UP)    out->menu_left = true;
                if (wdown & WPAD_BUTTON_DOWN)  out->menu_right = true;
                if (wdown & WPAD_BUTTON_RIGHT) out->menu_up = true;
                if (wdown & WPAD_BUTTON_LEFT)  out->menu_down = true;
            } else {
                if (wheld & WPAD_BUTTON_UP)         out->dir = DIR_UP;
                else if (wheld & WPAD_BUTTON_DOWN)  out->dir = DIR_DOWN;
                else if (wheld & WPAD_BUTTON_LEFT)  out->dir = DIR_LEFT;
                else if (wheld & WPAD_BUTTON_RIGHT) out->dir = DIR_RIGHT;

                if (wdown & WPAD_BUTTON_LEFT)  out->menu_left = true;
                if (wdown & WPAD_BUTTON_RIGHT) out->menu_right = true;
                if (wdown & WPAD_BUTTON_UP)    out->menu_up = true;
                if (wdown & WPAD_BUTTON_DOWN)  out->menu_down = true;
            }

            if (wdown & (WPAD_BUTTON_2 | WPAD_BUTTON_A)) {
                out->confirm_pressed = true;
            }
        }
    }

    u32 gc_bit = (idx == 0) ? PAD_CHAN0_BIT : PAD_CHAN1_BIT;
    if (gc_connected & gc_bit) {
        u16 gheld = PAD_ButtonsHeld(idx);
        u16 gdown = PAD_ButtonsDown(idx);
        s8 gx = PAD_StickX(idx);
        s8 gy = PAD_StickY(idx);
        if (gheld || gdown || abs(gx) > STICK_DEADZONE || abs(gy) > STICK_DEADZONE) {
            out->using_gc = true;
        }

        Dir gsd = stick_to_dir((int)gx, (int)gy, STICK_DEADZONE);
        if (gsd != DIR_NONE) out->dir = gsd;

        if (gheld & PAD_BUTTON_UP)         out->dir = DIR_UP;
        else if (gheld & PAD_BUTTON_DOWN)  out->dir = DIR_DOWN;
        else if (gheld & PAD_BUTTON_LEFT)  out->dir = DIR_LEFT;
        else if (gheld & PAD_BUTTON_RIGHT) out->dir = DIR_RIGHT;

        if (gdown & PAD_BUTTON_LEFT)  out->menu_left = true;
        if (gdown & PAD_BUTTON_RIGHT) out->menu_right = true;
        if (gdown & PAD_BUTTON_UP)    out->menu_up = true;
        if (gdown & PAD_BUTTON_DOWN)  out->menu_down = true;
        if (gdown & PAD_BUTTON_A)     out->confirm_pressed = true;
        if (gdown & PAD_BUTTON_START) out->pause_pressed = true;
    }
}

void input_poll(MultiInput *out) {
    WPAD_ScanPads();
    u32 gc_connected = PAD_ScanPads();
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        poll_player(i, gc_connected, &out->p[i]);
    }
}
