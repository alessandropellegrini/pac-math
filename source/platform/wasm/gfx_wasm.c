#include "gfx.h"
#include "config.h"
#include "maze.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <emscripten.h>

typedef struct {
    uint8_t r, g, b, a;
} Color;

static inline Color rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    Color c = { r, g, b, a };
    return c;
}

static int g_portrait = 0;
static float g_view_w = SCREEN_W;
static float g_view_h = SCREEN_H;
static float g_maze_ox = MAZE_OFFSET_X;
static float g_maze_oy = MAZE_OFFSET_Y;

EM_JS(int, wasm_is_portrait, (void), {
    return (window.innerHeight > window.innerWidth && window.innerWidth <= 768) ? 1 : 0;
});

EM_JS(void, wasm_set_2p_ui, (int is_2p), {
    if (document.body) {
        document.body.classList.toggle("mode-2p", is_2p !== 0);
    }
});

/* 2x HiDPI Canvas 2D backend (logical w x h space, 2x backing store) */
EM_JS(void, wasm_gfx_begin, (int w, int h), {
    var canvas = document.getElementById("canvas");
    if (!canvas) return;
    var bw = w * 2;
    var bh = h * 2;
    if (canvas.width !== bw || canvas.height !== bh) {
        canvas.width = bw;
        canvas.height = bh;
        canvas.style.aspectRatio = w + " / " + h;
    }
    var ctx = window._pacmathCtx;
    if (!ctx) {
        ctx = canvas.getContext("2d");
        window._pacmathCtx = ctx;
    }
    ctx.setTransform(2, 0, 0, 2, 0, 0);
    ctx.shadowBlur = 0;
    ctx.fillStyle = "#04040e";
    ctx.fillRect(0, 0, w, h);
});

EM_JS(void, wasm_gfx_rect, (float x, float y, float w, float h, int r, int g, int b, int a), {
    var ctx = window._pacmathCtx;
    if (!ctx) return;
    ctx.shadowBlur = 0;
    ctx.fillStyle = "rgba(" + r + "," + g + "," + b + "," + (a / 255) + ")";
    ctx.fillRect(x, y, w, h);
});

EM_JS(void, wasm_gfx_round_rect, (float x, float y, float w, float h, float rad,
                                  int fr, int fg, int fb, int fa,
                                  int sr, int sg, int sb, int sa, float lw, int glow), {
    var ctx = window._pacmathCtx;
    if (!ctx) return;
    ctx.beginPath();
    if (ctx.roundRect) {
        ctx.roundRect(x, y, w, h, rad);
    } else {
        ctx.moveTo(x + rad, y);
        ctx.arcTo(x + w, y, x + w, y + h, rad);
        ctx.arcTo(x + w, y + h, x, y + h, rad);
        ctx.arcTo(x, y + h, x, y, rad);
        ctx.arcTo(x, y, x + w, y, rad);
        ctx.closePath();
    }
    if (fa > 0) {
        ctx.shadowBlur = 0;
        ctx.fillStyle = "rgba(" + fr + "," + fg + "," + fb + "," + (fa / 255) + ")";
        ctx.fill();
    }
    if (sa > 0 && lw > 0) {
        ctx.strokeStyle = "rgba(" + sr + "," + sg + "," + sb + "," + (sa / 255) + ")";
        ctx.lineWidth = lw;
        ctx.shadowColor = "rgba(" + sr + "," + sg + "," + sb + ",0.7)";
        ctx.shadowBlur = glow;
        ctx.stroke();
        ctx.shadowBlur = 0;
    }
});

EM_JS(void, wasm_gfx_wall_tile, (float x, float y, float ts, int mask, int flash), {
    var ctx = window._pacmathCtx;
    if (!ctx) return;
    /* Subtle dark navy interior */
    ctx.fillStyle = flash ? "rgba(255,255,255,0.12)" : "rgba(10,16,60,0.65)";
    ctx.fillRect(x, y, ts, ts);

    var n = (mask & 1) !== 0;
    var e = (mask & 2) !== 0;
    var s = (mask & 4) !== 0;
    var w = (mask & 8) !== 0;
    if (n && e && s && w) return;

    var outer = flash ? "#ffffff" : "#2121ff";
    var inner = flash ? "#cfd8ff" : "#5c7cff";

    function drawEdge(x1, y1, x2, y2, col, lw) {
        ctx.strokeStyle = col;
        ctx.lineWidth = lw;
        ctx.lineCap = "round";
        ctx.beginPath();
        ctx.moveTo(x1, y1);
        ctx.lineTo(x2, y2);
        ctx.stroke();
    }

    var pad = 1.4;
    if (!n) {
        drawEdge(x + (w ? 0 : pad), y + pad, x + ts - (e ? 0 : pad), y + pad, outer, 2.0);
        drawEdge(x + (w ? 0 : pad), y + pad, x + ts - (e ? 0 : pad), y + pad, inner, 0.8);
    }
    if (!s) {
        drawEdge(x + (w ? 0 : pad), y + ts - pad, x + ts - (e ? 0 : pad), y + ts - pad, outer, 2.0);
        drawEdge(x + (w ? 0 : pad), y + ts - pad, x + ts - (e ? 0 : pad), y + ts - pad, inner, 0.8);
    }
    if (!w) {
        drawEdge(x + pad, y + (n ? 0 : pad), x + pad, y + ts - (s ? 0 : pad), outer, 2.0);
        drawEdge(x + pad, y + (n ? 0 : pad), x + pad, y + ts - (s ? 0 : pad), inner, 0.8);
    }
    if (!e) {
        drawEdge(x + ts - pad, y + (n ? 0 : pad), x + ts - pad, y + ts - (s ? 0 : pad), outer, 2.0);
        drawEdge(x + ts - pad, y + (n ? 0 : pad), x + ts - pad, y + ts - (s ? 0 : pad), inner, 0.8);
    }
});

