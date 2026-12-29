#ifndef PACMATH_STORAGE_H
#define PACMATH_STORAGE_H

#include <stdbool.h>
#include "config.h"

#define MAX_HIGH_SCORES 5
#define SAVE_PATH_SD "sd:/apps/pacman_math/save.dat"
#define SAVE_PATH_FALLBACK "save.dat"

typedef struct {
    int high_score;
    int top_scores[MAX_HIGH_SCORES];
    int no_math_games_left;
} SaveData;

void save_data_default(SaveData *data);
void save_data_record_score(SaveData *data, int score);
bool save_data_write_file(const char *path, const SaveData *data);
bool save_data_read_file(const char *path, SaveData *data);

bool storage_init(void);
bool storage_load(SaveData *out);
bool storage_save(const SaveData *data);

#endif /* PACMATH_STORAGE_H */
