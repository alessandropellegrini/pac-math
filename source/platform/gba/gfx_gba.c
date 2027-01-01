#include "gfx.h"
#include "config.h"
#include "maze.h"
#include "font8x8.h"
#include <stdio.h>
#include <string.h>
#include <gba_dma.h>
#include <gba_systemcalls.h>
#include <gba_video.h>

#define GBA_W 240
#define GBA_H 160
#define GBA_TILE 5
#define GBA_MAZE_W (MAZE_COLS * GBA_TILE) /* 140 */
#define GBA_MAZE_H (MAZE_ROWS * GBA_TILE) /* 155 */
#define GBA_MAZE_OX ((GBA_W - GBA_MAZE_W) / 2) /* 50 */
#define GBA_MAZE_OY 2

#define RGB555(r, g, b) ((u16)(((r) >> 3) | (((g) >> 3) << 5) | (((b) >> 3) << 10)))

/* Palette indices */
enum {
    COL_BG = 0,
    COL_NAVY,
    COL_WALL_OUTER,
    COL_WALL_INNER,
    COL_WALL_FLASH,
    COL_GATE,
    COL_PELLET,
    COL_POWER,
    COL_YELLOW,
    COL_BLINKY,
    COL_PINKY,
    COL_INKY,
    COL_CLYDE,
    COL_FRIGHT,
    COL_FRIGHT_FLASH,
    COL_WHITE,
    COL_GREEN,
    COL_RED,
    COL_CYAN,
    COL_MUTED,
    COL_BOX_BG,
    COL_BAR_BG,
    COL_BAR_RED_BG,
    COL_EYE_BLUE,
    COL_FACE_PEACH,
    COL_COUNT
};

static u16 *g_backbuf = (u16 *)0x0600A000;

/* Tiny 3x5 bitmap glyphs for digits 0-9, 'x', '=', '?', '+', '-', '/' inside 5px maze badges */
static const uint8_t FONT_3X5[16][5] = {
    /* 0 */ {0x7, 0x5, 0x5, 0x5, 0x7},
    /* 1 */ {0x2, 0x6, 0x2, 0x2, 0x7},
    /* 2 */ {0x7, 0x1, 0x7, 0x4, 0x7},
    /* 3 */ {0x7, 0x1, 0x7, 0x1, 0x7},
    /* 4 */ {0x5, 0x5, 0x7, 0x1, 0x1},
    /* 5 */ {0x7, 0x4, 0x7, 0x1, 0x7},
    /* 6 */ {0x7, 0x4, 0x7, 0x5, 0x7},
    /* 7 */ {0x7, 0x1, 0x2, 0x2, 0x2},
    /* 8 */ {0x7, 0x5, 0x7, 0x5, 0x7},
    /* 9 */ {0x7, 0x5, 0x7, 0x1, 0x7},
    /* 10 'x' */ {0x0, 0x5, 0x2, 0x5, 0x0},
    /* 11 '=' */ {0x0, 0x7, 0x0, 0x7, 0x0},
    /* 12 '?' */ {0x7, 0x1, 0x2, 0x0, 0x2},
    /* 13 '+' */ {0x0, 0x2, 0x7, 0x2, 0x0},
    /* 14 '-' */ {0x0, 0x0, 0x7, 0x0, 0x0},
    /* 15 '/' */ {0x1, 0x1, 0x2, 0x4, 0x4}
};

static inline void put_px(int x, int y, u8 col) {
    if ((unsigned)x >= GBA_W || (unsigned)y >= GBA_H) return;
    u16 *dst = &g_backbuf[(y * (GBA_W / 2)) + (x >> 1)];
    u16 val = *dst;
    if (x & 1) {
        *dst = (u16)((val & 0x00FFu) | ((u16)col << 8));
    } else {
        *dst = (u16)((val & 0xFF00u) | col);
    }
}

