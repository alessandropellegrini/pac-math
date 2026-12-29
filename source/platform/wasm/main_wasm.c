#include <time.h>
#include <emscripten.h>
#include "config.h"
#include "game.h"
#include "input.h"
#include "gfx.h"
#include "audio.h"
#include "storage.h"

static GameState g_game;
static SaveData g_save;
static MultiInput g_input;

static void main_tick(void) {
    input_poll(&g_input);

    if (g_game.state == STATE_TITLE) {
        bool up = g_input.p[0].menu_up || g_input.p[1].menu_up;
        bool dn = g_input.p[0].menu_down || g_input.p[1].menu_down;
        bool lt = g_input.p[0].menu_left || g_input.p[1].menu_left;
        bool rt = g_input.p[0].menu_right || g_input.p[1].menu_right;
        bool ok = g_input.p[0].confirm_pressed || g_input.p[1].confirm_pressed;

        if (up) game_move_title_row(&g_game, -1);
        if (dn) game_move_title_row(&g_game, +1);

        if (lt) {
            if (g_game.title_row == 0) game_toggle_num_players(&g_game);
            else game_cycle_table_mode(&g_game, -1);
        }
        if (rt) {
            if (g_game.title_row == 0) game_toggle_num_players(&g_game);
            else game_cycle_table_mode(&g_game, +1);
        }
        if (ok) {
            game_confirm(&g_game);
        }
    } else {
        if (g_input.p[0].pause_pressed || g_input.p[1].pause_pressed) {
            game_toggle_pause(&g_game);
        }
        if ((g_input.p[0].confirm_pressed || g_input.p[1].confirm_pressed) &&
            g_game.state == STATE_GAME_OVER) {
            game_confirm(&g_game);
        }

        if (g_game.num_players == 1) {
            Dir d = (g_input.p[0].dir != DIR_NONE) ? g_input.p[0].dir : g_input.p[1].dir;
            if (d != DIR_NONE) {
                game_set_direction(&g_game, 0, d);
            }
        } else {
            for (int i = 0; i < g_game.num_players; ++i) {
                if (g_input.p[i].dir != DIR_NONE) {
                    game_set_direction(&g_game, i, g_input.p[i].dir);
                }
            }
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

int main(void) {
    gfx_init();
    input_init();
    audio_init();
    storage_init();

    uint32_t seed = (uint32_t)time(NULL);
    if (seed == 0) seed = 0x20261228u;

    game_init(&g_game, seed);
    if (storage_load(&g_save)) {
        game_load_save(&g_game, &g_save);
    }

    emscripten_set_main_loop(main_tick, 60, 1);
    return 0;
}
