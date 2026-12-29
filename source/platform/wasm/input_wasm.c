#include "input.h"
#include <string.h>
#include <emscripten.h>
#include <emscripten/html5.h>

static bool g_p1_up, g_p1_down, g_p1_left, g_p1_right;
static bool g_p2_up, g_p2_down, g_p2_left, g_p2_right;

static bool g_p1_edge_up, g_p1_edge_down, g_p1_edge_left, g_p1_edge_right;
static bool g_p1_confirm, g_p1_pause;
static bool g_p2_edge_up, g_p2_edge_down, g_p2_edge_left, g_p2_edge_right;
static bool g_p2_confirm;

static Dir g_swipe_dir = DIR_NONE;
static int g_swipe_frames = 0;

EMSCRIPTEN_KEEPALIVE
void wasm_touch_dir(int player_idx, int dir, int pressed) {
    bool down = (pressed != 0);
    if (player_idx == 0) {
        switch ((Dir)dir) {
            case DIR_UP:    g_p1_up = down;    if (down) g_p1_edge_up = true;    break;
            case DIR_DOWN:  g_p1_down = down;  if (down) g_p1_edge_down = true;  break;
            case DIR_LEFT:  g_p1_left = down;  if (down) g_p1_edge_left = true;  break;
            case DIR_RIGHT: g_p1_right = down; if (down) g_p1_edge_right = true; break;
            default: break;
        }
    } else if (player_idx == 1) {
        switch ((Dir)dir) {
            case DIR_UP:    g_p2_up = down;    if (down) g_p2_edge_up = true;    break;
            case DIR_DOWN:  g_p2_down = down;  if (down) g_p2_edge_down = true;  break;
            case DIR_LEFT:  g_p2_left = down;  if (down) g_p2_edge_left = true;  break;
            case DIR_RIGHT: g_p2_right = down; if (down) g_p2_edge_right = true; break;
            default: break;
        }
    }
}

EMSCRIPTEN_KEEPALIVE
void wasm_touch_swipe(int dir) {
    Dir d = (Dir)dir;
    if (d == DIR_NONE) return;
    g_swipe_dir = d;
    g_swipe_frames = 15;
    switch (d) {
        case DIR_UP:    g_p1_edge_up = true;    break;
        case DIR_DOWN:  g_p1_edge_down = true;  break;
        case DIR_LEFT:  g_p1_edge_left = true;  break;
        case DIR_RIGHT: g_p1_edge_right = true; break;
        default: break;
    }
}

EMSCRIPTEN_KEEPALIVE
void wasm_touch_confirm(void) {
    g_p1_confirm = true;
}

EMSCRIPTEN_KEEPALIVE
void wasm_touch_pause(void) {
    g_p1_pause = true;
}

static EM_BOOL on_keydown(int event_type, const EmscriptenKeyboardEvent *e, void *user_data) {
    (void)event_type;
    (void)user_data;

    bool repeat = e->repeat;
    const char *code = e->code;

    if (strcmp(code, "ArrowUp") == 0) {
        g_p1_up = true;
        if (!repeat) g_p1_edge_up = true;
        return EM_TRUE;
    }
    if (strcmp(code, "ArrowDown") == 0) {
        g_p1_down = true;
        if (!repeat) g_p1_edge_down = true;
        return EM_TRUE;
    }
    if (strcmp(code, "ArrowLeft") == 0) {
        g_p1_left = true;
        if (!repeat) g_p1_edge_left = true;
        return EM_TRUE;
    }
    if (strcmp(code, "ArrowRight") == 0) {
        g_p1_right = true;
        if (!repeat) g_p1_edge_right = true;
        return EM_TRUE;
    }
    if (strcmp(code, "Enter") == 0 || strcmp(code, "Space") == 0) {
        if (!repeat) g_p1_confirm = true;
        return EM_TRUE;
    }
    if (strcmp(code, "KeyP") == 0 || strcmp(code, "Escape") == 0) {
        if (!repeat) g_p1_pause = true;
        return EM_TRUE;
    }

    if (strcmp(code, "KeyW") == 0) {
        g_p2_up = true;
        if (!repeat) g_p2_edge_up = true;
        return EM_TRUE;
    }
    if (strcmp(code, "KeyS") == 0) {
        g_p2_down = true;
        if (!repeat) g_p2_edge_down = true;
        return EM_TRUE;
    }
    if (strcmp(code, "KeyA") == 0) {
        g_p2_left = true;
        if (!repeat) g_p2_edge_left = true;
        return EM_TRUE;
    }
    if (strcmp(code, "KeyD") == 0) {
        g_p2_right = true;
        if (!repeat) g_p2_edge_right = true;
        return EM_TRUE;
    }
    if (strcmp(code, "ShiftLeft") == 0 || strcmp(code, "ShiftRight") == 0) {
        if (!repeat) g_p2_confirm = true;
        return EM_TRUE;
    }

    return EM_FALSE;
}

