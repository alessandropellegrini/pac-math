#ifndef PACMATH_MAZE_H
#define PACMATH_MAZE_H

#include <stdbool.h>
#include "config.h"

/* Tile characters used in the classic 28x31 maze */
#define TILE_EMPTY  ' '
#define TILE_WALL   '#'
#define TILE_PELLET '.'
#define TILE_POWER  'o'
#define TILE_GATE   '-'

/* Wall neighbor bitmask flags for rounded double-line rendering */
#define WALL_N (1u << 0)
#define WALL_E (1u << 1)
#define WALL_S (1u << 2)
#define WALL_W (1u << 3)

typedef struct {
    char tiles[MAZE_ROWS][MAZE_COLS];
} Maze;

/* Tunnel row (horizontal warp on left/right edges) */
#define MAZE_TUNNEL_ROW 14

/* Ghost house interior bounds (inclusive) */
#define HOUSE_MIN_COL 11
#define HOUSE_MAX_COL 16
#define HOUSE_MIN_ROW 13
#define HOUSE_MAX_ROW 15
#define HOUSE_GATE_ROW 12
#define HOUSE_EXIT_COL 13
#define HOUSE_EXIT_ROW 11

void maze_reset(Maze *maze);
char maze_get(const Maze *maze, int col, int row);
void maze_set(Maze *maze, int col, int row, char ch);
int  maze_wrap_col(int col);
bool maze_is_wall(const Maze *maze, int col, int row);
bool maze_is_gate(const Maze *maze, int col, int row);
bool maze_is_in_house(int col, int row);
bool maze_can_enter(const Maze *maze, int col, int row, bool is_ghost, bool can_use_gate);
int  maze_count_pellets(const Maze *maze);
unsigned int maze_wall_mask(const Maze *maze, int col, int row);

#endif /* PACMATH_MAZE_H */
