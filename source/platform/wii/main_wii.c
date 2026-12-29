#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include "config.h"
#include "game.h"
#include "input.h"
#include "gfx.h"
#include "audio.h"
#include "storage.h"

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    gfx_init();
    input_init();
    audio_init();
    storage_init();

    u32 seed = (u32)(gettime() & 0xFFFFFFFFu);
    if (seed == 0) seed = 0x20261228u;

    GameState game;
    game_init(&game, seed);

    SaveData save;
    if (storage_load(&save)) {
        game_load_save(&game, &save);
    }

    MultiInput input;
    while (SYS_MainLoop()) {
        input_poll(&input);

        if (input.p[0].home_pressed || input.p[1].home_pressed) {
            if (game.players[0].score > 0 || game.players[1].score > 0 || game.save_dirty) {
                game_export_save(&game, &save);
                for (int i = 0; i < game.num_players; ++i) {
                    save_data_record_score(&save, game.players[i].score);
                }
                storage_save(&save);
            }
            break;
        }

        if (game.state == STATE_TITLE) {
            bool up = input.p[0].menu_up || input.p[1].menu_up;
            bool dn = input.p[0].menu_down || input.p[1].menu_down;
            bool lt = input.p[0].menu_left || input.p[1].menu_left;
            bool rt = input.p[0].menu_right || input.p[1].menu_right;
            bool ok = input.p[0].confirm_pressed || input.p[1].confirm_pressed;

            if (up) game_move_title_row(&game, -1);
            if (dn) game_move_title_row(&game, +1);

            if (lt) {
                if (game.title_row == 0) game_toggle_num_players(&game);
                else game_cycle_table_mode(&game, -1);
            }
            if (rt) {
                if (game.title_row == 0) game_toggle_num_players(&game);
                else game_cycle_table_mode(&game, +1);
            }
            if (ok) {
                game_confirm(&game);
            }
        } else {
            if (input.p[0].pause_pressed || input.p[1].pause_pressed) {
                game_toggle_pause(&game);
            }
            if ((input.p[0].confirm_pressed || input.p[1].confirm_pressed) &&
                game.state == STATE_GAME_OVER) {
                game_confirm(&game);
            }
            for (int i = 0; i < game.num_players; ++i) {
                if (input.p[i].dir != DIR_NONE) {
                    game_set_direction(&game, i, input.p[i].dir);
                }
            }
        }

        game_update(&game, FIXED_DT);

        if (game_consume_save_dirty(&game)) {
            game_export_save(&game, &save);
            storage_save(&save);
        }

        u32 sfx = game_consume_sfx(&game);
        if (sfx) {
            audio_play_flags(sfx);
        }

        gfx_render(&game, &input);
    }

    audio_shutdown();
    return 0;
}