static EM_BOOL on_keyup(int event_type, const EmscriptenKeyboardEvent *e, void *user_data) {
    (void)event_type;
    (void)user_data;

    const char *code = e->code;
    if (strcmp(code, "ArrowUp") == 0)    { g_p1_up = false;    return EM_TRUE; }
    if (strcmp(code, "ArrowDown") == 0)  { g_p1_down = false;  return EM_TRUE; }
    if (strcmp(code, "ArrowLeft") == 0)  { g_p1_left = false;  return EM_TRUE; }
    if (strcmp(code, "ArrowRight") == 0) { g_p1_right = false; return EM_TRUE; }
    if (strcmp(code, "KeyW") == 0)       { g_p2_up = false;    return EM_TRUE; }
    if (strcmp(code, "KeyS") == 0)       { g_p2_down = false;  return EM_TRUE; }
    if (strcmp(code, "KeyA") == 0)       { g_p2_left = false;  return EM_TRUE; }
    if (strcmp(code, "KeyD") == 0)       { g_p2_right = false; return EM_TRUE; }

    return EM_FALSE;
}

void input_init(void) {
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, on_keydown);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, NULL, EM_FALSE, on_keyup);
}

void input_poll(MultiInput *out) {
    memset(out, 0, sizeof(*out));

    if (g_p1_up)         out->p[0].dir = DIR_UP;
    else if (g_p1_down)  out->p[0].dir = DIR_DOWN;
    else if (g_p1_left)  out->p[0].dir = DIR_LEFT;
    else if (g_p1_right) out->p[0].dir = DIR_RIGHT;
    else if (g_swipe_frames > 0) {
        out->p[0].dir = g_swipe_dir;
        g_swipe_frames--;
        if (g_swipe_frames == 0) g_swipe_dir = DIR_NONE;
    }

    out->p[0].menu_up = g_p1_edge_up;
    out->p[0].menu_down = g_p1_edge_down;
    out->p[0].menu_left = g_p1_edge_left;
    out->p[0].menu_right = g_p1_edge_right;
    out->p[0].confirm_pressed = g_p1_confirm;
    out->p[0].pause_pressed = g_p1_pause;

    if (g_p2_up)         out->p[1].dir = DIR_UP;
    else if (g_p2_down)  out->p[1].dir = DIR_DOWN;
    else if (g_p2_left)  out->p[1].dir = DIR_LEFT;
    else if (g_p2_right) out->p[1].dir = DIR_RIGHT;

    out->p[1].menu_up = g_p2_edge_up;
    out->p[1].menu_down = g_p2_edge_down;
    out->p[1].menu_left = g_p2_edge_left;
    out->p[1].menu_right = g_p2_edge_right;
    out->p[1].confirm_pressed = g_p2_confirm;

    g_p1_edge_up = g_p1_edge_down = g_p1_edge_left = g_p1_edge_right = false;
    g_p1_confirm = g_p1_pause = false;
    g_p2_edge_up = g_p2_edge_down = g_p2_edge_left = g_p2_edge_right = false;
    g_p2_confirm = false;
}
