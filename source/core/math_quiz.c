#include "math_quiz.h"
#include <stdio.h>
#include <stdlib.h>

static uint32_t quiz_rng(MathQuiz *quiz) {
    uint32_t x = quiz->rng_state;
    if (x == 0) x = 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    quiz->rng_state = x;
    return x;
}

static int quiz_rand_range(MathQuiz *quiz, int lo, int hi) {
    if (hi <= lo) return lo;
    return lo + (int)(quiz_rng(quiz) % (uint32_t)(hi - lo + 1));
}

char math_quiz_op_char(MathOp op) {
    switch (op) {
        case MATH_OP_ADD: return '+';
        case MATH_OP_SUB: return '-';
        case MATH_OP_DIV: return '/';
        case MATH_OP_MUL:
        default:          return 'x';
    }
}

const char *math_quiz_mode_label(TableMode mode) {
    switch (mode) {
        case TABLE_MODE_2_TO_10:   return "ALL 2-10";
        case TABLE_MODE_1_TO_12:   return "ALL 1-12";
        case TABLE_MODE_ALL_OPS:   return "ALL 4 OPS";
        case TABLE_MODE_SINGLE_2:  return "TABLE x2";
        case TABLE_MODE_SINGLE_3:  return "TABLE x3";
        case TABLE_MODE_SINGLE_4:  return "TABLE x4";
        case TABLE_MODE_SINGLE_5:  return "TABLE x5";
        case TABLE_MODE_SINGLE_6:  return "TABLE x6";
        case TABLE_MODE_SINGLE_7:  return "TABLE x7";
        case TABLE_MODE_SINGLE_8:  return "TABLE x8";
        case TABLE_MODE_SINGLE_9:  return "TABLE x9";
        case TABLE_MODE_SINGLE_10: return "TABLE x10";
        case TABLE_MODE_SINGLE_11: return "TABLE x11";
        case TABLE_MODE_SINGLE_12: return "TABLE x12";
        case TABLE_MODE_NO_MATH:   return "NO MATH";
        default:                   return "ALL 2-10";
    }
}

void math_quiz_init(MathQuiz *quiz, uint32_t seed) {
    quiz->active = false;
    quiz->op = MATH_OP_MUL;
    quiz->a = 0;
    quiz->b = 0;
    quiz->correct_answer = 0;
    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        quiz->choices[i].value = 0;
        quiz->choices[i].col = 0;
        quiz->choices[i].row = 0;
        quiz->choices[i].is_correct = false;
    }
    quiz->timer = 0.0f;
    quiz->cooldown = QUIZ_INITIAL_DELAY;
    quiz->feedback_timer = 0.0f;
    quiz->feedback_positive = true;
    quiz->feedback_text[0] = '\0';
    quiz->last_op = MATH_OP_MUL;
    quiz->last_a = -1;
    quiz->last_b = -1;
    quiz->rng_state = seed ? seed : 0xCAFEBABEu;
}

void math_quiz_reset_timers(MathQuiz *quiz, float initial_delay) {
    quiz->active = false;
    quiz->timer = 0.0f;
    quiz->cooldown = initial_delay;
    quiz->feedback_timer = 0.0f;
    quiz->feedback_text[0] = '\0';
}

static bool value_in_list(const int *vals, int count, int candidate) {
    for (int i = 0; i < count; ++i) {
        if (vals[i] == candidate) return true;
    }
    return false;
}

static bool is_valid_spawn_tile(const Maze *maze, int col, int row) {
    /* Stay strictly inside playable interior corridors (avoid outer void & warp edges) */
    if (col < 1 || col > MAZE_COLS - 2 || row < 1 || row > MAZE_ROWS - 2) {
        return false;
    }
    if (!maze_can_enter(maze, col, row, false, false)) {
        return false;
    }
    /* Avoid side voids outside the maze walls on rows 10..12, 16..18 */
    if (col < 6 && ((row >= 10 && row <= 12) || (row >= 16 && row <= 18))) {
        return false;
    }
    if (col > 21 && ((row >= 10 && row <= 12) || (row >= 16 && row <= 18))) {
        return false;
    }
    /* Avoid right on top of the ghost house gate entrance */
    if (col >= 11 && col <= 16 && row >= 11 && row <= 16) {
        return false;
    }
    return true;
}

