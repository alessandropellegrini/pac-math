#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "maze.h"
#include "math_quiz.h"
#include "game.h"
#include "storage.h"

static void test_maze_integrity(void) {
    Maze maze;
    maze_reset(&maze);

    int pellets = maze_count_pellets(&maze);
    assert(pellets > 200 && pellets < 260);

    assert(!maze_is_wall(&maze, 0, MAZE_TUNNEL_ROW));
    assert(!maze_is_wall(&maze, MAZE_COLS - 1, MAZE_TUNNEL_ROW));
    assert(maze_can_enter(&maze, -1, MAZE_TUNNEL_ROW, false, false));
    assert(maze_can_enter(&maze, MAZE_COLS, MAZE_TUNNEL_ROW, false, false));
    assert(maze_wrap_col(-1) == MAZE_COLS - 1);
    assert(maze_wrap_col(MAZE_COLS) == 0);

    assert(maze_is_gate(&maze, 13, HOUSE_GATE_ROW));
    assert(maze_is_gate(&maze, 14, HOUSE_GATE_ROW));
    assert(!maze_can_enter(&maze, 13, HOUSE_GATE_ROW, false, false));
    assert(maze_can_enter(&maze, 13, HOUSE_GATE_ROW, true, true));

    assert(maze_can_enter(&maze, 13, 23, false, false));
    assert(maze_can_enter(&maze, 14, 23, false, false));

    assert(maze_get(&maze, 1, 3) == TILE_POWER);
    assert(maze_get(&maze, 26, 3) == TILE_POWER);
    assert(maze_get(&maze, 1, 23) == TILE_POWER);
    assert(maze_get(&maze, 26, 23) == TILE_POWER);

    printf("[PASS] test_maze_integrity (pellets=%d)\n", pellets);
}

static void test_quiz_generation_modes(void) {
    Maze maze;
    maze_reset(&maze);

    MathQuiz quiz;
    math_quiz_init(&quiz, 0xDEADBEEFu);

    TableMode modes[] = {
        TABLE_MODE_2_TO_10,
        TABLE_MODE_1_TO_12,
        TABLE_MODE_SINGLE_2,
        TABLE_MODE_SINGLE_7,
        TABLE_MODE_SINGLE_10,
        TABLE_MODE_SINGLE_11,
        TABLE_MODE_SINGLE_12
    };

    const int pac_c[1] = { 14 };
    const int pac_r[1] = { 23 };

    for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); ++m) {
        TableMode mode = modes[m];
        for (int iter = 0; iter < 50; ++iter) {
            int prev_a = quiz.last_a;
            int prev_b = quiz.last_b;
            bool ok = math_quiz_generate(&quiz, &maze, mode, pac_c, pac_r, 1);
            assert(ok);
            assert(quiz.active);
            assert(quiz.correct_answer == quiz.a * quiz.b);
            if (prev_a >= 0) {
                assert(!(quiz.a == prev_a && quiz.b == prev_b));
                assert(!(quiz.a == prev_b && quiz.b == prev_a));
            }

            if (mode == TABLE_MODE_2_TO_10) {
                assert(quiz.a >= 2 && quiz.a <= 10);
                assert(quiz.b >= 2 && quiz.b <= 10);
            } else if (mode == TABLE_MODE_1_TO_12) {
                assert(quiz.a >= 1 && quiz.a <= 12);
                assert(quiz.b >= 1 && quiz.b <= 12);
            } else {
                int target = 2 + (int)(mode - TABLE_MODE_SINGLE_2);
                int max_other = (target > 10) ? 12 : 10;
                assert(quiz.a == target || quiz.b == target);
                assert(quiz.a >= 1 && quiz.a <= (target > 10 ? 12 : 10));
                assert(quiz.b >= 1 && quiz.b <= (target > 10 ? 12 : 10));
                (void)max_other;
            }

            int correct_count = 0;
            for (int i = 0; i < QUIZ_CHOICES; ++i) {
                const QuizChoice *c = &quiz.choices[i];
                assert(c->value > 0);
                if (c->is_correct) {
                    assert(c->value == quiz.correct_answer);
                    correct_count++;
                }
                assert(maze_can_enter(&maze, c->col, c->row, false, false));
                assert(!maze_is_in_house(c->col, c->row));
                int dist = abs(c->col - 14) + abs(c->row - 23);
                assert(dist >= QUIZ_MIN_DIST_FROM_PACMAN);

                for (int j = i + 1; j < QUIZ_CHOICES; ++j) {
                    assert(c->value != quiz.choices[j].value);
                    assert(!(c->col == quiz.choices[j].col && c->row == quiz.choices[j].row));
                }
            }
            assert(correct_count == 1);
        }
    }

    printf("[PASS] test_quiz_generation_modes\n");
}