EM_JS(void, wasm_gfx_disc, (float cx, float cy, float radius, int r, int g, int b, int a, int glow), {
    var ctx = window._pacmathCtx;
    if (!ctx) return;
    ctx.beginPath();
    ctx.arc(cx, cy, radius, 0, Math.PI * 2);
    ctx.fillStyle = "rgba(" + r + "," + g + "," + b + "," + (a / 255) + ")";
    if (glow > 0) {
        ctx.shadowColor = "rgba(" + r + "," + g + "," + b + ",0.85)";
        ctx.shadowBlur = glow;
    } else {
        ctx.shadowBlur = 0;
    }
    ctx.fill();
    ctx.shadowBlur = 0;
});

EM_JS(void, wasm_gfx_pacman, (float cx, float cy, float radius, float mouth_rad, int dir,
                              int r, int g, int b), {
    var ctx = window._pacmathCtx;
    if (!ctx) return;
    var base = 0;
    if (dir === 1) base = -Math.PI * 0.5;      /* UP */
    else if (dir === 2) base = Math.PI * 0.5;  /* DOWN */
    else if (dir === 3) base = Math.PI;        /* LEFT */

    ctx.save();
    ctx.beginPath();
    if (mouth_rad > 0.02) {
        ctx.moveTo(cx, cy);
        ctx.arc(cx, cy, radius, base + mouth_rad, base + Math.PI * 2 - mouth_rad);
        ctx.closePath();
    } else {
        ctx.arc(cx, cy, radius, 0, Math.PI * 2);
    }
    ctx.fillStyle = "rgb(" + r + "," + g + "," + b + ")";
    ctx.shadowColor = "rgba(" + r + "," + g + "," + b + ",0.55)";
    ctx.shadowBlur = 4;
    ctx.fill();
    ctx.restore();
});

EM_JS(void, wasm_gfx_ghost, (float cx, float cy, float size, int frame,
                             int r, int g, int b, int dir,
                             int frightened, int flash_white, int eaten), {
    var ctx = window._pacmathCtx;
    if (!ctx) return;
    var rad = size * 0.46;
    var top = cy - rad;
    var bot = cy + rad * 1.05;
    var left = cx - rad;
    var right = cx + rad;

    if (!eaten) {
        var fill = frightened
            ? (flash_white ? "#f5f5ff" : "#2121de")
            : ("rgb(" + r + "," + g + "," + b + ")");
        ctx.save();
        ctx.beginPath();
        ctx.arc(cx, top + rad * 0.85, rad, Math.PI, 0, false);
        ctx.lineTo(right, bot);

        /* Smooth classic 3-bump wavy skirt */
        var w = right - left;
        var shift = (frame & 1) ? 0.0 : -0.4;
        var steps = 6;
        for (var i = steps; i >= 0; --i) {
            var tx = left + (w * i) / steps;
            var bump = ((i + (frame & 1)) % 2 === 0) ? 0 : -rad * 0.34;
            ctx.lineTo(tx, bot + bump + shift * 0);
        }
        ctx.closePath();
        ctx.fillStyle = fill;
        ctx.shadowColor = fill;
        ctx.shadowBlur = 4;
        ctx.fill();
        ctx.restore();
    }

    if (frightened && !eaten) {
        var face = flash_white ? "#ff2222" : "#ffb897";
        ctx.fillStyle = face;
        ctx.fillRect(cx - rad * 0.45, cy - rad * 0.25, rad * 0.28, rad * 0.28);
        ctx.fillRect(cx + rad * 0.17, cy - rad * 0.25, rad * 0.28, rad * 0.28);
        ctx.strokeStyle = face;
        ctx.lineWidth = 1.25;
        ctx.beginPath();
        ctx.moveTo(cx - rad * 0.62, cy + rad * 0.32);
        ctx.lineTo(cx - rad * 0.36, cy + rad * 0.14);
        ctx.lineTo(cx - rad * 0.12, cy + rad * 0.32);
        ctx.lineTo(cx + rad * 0.12, cy + rad * 0.14);
        ctx.lineTo(cx + rad * 0.36, cy + rad * 0.32);
        ctx.lineTo(cx + rad * 0.62, cy + rad * 0.14);
        ctx.stroke();
        return;
    }

    var dx = (dir === 3) ? -1 : ((dir === 4) ? 1 : 0);
    var dy = (dir === 1) ? -1 : ((dir === 2) ? 1 : 0);
    var ox = dx * rad * 0.22;
    var oy = dy * rad * 0.22;

    for (var s = -1; s <= 1; s += 2) {
        var ex = cx + s * rad * 0.38 + ox * 0.35;
        var ey = cy - rad * 0.12 + oy * 0.35;
        ctx.beginPath();
        ctx.ellipse(ex, ey, rad * 0.26, rad * 0.31, 0, 0, Math.PI * 2);
        ctx.fillStyle = "#ffffff";
        ctx.fill();

        ctx.beginPath();
        ctx.arc(ex + ox * 0.65, ey + oy * 0.65, rad * 0.14, 0, Math.PI * 2);
        ctx.fillStyle = "#1926ff";
        ctx.fill();
    }
});

EM_JS(void, wasm_gfx_text, (const char *ptr, float x, float y, float px_size,
                            int align_center, int r, int g, int b, int glow), {
    var ctx = window._pacmathCtx;
    if (!ctx) return;
    var text = UTF8ToString(ptr);
    ctx.font = "bold " + px_size + "px ui-monospace, 'SFMono-Regular', Menlo, Consolas, monospace";
    ctx.textAlign = align_center ? "center" : "left";
    ctx.textBaseline = "top";
    ctx.fillStyle = "rgb(" + r + "," + g + "," + b + ")";
    if (glow > 0) {
        ctx.shadowColor = "rgba(" + r + "," + g + "," + b + ",0.75)";
        ctx.shadowBlur = glow;
    } else {
        ctx.shadowBlur = 0;
    }
    ctx.fillText(text, x, y);
    ctx.shadowBlur = 0;
});