static bool pick_quadrant_tile(MathQuiz *quiz, const Maze *maze, int quad,
                               const int *pac_cols, const int *pac_rows, int num_pac,
                               const QuizChoice *existing, int existing_count,
                               int *out_col, int *out_row) {
    int c_lo = (quad & 1) ? 14 : 1;
    int c_hi = (quad & 1) ? 26 : 13;
    int r_lo = (quad & 2) ? 16 : 1;
    int r_hi = (quad & 2) ? 29 : 14;

    int candidates_c[256];
    int candidates_r[256];
    int count = 0;

    for (int min_dist = QUIZ_MIN_DIST_FROM_PACMAN; min_dist >= 0 && count == 0; --min_dist) {
        for (int r = r_lo; r <= r_hi; ++r) {
            for (int c = c_lo; c <= c_hi; ++c) {
                if (!is_valid_spawn_tile(maze, c, r)) continue;
                bool too_close = false;
                for (int k = 0; k < num_pac; ++k) {
                    int dist = abs(c - pac_cols[k]) + abs(r - pac_rows[k]);
                    if (dist < min_dist) {
                        too_close = true;
                        break;
                    }
                }
                if (too_close) continue;

                bool dup = false;
                for (int i = 0; i < existing_count; ++i) {
                    if (existing[i].col == c && existing[i].row == r) {
                        dup = true;
                        break;
                    }
                }
                if (dup) continue;

                if (count < 256) {
                    candidates_c[count] = c;
                    candidates_r[count] = r;
                    ++count;
                }
            }
        }
    }

    if (count > 0) {
        int idx = quiz_rand_range(quiz, 0, count - 1);
        *out_col = candidates_c[idx];
        *out_row = candidates_r[idx];
        return true;
    }

    /* Ultra-safe global fallback (should never be needed on classic maze) */
    for (int r = 1; r < MAZE_ROWS - 1; ++r) {
        for (int c = 1; c < MAZE_COLS - 1; ++c) {
            if (!is_valid_spawn_tile(maze, c, r)) continue;
            bool dup = false;
            for (int i = 0; i < existing_count; ++i) {
                if (existing[i].col == c && existing[i].row == r) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                *out_col = c;
                *out_row = r;
                return true;
            }
        }
    }
    return false;
}

