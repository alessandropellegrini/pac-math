#include "audio.h"
#include "config.h"
#include <malloc.h>
#include <math.h>
#include <string.h>
#include <gccore.h>
#include <asndlib.h>

#define SAMPLE_RATE 22050
#define TWO_PI 6.28318530718f

typedef struct {
    int16_t *samples;
    s32 size_bytes;
} SoundClip;

enum {
    CLIP_WAKA_A = 0,
    CLIP_WAKA_B,
    CLIP_INTRO,
    CLIP_BONUS,
    CLIP_MALUS,
    CLIP_EAT_GHOST,
    CLIP_DEATH,
    CLIP_POWER,
    CLIP_COUNT
};

static SoundClip g_clips[CLIP_COUNT];
static bool g_audio_ready = false;

static int pad32(int bytes) {
    return (bytes + 31) & ~31;
}

static SoundClip alloc_clip(int num_samples) {
    SoundClip c;
    int raw_bytes = num_samples * (int)sizeof(int16_t);
    int padded = pad32(raw_bytes);
    c.samples = (int16_t *)memalign(32, (size_t)padded);
    c.size_bytes = padded;
    if (c.samples) {
        memset(c.samples, 0, (size_t)padded);
    }
    return c;
}

static void finalize_clip(SoundClip *c) {
    if (c->samples) {
        DCFlushRange(c->samples, (u32)c->size_bytes);
    }
}

static void synth_sweep(SoundClip *c, float f0, float f1, float dur_sec, float amp, bool square) {
    int n = (int)(dur_sec * (float)SAMPLE_RATE);
    *c = alloc_clip(n);
    if (!c->samples) return;
    float phase = 0.0f;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / (float)n;
        float freq = f0 + (f1 - f0) * t;
        phase += TWO_PI * freq / (float)SAMPLE_RATE;
        float s = sinf(phase);
        if (square) s = (s >= 0.0f) ? 0.65f : -0.65f;
        /* Smooth envelope to prevent clicks */
        float env = 1.0f;
        if (t < 0.04f) env = t / 0.04f;
        else if (t > 0.85f) env = (1.0f - t) / 0.15f;
        c->samples[i] = (int16_t)(s * env * amp * 28000.0f);
    }
    finalize_clip(c);
}

static void synth_notes(SoundClip *c, const float *freqs, int count, float note_dur, float amp, bool square) {
    int per_note = (int)(note_dur * (float)SAMPLE_RATE);
    int total = per_note * count;
    *c = alloc_clip(total);
    if (!c->samples) return;
    float phase = 0.0f;
    for (int k = 0; k < count; ++k) {
        float freq = freqs[k];
        for (int i = 0; i < per_note; ++i) {
            int idx = k * per_note + i;
            float lt = (float)i / (float)per_note;
            if (freq <= 1.0f) {
                c->samples[idx] = 0;
                continue;
            }
            phase += TWO_PI * freq / (float)SAMPLE_RATE;
            float s = sinf(phase);
            if (square) s = (s >= 0.0f) ? 0.6f : -0.6f;
            float env = 1.0f;
            if (lt < 0.05f) env = lt / 0.05f;
            else if (lt > 0.80f) env = (1.0f - lt) / 0.20f;
            c->samples[idx] = (int16_t)(s * env * amp * 26000.0f);
        }
    }
    finalize_clip(c);
}

void audio_init(void) {
    ASND_Init();
    ASND_Pause(0);

    synth_sweep(&g_clips[CLIP_WAKA_A], 420.0f, 660.0f, 0.065f, 0.45f, false);
    synth_sweep(&g_clips[CLIP_WAKA_B], 560.0f, 340.0f, 0.065f, 0.45f, false);

    /* Short retro Pac-Man-inspired arcade start melody */
    static const float intro_notes[] = {
        493.88f, 987.77f, 739.99f, 622.25f,
        987.77f, 739.99f, 622.25f, 0.0f,
        523.25f, 1046.50f, 783.99f, 659.25f,
        1046.50f, 783.99f, 659.25f
    };
    synth_notes(&g_clips[CLIP_INTRO], intro_notes,
                (int)(sizeof(intro_notes) / sizeof(intro_notes[0])), 0.105f, 0.50f, true);

    /* Cheerful ascending chime for correct multiplication */
    static const float bonus_notes[] = { 523.25f, 659.25f, 783.99f, 1046.50f };
    synth_notes(&g_clips[CLIP_BONUS], bonus_notes, 4, 0.09f, 0.55f, true);

    /* Low descending buzzer for wrong multiplication */
    static const float malus_notes[] = { 220.0f, 164.81f, 130.81f };
    synth_notes(&g_clips[CLIP_MALUS], malus_notes, 3, 0.13f, 0.55f, true);

    /* Rising chirp for eating a frightened ghost */
    synth_sweep(&g_clips[CLIP_EAT_GHOST], 350.0f, 1280.0f, 0.22f, 0.55f, true);

    /* Classic descending death wobble */
    static const float death_notes[] = {
        784.0f, 740.0f, 698.0f, 659.0f, 622.0f, 587.0f, 523.0f, 440.0f, 349.0f, 261.0f
    };
    synth_notes(&g_clips[CLIP_DEATH], death_notes, 10, 0.085f, 0.55f, false);

    /* Power pellet chime */
    synth_sweep(&g_clips[CLIP_POWER], 280.0f, 920.0f, 0.18f, 0.50f, false);

    g_audio_ready = true;
}

static void play_clip(int clip_id, s32 preferred_voice, s32 volume) {
    if (!g_audio_ready || clip_id < 0 || clip_id >= CLIP_COUNT) return;
    SoundClip *c = &g_clips[clip_id];
    if (!c->samples || c->size_bytes <= 0) return;

    ASND_SetVoice(preferred_voice, VOICE_MONO_16BIT, SAMPLE_RATE, 0,
                  c->samples, c->size_bytes, volume, volume, NULL);
}

void audio_play_flags(uint32_t sfx_flags) {
    if (!g_audio_ready || sfx_flags == 0) return;

    if (sfx_flags & SFX_WAKA_A)    play_clip(CLIP_WAKA_A, 1, 130);
    if (sfx_flags & SFX_WAKA_B)    play_clip(CLIP_WAKA_B, 1, 130);
    if (sfx_flags & SFX_POWER)     play_clip(CLIP_POWER, 2, 180);
    if (sfx_flags & SFX_EAT_GHOST) play_clip(CLIP_EAT_GHOST, 3, 200);
    if (sfx_flags & SFX_BONUS)     play_clip(CLIP_BONUS, 4, 210);
    if (sfx_flags & SFX_MALUS)     play_clip(CLIP_MALUS, 4, 210);
    if (sfx_flags & SFX_INTRO)     play_clip(CLIP_INTRO, 5, 190);
    if (sfx_flags & SFX_DEATH)     play_clip(CLIP_DEATH, 6, 210);
}

void audio_shutdown(void) {
    if (g_audio_ready) {
        ASND_Pause(1);
        ASND_End();
        g_audio_ready = false;
    }
    for (int i = 0; i < CLIP_COUNT; ++i) {
        free(g_clips[i].samples);
        g_clips[i].samples = NULL;
        g_clips[i].size_bytes = 0;
    }
}
