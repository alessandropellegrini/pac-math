#include "audio.h"
#include "config.h"
#include <emscripten.h>

EM_JS(void, wasm_audio_play_sweep, (double f0, double f1, double dur, double amp, int square), {
    try {
        var ctx = window._pacmathAudioCtx;
        if (!ctx) {
            var AC = window.AudioContext || window.webkitAudioContext;
            if (!AC) return;
            ctx = new AC();
            window._pacmathAudioCtx = ctx;
        }
        if (ctx.state === "suspended") ctx.resume();

        var now = ctx.currentTime;
        var osc = ctx.createOscillator();
        var gain = ctx.createGain();
        osc.type = square ? "square" : "sine";
        osc.frequency.setValueAtTime(f0, now);
        osc.frequency.linearRampToValueAtTime(f1, now + dur);

        gain.gain.setValueAtTime(0.001, now);
        gain.gain.linearRampToValueAtTime(amp * 0.25, now + dur * 0.08);
        gain.gain.setValueAtTime(amp * 0.25, now + dur * 0.80);
        gain.gain.linearRampToValueAtTime(0.001, now + dur);

        osc.connect(gain);
        gain.connect(ctx.destination);
        osc.start(now);
        osc.stop(now + dur + 0.01);
    } catch (e) {}
});

EM_JS(void, wasm_audio_play_seq, (int kind), {
    try {
        var ctx = window._pacmathAudioCtx;
        if (!ctx) {
            var AC = window.AudioContext || window.webkitAudioContext;
            if (!AC) return;
            ctx = new AC();
            window._pacmathAudioCtx = ctx;
        }
        if (ctx.state === "suspended") ctx.resume();

        var freqs = [];
        var noteDur = 0.09;
        var square = true;
        var amp = 0.20;

        if (kind === 1) {
            /* INTRO */
            freqs = [493.88, 987.77, 739.99, 622.25, 987.77, 739.99, 622.25, 0,
                     523.25, 1046.50, 783.99, 659.25, 1046.50, 783.99, 659.25];
            noteDur = 0.105;
        } else if (kind === 2) {
            /* BONUS */
            freqs = [523.25, 659.25, 783.99, 1046.50];
            noteDur = 0.09;
        } else if (kind === 3) {
            /* MALUS */
            freqs = [220.0, 164.81, 130.81];
            noteDur = 0.13;
        } else if (kind === 4) {
            /* DEATH */
            freqs = [784, 740, 698, 659, 622, 587, 523, 440, 349, 261];
            noteDur = 0.085;
            square = false;
        } else {
            return;
        }

        var now = ctx.currentTime;
        for (var i = 0; i < freqs.length; ++i) {
            var f = freqs[i];
            if (f <= 1.0) continue;
            var t0 = now + i * noteDur;
            var osc = ctx.createOscillator();
            var gain = ctx.createGain();
            osc.type = square ? "square" : "sine";
            osc.frequency.setValueAtTime(f, t0);
            gain.gain.setValueAtTime(0.001, t0);
            gain.gain.linearRampToValueAtTime(amp, t0 + 0.008);
            gain.gain.setValueAtTime(amp, t0 + noteDur * 0.78);
            gain.gain.linearRampToValueAtTime(0.001, t0 + noteDur);
            osc.connect(gain);
            gain.connect(ctx.destination);
            osc.start(t0);
            osc.stop(t0 + noteDur + 0.005);
        }
    } catch (e) {}
});

void audio_init(void) {
    /* Web Audio context initializes lazily on first user gesture */
}

void audio_play_flags(uint32_t sfx_flags) {
    if (sfx_flags == 0) return;

    if (sfx_flags & SFX_WAKA_A)    wasm_audio_play_sweep(420.0, 660.0, 0.065, 0.45, 0);
    if (sfx_flags & SFX_WAKA_B)    wasm_audio_play_sweep(560.0, 340.0, 0.065, 0.45, 0);
    if (sfx_flags & SFX_POWER)     wasm_audio_play_sweep(280.0, 920.0, 0.18,  0.50, 0);
    if (sfx_flags & SFX_EAT_GHOST) wasm_audio_play_sweep(350.0, 1280.0, 0.22, 0.55, 1);
    if (sfx_flags & SFX_INTRO)     wasm_audio_play_seq(1);
    if (sfx_flags & SFX_BONUS)     wasm_audio_play_seq(2);
    if (sfx_flags & SFX_MALUS)     wasm_audio_play_seq(3);
    if (sfx_flags & SFX_DEATH)     wasm_audio_play_seq(4);
}

void audio_shutdown(void) {
    /* Nothing to free */
}
