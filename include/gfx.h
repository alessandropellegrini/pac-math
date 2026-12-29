#ifndef PACMATH_GFX_H
#define PACMATH_GFX_H

#include "game.h"
#include "input.h"

void gfx_init(void);
void gfx_render(const GameState *game, const MultiInput *input);

#endif /* PACMATH_GFX_H */
