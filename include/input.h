#ifndef PACMATH_INPUT_H
#define PACMATH_INPUT_H

#include <stdbool.h>
#include "config.h"

typedef struct {
    Dir dir;
    bool confirm_pressed;
    bool pause_pressed;
    bool home_pressed;
    bool menu_left;
    bool menu_right;
    bool menu_up;
    bool menu_down;
    bool using_nunchuk;
    bool using_sideways;
    bool using_classic;
    bool using_gc;
} InputState;

typedef struct {
    InputState p[MAX_PLAYERS];
} MultiInput;

void input_init(void);
void input_poll(MultiInput *out);

#endif /* PACMATH_INPUT_H */
