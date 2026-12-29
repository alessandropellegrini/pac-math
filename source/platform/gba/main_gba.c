#include <gba_interrupt.h>
#include <gba_systemcalls.h>
#include <stdint.h>
#include "config.h"
#include "game.h"
#include "input.h"
#include "gfx.h"
#include "audio.h"
#include "storage.h"

static GameState g_game;
static SaveData g_save;
static MultiInput g_input;

int main(void) {
    irqInit();
    irqEnable(IRQ_VBLANK);

    gfx_init();
    input_init();
    audio_init();
    storage_init();

    game_init(&g_game, 0x20261229u);
    if (storage_load(&g_save)) {
        game_load_save(&g_game, &g_save);
    }
    g_game.num_players = 1;
    g_game.title_row = 1; /* Single-player GBA: Left/Right cycles table mode */

    uint32_t frame_count = 0;
    bool seeded_from_input = false;

    while (1) {
        frame_count++;
        input_poll(&g_input);

        if (g_game.state == STATE_TITLE) {
            if (g_input.p[0].menu_left) {
                game_cycle_table_mode(&g_game, -1);
            }
            if (g_input.p[0].menu_right) {
                game_cycle_table_mode(&g_game, +1);
            }
            if (g_input.p[0].confirm_pressed) {
                if (!seeded_from_input) {
                    seeded_from_input = true;
                    uint32_t s = 0x9E3779B9u ^ (frame_count * 2654435761u);
                    if (s == 0) s = 0xA5A55A5Au;
                    g_game.rng_state = s;
                    g_game.quiz.rng_state = s ^ 0xCAFEBABEu;
                }
                game_confirm(&g_game);
            }
        } else {
            if (g_input.p[0].pause_pressed) {
                game_toggle_pause(&g_game);
            }
            if (g_input.p[0].confirm_pressed && g_game.state == STATE_GAME_OVER) {
                game_confirm(&g_game);
            }
            if (g_input.p[0].dir != DIR_NONE) {
                game_set_direction(&g_game, 0, g_input.p[0].dir);
            }
        }

        game_update(&g_game, FIXED_DT);

        if (game_consume_save_dirty(&g_game)) {
            game_export_save(&g_game, &g_save);
            storage_save(&g_save);
        }

        uint32_t sfx = game_consume_sfx(&g_game);
        if (sfx) {
            audio_play_flags(sfx);
        }

        gfx_render(&g_game, &g_input);
    }

    return 0;
}