static void test_bonus_flow(void) {
    GameState game;
    game_init(&game, 0x11223344u);
    game_start_new(&game);
    game.state = STATE_PLAYING;
    game.players[0].score = 100;
    game.score = 100;

    game.ghosts[0].mode = GHOST_CHASE;

    const int pac_c[1] = { 14 };
    const int pac_r[1] = { 23 };
    assert(math_quiz_generate(&game.quiz, &game.maze, game.table_mode, pac_c, pac_r, 1));

    int corr_idx = -1;
    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        if (game.quiz.choices[i].is_correct) {
            corr_idx = i;
            break;
        }
    }
    assert(corr_idx >= 0);

    QuizHitResult res = math_quiz_check_hit(&game.quiz,
                                            game.quiz.choices[corr_idx].col,
                                            game.quiz.choices[corr_idx].row,
                                            0, 1);
    assert(res == QUIZ_HIT_CORRECT);
    assert(!game.quiz.active);
    assert(game.quiz.feedback_positive);
    assert(strstr(game.quiz.feedback_text, "+500") != NULL);

    game_apply_quiz_result(&game, 0, res);
    assert(game.score == 100 + QUIZ_BONUS_PTS);
    assert(game.players[0].score == game.score);
    assert(game.high_score == game.score);
    assert(game.fright_timer == FRIGHT_DURATION);
    assert(game.ghosts[0].mode == GHOST_FRIGHTENED);
    assert(game.correct_count == 1);
    uint32_t sfx = game_consume_sfx(&game);
    assert((sfx & SFX_BONUS) != 0);

    printf("[PASS] test_bonus_flow\n");
}

static void test_malus_flow(void) {
    GameState game;
    game_init(&game, 0x55667788u);
    game_start_new(&game);
    game.state = STATE_PLAYING;
    game.players[0].score = 120;
    game.score = 120;

    const int pac_c[1] = { 14 };
    const int pac_r[1] = { 23 };
    assert(math_quiz_generate(&game.quiz, &game.maze, game.table_mode, pac_c, pac_r, 1));

    int wrong_idx = -1;
    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        if (!game.quiz.choices[i].is_correct) {
            wrong_idx = i;
            break;
        }
    }
    assert(wrong_idx >= 0);

    char expected[32];
    snprintf(expected, sizeof(expected), "OOPS! %dx%d=%d",
             game.quiz.a, game.quiz.b, game.quiz.correct_answer);

    QuizHitResult res = math_quiz_check_hit(&game.quiz,
                                            game.quiz.choices[wrong_idx].col,
                                            game.quiz.choices[wrong_idx].row,
                                            0, 1);
    assert(res == QUIZ_HIT_WRONG);
    assert(!game.quiz.active);
    assert(!game.quiz.feedback_positive);
    assert(strcmp(game.quiz.feedback_text, expected) == 0);

    game_apply_quiz_result(&game, 0, res);
    assert(game.score == 0);
    assert(game.malus_timer == MALUS_DURATION);
    assert(game.wrong_count == 1);
    uint32_t sfx = game_consume_sfx(&game);
    assert((sfx & SFX_MALUS) != 0);

    printf("[PASS] test_malus_flow\n");
}

