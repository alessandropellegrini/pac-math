#include "input.h"
#include <string.h>
#include <gba_input.h>

void input_init(void) {
    /* GBA buttons require no initialization beyond libgba's scanKeys(). */
}

void input_poll(MultiInput *out) {
    memset(out, 0, sizeof(*out));

    scanKeys();
    u16 held = keysHeld();
    u16 down = keysDown();

    if (held & KEY_UP)         out->p[0].dir = DIR_UP;
    else if (held & KEY_DOWN)  out->p[0].dir = DIR_DOWN;
    else if (held & KEY_LEFT)  out->p[0].dir = DIR_LEFT;
    else if (held & KEY_RIGHT) out->p[0].dir = DIR_RIGHT;

    out->p[0].menu_up    = (down & KEY_UP) != 0;
    out->p[0].menu_down  = (down & KEY_DOWN) != 0;
    out->p[0].menu_left  = (down & KEY_LEFT) != 0;
    out->p[0].menu_right = (down & KEY_RIGHT) != 0;
    out->p[0].confirm_pressed = (down & (KEY_A | KEY_START)) != 0;
    out->p[0].pause_pressed   = (down & KEY_START) != 0;
}