static void clear_screen(void) {
    static const u32 zero = 0;
    REG_DMA3SAD = (u32)&zero;
    REG_DMA3DAD = (u32)g_backbuf;
    REG_DMA3CNT = DMA_ENABLE | DMA32 | DMA_SRC_FIXED | ((GBA_W * GBA_H) / 4);
}

static void fill_rect(int x, int y, int w, int h, u8 col) {
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > GBA_W) ? GBA_W : (x + w);
    int y1 = (y + h > GBA_H) ? GBA_H : (y + h);
    if (x0 >= x1 || y0 >= y1) return;

    u16 pair = (u16)(col | ((u16)col << 8));
    for (int py = y0; py < y1; ++py) {
        u16 *row = &g_backbuf[py * (GBA_W / 2)];
        int px = x0;
        if (px & 1) {
            u16 *dst = &row[px >> 1];
            *dst = (u16)((*dst & 0x00FFu) | ((u16)col << 8));
            px++;
        }
        int pairs_end = x1 & ~1;
        while (px < pairs_end) {
            row[px >> 1] = pair;
            px += 2;
        }
        if (px < x1) {
            u16 *dst = &row[px >> 1];
            *dst = (u16)((*dst & 0xFF00u) | col);
        }
    }
}

static void draw_rect_outline(int x, int y, int w, int h, u8 col) {
    if (w <= 0 || h <= 0) return;
    fill_rect(x, y, w, 1, col);
    fill_rect(x, y + h - 1, w, 1, col);
    fill_rect(x, y, 1, h, col);
    fill_rect(x + w - 1, y, 1, h, col);
}

static void draw_disc(int cx, int cy, int r, u8 col) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                put_px(cx + dx, cy + dy, col);
            }
        }
    }
}

static void draw_char_8x8(char ch, int x, int y, int scale, u8 col) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch < FONT_FIRST_CHAR || ch > FONT_LAST_CHAR) return;
    const uint8_t *glyph = FONT_8X8[ch - FONT_FIRST_CHAR];
    for (int r = 0; r < 8; ++r) {
        uint8_t bits = glyph[r];
        if (!bits) continue;
        for (int c = 0; c < 7; ++c) {
            if (bits & (0x80u >> c)) {
                if (scale == 1) {
                    put_px(x + c, y + r, col);
                } else {
                    fill_rect(x + c * scale, y + r * scale, scale, scale, col);
                }
            }
        }
    }
}

static void draw_text(const char *s, int x, int y, int scale, u8 col) {
    int adv = (scale == 1) ? 7 : (8 * scale);
    for (int i = 0; s[i]; ++i) {
        draw_char_8x8(s[i], x + i * adv, y, scale, col);
    }
}

static void draw_text_centered(const char *s, int cx, int y, int scale, u8 col) {
    int len = (int)strlen(s);
    int adv = (scale == 1) ? 7 : (8 * scale);
    int w = (len > 0) ? ((len - 1) * adv + 7 * scale) : 0;
    draw_text(s, cx - w / 2, y, scale, col);
}

static int font3x5_index(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch == 'x' || ch == 'X') return 10;
    if (ch == '=') return 11;
    if (ch == '?') return 12;
    if (ch == '+') return 13;
    if (ch == '-') return 14;
    if (ch == '/') return 15;
    return -1;
}

static void draw_text_tiny_centered(const char *s, int cx, int y, u8 col) {
    int len = (int)strlen(s);
    int w = (len > 0) ? (len * 4 - 1) : 0;
    int x = cx - w / 2;
    for (int i = 0; i < len; ++i) {
        int idx = font3x5_index(s[i]);
        if (idx >= 0) {
            for (int r = 0; r < 5; ++r) {
                uint8_t row = FONT_3X5[idx][r];
                for (int c = 0; c < 3; ++c) {
                    if (row & (0x4u >> c)) {
                        put_px(x + i * 4 + c, y + r, col);
                    }
                }
            }
        }
    }
}