static void test_ghost_collisions(void) {
    GameState game;
    game_init(&game, 0x99AABBCBu);
    game_start_new(&game);
    game.state = STATE_PLAYING;
    game.players[0].score = 0;

    game.ghosts[0].mode = GHOST_CHASE;
    game.ghosts[0].x = game.players[0].x;
    game.ghosts[0].y = game.players[0].y;
    game_update(&game, FIXED_DT);
    assert(game.state == STATE_DYING);

    game.state = STATE_PLAYING;
    game.fright_timer = 5.0f;
    game.malus_timer = 2.0f;
    game.ghosts_eaten_chain = 0;
    game.ghosts[0].mode = GHOST_FRIGHTENED;
    game.ghosts[0].x = game.players[0].x;
    game.ghosts[0].y = game.players[0].y;
    game_update(&game, FIXED_DT);
    assert(game.state == STATE_PLAYING);
    assert(game.ghosts[0].mode == GHOST_EATEN);
    assert(game.score == SCORE_GHOST_BASE);
    assert(game.fright_timer > 6.0f && game.fright_timer <= FRIGHT_DURATION);
    assert(game.malus_timer == 0.0f);
    assert(game.quiz.feedback_positive);
    assert(strcmp(game.quiz.feedback_text, "GHOST +200!") == 0);

    printf("[PASS] test_ghost_collisions\n");
}

static void test_table_mode_cycling(void) {
    GameState game;
    game_init(&game, 0x42424242u);
    assert(game.state == STATE_TITLE);
    assert(game.table_mode == TABLE_MODE_2_TO_10);

    game_cycle_table_mode(&game, -1);
    assert(game.table_mode == TABLE_MODE_NO_MATH);
    game_cycle_table_mode(&game, -1);
    assert(game.table_mode == TABLE_MODE_SINGLE_12);
    game_cycle_table_mode(&game, +1);
    assert(game.table_mode == TABLE_MODE_NO_MATH);
    game_cycle_table_mode(&game, +1);
    assert(game.table_mode == TABLE_MODE_2_TO_10);
    game_cycle_table_mode(&game, +1);
    assert(game.table_mode == TABLE_MODE_1_TO_12);
    game_cycle_table_mode(&game, +1);
    assert(game.table_mode == TABLE_MODE_ALL_OPS);
    game_cycle_table_mode(&game, +1);
    assert(game.table_mode == TABLE_MODE_SINGLE_2);

    printf("[PASS] test_table_mode_cycling\n");
}

static void test_no_math_mode(void) {
    GameState game;
    game_init(&game, 0x13579BDFu);
    game.table_mode = TABLE_MODE_NO_MATH;
    assert(strcmp(math_quiz_mode_label(TABLE_MODE_NO_MATH), "NO MATH") == 0);
    const int pac_c[1] = { 14 };
    const int pac_r[1] = { 23 };
    assert(!math_quiz_generate(&game.quiz, &game.maze, TABLE_MODE_NO_MATH, pac_c, pac_r, 1));

    game_start_new(&game);
    game.state = STATE_PLAYING;
    for (int i = 0; i < 1800; ++i) {
        game_update(&game, FIXED_DT);
        assert(!game.quiz.active);
        if (game.state != STATE_PLAYING) {
            game.state = STATE_PLAYING;
        }
    }

    printf("[PASS] test_no_math_mode\n");
}

static void test_turn_buffer_expires(void) {
    GameState game;
    game_init(&game, 0x778899AAu);
    game_start_new(&game);
    game.state = STATE_PLAYING;

    game_set_direction(&game, 0, DIR_UP);
    assert(game.players[0].next_dir == DIR_UP);

    for (int i = 0; i < 18; ++i) {
        game_update(&game, FIXED_DT);
    }

    assert(game.players[0].next_dir == DIR_NONE);
    assert(game.players[0].next_dir_timer == 0.0f);

    printf("[PASS] test_turn_buffer_expires\n");
}

