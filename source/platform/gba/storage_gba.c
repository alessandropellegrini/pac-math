#include "storage.h"
#include <stdint.h>
#include <stddef.h>

/* Signature string scanned by GBA emulators and flashcarts to enable SRAM. */
volatile const char g_sram_id[] __attribute__((used, aligned(4))) = "SRAM_V113";

#define GBA_SRAM ((volatile uint8_t *)0x0E000000)
#define GBA_SAVE_MAGIC 0x504D5448u /* "PMTH" */

typedef struct {
    uint32_t magic;
    SaveData data;
    uint32_t checksum;
} GbaSaveRecord;

static uint32_t calc_checksum(const SaveData *d) {
    uint32_t sum = 0x13579BDFu;
    const uint8_t *bytes = (const uint8_t *)d;
    for (size_t i = 0; i < sizeof(*d); ++i) {
        sum = (sum << 5) - sum + bytes[i];
    }
    return sum;
}

bool storage_init(void) {
    volatile char c = g_sram_id[0];
    return c == 'S';
}

bool storage_load(SaveData *out) {
    if (!out) return false;
    GbaSaveRecord rec;
    uint8_t *dst = (uint8_t *)&rec;
    for (size_t i = 0; i < sizeof(rec); ++i) {
        dst[i] = GBA_SRAM[i];
    }
    if (rec.magic != GBA_SAVE_MAGIC) {
        return false;
    }
    if (rec.checksum != calc_checksum(&rec.data)) {
        return false;
    }
    if (rec.data.high_score < 0 ||
        rec.data.no_math_games_left < 0 ||
        rec.data.no_math_games_left > NO_MATH_MAX_GAMES) {
        return false;
    }
    *out = rec.data;
    return true;
}

bool storage_save(const SaveData *data) {
    if (!data) return false;
    GbaSaveRecord rec;
    rec.magic = GBA_SAVE_MAGIC;
    rec.data = *data;
    rec.checksum = calc_checksum(&rec.data);
    const uint8_t *src = (const uint8_t *)&rec;
    for (size_t i = 0; i < sizeof(rec); ++i) {
        GBA_SRAM[i] = src[i];
    }
    return true;
}