static const char *short_mode_label(TableMode mode) {
    switch (mode) {
        case TABLE_MODE_2_TO_10:   return "2-10";
        case TABLE_MODE_1_TO_12:   return "1-12";
        case TABLE_MODE_ALL_OPS:   return "4 OPS";
        case TABLE_MODE_SINGLE_2:  return "x2";
        case TABLE_MODE_SINGLE_3:  return "x3";
        case TABLE_MODE_SINGLE_4:  return "x4";
        case TABLE_MODE_SINGLE_5:  return "x5";
        case TABLE_MODE_SINGLE_6:  return "x6";
        case TABLE_MODE_SINGLE_7:  return "x7";
        case TABLE_MODE_SINGLE_8:  return "x8";
        case TABLE_MODE_SINGLE_9:  return "x9";
        case TABLE_MODE_SINGLE_10: return "x10";
        case TABLE_MODE_SINGLE_11: return "x11";
        case TABLE_MODE_SINGLE_12: return "x12";
        case TABLE_MODE_NO_MATH:   return "NONE";
        default:                   return "2-10";
    }
}

static void draw_pacman_sprite(int cx, int cy, int r, Dir dir, bool mouth_open, u8 col) {
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy > r * r) continue;
            if (mouth_open) {
                int adx = (dx < 0) ? -dx : dx;
                int ady = (dy < 0) ? -dy : dy;
                if (dir == DIR_RIGHT && dx > 0 && ady * 2 <= dx * 2) continue;
                if (dir == DIR_LEFT  && dx < 0 && ady * 2 <= adx * 2) continue;
                if (dir == DIR_UP    && dy < 0 && adx * 2 <= ady * 2) continue;
                if (dir == DIR_DOWN  && dy > 0 && adx * 2 <= dy * 2) continue;
            }
            put_px(cx + dx, cy + dy, col);
        }
    }
}

static void draw_ghost_sprite(int cx, int cy, int r, u8 body_col, bool frightened, bool flash, bool eaten, int frame) {
    u8 col = frightened ? (flash ? COL_FRIGHT_FLASH : COL_FRIGHT) : body_col;
    if (!eaten) {
        /* Dome */
        for (int dy = -r; dy <= 0; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dy * dy <= r * r) {
                    put_px(cx + dx, cy + dy, col);
                }
            }
        }
        /* Skirt */
        fill_rect(cx - r, cy, r * 2 + 1, r, col);
        for (int dx = -r; dx <= r; ++dx) {
            if (((dx + r + frame) & 1) == 0) {
                put_px(cx + dx, cy + r, col);
            }
        }
    }
    if (frightened && !eaten) {
        u8 face = flash ? COL_RED : COL_FACE_PEACH;
        put_px(cx - 1, cy - 1, face);
        put_px(cx + 1, cy - 1, face);
        for (int dx = -2; dx <= 2; ++dx) {
            put_px(cx + dx, cy + 1 + ((dx & 1) ? 0 : 1), face);
        }
        return;
    }
    /* Eyes */
    put_px(cx - 1, cy - 1, COL_WHITE);
    put_px(cx + 1, cy - 1, COL_WHITE);
    put_px(cx - 1, cy, COL_EYE_BLUE);
    put_px(cx + 1, cy, COL_EYE_BLUE);
}