static void test_two_player_init_and_spawns(void) {
    GameState game;
    game_init(&game, 0x2468ACE0u);
    game_toggle_num_players(&game);
    assert(game.num_players == 2);

    game_start_new(&game);
    assert(game.players[0].active && game.players[0].alive);
    assert(game.players[1].active && game.players[1].alive);
    assert(game.players[0].lives == 3 && game.players[1].lives == 3);
    assert(fabsf(game.players[0].x - 11.5f) < 0.01f);
    assert(fabsf(game.players[1].x - 16.5f) < 0.01f);
    assert(game.players[0].dir == DIR_LEFT);
    assert(game.players[1].dir == DIR_RIGHT);

    printf("[PASS] test_two_player_init_and_spawns\n");
}

static void test_two_player_quiz_bonus_and_malus(void) {
    GameState game;
    game_init(&game, 0xFEDCBA98u);
    game_set_num_players(&game, 2);
    game_start_new(&game);
    game.state = STATE_PLAYING;
    game.players[0].score = 300;
    game.players[1].score = 100;
    game.ghosts[0].mode = GHOST_CHASE;

    const int pac_c[2] = { 11, 16 };
    const int pac_r[2] = { 23, 23 };
    assert(math_quiz_generate(&game.quiz, &game.maze, game.table_mode, pac_c, pac_r, 2));

    /* Choices must be >=5 Manhattan distance from BOTH players */
    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        int d0 = abs(game.quiz.choices[i].col - 11) + abs(game.quiz.choices[i].row - 23);
        int d1 = abs(game.quiz.choices[i].col - 16) + abs(game.quiz.choices[i].row - 23);
        assert(d0 >= QUIZ_MIN_DIST_FROM_PACMAN);
        assert(d1 >= QUIZ_MIN_DIST_FROM_PACMAN);
    }

    /* P2 eats correct answer -> P2 +500, ghosts frightened */
    int corr_idx = 0;
    while (!game.quiz.choices[corr_idx].is_correct) corr_idx++;
    QuizHitResult r2 = math_quiz_check_hit(&game.quiz,
                                           game.quiz.choices[corr_idx].col,
                                           game.quiz.choices[corr_idx].row,
                                           1, 2);
    assert(r2 == QUIZ_HIT_CORRECT);
    assert(strncmp(game.quiz.feedback_text, "P2", 2) == 0);
    game_apply_quiz_result(&game, 1, r2);
    assert(game.players[1].score == 600);
    assert(game.players[0].score == 300);
    assert(game.ghosts[0].mode == GHOST_FRIGHTENED);
    assert(game.fright_timer == FRIGHT_DURATION);

    /* New quiz: P1 eats wrong answer -> P1 -200 & slow ONLY on P1 */
    assert(math_quiz_generate(&game.quiz, &game.maze, game.table_mode, pac_c, pac_r, 2));
    int wrong_idx = 0;
    while (game.quiz.choices[wrong_idx].is_correct) wrong_idx++;
    QuizHitResult r1 = math_quiz_check_hit(&game.quiz,
                                           game.quiz.choices[wrong_idx].col,
                                           game.quiz.choices[wrong_idx].row,
                                           0, 2);
    assert(r1 == QUIZ_HIT_WRONG);
    assert(strncmp(game.quiz.feedback_text, "P1:", 3) == 0);
    game_apply_quiz_result(&game, 0, r1);
    assert(game.players[0].score == 100);
    assert(game.players[0].slow_timer == PLAYER_SLOW_DURATION);
    assert(game.players[1].slow_timer == 0.0f);
    assert(game.malus_timer == 0.0f); /* Ghosts NOT sped up in 2P friendly mode */

    printf("[PASS] test_two_player_quiz_bonus_and_malus\n");
}

