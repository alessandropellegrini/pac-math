#include "game.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static uint32_t game_rng(GameState *game) {
    uint32_t x = game->rng_state;
    if (x == 0) x = 0x12345678u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    game->rng_state = x;
    return x;
}

static void sync_compat_fields(GameState *game) {
    game->score = game->players[0].score;
    game->lives = game->players[0].lives;
    game->correct_count = game->players[0].correct_count;
    game->wrong_count = game->players[0].wrong_count;
}

static void add_player_score(GameState *game, int player_idx, int delta) {
    PacMan *p = &game->players[player_idx];
    p->score += delta;
    if (p->score < 0) p->score = 0;
    if (p->score > game->high_score) {
        game->high_score = p->score;
    }
    sync_compat_fields(game);
}

static float player_spawn_x(int num_players, int idx) {
    if (num_players == 1) return 14.0f;
    return (idx == 0) ? 11.5f : 16.5f;
}

static Dir player_spawn_dir(int idx) {
    return (idx == 0) ? DIR_LEFT : DIR_RIGHT;
}

static void reset_player_pos(GameState *game, int idx) {
    PacMan *p = &game->players[idx];
    p->x = player_spawn_x(game->num_players, idx);
    p->y = 23.5f;
    p->dir = player_spawn_dir(idx);
    p->next_dir = p->dir;
    p->next_dir_timer = 0.0f;
    p->anim_phase = 0.0f;
    p->respawn_timer = 0.0f;
    p->invuln_timer = 0.0f;
    p->slow_timer = 0.0f;
}

static void reset_entities(GameState *game) {
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        PacMan *p = &game->players[i];
        p->active = (i < game->num_players);
        p->alive = p->active && (p->lives > 0);
        reset_player_pos(game, i);
    }

    /* 0=Blinky (Red), 1=Pinky (Pink), 2=Inky (Cyan), 3=Clyde (Orange) */
    const float start_x[4] = { 14.0f, 14.0f, 12.5f, 15.5f };
    const float start_y[4] = { 11.5f, 14.5f, 14.5f, 14.5f };
    const Dir start_dir[4] = { DIR_LEFT, DIR_UP, DIR_UP, DIR_UP };
    const float release[4] = { 0.0f, 2.0f, 5.0f, 8.0f };
    const int scat_c[4] = { 25, 2, 27, 0 };
    const int scat_r[4] = { 0, 0, 30, 30 };
    const int home_c[4] = { 13, 13, 12, 15 };
    const int home_r[4] = { 14, 14, 14, 14 };

    for (int i = 0; i < 4; ++i) {
        Ghost *g = &game->ghosts[i];
        g->id = i;
        g->x = start_x[i];
        g->y = start_y[i];
        g->dir = start_dir[i];
        g->release_timer = release[i];
        g->scatter_col = scat_c[i];
        g->scatter_row = scat_r[i];
        g->home_col = home_c[i];
        g->home_row = home_r[i];
        g->last_turn_col = -1;
        g->last_turn_row = -1;
        if (i == 0) {
            g->mode = GHOST_SCATTER;
            g->exited_house = true;
        } else {
            g->mode = GHOST_HOUSE;
            g->exited_house = false;
        }
    }

    game->fright_timer = 0.0f;
    game->malus_timer = 0.0f;
    game->wave_timer = 7.0f;
    game->wave_is_chase = false;
    game->ghosts_eaten_chain = 0;
}

