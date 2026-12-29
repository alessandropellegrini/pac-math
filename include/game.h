#ifndef PACMATH_GAME_H
#define PACMATH_GAME_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "maze.h"
#include "math_quiz.h"
#include "storage.h"

typedef enum {
    STATE_TITLE = 0,
    STATE_READY,
    STATE_PLAYING,
    STATE_PAUSED,
    STATE_DYING,
    STATE_LEVEL_CLEAR,
    STATE_GAME_OVER
} GameScreenState;

typedef enum {
    GHOST_HOUSE = 0,
    GHOST_SCATTER,
    GHOST_CHASE,
    GHOST_FRIGHTENED,
    GHOST_EATEN
} GhostMode;

typedef struct {
    float x;            /* Tile coordinates (center of col c is c + 0.5f) */
    float y;
    Dir dir;
    Dir next_dir;
    float next_dir_timer;
    float anim_phase;
    int score;
    int lives;
    int correct_count;
    int wrong_count;
    bool active;
    bool alive;
    float respawn_timer;
    float invuln_timer;
    float slow_timer;
} PacMan;

typedef struct {
    float x;
    float y;
    Dir dir;
    GhostMode mode;
    float release_timer;
    int scatter_col;
    int scatter_row;
    int home_col;
    int home_row;
    int id;             /* 0=Blinky, 1=Pinky, 2=Inky, 3=Clyde */
    bool exited_house;
    int last_turn_col;
    int last_turn_row;
} Ghost;

typedef struct {
    GameScreenState state;
    TableMode table_mode;
    int num_players;    /* 1 or 2 */
    int title_row;      /* 0 = players, 1 = tables */
    int score;          /* Synced with players[0].score for 1P HUD/compat */
    int high_score;
    int top_scores[MAX_HIGH_SCORES];
    int lives;          /* Synced with players[0].lives for 1P HUD/compat */
    int level;
    int pellets_remaining;
    float state_timer;
    float global_time;
    float fright_timer;
    float malus_timer;
    float wave_timer;
    bool wave_is_chase;
    int ghosts_eaten_chain;
    uint32_t sfx_flags;
    bool waka_toggle;
    int correct_count;  /* Synced with players[0].correct_count for 1P compat */
    int wrong_count;    /* Synced with players[0].wrong_count for 1P compat */
    int no_math_games_left;
    bool save_dirty;
    uint32_t rng_state;

    Maze maze;
    PacMan players[MAX_PLAYERS];
    Ghost ghosts[4];
    MathQuiz quiz;
} GameState;

void game_init(GameState *game, uint32_t seed);
void game_start_new(GameState *game);
bool game_is_no_math_unlocked(const GameState *game);
void game_set_num_players(GameState *game, int num_players);
void game_toggle_num_players(GameState *game);
void game_move_title_row(GameState *game, int delta);
void game_cycle_table_mode(GameState *game, int delta);
void game_set_direction(GameState *game, int player_idx, Dir dir);
void game_toggle_pause(GameState *game);
void game_confirm(GameState *game);
void game_update(GameState *game, float dt);
uint32_t game_consume_sfx(GameState *game);
void game_apply_quiz_result(GameState *game, int player_idx, QuizHitResult res);
void game_load_save(GameState *game, const SaveData *data);
void game_export_save(const GameState *game, SaveData *out);
bool game_consume_save_dirty(GameState *game);

#endif /* PACMATH_GAME_H */