static void draw_rect(float x, float y, float w, float h, Color c) {
    wasm_gfx_rect(x, y, w, h, c.r, c.g, c.b, c.a);
}

static void draw_round_box(float x, float y, float w, float h, float rad,
                           Color fill, Color stroke, float lw, int glow) {
    wasm_gfx_round_rect(x, y, w, h, rad,
                        fill.r, fill.g, fill.b, fill.a,
                        stroke.r, stroke.g, stroke.b, stroke.a,
                        lw, glow);
}

static void draw_text(const char *s, float x, float y, float px_size, Color c) {
    wasm_gfx_text(s, x, y, px_size, 0, c.r, c.g, c.b, 0);
}

static void draw_text_glow(const char *s, float x, float y, float px_size, Color c, int glow) {
    wasm_gfx_text(s, x, y, px_size, 0, c.r, c.g, c.b, glow);
}

static void draw_text_centered(const char *s, float cx, float y, float px_size, Color c, int glow) {
    wasm_gfx_text(s, cx, y, px_size, 1, c.r, c.g, c.b, glow);
}

static void draw_maze(const GameState *game) {
    bool flash = (game->state == STATE_LEVEL_CLEAR) && (((int)(game->global_time * 8.0f)) & 1);
    bool power_visible = (((int)(game->global_time * 4.5f)) & 1) == 0;

    for (int r = 0; r < MAZE_ROWS; ++r) {
        for (int c = 0; c < MAZE_COLS; ++c) {
            char ch = maze_get(&game->maze, c, r);
            float x = g_maze_ox + (float)(c * TILE_SIZE);
            float y = g_maze_oy + (float)(r * TILE_SIZE);

            if (ch == TILE_WALL) {
                int m = (int)maze_wall_mask(&game->maze, c, r);
                wasm_gfx_wall_tile(x, y, (float)TILE_SIZE, m, flash ? 1 : 0);
            } else if (ch == TILE_GATE) {
                wasm_gfx_rect(x, y + 4.0f, TILE_SIZE, 2.8f, 255, 184, 255, 255);
            } else if (ch == TILE_PELLET) {
                wasm_gfx_disc(x + TILE_SIZE * 0.5f, y + TILE_SIZE * 0.5f, 1.8f, 255, 198, 165, 255, 0);
            } else if (ch == TILE_POWER && power_visible) {
                wasm_gfx_disc(x + TILE_SIZE * 0.5f, y + TILE_SIZE * 0.5f, 4.1f, 255, 210, 175, 255, 7);
            }
        }
    }
}

static void draw_quiz_choices(const GameState *game) {
    if (!game->quiz.active) return;

    float pulse = 0.5f + 0.5f * sinf(game->global_time * 7.0f);
    Color border_col = rgba(255, (uint8_t)(190 + (int)(65.0f * pulse)), 0, 255);
    Color bg_col = rgba(12, 22, 72, 240);
    Color text_col = rgba(255, 255, 255, 255);

    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        const QuizChoice *ch = &game->quiz.choices[i];
        float cx = g_maze_ox + (float)(ch->col * TILE_SIZE) + TILE_SIZE * 0.5f;
        float cy = g_maze_oy + (float)(ch->row * TILE_SIZE) + TILE_SIZE * 0.5f;

        char buf[16];
        snprintf(buf, sizeof(buf), "%d", ch->value);
        int len = (int)strlen(buf);
        float bw = (len >= 3) ? 28.0f : (len == 2 ? 23.0f : 18.0f);
        float bh = 16.0f;

        draw_round_box(cx - bw * 0.5f, cy - bh * 0.5f, bw, bh, 4.0f, bg_col, border_col, 1.8f, 5);
        draw_text_centered(buf, cx, cy - 5.5f, (len >= 3) ? 10.5f : 12.0f, text_col, 0);
    }
}

static void draw_pacman_entities(const GameState *game) {
    static const Color player_cols[MAX_PLAYERS] = {
        { 255, 232,   0, 255 },
        {  76, 255,  80, 255 }
    };

    for (int i = 0; i < game->num_players; ++i) {
        const PacMan *p = &game->players[i];
        if (!p->active) continue;
        if (game->num_players > 1 && !p->alive) continue;
        if (p->invuln_timer > 0.0f && (((int)(game->global_time * 12.0f)) & 1)) continue;

        float px = g_maze_ox + p->x * TILE_SIZE;
        float py = g_maze_oy + p->y * TILE_SIZE;
        Color col = player_cols[i];

        if (game->state == STATE_DYING && i == 0) {
            float progress = 1.0f - (game->state_timer / DYING_DURATION);
            if (progress < 0.0f) progress = 0.0f;
            if (progress > 1.0f) progress = 1.0f;
            float r = 6.5f * (1.0f - progress * 0.85f);
            if (r > 1.0f) {
                wasm_gfx_pacman(px, py, r, progress * 2.8f, DIR_UP, col.r, col.g, col.b);
            }
            continue;
        }

        if (p->slow_timer > 0.0f) {
            wasm_gfx_disc(px, py, 8.8f, 80, 180, 255, 95, 6);
        }

        float mouth = 0.08f + 0.62f * (0.5f + 0.5f * sinf(p->anim_phase * 1.6f));
        wasm_gfx_pacman(px, py, 6.4f, mouth, (int)p->dir, col.r, col.g, col.b);
    }
}

