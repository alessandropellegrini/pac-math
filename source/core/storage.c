#include "storage.h"
#include <stdio.h>
#include <string.h>

#ifdef __wii__
#include <fat.h>
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

#ifndef __GBA__
static bool g_fat_ready = false;
#endif

void save_data_default(SaveData *data) {
    data->high_score = 0;
    for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
        data->top_scores[i] = 0;
    }
    data->no_math_games_left = NO_MATH_MAX_GAMES;
}

void save_data_record_score(SaveData *data, int score) {
    if (score <= 0) return;

    int insert_pos = -1;
    for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
        if (score > data->top_scores[i]) {
            insert_pos = i;
            break;
        }
    }

    if (insert_pos >= 0) {
        for (int i = MAX_HIGH_SCORES - 1; i > insert_pos; --i) {
            data->top_scores[i] = data->top_scores[i - 1];
        }
        data->top_scores[insert_pos] = score;
    }

    if (data->top_scores[0] > data->high_score) {
        data->high_score = data->top_scores[0];
    }
    if (score > data->high_score) {
        data->high_score = score;
    }
}

static int save_data_serialize(char *buf, size_t size, const SaveData *data) {
    return snprintf(buf, size,
                    "PACMATH1\n"
                    "high_score=%d\n"
                    "no_math_left=%d\n"
                    "top=%d,%d,%d,%d,%d\n",
                    data->high_score,
                    data->no_math_games_left,
                    data->top_scores[0],
                    data->top_scores[1],
                    data->top_scores[2],
                    data->top_scores[3],
                    data->top_scores[4]);
}

static bool save_data_parse(const char *text, SaveData *data) {
    if (!text || strncmp(text, "PACMATH1", 8) != 0) {
        return false;
    }

    SaveData tmp;
    save_data_default(&tmp);

    const char *p = text;
    while (*p) {
        char line[128];
        size_t len = 0;
        while (p[len] && p[len] != '\n' && len + 1 < sizeof(line)) {
            line[len] = p[len];
            ++len;
        }
        line[len] = '\0';
        p += len;
        if (*p == '\n') ++p;

        int v = 0;
        int t[MAX_HIGH_SCORES] = { 0 };
        if (sscanf(line, "high_score=%d", &v) == 1) {
            tmp.high_score = (v >= 0) ? v : 0;
        } else if (sscanf(line, "no_math_left=%d", &v) == 1) {
            if (v < 0) v = 0;
            if (v > NO_MATH_MAX_GAMES) v = NO_MATH_MAX_GAMES;
            tmp.no_math_games_left = v;
        } else if (sscanf(line, "top=%d,%d,%d,%d,%d",
                          &t[0], &t[1], &t[2], &t[3], &t[4]) == MAX_HIGH_SCORES) {
            for (int i = 0; i < MAX_HIGH_SCORES; ++i) {
                tmp.top_scores[i] = (t[i] >= 0) ? t[i] : 0;
            }
        }
    }

    if (tmp.top_scores[0] > tmp.high_score) {
        tmp.high_score = tmp.top_scores[0];
    }

    *data = tmp;
    return true;
}

bool save_data_write_file(const char *path, const SaveData *data) {
    char buf[256];
    int n = save_data_serialize(buf, sizeof(buf), data);
    if (n <= 0 || (size_t)n >= sizeof(buf)) return false;

    FILE *fp = fopen(path, "w");
    if (!fp) return false;

    size_t written = fwrite(buf, 1, (size_t)n, fp);
    int err = fclose(fp);
    return (written == (size_t)n && err == 0);
}

bool save_data_read_file(const char *path, SaveData *data) {
    FILE *fp = fopen(path, "r");
    if (!fp) return false;

    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    if (n == 0) return false;
    buf[n] = '\0';

    return save_data_parse(buf, data);
}

#ifdef __EMSCRIPTEN__
EM_JS(void, wasm_storage_set, (const char *text), {
    try {
        window.localStorage.setItem("pacmath_save", UTF8ToString(text));
    } catch (e) {}
});

EM_JS(int, wasm_storage_get, (char *buf, int max_len), {
    try {
        var s = window.localStorage.getItem("pacmath_save");
        if (!s) return 0;
        var n = lengthBytesUTF8(s);
        if (n + 1 > max_len) return 0;
        stringToUTF8(s, buf, max_len);
        return 1;
    } catch (e) {
        return 0;
    }
});
#endif

#ifndef __GBA__
bool storage_init(void) {
#ifdef __wii__
    g_fat_ready = fatInitDefault();
    return g_fat_ready;
#else
    g_fat_ready = true;
    return true;
#endif
}

bool storage_load(SaveData *out) {
    save_data_default(out);
    if (!g_fat_ready) return false;

#ifdef __wii__
    if (save_data_read_file(SAVE_PATH_SD, out)) {
        return true;
    }
    return save_data_read_file(SAVE_PATH_FALLBACK, out);
#elif defined(__EMSCRIPTEN__)
    char buf[512];
    if (wasm_storage_get(buf, (int)sizeof(buf))) {
        return save_data_parse(buf, out);
    }
    return false;
#else
    return save_data_read_file(SAVE_PATH_FALLBACK, out);
#endif
}

bool storage_save(const SaveData *data) {
    if (!g_fat_ready) return false;

#ifdef __wii__
    if (save_data_write_file(SAVE_PATH_SD, data)) {
        return true;
    }
    return save_data_write_file(SAVE_PATH_FALLBACK, data);
#elif defined(__EMSCRIPTEN__)
    char buf[256];
    int n = save_data_serialize(buf, sizeof(buf), data);
    if (n <= 0 || (size_t)n >= sizeof(buf)) return false;
    wasm_storage_set(buf);
    return true;
#else
    return save_data_write_file(SAVE_PATH_FALLBACK, data);
#endif
}
#endif /* !__GBA__ */