static void test_two_player_respawn_and_gameover(void) {
    GameState game;
    game_init(&game, 0x01020304u);
    game_set_num_players(&game, 2);
    game_start_new(&game);
    game.state = STATE_PLAYING;

    /* P1 hits Blinky -> P1 loses a life & waits to respawn, game keeps playing for P2 */
    game.ghosts[0].mode = GHOST_CHASE;
    game.ghosts[0].x = game.players[0].x;
    game.ghosts[0].y = game.players[0].y;
    game_update(&game, FIXED_DT);
    assert(game.state == STATE_PLAYING);
    assert(!game.players[0].alive);
    assert(game.players[0].lives == 2);
    assert(game.players[1].alive);

    /* Advance past respawn delay -> P1 respawns with invulnerability */
    game.ghosts[0].x = 2.0f;
    game.ghosts[0].y = 1.5f;
    for (int i = 0; i < 100; ++i) { /* ~1.67s > 1.5s */
        game_update(&game, FIXED_DT);
    }
    assert(game.players[0].alive);
    assert(game.players[0].invuln_timer > 0.0f);

    /* Drop both players to 1 life and kill P1 then P2 -> GAME_OVER */
    game.players[0].lives = 1;
    game.players[0].invuln_timer = 0.0f;
    game.players[1].lives = 1;
    game.players[1].invuln_timer = 0.0f;

    game.ghosts[0].mode = GHOST_CHASE;
    game.ghosts[0].x = game.players[0].x;
    game.ghosts[0].y = game.players[0].y;
    game_update(&game, FIXED_DT);
    assert(game.state == STATE_PLAYING);
    assert(game.players[0].lives == 0 && !game.players[0].alive);

    game.ghosts[0].mode = GHOST_CHASE;
    game.ghosts[0].x = game.players[1].x;
    game.ghosts[0].y = game.players[1].y;
    game_update(&game, FIXED_DT);
    assert(game.state == STATE_GAME_OVER);
    assert(game.players[1].lives == 0 && !game.players[1].alive);

    printf("[PASS] test_two_player_respawn_and_gameover\n");
}

static void test_no_math_two_game_limit(void) {
    GameState game;
    game_init(&game, 0xCAFE1234u);
    assert(game.no_math_games_left == NO_MATH_MAX_GAMES);
    assert(game_is_no_math_unlocked(&game));

    game.table_mode = TABLE_MODE_NO_MATH;

    /* Game 1 in NO MATH */
    game_start_new(&game);
    assert(game.table_mode == TABLE_MODE_NO_MATH);
    assert(game.no_math_games_left == 1);

    /* Game 2 in NO MATH */
    game_start_new(&game);
    assert(game.table_mode == TABLE_MODE_NO_MATH);
    assert(game.no_math_games_left == 0);
    assert(!game_is_no_math_unlocked(&game));

    /* Game 3 attempt in NO MATH -> forced to default ALL 2-10 */
    game_start_new(&game);
    assert(game.table_mode == TABLE_MODE_2_TO_10);
    assert(game.no_math_games_left == 0);

    /* Complete that math game (last life lost -> GAME_OVER) -> NO MATH unlocked again! */
    game.state = STATE_DYING;
    game.state_timer = 0.01f;
    game.players[0].lives = 1;
    game_update(&game, FIXED_DT);
    assert(game.state == STATE_GAME_OVER);
    assert(game.no_math_games_left == NO_MATH_MAX_GAMES);
    assert(game_is_no_math_unlocked(&game));

    printf("[PASS] test_no_math_two_game_limit\n");
}