bool math_quiz_generate(MathQuiz *quiz, const Maze *maze, TableMode mode,
                        const int *pac_cols, const int *pac_rows, int num_pac) {
    if (mode == TABLE_MODE_NO_MATH) return false;
    MathOp op = MATH_OP_MUL;
    int a = 2, b = 2, correct = 4;
    for (int tries = 0; tries < 12; ++tries) {
        if (mode == TABLE_MODE_ALL_OPS) {
            op = (MathOp)quiz_rand_range(quiz, 0, 3);
            if (op == MATH_OP_ADD) {
                a = quiz_rand_range(quiz, 2, 49);
                b = quiz_rand_range(quiz, 2, 50);
                correct = a + b;
            } else if (op == MATH_OP_SUB) {
                a = quiz_rand_range(quiz, 4, 99);
                b = quiz_rand_range(quiz, 2, a - 1);
                correct = a - b;
            } else if (op == MATH_OP_DIV) {
                b = quiz_rand_range(quiz, 2, 10);
                int q = quiz_rand_range(quiz, 2, 10);
                a = b * q;
                correct = q;
            } else {
                a = quiz_rand_range(quiz, 2, 10);
                b = quiz_rand_range(quiz, 2, 10);
                correct = a * b;
            }
        } else {
            op = MATH_OP_MUL;
            if (mode == TABLE_MODE_2_TO_10) {
                a = quiz_rand_range(quiz, 2, 10);
                b = quiz_rand_range(quiz, 2, 10);
            } else if (mode == TABLE_MODE_1_TO_12) {
                a = quiz_rand_range(quiz, 1, 12);
                b = quiz_rand_range(quiz, 1, 12);
            } else if (mode >= TABLE_MODE_SINGLE_2 && mode <= TABLE_MODE_SINGLE_12) {
                a = 2 + (int)(mode - TABLE_MODE_SINGLE_2);
                b = quiz_rand_range(quiz, 1, (a > 10) ? 12 : 10);
                /* Randomly swap order half the time so kids learn commutativity */
                if (quiz_rng(quiz) & 1u) {
                    int tmp = a;
                    a = b;
                    b = tmp;
                }
            }
            correct = a * b;
        }
        bool same_q = false;
        if (op == quiz->last_op) {
            bool commutative = (op == MATH_OP_ADD || op == MATH_OP_MUL);
            same_q = (a == quiz->last_a && b == quiz->last_b) ||
                     (commutative && a == quiz->last_b && b == quiz->last_a);
        }
        if (!same_q) break;
    }

    int values[QUIZ_CHOICES];
    values[0] = correct;
    int vcount = 1;

    /* Candidate plausible distractors */
    int pool[14];
    int pool_len = 0;
    if (op == MATH_OP_ADD) {
        int add_pool[] = {
            correct + 10, correct - 10,
            correct + 1,  correct - 1,
            correct + 2,  correct - 2,
            correct + 5,  correct - 5,
            correct + 3,  correct - 3,
            correct + 9,  correct - 9,
            correct + 11, correct - 11
        };
        pool_len = (int)(sizeof(add_pool) / sizeof(add_pool[0]));
        for (int i = 0; i < pool_len; ++i) pool[i] = add_pool[i];
    } else if (op == MATH_OP_SUB) {
        int sub_pool[] = {
            correct + 10, correct - 10,
            correct + 1,  correct - 1,
            correct + 2,  correct - 2,
            correct + 5,  correct - 5,
            correct + 3,  correct - 3,
            correct + 9,  correct - 9,
            correct + 4,  correct - 4
        };
        pool_len = (int)(sizeof(sub_pool) / sizeof(sub_pool[0]));
        for (int i = 0; i < pool_len; ++i) pool[i] = sub_pool[i];
    } else if (op == MATH_OP_DIV) {
        int div_pool[] = {
            correct + 1, correct - 1,
            correct + 2, correct - 2,
            correct + 3, correct - 3,
            correct + 4, correct - 4,
            b,
            correct + 5,
            correct * 2
        };
        pool_len = (int)(sizeof(div_pool) / sizeof(div_pool[0]));
        for (int i = 0; i < pool_len; ++i) pool[i] = div_pool[i];
    } else {
        int mul_pool[] = {
            (a + 1) * b,
            (a - 1) * b,
            a * (b + 1),
            a * (b - 1),
            correct + 10,
            correct - 10,
            correct + 2,
            correct - 2,
            correct + 1,
            correct - 1,
            correct + 3,
            correct - 3,
            correct + 5,
            correct - 5
        };
        pool_len = (int)(sizeof(mul_pool) / sizeof(mul_pool[0]));
        for (int i = 0; i < pool_len; ++i) pool[i] = mul_pool[i];
    }

    /* Shuffle pool with Fisher-Yates */
    for (int i = pool_len - 1; i > 0; --i) {
        int j = quiz_rand_range(quiz, 0, i);
        int tmp = pool[i];
        pool[i] = pool[j];
        pool[j] = tmp;
    }

    for (int i = 0; i < pool_len && vcount < QUIZ_CHOICES; ++i) {
        int cand = pool[i];
        if (cand > 0 && !value_in_list(values, vcount, cand)) {
            values[vcount++] = cand;
        }
    }

    /* Deterministic fallback if pool exhausted (e.g. for 1x1=1) */
    for (int cand = 1; vcount < QUIZ_CHOICES; ++cand) {
        if (!value_in_list(values, vcount, cand)) {
            values[vcount++] = cand;
        }
    }

    /* Shuffle final 4 values across the 4 maze quadrants */
    bool is_corr[QUIZ_CHOICES] = { true, false, false, false };
    for (int i = QUIZ_CHOICES - 1; i > 0; --i) {
        int j = quiz_rand_range(quiz, 0, i);
        int tv = values[i]; values[i] = values[j]; values[j] = tv;
        bool tc = is_corr[i]; is_corr[i] = is_corr[j]; is_corr[j] = tc;
    }

    for (int q = 0; q < QUIZ_CHOICES; ++q) {
        int col = 0, row = 0;
        if (!pick_quadrant_tile(quiz, maze, q, pac_cols, pac_rows, num_pac,
                                quiz->choices, q, &col, &row)) {
            return false;
        }
        quiz->choices[q].value = values[q];
        quiz->choices[q].col = col;
        quiz->choices[q].row = row;
        quiz->choices[q].is_correct = is_corr[q];
    }

    quiz->active = true;
    quiz->op = op;
    quiz->a = a;
    quiz->b = b;
    quiz->last_op = op;
    quiz->last_a = a;
    quiz->last_b = b;
    quiz->correct_answer = correct;
    quiz->timer = QUIZ_TIMEOUT;
    quiz->cooldown = QUIZ_COOLDOWN;
    return true;
}

