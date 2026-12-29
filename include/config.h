#ifndef PACMATH_CONFIG_H
#define PACMATH_CONFIG_H

#include <stdint.h>

/* Screen dimensions (Wii 4:3 GX orthographic canvas) */
#define SCREEN_W 640
#define SCREEN_H 480

/* Classic Pac-Man maze grid dimensions */
#define MAZE_COLS 28
#define MAZE_ROWS 31
#define TILE_SIZE 11

/* Centered maze placement inside TV overscan safe area:
 * 28 * 11 = 308px wide (x = 166..474), 31 * 11 = 341px tall (y = 74..415) */
#define MAZE_PIXEL_W (MAZE_COLS * TILE_SIZE)
#define MAZE_PIXEL_H (MAZE_ROWS * TILE_SIZE)
#define MAZE_OFFSET_X ((SCREEN_W - MAZE_PIXEL_W) / 2)
#define MAZE_OFFSET_Y 74

/* Players */
#define MAX_PLAYERS 2
#define NO_MATH_MAX_GAMES 2

/* Arcade speed constants (tiles per second) */
#define PACMAN_SPEED 5.4f
#define PACMAN_SLOW_MULT 0.60f
#define GHOST_BASE_SPEED 4.5f
#define GHOST_SPEED_PER_LEVEL 0.18f
#define GHOST_MAX_SPEED 6.2f
#define GHOST_FRIGHT_SPEED 2.6f
#define GHOST_EATEN_SPEED 9.0f
#define GHOST_MALUS_MULT 1.35f

/* Timers (seconds) */
#define READY_DURATION 2.2f
#define DYING_DURATION 1.6f
#define LEVEL_CLEAR_DURATION 2.0f
#define FRIGHT_DURATION 8.0f
#define GHOST_EAT_FRIGHT_BONUS 1.5f
#define MALUS_DURATION 8.0f
#define EXPIRE_MALUS_DURATION 3.0f
#define PLAYER_SLOW_DURATION 6.0f
#define PLAYER_RESPAWN_DELAY 1.5f
#define PLAYER_INVULN_DURATION 2.0f
#define FEEDBACK_DURATION 2.8f

/* Multiplication quiz settings */
#define QUIZ_INITIAL_DELAY 4.0f
#define QUIZ_COOLDOWN 9.0f
#define QUIZ_TIMEOUT 25.0f
#define QUIZ_CHOICES 4
#define QUIZ_MIN_DIST_FROM_PACMAN 5

/* Scoring */
#define SCORE_PELLET 10
#define SCORE_POWER_PELLET 50
#define SCORE_GHOST_BASE 200
#define QUIZ_BONUS_PTS 500
#define QUIZ_MALUS_PTS 200
#define QUIZ_EXPIRE_PTS 50

/* Fixed timestep */
#define FIXED_DT (1.0f / 60.0f)

/* Cardinal directions */
typedef enum {
    DIR_NONE = 0,
    DIR_UP,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} Dir;

/* Sound effect event bitmask consumed by audio_wii.c */
#define SFX_WAKA_A    (1u << 0)
#define SFX_WAKA_B    (1u << 1)
#define SFX_INTRO     (1u << 2)
#define SFX_BONUS     (1u << 3)
#define SFX_MALUS     (1u << 4)
#define SFX_EAT_GHOST (1u << 5)
#define SFX_DEATH     (1u << 6)
#define SFX_POWER     (1u << 7)

static inline int dir_dx(Dir d) {
    switch (d) {
        case DIR_LEFT:  return -1;
        case DIR_RIGHT: return 1;
        default:        return 0;
    }
}

static inline int dir_dy(Dir d) {
    switch (d) {
        case DIR_UP:   return -1;
        case DIR_DOWN: return 1;
        default:       return 0;
    }
}

static inline Dir dir_opposite(Dir d) {
    switch (d) {
        case DIR_UP:    return DIR_DOWN;
        case DIR_DOWN:  return DIR_UP;
        case DIR_LEFT:  return DIR_RIGHT;
        case DIR_RIGHT: return DIR_LEFT;
        default:        return DIR_NONE;
    }
}

#endif /* PACMATH_CONFIG_H */