static void test_storage_roundtrip(void) {
    SaveData d;
    save_data_default(&d);
    assert(d.high_score == 0);
    assert(d.no_math_games_left == NO_MATH_MAX_GAMES);

    save_data_record_score(&d, 1200);
    save_data_record_score(&d, 4500);
    save_data_record_score(&d, 300);
    save_data_record_score(&d, 9000);
    save_data_record_score(&d, 2500);
    save_data_record_score(&d, 7000);
    assert(d.high_score == 9000);
    assert(d.top_scores[0] == 9000);
    assert(d.top_scores[1] == 7000);
    assert(d.top_scores[2] == 4500);
    assert(d.top_scores[3] == 2500);
    assert(d.top_scores[4] == 1200);
    d.no_math_games_left = 1;

    const char *tmp = "/tmp/pacmath_test_save.dat";
    assert(save_data_write_file(tmp, &d));

    SaveData loaded;
    save_data_default(&loaded);
    assert(save_data_read_file(tmp, &loaded));
    remove(tmp);

    assert(loaded.high_score == 9000);
    assert(loaded.no_math_games_left == 1);
    for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
        assert(loaded.top_scores[i] == d.top_scores[i]);
    }

    GameState game;
    game_init(&game, 0xABCD1234u);
    game_load_save(&game, &loaded);
    assert(game.high_score == 9000);
    assert(game.no_math_games_left == 1);
    assert(!game_consume_save_dirty(&game));

    /* Starting NO MATH marks save dirty so rebooting can't bypass the limit */
    game.table_mode = TABLE_MODE_NO_MATH;
    game_start_new(&game);
    assert(game.no_math_games_left == 0);
    assert(game_consume_save_dirty(&game));

    printf("[PASS] test_storage_roundtrip\n");
}

static void test_ghost_never_stalls_in_tunnel(void) {
    GameState game;
    game_init(&game, 0x31415926u);
    game_start_new(&game);
    game.state = STATE_PLAYING;
    game.fright_timer = 10.0f;

    /* Put Blinky (frightened, slowest speed: 2.6 * 0.6 = 1.56 tiles/s) inside row 14 tunnel */
    Ghost *g = &game.ghosts[0];
    g->mode = GHOST_FRIGHTENED;
    g->x = 3.5f;
    g->y = (float)MAZE_TUNNEL_ROW + 0.5f;
    g->dir = DIR_LEFT;
    g->last_turn_col = -1;
    g->last_turn_row = -1;

    /* Keep other ghosts parked in house and Pac-Man far away */
    game.players[0].x = 14.0f;
    game.players[0].y = 23.5f;
    for (int i = 1; i < 4; ++i) {
        game.ghosts[i].release_timer = 999.0f;
    }

    float total_dist = 0.0f;
    float prev_x = g->x;
    for (int i = 0; i < 120; ++i) { /* 2.0s at 60 FPS -> expected ~3.12 tiles */
        game_update(&game, FIXED_DT);
        float dx = g->x - prev_x;
        if (dx > (float)MAZE_COLS * 0.5f) dx -= (float)MAZE_COLS;
        if (dx < -(float)MAZE_COLS * 0.5f) dx += (float)MAZE_COLS;
        total_dist += fabsf(dx);
        prev_x = g->x;
    }
    assert(total_dist > 2.5f);

    printf("[PASS] test_ghost_never_stalls_in_tunnel (dist=%.2f)\n", total_dist);
}