QuizHitResult math_quiz_check_hit(MathQuiz *quiz, int pac_col, int pac_row,
                                  int player_idx, int num_players) {
    if (!quiz->active) return QUIZ_NONE;

    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        if (quiz->choices[i].col == pac_col && quiz->choices[i].row == pac_row) {
            bool ok = quiz->choices[i].is_correct;
            quiz->active = false;
            quiz->timer = 0.0f;
            quiz->cooldown = QUIZ_COOLDOWN;
            quiz->feedback_timer = FEEDBACK_DURATION;
            quiz->feedback_positive = ok;
            if (ok) {
                if (num_players > 1) {
                    snprintf(quiz->feedback_text, sizeof(quiz->feedback_text),
                             "P%d +%d!", player_idx + 1, QUIZ_BONUS_PTS);
                } else {
                    snprintf(quiz->feedback_text, sizeof(quiz->feedback_text),
                             "NICE! +%d", QUIZ_BONUS_PTS);
                }
                return QUIZ_HIT_CORRECT;
            } else {
                if (num_players > 1) {
                    snprintf(quiz->feedback_text, sizeof(quiz->feedback_text),
                             "P%d:%d%c%d=%d", player_idx + 1, quiz->a,
                             math_quiz_op_char(quiz->op), quiz->b, quiz->correct_answer);
                } else {
                    snprintf(quiz->feedback_text, sizeof(quiz->feedback_text),
                             "OOPS! %d%c%d=%d", quiz->a,
                             math_quiz_op_char(quiz->op), quiz->b, quiz->correct_answer);
                }
                return QUIZ_HIT_WRONG;
            }
        }
    }
    return QUIZ_NONE;
}

bool math_quiz_update(MathQuiz *quiz, const Maze *maze, TableMode mode,
                      const int *pac_cols, const int *pac_rows, int num_pac, float dt) {
    if (mode == TABLE_MODE_NO_MATH) return false;
    if (quiz->feedback_timer > 0.0f) {
        quiz->feedback_timer -= dt;
        if (quiz->feedback_timer < 0.0f) quiz->feedback_timer = 0.0f;
    }

    if (quiz->active) {
        quiz->timer -= dt;
        if (quiz->timer <= 0.0f) {
            quiz->active = false;
            quiz->timer = 0.0f;
            quiz->cooldown = QUIZ_COOLDOWN;
            quiz->feedback_timer = 2.0f;
            quiz->feedback_positive = false;
            snprintf(quiz->feedback_text, sizeof(quiz->feedback_text),
                     "TIME! %d%c%d=%d", quiz->a,
                     math_quiz_op_char(quiz->op), quiz->b, quiz->correct_answer);
            return true;
        }
    } else {
        quiz->cooldown -= dt;
        if (quiz->cooldown <= 0.0f) {
            math_quiz_generate(quiz, maze, mode, pac_cols, pac_rows, num_pac);
        }
    }
    return false;
}