void game_init(GameState *game, uint32_t seed) {
    game->state = STATE_TITLE;
    game->table_mode = TABLE_MODE_2_TO_10;
    game->num_players = 1;
    game->title_row = 1; /* Default on TABLES row so Left/Right cycles tables right away */
    game->high_score = 0;
    for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
        game->top_scores[i] = 0;
    }
    game->level = 1;
    game->state_timer = 0.0f;
    game->global_time = 0.0f;
    game->sfx_flags = 0;
    game->waka_toggle = false;
    game->no_math_games_left = NO_MATH_MAX_GAMES;
    game->save_dirty = false;
    game->rng_state = seed ? seed : 0xA5A55A5Au;

    for (int i = 0; i < MAX_PLAYERS; ++i) {
        game->players[i].score = 0;
        game->players[i].lives = (i == 0) ? 3 : 0;
        game->players[i].correct_count = 0;
        game->players[i].wrong_count = 0;
        game->players[i].active = (i == 0);
        game->players[i].alive = (i == 0);
        game->players[i].respawn_timer = 0.0f;
        game->players[i].invuln_timer = 0.0f;
        game->players[i].slow_timer = 0.0f;
    }

    maze_reset(&game->maze);
    game->pellets_remaining = maze_count_pellets(&game->maze);
    math_quiz_init(&game->quiz, game->rng_state ^ 0x55AA33CCu);
    reset_entities(game);
    sync_compat_fields(game);
}

static void finalize_scores_and_mark_save(GameState *game) {
    SaveData tmp;
    game_export_save(game, &tmp);
    for (int i = 0; i < game->num_players; ++i) {
        save_data_record_score(&tmp, game->players[i].score);
    }
    game->high_score = tmp.high_score;
    for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
        game->top_scores[i] = tmp.top_scores[i];
    }
    game->save_dirty = true;
}

void game_load_save(GameState *game, const SaveData *data) {
    if (!data) return;
    game->high_score = (data->high_score >= 0) ? data->high_score : 0;
    for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
        game->top_scores[i] = (data->top_scores[i] >= 0) ? data->top_scores[i] : 0;
    }
    if (game->top_scores[0] > game->high_score) {
        game->high_score = game->top_scores[0];
    }
    int nm = data->no_math_games_left;
    if (nm < 0) nm = 0;
    if (nm > NO_MATH_MAX_GAMES) nm = NO_MATH_MAX_GAMES;
    game->no_math_games_left = nm;
    game->save_dirty = false;
}

void game_export_save(const GameState *game, SaveData *out) {
    out->high_score = game->high_score;
    for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
        out->top_scores[i] = game->top_scores[i];
    }
    out->no_math_games_left = game->no_math_games_left;
}

bool game_consume_save_dirty(GameState *game) {
    bool d = game->save_dirty;
    game->save_dirty = false;
    return d;
}

bool game_is_no_math_unlocked(const GameState *game) {
    return game->no_math_games_left > 0;
}

void game_start_new(GameState *game) {
    if (game->table_mode == TABLE_MODE_NO_MATH) {
        if (game->no_math_games_left > 0) {
            game->no_math_games_left--;
            game->save_dirty = true;
        } else {
            game->table_mode = TABLE_MODE_2_TO_10;
        }
    }

    game->level = 1;
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        game->players[i].score = 0;
        game->players[i].lives = (i < game->num_players) ? 3 : 0;
        game->players[i].correct_count = 0;
        game->players[i].wrong_count = 0;
    }
    maze_reset(&game->maze);
    game->pellets_remaining = maze_count_pellets(&game->maze);
    math_quiz_reset_timers(&game->quiz, QUIZ_INITIAL_DELAY);
    reset_entities(game);
    sync_compat_fields(game);
    game->state = STATE_READY;
    game->state_timer = READY_DURATION;
    game->sfx_flags |= SFX_INTRO;
}

void game_set_num_players(GameState *game, int num_players) {
    if (num_players < 1) num_players = 1;
    if (num_players > MAX_PLAYERS) num_players = MAX_PLAYERS;
    game->num_players = num_players;
}

void game_toggle_num_players(GameState *game) {
    if (game->state != STATE_TITLE) return;
    game->num_players = (game->num_players == 1) ? 2 : 1;
}

void game_move_title_row(GameState *game, int delta) {
    if (game->state != STATE_TITLE) return;
    int r = (game->title_row + delta) % 2;
    if (r < 0) r += 2;
    game->title_row = r;
}

void game_cycle_table_mode(GameState *game, int delta) {
    if (game->state != STATE_TITLE) return;
    int m = (int)game->table_mode + delta;
    while (m < 0) m += (int)TABLE_MODE_COUNT;
    while (m >= (int)TABLE_MODE_COUNT) m -= (int)TABLE_MODE_COUNT;
    game->table_mode = (TableMode)m;
}