static void draw_maze(const GameState *game) {
    bool flash = (game->state == STATE_LEVEL_CLEAR) && (((int)(game->global_time * 8.0f)) & 1);
    bool power_on = (((int)(game->global_time * 4.5f)) & 1) == 0;
    u8 outer = flash ? COL_WALL_FLASH : COL_WALL_OUTER;
    u8 inner = flash ? COL_WHITE : COL_WALL_INNER;

    for (int r = 0; r < MAZE_ROWS; ++r) {
        int y = GBA_MAZE_OY + r * GBA_TILE;
        for (int c = 0; c < MAZE_COLS; ++c) {
            int x = GBA_MAZE_OX + c * GBA_TILE;
            char ch = maze_get(&game->maze, c, r);

            if (ch == TILE_WALL) {
                unsigned int m = maze_wall_mask(&game->maze, c, r);
                fill_rect(x, y, GBA_TILE, GBA_TILE, COL_NAVY);
                if (!(m & WALL_N)) {
                    fill_rect(x, y, GBA_TILE, 1, outer);
                    fill_rect(x + 1, y + 1, GBA_TILE - 2, 1, inner);
                }
                if (!(m & WALL_S)) {
                    fill_rect(x, y + GBA_TILE - 1, GBA_TILE, 1, outer);
                }
                if (!(m & WALL_W)) {
                    fill_rect(x, y, 1, GBA_TILE, outer);
                }
                if (!(m & WALL_E)) {
                    fill_rect(x + GBA_TILE - 1, y, 1, GBA_TILE, outer);
                }
            } else if (ch == TILE_GATE) {
                fill_rect(x, y + 2, GBA_TILE, 1, COL_GATE);
            } else if (ch == TILE_PELLET) {
                put_px(x + 2, y + 2, COL_PELLET);
            } else if (ch == TILE_POWER && power_on) {
                draw_disc(x + 2, y + 2, 1, COL_POWER);
                put_px(x + 2, y + 2, COL_WHITE);
            }
        }
    }
}

static void draw_quiz_choices(const GameState *game) {
    if (!game->quiz.active) return;
    bool blink = (((int)(game->global_time * 6.0f)) & 1) == 0;
    u8 border = blink ? COL_YELLOW : COL_POWER;

    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        const QuizChoice *ch = &game->quiz.choices[i];
        int cx = GBA_MAZE_OX + ch->col * GBA_TILE + GBA_TILE / 2;
        int cy = GBA_MAZE_OY + ch->row * GBA_TILE + GBA_TILE / 2;

        char buf[8];
        snprintf(buf, sizeof(buf), "%d", ch->value);
        int len = (int)strlen(buf);
        int bw = len * 4 + 3;
        int bh = 9;
        int bx = cx - bw / 2;
        int by = cy - bh / 2;
        if (bx < GBA_MAZE_OX) bx = GBA_MAZE_OX;
        if (bx + bw > GBA_MAZE_OX + GBA_MAZE_W) bx = GBA_MAZE_OX + GBA_MAZE_W - bw;

        fill_rect(bx, by, bw, bh, COL_BOX_BG);
        draw_rect_outline(bx, by, bw, bh, border);
        draw_text_tiny_centered(buf, bx + bw / 2, by + 2, COL_WHITE);
    }
}

static void draw_entities(const GameState *game) {
    const PacMan *p = &game->players[0];
    if (p->active && !(p->invuln_timer > 0.0f && (((int)(game->global_time * 12.0f)) & 1))) {
        int px = GBA_MAZE_OX + (int)(p->x * GBA_TILE);
        int py = GBA_MAZE_OY + (int)(p->y * GBA_TILE);
        if (game->state == STATE_DYING) {
            float prog = 1.0f - (game->state_timer / DYING_DURATION);
            int r = (prog < 0.5f) ? 3 : ((prog < 0.8f) ? 2 : 1);
            draw_pacman_sprite(px, py, r, DIR_UP, true, COL_YELLOW);
        } else {
            bool mouth_open = (((int)(p->anim_phase * 2.0f)) & 1) == 0;
            draw_pacman_sprite(px, py, 3, p->dir, mouth_open, COL_YELLOW);
        }
    }

    static const u8 gcols[4] = { COL_BLINKY, COL_PINKY, COL_INKY, COL_CLYDE };
    int frame = ((int)(game->global_time * 8.0f)) & 1;
    bool flash = (game->fright_timer > 0.0f && game->fright_timer < 2.2f &&
                  (((int)(game->global_time * 10.0f)) & 1));
    for (int i = 0; i < 4; ++i) {
        const Ghost *g = &game->ghosts[i];
        int gx = GBA_MAZE_OX + (int)(g->x * GBA_TILE);
        int gy = GBA_MAZE_OY + (int)(g->y * GBA_TILE);
        draw_ghost_sprite(gx, gy, 3, gcols[i],
                          g->mode == GHOST_FRIGHTENED,
                          flash,
                          g->mode == GHOST_EATEN,
                          frame);
    }
}

