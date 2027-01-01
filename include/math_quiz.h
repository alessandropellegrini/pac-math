#ifndef PACMATH_MATH_QUIZ_H
#define PACMATH_MATH_QUIZ_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "maze.h"

typedef enum {
    TABLE_MODE_2_TO_10 = 0,
    TABLE_MODE_1_TO_12,
    TABLE_MODE_ALL_OPS,
    TABLE_MODE_SINGLE_2,
    TABLE_MODE_SINGLE_3,
    TABLE_MODE_SINGLE_4,
    TABLE_MODE_SINGLE_5,
    TABLE_MODE_SINGLE_6,
    TABLE_MODE_SINGLE_7,
    TABLE_MODE_SINGLE_8,
    TABLE_MODE_SINGLE_9,
    TABLE_MODE_SINGLE_10,
    TABLE_MODE_SINGLE_11,
    TABLE_MODE_SINGLE_12,
    TABLE_MODE_NO_MATH,
    TABLE_MODE_COUNT
} TableMode;

typedef enum {
    MATH_OP_MUL = 0,
    MATH_OP_ADD,
    MATH_OP_SUB,
    MATH_OP_DIV
} MathOp;

typedef enum {
    QUIZ_NONE = 0,
    QUIZ_HIT_CORRECT,
    QUIZ_HIT_WRONG
} QuizHitResult;

typedef struct {
    int value;
    int col;
    int row;
    bool is_correct;
} QuizChoice;

typedef struct {
    bool active;
    MathOp op;
    int a;
    int b;
    int correct_answer;
    QuizChoice choices[QUIZ_CHOICES];
    float timer;            /* Remaining time before question expires */
    float cooldown;         /* Time until next question spawns */
    float feedback_timer;   /* Remaining time for NICE!/OOPS! banner */
    bool feedback_positive;
    char feedback_text[32];
    MathOp last_op;
    int last_a;
    int last_b;
    uint32_t rng_state;
} MathQuiz;

char math_quiz_op_char(MathOp op);
const char *math_quiz_mode_label(TableMode mode);
void math_quiz_init(MathQuiz *quiz, uint32_t seed);
void math_quiz_reset_timers(MathQuiz *quiz, float initial_delay);
bool math_quiz_generate(MathQuiz *quiz, const Maze *maze, TableMode mode,
                        const int *pac_cols, const int *pac_rows, int num_pac);
QuizHitResult math_quiz_check_hit(MathQuiz *quiz, int pac_col, int pac_row,
                                  int player_idx, int num_players);
bool math_quiz_update(MathQuiz *quiz, const Maze *maze, TableMode mode,
                      const int *pac_cols, const int *pac_rows, int num_pac, float dt);

#endif /* PACMATH_MATH_QUIZ_H */