void game_set_direction(GameState *game, int player_idx, Dir dir) {
    if (dir == DIR_NONE) return;
    if (player_idx < 0 || player_idx >= game->num_players) return;
    if (game->state == STATE_PLAYING || game->state == STATE_READY) {
        game->players[player_idx].next_dir = dir;
        game->players[player_idx].next_dir_timer = 0.25f;
    }
}

void game_toggle_pause(GameState *game) {
    if (game->state == STATE_PLAYING) {
        game->state = STATE_PAUSED;
    } else if (game->state == STATE_PAUSED) {
        game->state = STATE_PLAYING;
    }
}

void game_confirm(GameState *game) {
    if (game->state == STATE_TITLE || game->state == STATE_GAME_OVER) {
        game_start_new(game);
    } else if (game->state == STATE_PAUSED) {
        game->state = STATE_PLAYING;
    }
}

uint32_t game_consume_sfx(GameState *game) {
    uint32_t flags = game->sfx_flags;
    game->sfx_flags = 0;
    return flags;
}

static void trigger_frightened(GameState *game) {
    game->fright_timer = FRIGHT_DURATION;
    game->ghosts_eaten_chain = 0;
    for (int i = 0; i < 4; ++i) {
        Ghost *g = &game->ghosts[i];
        if (g->mode == GHOST_SCATTER || g->mode == GHOST_CHASE || g->mode == GHOST_FRIGHTENED) {
            if (g->mode != GHOST_FRIGHTENED) {
                g->dir = dir_opposite(g->dir);
                g->last_turn_col = -1;
                g->last_turn_row = -1;
            }
            g->mode = GHOST_FRIGHTENED;
        }
    }
}

void game_apply_quiz_result(GameState *game, int player_idx, QuizHitResult res) {
    if (player_idx < 0 || player_idx >= game->num_players) return;
    PacMan *p = &game->players[player_idx];

    if (res == QUIZ_HIT_CORRECT) {
        add_player_score(game, player_idx, QUIZ_BONUS_PTS);
        p->correct_count++;
        trigger_frightened(game);
        game->sfx_flags |= SFX_BONUS;
    } else if (res == QUIZ_HIT_WRONG) {
        add_player_score(game, player_idx, -QUIZ_MALUS_PTS);
        p->wrong_count++;
        if (game->num_players == 1) {
            game->malus_timer = MALUS_DURATION;
        } else {
            p->slow_timer = PLAYER_SLOW_DURATION;
        }
        game->sfx_flags |= SFX_MALUS;
    }
    sync_compat_fields(game);
}

static void wrap_entity_x(float *x) {
    while (*x < 0.0f) *x += (float)MAZE_COLS;
    while (*x >= (float)MAZE_COLS) *x -= (float)MAZE_COLS;
}

