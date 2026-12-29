#include "maze.h"

/*
 * Authentic 28x31 classic arcade Pac-Man maze layout.
 * Legend:
 *   '#' = wall
 *   '.' = pellet
 *   'o' = power pellet (energizer)
 *   '-' = ghost house gate
 *   ' ' = empty corridor / warp tunnel / ghost house interior
 */
static const char *const CLASSIC_MAZE[MAZE_ROWS] = {
    "############################", /* 00 */
    "#............##............#", /* 01 */
    "#.####.#####.##.#####.####.#", /* 02 */
    "#o####.#####.##.#####.####o#", /* 03 */
    "#.####.#####.##.#####.####.#", /* 04 */
    "#..........................#", /* 05 */
    "#.####.##.########.##.####.#", /* 06 */
    "#.####.##.########.##.####.#", /* 07 */
    "#......##....##....##......#", /* 08 */
    "######.##### ## #####.######", /* 09 */
    "     #.##### ## #####.#     ", /* 10 */
    "     #.##          ##.#     ", /* 11 */
    "     #.## ###--### ##.#     ", /* 12 */
    "######.## #      # ##.######", /* 13 */
    "      .   #      #   .      ", /* 14 - warp tunnel */
    "######.## #      # ##.######", /* 15 */
    "     #.## ######## ##.#     ", /* 16 */
    "     #.##          ##.#     ", /* 17 */
    "     #.## ######## ##.#     ", /* 18 */
    "######.## ######## ##.######", /* 19 */
    "#............##............#", /* 20 */
    "#.####.#####.##.#####.####.#", /* 21 */
    "#.####.#####.##.#####.####.#", /* 22 */
    "#o..##.......  .......##..o#", /* 23 - Pac-Man starts at (13.5, 23.5) */
    "###.##.##.########.##.##.###", /* 24 */
    "###.##.##.########.##.##.###", /* 25 */
    "#......##....##....##......#", /* 26 */
    "#.##########.##.##########.#", /* 27 */
    "#.##########.##.##########.#", /* 28 */
    "#..........................#", /* 29 */
    "############################"  /* 30 */
};

void maze_reset(Maze *maze) {
    for (int r = 0; r < MAZE_ROWS; ++r) {
        for (int c = 0; c < MAZE_COLS; ++c) {
            maze->tiles[r][c] = CLASSIC_MAZE[r][c];
        }
    }
}

int maze_wrap_col(int col) {
    while (col < 0) col += MAZE_COLS;
    while (col >= MAZE_COLS) col -= MAZE_COLS;
    return col;
}

char maze_get(const Maze *maze, int col, int row) {
    if (row < 0 || row >= MAZE_ROWS) {
        return TILE_WALL;
    }
    if (row == MAZE_TUNNEL_ROW && (col < 0 || col >= MAZE_COLS)) {
        return TILE_EMPTY;
    }
    if (col < 0 || col >= MAZE_COLS) {
        return TILE_WALL;
    }
    return maze->tiles[row][col];
}

void maze_set(Maze *maze, int col, int row, char ch) {
    if (row < 0 || row >= MAZE_ROWS || col < 0 || col >= MAZE_COLS) {
        return;
    }
    maze->tiles[row][col] = ch;
}

bool maze_is_wall(const Maze *maze, int col, int row) {
    return maze_get(maze, col, row) == TILE_WALL;
}

bool maze_is_gate(const Maze *maze, int col, int row) {
    return maze_get(maze, col, row) == TILE_GATE;
}

bool maze_is_in_house(int col, int row) {
    return (col >= HOUSE_MIN_COL && col <= HOUSE_MAX_COL &&
            row >= HOUSE_MIN_ROW && row <= HOUSE_MAX_ROW);
}

bool maze_can_enter(const Maze *maze, int col, int row, bool is_ghost, bool can_use_gate) {
    if (row < 0 || row >= MAZE_ROWS) {
        return false;
    }
    if (row == MAZE_TUNNEL_ROW && (col < 0 || col >= MAZE_COLS)) {
        return true;
    }
    if (col < 0 || col >= MAZE_COLS) {
        return false;
    }
    char ch = maze->tiles[row][col];
    if (ch == TILE_WALL) {
        return false;
    }
    if (ch == TILE_GATE) {
        return is_ghost && can_use_gate;
    }
    /* Non-ghosts cannot enter the ghost house */
    if (!is_ghost && maze_is_in_house(col, row)) {
        return false;
    }
    return true;
}

int maze_count_pellets(const Maze *maze) {
    int count = 0;
    for (int r = 0; r < MAZE_ROWS; ++r) {
        for (int c = 0; c < MAZE_COLS; ++c) {
            char ch = maze->tiles[r][c];
            if (ch == TILE_PELLET || ch == TILE_POWER) {
                ++count;
            }
        }
    }
    return count;
}

unsigned int maze_wall_mask(const Maze *maze, int col, int row) {
    unsigned int mask = 0;
    if (row > 0 && maze_is_wall(maze, col, row - 1)) mask |= WALL_N;
    if (col + 1 < MAZE_COLS && maze_is_wall(maze, col + 1, row)) mask |= WALL_E;
    if (row + 1 < MAZE_ROWS && maze_is_wall(maze, col, row + 1)) mask |= WALL_S;
    if (col > 0 && maze_is_wall(maze, col - 1, row)) mask |= WALL_W;
    return mask;
}