static void draw_ghosts(const GameState *game) {
    static const Color ghost_cols[4] = {
        { 255,  32,  32, 255 },
        { 255, 184, 255, 255 },
        {   0, 245, 255, 255 },
        { 255, 184,  82, 255 }
    };

    int frame = ((int)(game->global_time * 8.0f)) & 1;
    bool flash_white = (game->fright_timer > 0.0f && game->fright_timer < 2.2f &&
                        (((int)(game->global_time * 10.0f)) & 1));

    for (int i = 0; i < 4; ++i) {
        const Ghost *g = &game->ghosts[i];
        float gx = g_maze_ox + g->x * TILE_SIZE;
        float gy = g_maze_oy + g->y * TILE_SIZE;
        wasm_gfx_ghost(gx, gy, 13.5f, frame,
                       ghost_cols[i].r, ghost_cols[i].g, ghost_cols[i].b, (int)g->dir,
                       (g->mode == GHOST_FRIGHTENED) ? 1 : 0,
                       flash_white ? 1 : 0,
                       (g->mode == GHOST_EATEN) ? 1 : 0);
    }
}

static void draw_hud(const GameState *game) {
    Color white  = rgba(255, 255, 255, 255);
    Color yellow = rgba(255, 224, 0, 255);
    Color lime   = rgba(76, 255, 80, 255);
    Color cyan   = rgba(0, 245, 255, 255);
    Color green  = rgba(80, 255, 120, 255);
    Color red    = rgba(255, 75, 75, 255);
    Color muted  = rgba(170, 178, 215, 255);
    char buf[48];

    float banner_x = 188.0f;
    float banner_w = 264.0f;
    if (game->quiz.active) {
        draw_round_box(banner_x, 30, banner_w, 36, 7.0f, rgba(14, 24, 82, 245), yellow, 2.0f, 8);
        snprintf(buf, sizeof(buf), "%d %c %d = ?",
                 game->quiz.a, math_quiz_op_char(game->quiz.op), game->quiz.b);
        draw_text_centered(buf, SCREEN_W * 0.5f, 36, 20.0f, yellow, 6);
        float frac = game->quiz.timer / QUIZ_TIMEOUT;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        draw_rect(banner_x + 8, 60, (banner_w - 16) * frac, 3, (frac < 0.25f) ? red : cyan);
    } else if (game->quiz.feedback_timer > 0.0f) {
        Color fc = game->quiz.feedback_positive ? green : red;
        draw_round_box(banner_x, 30, banner_w, 36, 7.0f, rgba(20, 12, 34, 245), fc, 2.0f, 8);
        draw_text_centered(game->quiz.feedback_text, SCREEN_W * 0.5f, 40, 16.5f, fc, 4);
    } else {
        draw_text_centered("PAC-MATH", SCREEN_W * 0.5f, 38, 20.0f, yellow, 8);
    }

    if (game->num_players == 1) {
        draw_text("SCORE", 40, 32, 11.5f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->score);
        draw_text(buf, 40, 46, 15.0f, white);

        draw_text("HIGH", 516, 32, 11.5f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->high_score);
        draw_text(buf, 504, 46, 15.0f, white);

        draw_text("MODE", 40, 98, 11.0f, muted);
        draw_text_glow(math_quiz_mode_label(game->table_mode), 40, 114, 13.0f, yellow, 3);

        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "OK:  %d", game->correct_count);
            draw_text(buf, 40, 154, 12.5f, green);
            snprintf(buf, sizeof(buf), "ERR: %d", game->wrong_count);
            draw_text(buf, 40, 174, 12.5f, red);
        }

        if (game->fright_timer > 0.0f) {
            draw_text_glow("BONUS!", 494, 98, 14.0f, green, 5);
            draw_text("EAT GHOSTS", 494, 118, 11.0f, cyan);
            float frac = game->fright_timer / FRIGHT_DURATION;
            draw_round_box(494, 138, 98, 8, 4.0f, rgba(25, 35, 55, 255), rgba(0, 0, 0, 0), 0, 0);
            draw_round_box(494, 138, 98 * frac, 8, 4.0f, green, rgba(0, 0, 0, 0), 0, 0);
        }
        if (game->malus_timer > 0.0f) {
            bool blink = (((int)(game->global_time * 8.0f)) & 1) == 0;
            draw_text_glow("MALUS!", 494, 174, 14.0f, blink ? red : yellow, 5);
            draw_text("FAST GHOSTS", 494, 194, 11.0f, red);
            float frac = game->malus_timer / MALUS_DURATION;
            draw_round_box(494, 214, 98, 8, 4.0f, rgba(50, 16, 16, 255), rgba(0, 0, 0, 0), 0, 0);
            draw_round_box(494, 214, 98 * frac, 8, 4.0f, red, rgba(0, 0, 0, 0), 0, 0);
        }

        for (int i = 0; i < game->lives - 1; ++i) {
            wasm_gfx_pacman(176.0f + (float)i * 20.0f, 432.0f, 6.2f, 0.55f, DIR_LEFT, 255, 232, 0);
        }
        snprintf(buf, sizeof(buf), "LVL %d", game->level);
        draw_text_centered(buf, SCREEN_W * 0.5f, 425, 13.5f, white, 0);
        draw_text("WEB", 424, 426, 12.0f, muted);
    } else {
        const PacMan *p1 = &game->players[0];
        const PacMan *p2 = &game->players[1];

        draw_text("HIGH", 40, 32, 11.0f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->high_score);
        draw_text(buf, 40, 46, 13.0f, white);

        draw_text("MODE", 494, 32, 11.0f, muted);
        draw_text(math_quiz_mode_label(game->table_mode), 494, 46, 12.0f, yellow);

        draw_text_glow("P1", 40, 96, 16.0f, yellow, 4);
        snprintf(buf, sizeof(buf), "%06d", p1->score);
        draw_text(buf, 40, 118, 14.0f, white);
        for (int i = 0; i < p1->lives; ++i) {
            wasm_gfx_pacman(48.0f + (float)i * 18.0f, 146.0f, 5.8f, 0.55f, DIR_LEFT, 255, 232, 0);
        }
        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "OK:  %d", p1->correct_count);
            draw_text(buf, 40, 166, 11.5f, green);
            snprintf(buf, sizeof(buf), "ERR: %d", p1->wrong_count);
            draw_text(buf, 40, 184, 11.5f, red);
        }
        if (p1->slow_timer > 0.0f) {
            draw_text_glow("SLOW!", 40, 218, 13.0f, cyan, 4);
            float frac = p1->slow_timer / PLAYER_SLOW_DURATION;
            draw_round_box(40, 236, 96, 7, 3.5f, rgba(20, 40, 60, 255), rgba(0, 0, 0, 0), 0, 0);
            draw_round_box(40, 236, 96 * frac, 7, 3.5f, cyan, rgba(0, 0, 0, 0), 0, 0);
        }

        draw_text_glow("P2", 494, 96, 16.0f, lime, 4);
        snprintf(buf, sizeof(buf), "%06d", p2->score);
        draw_text(buf, 494, 118, 14.0f, white);
        for (int i = 0; i < p2->lives; ++i) {
            wasm_gfx_pacman(502.0f + (float)i * 18.0f, 146.0f, 5.8f, 0.55f, DIR_LEFT, 76, 255, 80);
        }
        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "OK:  %d", p2->correct_count);
            draw_text(buf, 494, 166, 11.5f, green);
            snprintf(buf, sizeof(buf), "ERR: %d", p2->wrong_count);
            draw_text(buf, 494, 184, 11.5f, red);
        }
        if (p2->slow_timer > 0.0f) {
            draw_text_glow("SLOW!", 494, 218, 13.0f, cyan, 4);
            float frac = p2->slow_timer / PLAYER_SLOW_DURATION;
            draw_round_box(494, 236, 96, 7, 3.5f, rgba(20, 40, 60, 255), rgba(0, 0, 0, 0), 0, 0);
            draw_round_box(494, 236, 96 * frac, 7, 3.5f, cyan, rgba(0, 0, 0, 0), 0, 0);
        }

        if (game->fright_timer > 0.0f) {
            float frac = game->fright_timer / FRIGHT_DURATION;
            draw_text_glow("BONUS!", 40, 270, 12.5f, green, 4);
            draw_round_box(40, 288, 96, 6, 3.0f, rgba(30, 30, 50, 255), rgba(0, 0, 0, 0), 0, 0);
            draw_round_box(40, 288, 96 * frac, 6, 3.0f, green, rgba(0, 0, 0, 0), 0, 0);
        }

        draw_text("P1: ARROWS", 110, 426, 11.5f, yellow);
        snprintf(buf, sizeof(buf), "LVL %d", game->level);
        draw_text_centered(buf, SCREEN_W * 0.5f, 425, 13.5f, white, 0);
        draw_text("P2: WASD", 404, 426, 11.5f, lime);
    }
}