static void test_quiz_expire_penalty(void) {
    /* 1P: normal score deduction, malus_timer, SFX_MALUS, TIME! hint, wrong_count unchanged */
    GameState game;
    game_init(&game, 0x55AA1234u);
    game_start_new(&game);
    game.state = STATE_PLAYING;
    game.players[0].score = 120;
    game.score = 120;
    game.players[0].dir = DIR_NONE;
    game.players[0].x = 14.0f;
    game.players[0].y = 23.5f;
    for (int i = 0; i < 4; ++i) {
        game.ghosts[i].release_timer = 999.0f;
    }

    int pc = 14, pr = 23;
    assert(math_quiz_generate(&game.quiz, &game.maze, TABLE_MODE_2_TO_10, &pc, &pr, 1));
    game.quiz.timer = 0.005f;
    (void)game_consume_sfx(&game);

    game_update(&game, FIXED_DT);

    assert(!game.quiz.active);
    assert(game.score == 120 - QUIZ_EXPIRE_PTS);
    assert(game.players[0].score == 120 - QUIZ_EXPIRE_PTS);
    assert(game.wrong_count == 0);
    assert(game.players[0].wrong_count == 0);
    assert(fabsf(game.malus_timer - EXPIRE_MALUS_DURATION) < 0.001f);
    assert((game_consume_sfx(&game) & SFX_MALUS) != 0);
    assert(strncmp(game.quiz.feedback_text, "TIME! ", 6) == 0);
    assert(!game.quiz.feedback_positive);

    /* 1P: clamp at 0 */
    game.players[0].score = 20;
    game.score = 20;
    game.malus_timer = 0.0f;
    assert(math_quiz_generate(&game.quiz, &game.maze, TABLE_MODE_2_TO_10, &pc, &pr, 1));
    game.quiz.timer = 0.005f;
    game_update(&game, FIXED_DT);
    assert(game.score == 0);
    assert(game.players[0].score == 0);

    /* 2P: both active players take small penalty + brief malus_timer */
    GameState g2;
    game_init(&g2, 0xCAFE1234u);
    game_set_num_players(&g2, 2);
    game_start_new(&g2);
    g2.state = STATE_PLAYING;
    g2.players[0].score = 100;
    g2.players[1].score = 30;
    g2.players[0].dir = DIR_NONE;
    g2.players[1].dir = DIR_NONE;
    g2.players[0].x = 13.5f;
    g2.players[0].y = 23.5f;
    g2.players[1].x = 14.5f;
    g2.players[1].y = 23.5f;
    for (int i = 0; i < 4; ++i) {
        g2.ghosts[i].release_timer = 999.0f;
    }
    int pac_c[2] = { 13, 14 };
    int pac_r[2] = { 23, 23 };
    assert(math_quiz_generate(&g2.quiz, &g2.maze, TABLE_MODE_2_TO_10, pac_c, pac_r, 2));
    g2.quiz.timer = 0.005f;
    (void)game_consume_sfx(&g2);

    game_update(&g2, FIXED_DT);

    assert(!g2.quiz.active);
    assert(g2.players[0].score == 100 - QUIZ_EXPIRE_PTS);
    assert(g2.players[1].score == 0);
    assert(g2.players[0].wrong_count == 0);
    assert(g2.players[1].wrong_count == 0);
    assert(fabsf(g2.malus_timer - EXPIRE_MALUS_DURATION) < 0.001f);
    assert((game_consume_sfx(&g2) & SFX_MALUS) != 0);

    printf("[PASS] test_quiz_expire_penalty\n");
}

