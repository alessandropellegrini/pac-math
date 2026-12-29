#include "audio.h"
#include <gba_sound.h>
#include <stdbool.h>

static bool g_audio_ready = false;

static void play_ch1(u16 sweep, u16 env_duty, u16 freq_reg) {
    REG_SOUND1CNT_L = sweep;
    REG_SOUND1CNT_H = env_duty;
    REG_SOUND1CNT_X = (u16)(freq_reg | 0xC000u); /* Trigger + timed length */
}

static void play_noise(u16 env, u16 poly) {
    REG_SOUND4CNT_L = env;
    REG_SOUND4CNT_H = (u16)(poly | 0xC000u);
}

void audio_init(void) {
    REG_SOUNDCNT_X = 0x0080u; /* Master PSG enable */
    REG_SOUNDCNT_L = 0xFF77u; /* Max volume L/R, enable ch1-ch4 on L/R */
    REG_SOUNDCNT_H = 0x0002u; /* PSG volume 100% */
    g_audio_ready = true;
}

void audio_play_flags(uint32_t sfx_flags) {
    if (!g_audio_ready || sfx_flags == 0) return;

    /* Highest-priority event plays immediately on PSG channel 1 / noise. */
    if (sfx_flags & (1u << 6)) { /* SFX_DEATH */
        play_ch1(0x007Du, 0xF580u, 0x05F0u);
        play_noise(0xD390u, 0x0056u);
    } else if (sfx_flags & (1u << 3)) { /* SFX_BONUS */
        play_ch1(0x0024u, 0xF280u, 0x0640u);
    } else if (sfx_flags & (1u << 4)) { /* SFX_MALUS */
        play_ch1(0x004Au, 0xE380u, 0x04A0u);
    } else if (sfx_flags & (1u << 5)) { /* SFX_EAT_GHOST */
        play_ch1(0x0013u, 0xE280u, 0x06E0u);
    } else if (sfx_flags & (1u << 7)) { /* SFX_POWER */
        play_ch1(0x0033u, 0xE340u, 0x0580u);
    } else if (sfx_flags & (1u << 2)) { /* SFX_INTRO */
        play_ch1(0x0015u, 0xD380u, 0x05C0u);
    } else if (sfx_flags & (1u << 0)) { /* SFX_WAKA_A */
        play_ch1(0x0012u, 0xA148u, 0x0620u);
    } else if (sfx_flags & (1u << 1)) { /* SFX_WAKA_B */
        play_ch1(0x001Au, 0xA148u, 0x05C0u);
    }
}

void audio_shutdown(void) {
    REG_SOUNDCNT_X = 0x0000u;
    g_audio_ready = false;
}