static void draw_title_screen(const GameState *game) {
    Color yellow = rgba(255, 224, 0, 255);
    Color lime   = rgba(76, 255, 80, 255);
    Color white  = rgba(255, 255, 255, 255);
    Color cyan   = rgba(0, 245, 255, 255);
    Color green  = rgba(80, 255, 120, 255);
    Color red    = rgba(255, 75, 75, 255);
    Color muted  = rgba(170, 178, 215, 255);

    draw_round_box(44, 34, SCREEN_W - 88, SCREEN_H - 68, 12.0f,
                   rgba(6, 10, 28, 255), rgba(33, 33, 255, 255), 3.0f, 12);
    draw_round_box(52, 42, SCREEN_W - 104, SCREEN_H - 84, 8.0f,
                   rgba(0, 0, 0, 0), rgba(92, 124, 255, 200), 1.4f, 0);

    draw_text_centered("PAC-MATH", SCREEN_W * 0.5f, 56, 36.0f, yellow, 12);
    draw_text_centered("MULTIPLICATION ARCADE", SCREEN_W * 0.5f, 99, 13.5f, cyan, 4);

    int frame = ((int)(game->global_time * 6.0f)) & 1;
    float mouth = 0.14f + 0.52f * (0.5f + 0.5f * sinf(game->global_time * 10.0f));
    if (game->num_players == 2) {
        wasm_gfx_pacman(184, 148, 11.5f, mouth, DIR_RIGHT, yellow.r, yellow.g, yellow.b);
        wasm_gfx_pacman(216, 148, 11.5f, mouth, DIR_RIGHT, lime.r, lime.g, lime.b);
    } else {
        wasm_gfx_pacman(202, 148, 11.5f, mouth, DIR_RIGHT, yellow.r, yellow.g, yellow.b);
    }
    wasm_gfx_ghost(278, 148, 22.0f, frame, 255,  32,  32, DIR_LEFT, 0, 0, 0);
    wasm_gfx_ghost(326, 148, 22.0f, frame, 255, 184, 255, DIR_LEFT, 0, 0, 0);
    wasm_gfx_ghost(374, 148, 22.0f, frame,   0, 245, 255, DIR_LEFT, 0, 0, 0);
    wasm_gfx_ghost(422, 148, 22.0f, frame, 255, 184,  82, DIR_LEFT, 0, 0, 0);

    bool sel_players = (game->title_row == 0);
    draw_round_box(170, 182, 300, 38, 8.0f,
                   rgba(16, 26, 78, 255),
                   sel_players ? yellow : rgba(90, 100, 150, 200),
                   sel_players ? 2.4f : 1.4f,
                   sel_players ? 8 : 0);
    draw_text_centered((game->num_players == 2) ? "<  2 PLAYERS  >" : "<  1 PLAYER  >",
                       SCREEN_W * 0.5f, 192, 17.5f, sel_players ? yellow : white, 0);

    bool sel_tables = (game->title_row == 1);
    draw_round_box(170, 232, 300, 38, 8.0f,
                   rgba(16, 26, 78, 255),
                   sel_tables ? yellow : rgba(90, 100, 150, 200),
                   sel_tables ? 2.4f : 1.4f,
                   sel_tables ? 8 : 0);
    char sel[40];
    snprintf(sel, sizeof(sel), "<  %s  >", math_quiz_mode_label(game->table_mode));
    draw_text_centered(sel, SCREEN_W * 0.5f, 242, 17.5f, sel_tables ? yellow : white, 0);

    if (game->table_mode == TABLE_MODE_NO_MATH) {
        if (game->no_math_games_left > 0) {
            char msg[48];
            snprintf(msg, sizeof(msg), "NO MATH (%d %s LEFT)",
                     game->no_math_games_left,
                     (game->no_math_games_left == 1) ? "GAME" : "GAMES");
            draw_text_centered(msg, SCREEN_W * 0.5f, 296, 13.5f, cyan, 3);
        } else {
            draw_text_centered("LOCKED! PLAY MATH TO UNLOCK", SCREEN_W * 0.5f, 286, 13.0f, red, 3);
            draw_text_centered("PRESS ENTER FOR ALL 2-10", SCREEN_W * 0.5f, 308, 12.5f, yellow, 0);
        }
    } else if (game->num_players == 2) {
        draw_text_centered("RIGHT: +500 AND EDIBLE GHOSTS", SCREEN_W * 0.5f, 286, 12.5f, green, 0);
        draw_text_centered("WRONG: -200 AND SLOWS ONLY YOU", SCREEN_W * 0.5f, 308, 12.5f, red, 0);
    } else {
        draw_text_centered("CORRECT: +500 AND EDIBLE GHOSTS", SCREEN_W * 0.5f, 286, 12.5f, green, 0);
        draw_text_centered("WRONG:   -200 AND FAST GHOSTS", SCREEN_W * 0.5f, 308, 12.5f, red, 0);
    }

    if (game->high_score > 0) {
        char hbuf[40];
        snprintf(hbuf, sizeof(hbuf), "HIGH SCORE: %06d", game->high_score);
        draw_text_centered(hbuf, SCREEN_W * 0.5f, 333, 13.0f, cyan, 3);
    }

    if ((((int)(game->global_time * 3.0f)) & 1) == 0) {
        draw_text_centered("PRESS ENTER TO START", SCREEN_W * 0.5f, 362, 16.5f, white, 5);
    }

    draw_text_centered("P1: ARROWS  |  P2: WASD  |  P: PAUSE", SCREEN_W * 0.5f, 404, 11.5f, muted, 0);
}