static void test_all_ops_mode(void) {
    Maze maze;
    maze_reset(&maze);

    MathQuiz quiz;
    math_quiz_init(&quiz, 0xA1109500u);

    assert(strcmp(math_quiz_mode_label(TABLE_MODE_ALL_OPS), "ALL 4 OPS") == 0);

    const int pac_c[1] = { 14 };
    const int pac_r[1] = { 23 };
    int op_counts[4] = { 0, 0, 0, 0 };

    for (int iter = 0; iter < 200; ++iter) {
        MathOp prev_op = quiz.last_op;
        int prev_a = quiz.last_a;
        int prev_b = quiz.last_b;

        assert(math_quiz_generate(&quiz, &maze, TABLE_MODE_ALL_OPS, pac_c, pac_r, 1));
        assert(quiz.active);
        assert(quiz.op >= MATH_OP_MUL && quiz.op <= MATH_OP_DIV);
        op_counts[quiz.op]++;

        if (prev_a >= 0 && quiz.op == prev_op) {
            bool commutative = (quiz.op == MATH_OP_ADD || quiz.op == MATH_OP_MUL);
            assert(!(quiz.a == prev_a && quiz.b == prev_b));
            if (commutative) {
                assert(!(quiz.a == prev_b && quiz.b == prev_a));
            }
        }

        assert(quiz.correct_answer > 0);
        if (quiz.op == MATH_OP_ADD) {
            assert(quiz.a >= 2 && quiz.a <= 49);
            assert(quiz.b >= 2 && quiz.b <= 50);
            assert(quiz.correct_answer == quiz.a + quiz.b);
        } else if (quiz.op == MATH_OP_SUB) {
            assert(quiz.a >= 4 && quiz.a <= 99);
            assert(quiz.b >= 2 && quiz.b <= quiz.a - 1);
            assert(quiz.correct_answer == quiz.a - quiz.b);
        } else if (quiz.op == MATH_OP_MUL) {
            assert(quiz.a >= 2 && quiz.a <= 10);
            assert(quiz.b >= 2 && quiz.b <= 10);
            assert(quiz.correct_answer == quiz.a * quiz.b);
        } else if (quiz.op == MATH_OP_DIV) {
            assert(quiz.b >= 2 && quiz.b <= 10);
            assert(quiz.a % quiz.b == 0);
            int q = quiz.a / quiz.b;
            assert(q >= 2 && q <= 10);
            assert(quiz.correct_answer == q);
        }

        int correct_count = 0;
        for (int i = 0; i < QUIZ_CHOICES; ++i) {
            const QuizChoice *c = &quiz.choices[i];
            assert(c->value > 0);
            if (c->is_correct) {
                assert(c->value == quiz.correct_answer);
                correct_count++;
            }
            assert(maze_can_enter(&maze, c->col, c->row, false, false));
            assert(!maze_is_in_house(c->col, c->row));
            int dist = abs(c->col - 14) + abs(c->row - 23);
            assert(dist >= QUIZ_MIN_DIST_FROM_PACMAN);

            for (int j = i + 1; j < QUIZ_CHOICES; ++j) {
                assert(c->value != quiz.choices[j].value);
                assert(!(c->col == quiz.choices[j].col && c->row == quiz.choices[j].row));
            }
        }
        assert(correct_count == 1);
    }

    for (int i = 0; i < 4; ++i) {
        assert(op_counts[i] > 0);
    }

    /* Verify wrong-hit feedback text formats operator via math_quiz_op_char */
    for (int op_target = 0; op_target < 4; ++op_target) {
        for (int tries = 0; tries < 100; ++tries) {
            assert(math_quiz_generate(&quiz, &maze, TABLE_MODE_ALL_OPS, pac_c, pac_r, 1));
            if ((int)quiz.op == op_target) break;
        }
        assert((int)quiz.op == op_target);
        int wrong_idx = 0;
        while (quiz.choices[wrong_idx].is_correct) wrong_idx++;
        char expected[32];
        snprintf(expected, sizeof(expected), "OOPS! %d%c%d=%d",
                 quiz.a, math_quiz_op_char(quiz.op), quiz.b, quiz.correct_answer);
        QuizHitResult res = math_quiz_check_hit(&quiz,
                                                quiz.choices[wrong_idx].col,
                                                quiz.choices[wrong_idx].row,
                                                0, 1);
        assert(res == QUIZ_HIT_WRONG);
        assert(strcmp(quiz.feedback_text, expected) == 0);
    }

    printf("[PASS] test_all_ops_mode (mul=%d add=%d sub=%d div=%d)\n",
           op_counts[MATH_OP_MUL], op_counts[MATH_OP_ADD],
           op_counts[MATH_OP_SUB], op_counts[MATH_OP_DIV]);
}

int main(void) {
    test_maze_integrity();
    test_quiz_generation_modes();
    test_all_ops_mode();
    test_bonus_flow();
    test_malus_flow();
    test_quiz_expire_penalty();
    test_ghost_collisions();
    test_ghost_never_stalls_in_tunnel();
    test_table_mode_cycling();
    test_no_math_mode();
    test_no_math_two_game_limit();
    test_storage_roundtrip();
    test_turn_buffer_expires();
    test_two_player_init_and_spawns();
    test_two_player_quiz_bonus_and_malus();
    test_two_player_respawn_and_gameover();
    printf("ALL UNIT TESTS PASSED!\n");
    return 0;
}