static void update_player(GameState *game, int idx, float dt) {
    PacMan *p = &game->players[idx];
    if (!p->active) return;

    if (!p->alive) {
        if (p->lives > 0 && p->respawn_timer > 0.0f) {
            p->respawn_timer -= dt;
            if (p->respawn_timer <= 0.0f) {
                reset_player_pos(game, idx);
                p->alive = true;
                p->invuln_timer = PLAYER_INVULN_DURATION;
            }
        }
        return;
    }

    if (p->invuln_timer > 0.0f) {
        p->invuln_timer -= dt;
        if (p->invuln_timer < 0.0f) p->invuln_timer = 0.0f;
    }
    if (p->slow_timer > 0.0f) {
        p->slow_timer -= dt;
        if (p->slow_timer < 0.0f) p->slow_timer = 0.0f;
    }

    float speed = PACMAN_SPEED * ((p->slow_timer > 0.0f) ? PACMAN_SLOW_MULT : 1.0f);
    float step = speed * dt;

    /* Expire stale queued turns so quick taps never cause surprise turns later */
    if (p->next_dir_timer > 0.0f) {
        p->next_dir_timer -= dt;
        if (p->next_dir_timer <= 0.0f) {
            p->next_dir_timer = 0.0f;
            p->next_dir = DIR_NONE;
        }
    }

    /* Allow immediate 180-degree reversal */
    if (p->next_dir != DIR_NONE && p->next_dir == dir_opposite(p->dir)) {
        p->dir = p->next_dir;
        p->next_dir = DIR_NONE;
        p->next_dir_timer = 0.0f;
    }

    int col = maze_wrap_col((int)floorf(p->x));
    int row = (int)floorf(p->y);
    float cx = (float)col + 0.5f;
    float cy = (float)row + 0.5f;

    /* Try queued turn when near tile center */
    if (p->next_dir != DIR_NONE && p->next_dir != p->dir) {
        int nc = col + dir_dx(p->next_dir);
        int nr = row + dir_dy(p->next_dir);
        if (maze_can_enter(&game->maze, nc, nr, false, false)) {
            if (fabsf(p->x - cx) < 0.24f && fabsf(p->y - cy) < 0.24f) {
                p->x = cx;
                p->y = cy;
                p->dir = p->next_dir;
                p->next_dir = DIR_NONE;
                p->next_dir_timer = 0.0f;
            }
        }
    }

    if (p->dir != DIR_NONE) {
        int dx = dir_dx(p->dir);
        int dy = dir_dy(p->dir);
        int nc = col + dx;
        int nr = row + dy;
        bool can_ahead = maze_can_enter(&game->maze, nc, nr, false, false);

        float next_x = p->x + (float)dx * step;
        float next_y = p->y + (float)dy * step;

        if (!can_ahead) {
            /* Clamp at center of current tile */
            if (dx > 0 && next_x > cx) next_x = cx;
            if (dx < 0 && next_x < cx) next_x = cx;
            if (dy > 0 && next_y > cy) next_y = cy;
            if (dy < 0 && next_y < cy) next_y = cy;
        } else {
            /* Gently keep aligned to corridor center */
            if (dx != 0) p->y = cy;
            if (dy != 0) p->x = cx;
            next_x = (dx != 0) ? next_x : cx;
            next_y = (dy != 0) ? next_y : cy;
        }

        float moved = fabsf(next_x - p->x) + fabsf(next_y - p->y);
        p->x = next_x;
        p->y = next_y;
        wrap_entity_x(&p->x);

        if (moved > 0.0001f) {
            p->anim_phase += dt * 11.0f;
        }
    }

    /* Check pellet / power pellet consumption */
    int pc = maze_wrap_col((int)floorf(p->x));
    int pr = (int)floorf(p->y);
    char tile = maze_get(&game->maze, pc, pr);
    if (tile == TILE_PELLET) {
        maze_set(&game->maze, pc, pr, TILE_EMPTY);
        add_player_score(game, idx, SCORE_PELLET);
        game->pellets_remaining--;
        game->sfx_flags |= game->waka_toggle ? SFX_WAKA_B : SFX_WAKA_A;
        game->waka_toggle = !game->waka_toggle;
    } else if (tile == TILE_POWER) {
        maze_set(&game->maze, pc, pr, TILE_EMPTY);
        add_player_score(game, idx, SCORE_POWER_PELLET);
        game->pellets_remaining--;
        trigger_frightened(game);
        game->sfx_flags |= SFX_POWER;
    }

    /* Check multiplication quiz choices */
    QuizHitResult qres = math_quiz_check_hit(&game->quiz, pc, pr, idx, game->num_players);
    if (qres != QUIZ_NONE) {
        game_apply_quiz_result(game, idx, qres);
    }

    if (game->pellets_remaining <= 0) {
        if (game->table_mode != TABLE_MODE_NO_MATH) {
            game->no_math_games_left = NO_MATH_MAX_GAMES;
        }
        finalize_scores_and_mark_save(game);
        game->state = STATE_LEVEL_CLEAR;
        game->state_timer = LEVEL_CLEAR_DURATION;
    }
}