static void draw_hud_portrait(const GameState *game) {
    Color white  = rgba(255, 255, 255, 255);
    Color yellow = rgba(255, 224, 0, 255);
    Color lime   = rgba(76, 255, 80, 255);
    Color cyan   = rgba(0, 245, 255, 255);
    Color green  = rgba(80, 255, 120, 255);
    Color red    = rgba(255, 75, 75, 255);
    Color muted  = rgba(170, 178, 215, 255);
    char buf[48];

    /* Top row (y = 6..34) */
    if (game->num_players == 1) {
        draw_text("SCORE", 14, 6, 9.5f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->score);
        draw_text(buf, 14, 18, 13.0f, white);

        draw_text_centered(math_quiz_mode_label(game->table_mode), 180, 6, 10.0f, yellow, 2);
        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "OK:%d ERR:%d", game->correct_count, game->wrong_count);
            draw_text_centered(buf, 180, 20, 10.0f, green, 0);
        }

        draw_text("HIGH", 286, 6, 9.5f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->high_score);
        draw_text(buf, 286, 18, 13.0f, white);
    } else {
        const PacMan *p1 = &game->players[0];
        const PacMan *p2 = &game->players[1];

        draw_text_glow("P1", 14, 6, 11.0f, yellow, 3);
        for (int i = 0; i < p1->lives; ++i) {
            wasm_gfx_pacman(44.0f + (float)i * 13.0f, 12.0f, 4.4f, 0.55f, DIR_LEFT, 255, 232, 0);
        }
        snprintf(buf, sizeof(buf), "%06d", p1->score);
        draw_text(buf, 14, 20, 12.0f, white);

        draw_text_centered(math_quiz_mode_label(game->table_mode), 180, 6, 9.5f, yellow, 2);

        draw_text_glow("P2", 244, 6, 11.0f, lime, 3);
        for (int i = 0; i < p2->lives; ++i) {
            wasm_gfx_pacman(274.0f + (float)i * 13.0f, 12.0f, 4.4f, 0.55f, DIR_LEFT, 76, 255, 80);
        }
        snprintf(buf, sizeof(buf), "%06d", p2->score);
        draw_text(buf, 244, 20, 12.0f, white);
    }

    /* Quiz / feedback / title banner (x = 48, y = 40, w = 264, h = 34) */
    float banner_x = 48.0f;
    float banner_w = 264.0f;
    if (game->quiz.active) {
        draw_round_box(banner_x, 40, banner_w, 34, 7.0f, rgba(14, 24, 82, 245), yellow, 2.0f, 7);
        snprintf(buf, sizeof(buf), "%d %c %d = ?",
                 game->quiz.a, math_quiz_op_char(game->quiz.op), game->quiz.b);
        draw_text_centered(buf, 180.0f, 45, 18.0f, yellow, 5);
        float frac = game->quiz.timer / QUIZ_TIMEOUT;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        draw_rect(banner_x + 8, 68, (banner_w - 16) * frac, 3, (frac < 0.25f) ? red : cyan);
    } else if (game->quiz.feedback_timer > 0.0f) {
        Color fc = game->quiz.feedback_positive ? green : red;
        draw_round_box(banner_x, 40, banner_w, 34, 7.0f, rgba(20, 12, 34, 245), fc, 2.0f, 7);
        draw_text_centered(game->quiz.feedback_text, 180.0f, 49, 15.0f, fc, 4);
    } else {
        draw_text_centered("PAC-MATH", 180.0f, 47, 18.0f, yellow, 7);
    }

    /* Thin full-maze-width status bar above maze (y = 80, h = 5) */
    if (game->fright_timer > 0.0f) {
        float frac = game->fright_timer / FRIGHT_DURATION;
        if (frac > 1.0f) frac = 1.0f;
        draw_round_box(g_maze_ox, 80, MAZE_PIXEL_W, 5, 2.5f, rgba(25, 35, 55, 255), rgba(0, 0, 0, 0), 0, 0);
        draw_round_box(g_maze_ox, 80, MAZE_PIXEL_W * frac, 5, 2.5f, green, rgba(0, 0, 0, 0), 0, 0);
    } else if (game->malus_timer > 0.0f) {
        float frac = game->malus_timer / MALUS_DURATION;
        if (frac > 1.0f) frac = 1.0f;
        draw_round_box(g_maze_ox, 80, MAZE_PIXEL_W, 5, 2.5f, rgba(50, 16, 16, 255), rgba(0, 0, 0, 0), 0, 0);
        draw_round_box(g_maze_ox, 80, MAZE_PIXEL_W * frac, 5, 2.5f, red, rgba(0, 0, 0, 0), 0, 0);
    }

    /* Bottom row (y = 440..468) */
    if (game->num_players == 1) {
        for (int i = 0; i < game->lives - 1; ++i) {
            wasm_gfx_pacman(34.0f + (float)i * 18.0f, 454.0f, 6.0f, 0.55f, DIR_LEFT, 255, 232, 0);
        }
        snprintf(buf, sizeof(buf), "LVL %d", game->level);
        draw_text_centered(buf, 180.0f, 448, 12.5f, white, 0);

        if (game->fright_timer > 0.0f) {
            draw_text_glow("BONUS!", 276, 448, 11.5f, green, 4);
        } else if (game->malus_timer > 0.0f) {
            bool blink = (((int)(game->global_time * 8.0f)) & 1) == 0;
            draw_text_glow("MALUS!", 276, 448, 11.5f, blink ? red : yellow, 4);
        } else {
            draw_text("WEB", 302, 449, 11.5f, muted);
        }
    } else {
        const PacMan *p1 = &game->players[0];
        const PacMan *p2 = &game->players[1];
        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "P1 OK:%d E:%d", p1->correct_count, p1->wrong_count);
            draw_text(buf, 26, 449, 10.0f, yellow);
            snprintf(buf, sizeof(buf), "P2 OK:%d E:%d", p2->correct_count, p2->wrong_count);
            draw_text(buf, 248, 449, 10.0f, lime);
        }
        snprintf(buf, sizeof(buf), "LVL %d", game->level);
        draw_text_centered(buf, 180.0f, 448, 12.0f, white, 0);
    }
}