static void draw_hud(const GameState *game) {
    char buf[32];

    /* Left sidebar (x = 2..48) */
    draw_text("SCORE", 3, 6, 1, COL_CYAN);
    snprintf(buf, sizeof(buf), "%06d", game->score);
    draw_text(buf, 3, 17, 1, COL_WHITE);

    draw_text("MODE", 3, 36, 1, COL_MUTED);
    draw_text(short_mode_label(game->table_mode), 3, 47, 1, COL_YELLOW);

    if (game->table_mode != TABLE_MODE_NO_MATH) {
        snprintf(buf, sizeof(buf), "OK:%d", game->correct_count);
        draw_text(buf, 3, 68, 1, COL_GREEN);
        snprintf(buf, sizeof(buf), "ER:%d", game->wrong_count);
        draw_text(buf, 3, 79, 1, COL_RED);
    }

    for (int i = 0; i < game->lives - 1; ++i) {
        draw_pacman_sprite(8 + i * 11, 108, 3, DIR_LEFT, true, COL_YELLOW);
    }

    snprintf(buf, sizeof(buf), "LV:%d", game->level);
    draw_text(buf, 3, 144, 1, COL_WHITE);

    /* Right sidebar (x = 192..238) */
    draw_text("HIGH", 194, 6, 1, COL_CYAN);
    snprintf(buf, sizeof(buf), "%06d", game->high_score);
    draw_text(buf, 194, 17, 1, COL_WHITE);

    if (game->quiz.active) {
        fill_rect(193, 34, 44, 38, COL_BOX_BG);
        draw_rect_outline(193, 34, 44, 38, COL_YELLOW);
        snprintf(buf, sizeof(buf), "%d%c%d",
                 game->quiz.a, math_quiz_op_char(game->quiz.op), game->quiz.b);
        draw_text_centered(buf, 215, 39, 1, COL_YELLOW);
        draw_text_centered("= ?", 215, 50, 1, COL_WHITE);

        float frac = game->quiz.timer / QUIZ_TIMEOUT;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        fill_rect(196, 63, 38, 4, COL_BAR_BG);
        fill_rect(196, 63, (int)(38.0f * frac), 4, (frac < 0.25f) ? COL_RED : COL_CYAN);
    } else if (game->quiz.feedback_timer > 0.0f) {
        u8 fc = game->quiz.feedback_positive ? COL_GREEN : COL_RED;
        fill_rect(193, 34, 44, 38, COL_BOX_BG);
        draw_rect_outline(193, 34, 44, 38, fc);
        if (game->quiz.feedback_positive) {
            if (strncmp(game->quiz.feedback_text, "GHOST ", 6) == 0) {
                draw_text_centered("GHOST", 215, 41, 1, COL_GREEN);
                draw_text_centered(game->quiz.feedback_text + 6, 215, 53, 1, COL_WHITE);
            } else {
                draw_text_centered("NICE!", 215, 41, 1, COL_GREEN);
                snprintf(buf, sizeof(buf), "+%d", QUIZ_BONUS_PTS);
                draw_text_centered(buf, 215, 53, 1, COL_WHITE);
            }
        } else {
            const char *lbl = (strncmp(game->quiz.feedback_text, "TIME!", 5) == 0) ? "TIME!" : "OOPS!";
            draw_text_centered(lbl, 215, 41, 1, COL_RED);
            snprintf(buf, sizeof(buf), "%d%c%d=%d",
                     game->quiz.a, math_quiz_op_char(game->quiz.op),
                     game->quiz.b, game->quiz.correct_answer);
            draw_text_tiny_centered(buf, 215, 55, COL_WHITE);
        }
    } else {
        draw_text_centered("PAC", 215, 40, 1, COL_YELLOW);
        draw_text_centered("MATH", 215, 50, 1, COL_YELLOW);
    }

    if (game->fright_timer > 0.0f) {
        float frac = game->fright_timer / FRIGHT_DURATION;
        if (frac > 1.0f) frac = 1.0f;
        draw_text_centered("BONUS!", 215, 86, 1, COL_GREEN);
        fill_rect(194, 98, 42, 5, COL_BAR_BG);
        fill_rect(194, 98, (int)(42.0f * frac), 5, COL_GREEN);
    } else if (game->malus_timer > 0.0f) {
        bool blink = (((int)(game->global_time * 8.0f)) & 1) == 0;
        float frac = game->malus_timer / MALUS_DURATION;
        if (frac > 1.0f) frac = 1.0f;
        draw_text_centered("MALUS!", 215, 86, 1, blink ? COL_RED : COL_YELLOW);
        fill_rect(194, 98, 42, 5, COL_BAR_RED_BG);
        fill_rect(194, 98, (int)(42.0f * frac), 5, COL_RED);
    }

    draw_text("GBA", 206, 144, 1, COL_MUTED);
}