static int find_nearest_alive_player(const GameState *game, float gx, float gy) {
    int best = -1;
    float best_d2 = 1e9f;
    for (int i = 0; i < game->num_players; ++i) {
        const PacMan *p = &game->players[i];
        if (!p->active || !p->alive) continue;
        float dx = p->x - gx;
        float dy = p->y - gy;
        if (dx > (float)MAZE_COLS * 0.5f) dx -= (float)MAZE_COLS;
        if (dx < -(float)MAZE_COLS * 0.5f) dx += (float)MAZE_COLS;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

static void get_ghost_target(const GameState *game, const Ghost *g, int *out_c, int *out_r) {
    if (g->mode == GHOST_EATEN) {
        *out_c = HOUSE_EXIT_COL;
        *out_r = HOUSE_EXIT_ROW;
        return;
    }
    if (g->mode == GHOST_SCATTER) {
        *out_c = g->scatter_col;
        *out_r = g->scatter_row;
        return;
    }

    int target_idx = find_nearest_alive_player(game, g->x, g->y);
    if (target_idx < 0) {
        *out_c = g->scatter_col;
        *out_r = g->scatter_row;
        return;
    }

    const PacMan *tp = &game->players[target_idx];
    int pc = maze_wrap_col((int)floorf(tp->x));
    int pr = (int)floorf(tp->y);
    int pdx = dir_dx(tp->dir);
    int pdy = dir_dy(tp->dir);

    switch (g->id) {
        case 0: /* Blinky: direct chase */
            *out_c = pc;
            *out_r = pr;
            break;
        case 1: /* Pinky: 4 tiles ahead */
            *out_c = pc + pdx * 4;
            *out_r = pr + pdy * 4;
            break;
        case 2: { /* Inky: flanking vector from Blinky through 2 tiles ahead */
            int ac = pc + pdx * 2;
            int ar = pr + pdy * 2;
            int bc = (int)floorf(game->ghosts[0].x);
            int br = (int)floorf(game->ghosts[0].y);
            *out_c = ac + (ac - bc);
            *out_r = ar + (ar - br);
            break;
        }
        case 3: default: { /* Clyde: chase when far (>8 tiles), scatter when close */
            float dx = g->x - tp->x;
            float dy = g->y - tp->y;
            if (dx * dx + dy * dy > 64.0f) {
                *out_c = pc;
                *out_r = pr;
            } else {
                *out_c = g->scatter_col;
                *out_r = g->scatter_row;
            }
            break;
        }
    }
}

static Dir choose_ghost_dir(GameState *game, Ghost *g, int col, int row, bool can_use_gate) {
    /* Classic arcade tie-break priority: UP, LEFT, DOWN, RIGHT */
    const Dir order[4] = { DIR_UP, DIR_LEFT, DIR_DOWN, DIR_RIGHT };
    Dir opp = dir_opposite(g->dir);

    Dir valid[4];
    int vcount = 0;
    for (int i = 0; i < 4; ++i) {
        Dir d = order[i];
        if (d == opp) continue;
        int nc = col + dir_dx(d);
        int nr = row + dir_dy(d);
        if (maze_can_enter(&game->maze, nc, nr, true, can_use_gate)) {
            valid[vcount++] = d;
        }
    }

    if (vcount == 0) {
        if (opp != DIR_NONE && maze_can_enter(&game->maze, col + dir_dx(opp), row + dir_dy(opp), true, can_use_gate)) {
            return opp;
        }
        return g->dir;
    }

    if (g->mode == GHOST_FRIGHTENED) {
        return valid[game_rng(game) % (uint32_t)vcount];
    }

    int tc = 0, tr = 0;
    get_ghost_target(game, g, &tc, &tr);

    Dir best = valid[0];
    int best_dist = 1000000;
    for (int i = 0; i < vcount; ++i) {
        Dir d = valid[i];
        int nc = col + dir_dx(d);
        int nr = row + dir_dy(d);
        int dx = nc - tc;
        int dy = nr - tr;
        int dist2 = dx * dx + dy * dy;
        if (dist2 < best_dist) {
            best_dist = dist2;
            best = d;
        }
    }
    return best;
}

static void update_ghost(GameState *game, Ghost *g, float dt) {
    if (g->mode == GHOST_HOUSE) {
        g->release_timer -= dt;
        if (g->release_timer <= 0.0f) {
            float exit_x = 14.0f;
            float exit_y = 11.5f;
            float step = 2.6f * dt;
            if (fabsf(g->x - exit_x) > 0.08f) {
                g->x += (g->x < exit_x) ? step : -step;
                g->dir = (g->x < exit_x) ? DIR_RIGHT : DIR_LEFT;
            } else {
                g->x = exit_x;
                g->y -= step;
                g->dir = DIR_UP;
                if (g->y <= exit_y) {
                    g->y = exit_y;
                    g->dir = DIR_LEFT;
                    g->exited_house = true;
                    if (game->fright_timer > 0.0f) {
                        g->mode = GHOST_FRIGHTENED;
                    } else {
                        g->mode = game->wave_is_chase ? GHOST_CHASE : GHOST_SCATTER;
                    }
                }
            }
        } else {
            g->y = 14.5f + sinf(game->global_time * 5.0f + (float)g->id) * 0.25f;
        }
        return;
    }

    float base_speed = GHOST_BASE_SPEED + (float)(game->level - 1) * GHOST_SPEED_PER_LEVEL;
    if (base_speed > GHOST_MAX_SPEED) base_speed = GHOST_MAX_SPEED;

    float speed = base_speed;
    if (g->mode == GHOST_FRIGHTENED) {
        speed = GHOST_FRIGHT_SPEED;
    } else if (g->mode == GHOST_EATEN) {
        speed = GHOST_EATEN_SPEED;
    } else if (game->malus_timer > 0.0f) {
        speed *= GHOST_MALUS_MULT;
    }

    int cur_row = (int)floorf(g->y);
    int cur_col = maze_wrap_col((int)floorf(g->x));
    if (cur_row == MAZE_TUNNEL_ROW && (cur_col < 5 || cur_col > 22) && g->mode != GHOST_EATEN) {
        speed *= 0.6f;
    }

    bool can_use_gate = (g->mode == GHOST_EATEN);
    float prev_cx = (float)cur_col + 0.5f;
    float prev_cy = (float)cur_row + 0.5f;

    float step = speed * dt;
    int dx = dir_dx(g->dir);
    int dy = dir_dy(g->dir);
    float nx = g->x + (float)dx * step;
    float ny = g->y + (float)dy * step;

    bool at_new_tile = (cur_col != g->last_turn_col || cur_row != g->last_turn_row);
    bool crossed_center = false;
    float dist_to_center = 0.0f;
    if (dx > 0) {
        dist_to_center = prev_cx - g->x;
        crossed_center = (g->x <= prev_cx && nx >= prev_cx);
    } else if (dx < 0) {
        dist_to_center = g->x - prev_cx;
        crossed_center = (g->x >= prev_cx && nx <= prev_cx);
    } else if (dy > 0) {
        dist_to_center = prev_cy - g->y;
        crossed_center = (g->y <= prev_cy && ny >= prev_cy);
    } else if (dy < 0) {
        dist_to_center = g->y - prev_cy;
        crossed_center = (g->y >= prev_cy && ny <= prev_cy);
    }

    bool blocked = !maze_can_enter(&game->maze, cur_col + dx, cur_row + dy, true, can_use_gate);

    if ((at_new_tile && crossed_center) || blocked) {
        float rem = step - dist_to_center;
        if (blocked || rem < 0.0f) rem = 0.0f;
        if (rem > step) rem = step;
        if (blocked) rem = step;

        g->x = prev_cx;
        g->y = prev_cy;
        g->dir = choose_ghost_dir(game, g, cur_col, cur_row, can_use_gate);
        g->last_turn_col = cur_col;
        g->last_turn_row = cur_row;
        dx = dir_dx(g->dir);
        dy = dir_dy(g->dir);
        if (maze_can_enter(&game->maze, cur_col + dx, cur_row + dy, true, can_use_gate)) {
            g->x += (float)dx * rem;
            g->y += (float)dy * rem;
        }
    } else {
        if (dx != 0) {
            g->x = nx;
            g->y = prev_cy;
        } else if (dy != 0) {
            g->x = prev_cx;
            g->y = ny;
        } else {
            g->x = prev_cx;
            g->y = prev_cy;
        }
    }

    wrap_entity_x(&g->x);

    if (g->mode == GHOST_EATEN) {
        float ex = (float)HOUSE_EXIT_COL + 0.5f;
        float ey = (float)HOUSE_EXIT_ROW + 0.5f;
        if (fabsf(g->x - ex) < 0.6f && fabsf(g->y - ey) < 0.6f) {
            g->x = 14.0f;
            g->y = 14.5f;
            g->dir = DIR_UP;
            g->mode = GHOST_HOUSE;
            g->release_timer = 1.2f;
            g->exited_house = false;
            g->last_turn_col = -1;
            g->last_turn_row = -1;
        }
    }
}

static void check_ghost_collisions(GameState *game) {
    for (int i = 0; i < 4; ++i) {
        Ghost *g = &game->ghosts[i];
        if (g->mode == GHOST_HOUSE || g->mode == GHOST_EATEN) continue;

        for (int p_idx = 0; p_idx < game->num_players; ++p_idx) {
            PacMan *p = &game->players[p_idx];
            if (!p->active || !p->alive) continue;

            float dx = g->x - p->x;
            float dy = g->y - p->y;
            if (dx > (float)MAZE_COLS * 0.5f) dx -= (float)MAZE_COLS;
            if (dx < -(float)MAZE_COLS * 0.5f) dx += (float)MAZE_COLS;

            if (dx * dx + dy * dy < 0.42f) {
                if (g->mode == GHOST_FRIGHTENED) {
                    g->mode = GHOST_EATEN;
                    int pts = SCORE_GHOST_BASE << game->ghosts_eaten_chain;
                    if (game->ghosts_eaten_chain < 3) game->ghosts_eaten_chain++;
                    add_player_score(game, p_idx, pts);
                    if (game->fright_timer > 0.0f) {
                        game->fright_timer += GHOST_EAT_FRIGHT_BONUS;
                        if (game->fright_timer > FRIGHT_DURATION) {
                            game->fright_timer = FRIGHT_DURATION;
                        }
                    }
                    game->malus_timer = 0.0f;
                    p->slow_timer = 0.0f;
                    if (!game->quiz.active) {
                        if (game->num_players > 1) {
                            snprintf(game->quiz.feedback_text, sizeof(game->quiz.feedback_text),
                                     "P%d +%d!", p_idx + 1, pts);
                        } else {
                            snprintf(game->quiz.feedback_text, sizeof(game->quiz.feedback_text),
                                     "GHOST +%d!", pts);
                        }
                        game->quiz.feedback_positive = true;
                        game->quiz.feedback_timer = 1.2f;
                    }
                    game->sfx_flags |= SFX_EAT_GHOST;
                    break; /* Ghost is now eaten; move to next ghost */
                } else if (p->invuln_timer <= 0.0f) {
                    if (game->num_players == 1) {
                        game->state = STATE_DYING;
                        game->state_timer = DYING_DURATION;
                        game->sfx_flags |= SFX_DEATH;
                        return;
                    } else {
                        p->alive = false;
                        p->lives--;
                        game->sfx_flags |= SFX_DEATH;
                        if (p->lives > 0) {
                            p->respawn_timer = PLAYER_RESPAWN_DELAY;
                        }
                        sync_compat_fields(game);

                        bool any_lives_left = false;
                        for (int k = 0; k < game->num_players; ++k) {
                            if (game->players[k].lives > 0) any_lives_left = true;
                        }
                        if (!any_lives_left) {
                            if (game->table_mode != TABLE_MODE_NO_MATH) {
                                game->no_math_games_left = NO_MATH_MAX_GAMES;
                            }
                            finalize_scores_and_mark_save(game);
                            game->state = STATE_GAME_OVER;
                            return;
                        }
                    }
                }
            }
        }
    }
}

void game_update(GameState *game, float dt) {
    game->global_time += dt;

    switch (game->state) {
        case STATE_TITLE:
        case STATE_PAUSED:
        case STATE_GAME_OVER:
            return;

        case STATE_READY:
            game->state_timer -= dt;
            if (game->state_timer <= 0.0f) {
                game->state = STATE_PLAYING;
            }
            return;

        case STATE_DYING:
            game->state_timer -= dt;
            if (game->state_timer <= 0.0f) {
                game->players[0].lives--;
                sync_compat_fields(game);
                if (game->players[0].lives <= 0) {
                    if (game->table_mode != TABLE_MODE_NO_MATH) {
                        game->no_math_games_left = NO_MATH_MAX_GAMES;
                    }
                    finalize_scores_and_mark_save(game);
                    game->state = STATE_GAME_OVER;
                } else {
                    reset_entities(game);
                    math_quiz_reset_timers(&game->quiz, 3.5f);
                    game->state = STATE_READY;
                    game->state_timer = 1.6f;
                }
            }
            return;

        case STATE_LEVEL_CLEAR:
            game->state_timer -= dt;
            if (game->state_timer <= 0.0f) {
                game->level++;
                if (game->num_players == 2) {
                    /* Grant 1 comeback life so siblings keep playing together */
                    for (int i = 0; i < game->num_players; ++i) {
                        if (game->players[i].lives <= 0) {
                            game->players[i].lives = 1;
                        }
                    }
                }
                maze_reset(&game->maze);
                game->pellets_remaining = maze_count_pellets(&game->maze);
                reset_entities(game);
                sync_compat_fields(game);
                math_quiz_reset_timers(&game->quiz, QUIZ_INITIAL_DELAY);
                game->state = STATE_READY;
                game->state_timer = READY_DURATION;
                game->sfx_flags |= SFX_INTRO;
            }
            return;

        case STATE_PLAYING:
            break;
    }

    if (game->fright_timer > 0.0f) {
        game->fright_timer -= dt;
        if (game->fright_timer <= 0.0f) {
            game->fright_timer = 0.0f;
            for (int i = 0; i < 4; ++i) {
                if (game->ghosts[i].mode == GHOST_FRIGHTENED) {
                    game->ghosts[i].mode = game->wave_is_chase ? GHOST_CHASE : GHOST_SCATTER;
                }
            }
        }
    } else {
        game->wave_timer -= dt;
        if (game->wave_timer <= 0.0f) {
            game->wave_is_chase = !game->wave_is_chase;
            game->wave_timer = game->wave_is_chase ? 20.0f : 7.0f;
            for (int i = 0; i < 4; ++i) {
                Ghost *g = &game->ghosts[i];
                if (g->mode == GHOST_SCATTER || g->mode == GHOST_CHASE) {
                    g->mode = game->wave_is_chase ? GHOST_CHASE : GHOST_SCATTER;
                    g->dir = dir_opposite(g->dir);
                    g->last_turn_col = -1;
                    g->last_turn_row = -1;
                }
            }
        }
    }

    if (game->malus_timer > 0.0f) {
        game->malus_timer -= dt;
        if (game->malus_timer < 0.0f) game->malus_timer = 0.0f;
    }

    for (int i = 0; i < game->num_players; ++i) {
        update_player(game, i, dt);
        if (game->state != STATE_PLAYING) return;
    }

    int pac_cols[MAX_PLAYERS];
    int pac_rows[MAX_PLAYERS];
    int num_pac = 0;
    for (int i = 0; i < game->num_players; ++i) {
        if (game->players[i].active && game->players[i].alive) {
            pac_cols[num_pac] = maze_wrap_col((int)floorf(game->players[i].x));
            pac_rows[num_pac] = (int)floorf(game->players[i].y);
            num_pac++;
        }
    }
    if (math_quiz_update(&game->quiz, &game->maze, game->table_mode,
                         pac_cols, pac_rows, num_pac, dt)) {
        for (int i = 0; i < game->num_players; ++i) {
            if (game->players[i].active) {
                add_player_score(game, i, -QUIZ_EXPIRE_PTS);
            }
        }
        if (game->malus_timer < EXPIRE_MALUS_DURATION) {
            game->malus_timer = EXPIRE_MALUS_DURATION;
        }
        game->sfx_flags |= SFX_MALUS;
        sync_compat_fields(game);
    }

    for (int i = 0; i < 4; ++i) {
        update_ghost(game, &game->ghosts[i], dt);
    }

    check_ghost_collisions(game);
}