static void draw_title_screen_portrait(const GameState *game) {
    Color yellow = rgba(255, 224, 0, 255);
    Color lime   = rgba(76, 255, 80, 255);
    Color white  = rgba(255, 255, 255, 255);
    Color cyan   = rgba(0, 245, 255, 255);
    Color green  = rgba(80, 255, 120, 255);
    Color red    = rgba(255, 75, 75, 255);
    Color muted  = rgba(170, 178, 215, 255);

    draw_round_box(14, 14, 332, 452, 12.0f,
                   rgba(6, 10, 28, 255), rgba(33, 33, 255, 255), 3.0f, 10);
    draw_round_box(20, 20, 320, 440, 8.0f,
                   rgba(0, 0, 0, 0), rgba(92, 124, 255, 200), 1.4f, 0);

    draw_text_centered("PAC-MATH", 180.0f, 36, 32.0f, yellow, 10);
    draw_text_centered("MULTIPLICATION ARCADE", 180.0f, 76, 12.0f, cyan, 4);

    int frame = ((int)(game->global_time * 6.0f)) & 1;
    float mouth = 0.14f + 0.52f * (0.5f + 0.5f * sinf(game->global_time * 10.0f));
    if (game->num_players == 2) {
        wasm_gfx_pacman(74, 122, 10.5f, mouth, DIR_RIGHT, yellow.r, yellow.g, yellow.b);
        wasm_gfx_pacman(102, 122, 10.5f, mouth, DIR_RIGHT, lime.r, lime.g, lime.b);
    } else {
        wasm_gfx_pacman(88, 122, 10.5f, mouth, DIR_RIGHT, yellow.r, yellow.g, yellow.b);
    }
    wasm_gfx_ghost(148, 122, 20.0f, frame, 255,  32,  32, DIR_LEFT, 0, 0, 0);
    wasm_gfx_ghost(190, 122, 20.0f, frame, 255, 184, 255, DIR_LEFT, 0, 0, 0);
    wasm_gfx_ghost(232, 122, 20.0f, frame,   0, 245, 255, DIR_LEFT, 0, 0, 0);
    wasm_gfx_ghost(274, 122, 20.0f, frame, 255, 184,  82, DIR_LEFT, 0, 0, 0);

    bool sel_players = (game->title_row == 0);
    draw_round_box(40, 162, 280, 38, 8.0f,
                   rgba(16, 26, 78, 255),
                   sel_players ? yellow : rgba(90, 100, 150, 200),
                   sel_players ? 2.4f : 1.4f,
                   sel_players ? 8 : 0);
    draw_text_centered((game->num_players == 2) ? "<  2 PLAYERS  >" : "<  1 PLAYER  >",
                       180.0f, 172, 16.5f, sel_players ? yellow : white, 0);

    bool sel_tables = (game->title_row == 1);
    draw_round_box(40, 212, 280, 38, 8.0f,
                   rgba(16, 26, 78, 255),
                   sel_tables ? yellow : rgba(90, 100, 150, 200),
                   sel_tables ? 2.4f : 1.4f,
                   sel_tables ? 8 : 0);
    char sel[40];
    snprintf(sel, sizeof(sel), "<  %s  >", math_quiz_mode_label(game->table_mode));
    draw_text_centered(sel, 180.0f, 222, 16.5f, sel_tables ? yellow : white, 0);

    if (game->table_mode == TABLE_MODE_NO_MATH) {
        if (game->no_math_games_left > 0) {
            char msg[48];
            snprintf(msg, sizeof(msg), "NO MATH (%d %s LEFT)",
                     game->no_math_games_left,
                     (game->no_math_games_left == 1) ? "GAME" : "GAMES");
            draw_text_centered(msg, 180.0f, 276, 12.0f, cyan, 3);
        } else {
            draw_text_centered("LOCKED! PLAY MATH TO UNLOCK", 180.0f, 268, 11.5f, red, 3);
            draw_text_centered("TAP START FOR ALL 2-10", 180.0f, 290, 11.5f, yellow, 0);
        }
    } else if (game->num_players == 2) {
        draw_text_centered("RIGHT: +500 & EDIBLE GHOSTS", 180.0f, 268, 11.5f, green, 0);
        draw_text_centered("WRONG: -200 & SLOWS ONLY YOU", 180.0f, 290, 11.5f, red, 0);
    } else {
        draw_text_centered("CORRECT: +500 & EDIBLE GHOSTS", 180.0f, 268, 11.5f, green, 0);
        draw_text_centered("WRONG:   -200 & FAST GHOSTS", 180.0f, 290, 11.5f, red, 0);
    }

    if (game->high_score > 0) {
        char hbuf[40];
        snprintf(hbuf, sizeof(hbuf), "HIGH SCORE: %06d", game->high_score);
        draw_text_centered(hbuf, 180.0f, 322, 12.5f, cyan, 3);
    }

    if ((((int)(game->global_time * 3.0f)) & 1) == 0) {
        draw_text_centered("TAP OR START TO PLAY", 180.0f, 362, 14.5f, white, 5);
    }

    draw_text_centered("SWIPE OR USE D-PAD", 180.0f, 414, 11.0f, muted, 0);
}