static void draw_title_screen(const GameState *game) {
    draw_rect_outline(6, 6, GBA_W - 12, GBA_H - 12, COL_WALL_OUTER);
    draw_rect_outline(9, 9, GBA_W - 18, GBA_H - 18, COL_WALL_INNER);

    draw_text_centered("PAC-MATH", GBA_W / 2, 18, 2, COL_YELLOW);
    draw_text_centered("MULTIPLICATION ARCADE", GBA_W / 2, 39, 1, COL_CYAN);

    int frame = ((int)(game->global_time * 6.0f)) & 1;
    bool open = (((int)(game->global_time * 8.0f)) & 1) == 0;
    draw_pacman_sprite(70, 61, 6, DIR_RIGHT, open, COL_YELLOW);
    draw_ghost_sprite(108, 61, 5, COL_BLINKY, false, false, false, frame);
    draw_ghost_sprite(128, 61, 5, COL_PINKY,  false, false, false, frame);
    draw_ghost_sprite(148, 61, 5, COL_INKY,   false, false, false, frame);
    draw_ghost_sprite(168, 61, 5, COL_CLYDE,  false, false, false, frame);

    fill_rect(42, 76, GBA_W - 84, 22, COL_BOX_BG);
    draw_rect_outline(42, 76, GBA_W - 84, 22, COL_YELLOW);
    char sel[32];
    snprintf(sel, sizeof(sel), "< %s >", math_quiz_mode_label(game->table_mode));
    draw_text_centered(sel, GBA_W / 2, 83, 1, COL_YELLOW);

    if (game->table_mode == TABLE_MODE_NO_MATH) {
        if (game->no_math_games_left > 0) {
            snprintf(sel, sizeof(sel), "NO MATH (%d LEFT)", game->no_math_games_left);
            draw_text_centered(sel, GBA_W / 2, 106, 1, COL_CYAN);
        } else {
            draw_text_centered("LOCKED! PLAY MATH", GBA_W / 2, 104, 1, COL_RED);
            draw_text_centered("START: ALL 2-10", GBA_W / 2, 114, 1, COL_YELLOW);
        }
    } else {
        draw_text_centered("+500 EDIBLE GHOSTS", GBA_W / 2, 104, 1, COL_GREEN);
        draw_text_centered("-200 FAST GHOSTS", GBA_W / 2, 114, 1, COL_RED);
    }

    if (game->high_score > 0) {
        snprintf(sel, sizeof(sel), "HIGH: %06d", game->high_score);
        draw_text_centered(sel, GBA_W / 2, 126, 1, COL_CYAN);
    }

    if ((((int)(game->global_time * 3.0f)) & 1) == 0) {
        draw_text_centered("PRESS START", GBA_W / 2, 138, 1, COL_WHITE);
    }
}