void gfx_init(void) {
    g_portrait = wasm_is_portrait();
    g_view_w = g_portrait ? 360.0f : (float)SCREEN_W;
    g_view_h = (float)SCREEN_H;
    g_maze_ox = g_portrait ? ((360.0f - MAZE_PIXEL_W) * 0.5f) : (float)MAZE_OFFSET_X;
    g_maze_oy = g_portrait ? 90.0f : (float)MAZE_OFFSET_Y;
    wasm_gfx_begin((int)g_view_w, (int)g_view_h);
}

void gfx_render(const GameState *game, const MultiInput *input) {
    (void)input;
    static int last_2p = -1;
    int is_2p = (game->num_players == 2) ? 1 : 0;
    if (is_2p != last_2p) {
        last_2p = is_2p;
        wasm_set_2p_ui(is_2p);
    }
    g_portrait = wasm_is_portrait();
    g_view_w = g_portrait ? 360.0f : (float)SCREEN_W;
    g_view_h = (float)SCREEN_H;
    g_maze_ox = g_portrait ? ((360.0f - MAZE_PIXEL_W) * 0.5f) : (float)MAZE_OFFSET_X;
    g_maze_oy = g_portrait ? 90.0f : (float)MAZE_OFFSET_Y;
    wasm_gfx_begin((int)g_view_w, (int)g_view_h);

    float cx = g_view_w * 0.5f;

    if (game->state == STATE_TITLE) {
        if (g_portrait) draw_title_screen_portrait(game);
        else draw_title_screen(game);
    } else {
        draw_maze(game);
        draw_quiz_choices(game);
        draw_pacman_entities(game);
        draw_ghosts(game);
        if (g_portrait) draw_hud_portrait(game);
        else draw_hud(game);

        if (game->state == STATE_READY) {
            draw_text_centered("READY!", cx, g_maze_oy + 17 * TILE_SIZE + 0.5f,
                               13.5f, rgba(255, 228, 0, 255), 5);
        } else if (game->state == STATE_PAUSED) {
            draw_round_box(cx - 100.0f, 210, 200, 60, 10.0f,
                           rgba(4, 8, 28, 238), rgba(255, 224, 0, 255), 2.5f, 10);
            draw_text_centered("PAUSED", cx, 228, 22.0f, rgba(255, 224, 0, 255), 6);
        } else if (game->state == STATE_GAME_OVER) {
            const char *prompt = (game->table_mode == TABLE_MODE_NO_MATH &&
                                  game->no_math_games_left <= 0)
                ? "START: MATH GAME"
                : (g_portrait ? "TAP OR START" : "PRESS ENTER");
            if (game->num_players == 2) {
                int s1 = game->players[0].score;
                int s2 = game->players[1].score;
                const char *title = (s1 > s2) ? "P1 WINS!" : ((s2 > s1) ? "P2 WINS!" : "TIE GAME!");
                Color tc = (s1 > s2) ? rgba(255, 224, 0, 255)
                         : ((s2 > s1) ? rgba(76, 255, 80, 255) : rgba(0, 245, 255, 255));
                char sbuf[40];
                snprintf(sbuf, sizeof(sbuf), "P1: %06d   P2: %06d", s1, s2);
                float bw = g_portrait ? 288.0f : 304.0f;

                draw_round_box(cx - bw * 0.5f, 186, bw, 110, 10.0f, rgba(4, 8, 28, 242), tc, 2.5f, 10);
                draw_text_centered(title, cx, 204, 22.0f, tc, 6);
                draw_text_centered(sbuf, cx, 240, 13.5f, rgba(255, 255, 255, 255), 0);
                draw_text_centered(prompt, cx, 266, 12.5f, rgba(180, 190, 220, 255), 0);
            } else {
                float bw = g_portrait ? 240.0f : 260.0f;
                draw_round_box(cx - bw * 0.5f, 194, bw, 92, 10.0f,
                               rgba(4, 8, 28, 242), rgba(255, 75, 75, 255), 2.5f, 10);
                draw_text_centered("GAME OVER", cx, 212, 22.0f, rgba(255, 75, 75, 255), 6);
                draw_text_centered(prompt, cx, 250, 13.5f, rgba(255, 255, 255, 255), 0);
            }
        }
    }
}