void gfx_init(void) {
    BG_PALETTE[COL_BG]           = RGB555(4, 4, 14);
    BG_PALETTE[COL_NAVY]         = RGB555(10, 16, 56);
    BG_PALETTE[COL_WALL_OUTER]   = RGB555(33, 33, 255);
    BG_PALETTE[COL_WALL_INNER]   = RGB555(92, 124, 255);
    BG_PALETTE[COL_WALL_FLASH]   = RGB555(255, 255, 255);
    BG_PALETTE[COL_GATE]         = RGB555(255, 184, 255);
    BG_PALETTE[COL_PELLET]       = RGB555(255, 198, 165);
    BG_PALETTE[COL_POWER]        = RGB555(255, 210, 175);
    BG_PALETTE[COL_YELLOW]       = RGB555(255, 228, 0);
    BG_PALETTE[COL_BLINKY]       = RGB555(255, 32, 32);
    BG_PALETTE[COL_PINKY]        = RGB555(255, 184, 255);
    BG_PALETTE[COL_INKY]         = RGB555(0, 245, 255);
    BG_PALETTE[COL_CLYDE]        = RGB555(255, 184, 82);
    BG_PALETTE[COL_FRIGHT]       = RGB555(33, 33, 222);
    BG_PALETTE[COL_FRIGHT_FLASH] = RGB555(245, 245, 255);
    BG_PALETTE[COL_WHITE]        = RGB555(255, 255, 255);
    BG_PALETTE[COL_GREEN]        = RGB555(80, 255, 120);
    BG_PALETTE[COL_RED]          = RGB555(255, 75, 75);
    BG_PALETTE[COL_CYAN]         = RGB555(0, 245, 255);
    BG_PALETTE[COL_MUTED]        = RGB555(165, 175, 215);
    BG_PALETTE[COL_BOX_BG]       = RGB555(14, 22, 72);
    BG_PALETTE[COL_BAR_BG]       = RGB555(25, 35, 55);
    BG_PALETTE[COL_BAR_RED_BG]   = RGB555(52, 16, 16);
    BG_PALETTE[COL_EYE_BLUE]     = RGB555(25, 38, 255);
    BG_PALETTE[COL_FACE_PEACH]   = RGB555(255, 184, 151);

    REG_DISPCNT = MODE_4 | BG2_ON;
    g_backbuf = (u16 *)0x0600A000;
    clear_screen();
}

void gfx_render(const GameState *game, const MultiInput *input) {
    (void)input;
    clear_screen();

    if (game->state == STATE_TITLE) {
        draw_title_screen(game);
    } else {
        draw_maze(game);
        draw_quiz_choices(game);
        draw_entities(game);
        draw_hud(game);

        if (game->state == STATE_READY) {
            draw_text_centered("READY!", GBA_W / 2, GBA_MAZE_OY + 17 * GBA_TILE - 1, 1, COL_YELLOW);
        } else if (game->state == STATE_PAUSED) {
            fill_rect(GBA_W / 2 - 38, 66, 76, 26, COL_BOX_BG);
            draw_rect_outline(GBA_W / 2 - 38, 66, 76, 26, COL_YELLOW);
            draw_text_centered("PAUSED", GBA_W / 2, 75, 1, COL_YELLOW);
        } else if (game->state == STATE_GAME_OVER) {
            const char *prompt = (game->table_mode == TABLE_MODE_NO_MATH &&
                                  game->no_math_games_left <= 0)
                ? "START:MATH"
                : "PRESS START";
            fill_rect(GBA_W / 2 - 48, 60, 96, 38, COL_BOX_BG);
            draw_rect_outline(GBA_W / 2 - 48, 60, 96, 38, COL_RED);
            draw_text_centered("GAME OVER", GBA_W / 2, 68, 1, COL_RED);
            draw_text_centered(prompt, GBA_W / 2, 82, 1, COL_WHITE);
        }
    }

    VBlankIntrWait();
    REG_DISPCNT ^= BACKBUFFER;
    g_backbuf = (REG_DISPCNT & BACKBUFFER) ? (u16 *)0x06000000 : (u16 *)0x0600A000;
}
