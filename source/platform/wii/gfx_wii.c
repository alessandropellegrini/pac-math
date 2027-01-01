#include "gfx.h"
#include "config.h"
#include "maze.h"
#include "font8x8.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <math.h>
#include <gccore.h>

#define DEFAULT_FIFO_SIZE (256 * 1024)
#define ATLAS_SIZE 256

/* Atlas layout (256x256 RGBA8) */
#define WHITE_X 0
#define WHITE_Y 0
#define WHITE_W 8
#define WHITE_H 8

/* Sprites sit on row y = 16, each 16x16 */
#define SPR_Y 16
#define SPR_PAC_CLOSED 0
#define SPR_PAC_HALF   16
#define SPR_PAC_WIDE   32
#define SPR_GHOST_A    48
#define SPR_GHOST_B    64
#define SPR_DISC       80   /* solid circle for pellets/energizers */

/* Bitmap 8x8 font starts at y = 40, 16 chars per row */
#define FONT_Y 40

typedef struct {
    u8 r, g, b, a;
} Color;

static inline Color rgba(u8 r, u8 g, u8 b, u8 a) {
    Color c = { r, g, b, a };
    return c;
}

static void *g_frameBuffer[2] = { NULL, NULL };
static u32 g_fb = 0;
static GXRModeObj *g_rmode = NULL;
static u8 *g_atlas_swizzled = NULL;
static GXTexObj g_tex_obj;

static void atlas_put(u8 *linear, int x, int y, u8 r, u8 g, u8 b, u8 a) {
    if (x < 0 || x >= ATLAS_SIZE || y < 0 || y >= ATLAS_SIZE) return;
    int idx = (y * ATLAS_SIZE + x) * 4;
    linear[idx + 0] = r;
    linear[idx + 1] = g;
    linear[idx + 2] = b;
    linear[idx + 3] = a;
}

static void build_swizzled_atlas(void) {
    u8 *linear = (u8 *)calloc(ATLAS_SIZE * ATLAS_SIZE * 4, 1);
    if (!linear) return;

    /* Solid white 8x8 swatch for flat colored quads */
    for (int y = WHITE_Y; y < WHITE_Y + WHITE_H; ++y) {
        for (int x = WHITE_X; x < WHITE_X + WHITE_W; ++x) {
            atlas_put(linear, x, y, 255, 255, 255, 255);
        }
    }

    /* Pac-Man 16x16 white silhouettes (tinted yellow at draw time), facing RIGHT */
    for (int frame = 0; frame < 3; ++frame) {
        int ox = frame * 16;
        float half_angle = (frame == 0) ? 0.0f : (frame == 1 ? 0.42f : 0.78f);
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                float dx = ((float)x + 0.5f) - 8.0f;
                float dy = ((float)y + 0.5f) - 8.0f;
                float dist = sqrtf(dx * dx + dy * dy);
                if (dist <= 7.2f) {
                    float ang = fabsf(atan2f(dy, dx));
                    if (half_angle <= 0.01f || ang >= half_angle) {
                        atlas_put(linear, ox + x, SPR_Y + y, 255, 255, 255, 255);
                    }
                }
            }
        }
    }

    /* Ghost body 16x16 white silhouettes (2 wavy skirt frames), tinted by ghost color */
    for (int frame = 0; frame < 2; ++frame) {
        int ox = SPR_GHOST_A + frame * 16;
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool solid = false;
                if (x >= 1 && x <= 14) {
                    if (y < 8) {
                        float dx = ((float)x + 0.5f) - 8.0f;
                        float dy = ((float)y + 0.5f) - 8.0f;
                        solid = (dx * dx + dy * dy <= 49.0f);
                    } else if (y < 13) {
                        solid = true;
                    } else if (y < 15) {
                        int phase = (x - 1 + frame * 2) % 4;
                        if (y == 13 && phase != 1) solid = true;
                        if (y == 14 && (phase == 0 || phase == 3)) solid = true;
                    }
                }
                if (solid) {
                    atlas_put(linear, ox + x, SPR_Y + y, 255, 255, 255, 255);
                }
            }
        }
    }

    /* Solid crisp disc for pellets / power pellets */
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            float dx = ((float)x + 0.5f) - 8.0f;
            float dy = ((float)y + 0.5f) - 8.0f;
            if (dx * dx + dy * dy <= 52.0f) {
                atlas_put(linear, SPR_DISC + x, SPR_Y + y, 255, 255, 255, 255);
            }
        }
    }

    /* Crisp 8x8 bitmap font (ASCII 32..95), 16 chars per row */
    for (int i = 0; i < 64; ++i) {
        int gx = (i % 16) * FONT_CELL;
        int gy = FONT_Y + (i / 16) * FONT_CELL;
        for (int r = 0; r < 8; ++r) {
            u8 bits = FONT_8X8[i][r];
            for (int c = 0; c < 8; ++c) {
                if (bits & (0x80u >> c)) {
                    atlas_put(linear, gx + c, gy + r, 255, 255, 255, 255);
                }
            }
        }
    }

    /* Swizzle linear RGBA8 into Wii GX_TF_RGBA8 4x4 tiles */
    g_atlas_swizzled = (u8 *)memalign(32, ATLAS_SIZE * ATLAS_SIZE * 4);
    if (g_atlas_swizzled) {
        u8 *dst = g_atlas_swizzled;
        for (int by = 0; by < ATLAS_SIZE; by += 4) {
            for (int bx = 0; bx < ATLAS_SIZE; bx += 4) {
                /* First 32 bytes: AR pairs */
                for (int ty = 0; ty < 4; ++ty) {
                    for (int tx = 0; tx < 4; ++tx) {
                        int idx = ((by + ty) * ATLAS_SIZE + (bx + tx)) * 4;
                        *dst++ = linear[idx + 3]; /* A */
                        *dst++ = linear[idx + 0]; /* R */
                    }
                }
                /* Next 32 bytes: GB pairs */
                for (int ty = 0; ty < 4; ++ty) {
                    for (int tx = 0; tx < 4; ++tx) {
                        int idx = ((by + ty) * ATLAS_SIZE + (bx + tx)) * 4;
                        *dst++ = linear[idx + 1]; /* G */
                        *dst++ = linear[idx + 2]; /* B */
                    }
                }
            }
        }
        DCFlushRange(g_atlas_swizzled, ATLAS_SIZE * ATLAS_SIZE * 4);
    }

    free(linear);
}

void gfx_init(void) {
    VIDEO_Init();
    g_rmode = VIDEO_GetPreferredMode(NULL);

    g_frameBuffer[0] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(g_rmode));
    g_frameBuffer[1] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(g_rmode));
    g_fb = 0;

    VIDEO_Configure(g_rmode);
    VIDEO_SetNextFramebuffer(g_frameBuffer[g_fb]);
    VIDEO_SetBlack(false);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (g_rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
    g_fb ^= 1;

    void *gp_fifo = memalign(32, DEFAULT_FIFO_SIZE);
    memset(gp_fifo, 0, DEFAULT_FIFO_SIZE);
    GX_Init(gp_fifo, DEFAULT_FIFO_SIZE);

    GXColor bg = { 0, 0, 0, 255 };
    GX_SetCopyClear(bg, 0x00ffffff);

    GX_SetViewport(0, 0, g_rmode->fbWidth, g_rmode->efbHeight, 0, 1);
    f32 yscale = GX_GetYScaleFactor(g_rmode->efbHeight, g_rmode->xfbHeight);
    u32 xfbHeight = GX_SetDispCopyYScale(yscale);
    GX_SetScissor(0, 0, g_rmode->fbWidth, g_rmode->efbHeight);
    GX_SetDispCopySrc(0, 0, g_rmode->fbWidth, g_rmode->efbHeight);
    GX_SetDispCopyDst(g_rmode->fbWidth, xfbHeight);
    GX_SetCopyFilter(g_rmode->aa, g_rmode->sample_pattern, GX_TRUE, g_rmode->vfilter);
    GX_SetFieldMode(g_rmode->field_rendering,
                    (g_rmode->viHeight == 2 * g_rmode->xfbHeight) ? GX_ENABLE : GX_DISABLE);

    if (g_rmode->aa) GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
    else             GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    GX_SetCullMode(GX_CULL_NONE);
    GX_SetZMode(GX_FALSE, GX_LEQUAL, GX_TRUE);
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GX_SetAlphaUpdate(GX_TRUE);
    GX_SetColorUpdate(GX_TRUE);
    GX_CopyDisp(g_frameBuffer[g_fb], GX_TRUE);
    GX_SetDispCopyGamma(GX_GM_1_0);

    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);

    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

    GX_SetNumChans(1);
    GX_SetNumTexGens(1);
    GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);

    build_swizzled_atlas();
    GX_InvalidateTexAll();
    GX_InitTexObj(&g_tex_obj, g_atlas_swizzled, ATLAS_SIZE, ATLAS_SIZE,
                  GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjFilterMode(&g_tex_obj, GX_NEAR, GX_NEAR);
    GX_LoadTexObj(&g_tex_obj, GX_TEXMAP0);

    Mtx44 ortho;
    guOrtho(ortho, 0, SCREEN_H, 0, SCREEN_W, 0, 300);
    GX_LoadProjectionMtx(ortho, GX_ORTHOGRAPHIC);
}

static void draw_quad_uv(float x, float y, float w, float h,
                         float u0, float v0, float u1, float v1, Color c) {
    GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
    GX_Position2f32(x, y);         GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(u0, v0);
    GX_Position2f32(x + w, y);     GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(u1, v0);
    GX_Position2f32(x + w, y + h); GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(u1, v1);
    GX_Position2f32(x, y + h);     GX_Color4u8(c.r, c.g, c.b, c.a); GX_TexCoord2f32(u0, v1);
    GX_End();
}

static void draw_rect(float x, float y, float w, float h, Color c) {
    float u0 = (float)(WHITE_X + 2) / ATLAS_SIZE;
    float v0 = (float)(WHITE_Y + 2) / ATLAS_SIZE;
    float u1 = (float)(WHITE_X + 6) / ATLAS_SIZE;
    float v1 = (float)(WHITE_Y + 6) / ATLAS_SIZE;
    draw_quad_uv(x, y, w, h, u0, v0, u1, v1, c);
}

static void draw_rect_outline(float x, float y, float w, float h, float t, Color c) {
    draw_rect(x, y, w, t, c);
    draw_rect(x, y + h - t, w, t, c);
    draw_rect(x, y, t, h, c);
    draw_rect(x + w - t, y, t, h, c);
}

static void draw_sprite_rot(float cx, float cy, float size, int sx, int sy, int sw, int sh,
                            Dir dir, Color c) {
    float u0 = (float)sx / ATLAS_SIZE;
    float v0 = (float)sy / ATLAS_SIZE;
    float u1 = (float)(sx + sw) / ATLAS_SIZE;
    float v1 = (float)(sy + sh) / ATLAS_SIZE;
    float hs = size * 0.5f;

    float tu[4] = { u0, u1, u1, u0 };
    float tv[4] = { v0, v0, v1, v1 };

    /* Rotate UV mapping so RIGHT-facing sprite faces 'dir' */
    int rot = 0;
    if (dir == DIR_DOWN) rot = 3;
    else if (dir == DIR_LEFT) rot = 2;
    else if (dir == DIR_UP) rot = 1;

    float px[4] = { cx - hs, cx + hs, cx + hs, cx - hs };
    float py[4] = { cy - hs, cy - hs, cy + hs, cy + hs };

    GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
    for (int i = 0; i < 4; ++i) {
        int ti = (i + rot) & 3;
        GX_Position2f32(px[i], py[i]);
        GX_Color4u8(c.r, c.g, c.b, c.a);
        GX_TexCoord2f32(tu[ti], tv[ti]);
    }
    GX_End();
}

static void draw_disc(float cx, float cy, float diameter, Color c) {
    float u0 = (float)SPR_DISC / ATLAS_SIZE;
    float v0 = (float)SPR_Y / ATLAS_SIZE;
    float u1 = (float)(SPR_DISC + 16) / ATLAS_SIZE;
    float v1 = (float)(SPR_Y + 16) / ATLAS_SIZE;
    draw_quad_uv(cx - diameter * 0.5f, cy - diameter * 0.5f, diameter, diameter, u0, v0, u1, v1, c);
}

static void draw_char(char ch, float x, float y, float scale, Color c) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch < FONT_FIRST_CHAR || ch > FONT_LAST_CHAR) return;
    int idx = ch - FONT_FIRST_CHAR;
    int gx = (idx % 16) * FONT_CELL;
    int gy = FONT_Y + (idx / 16) * FONT_CELL;
    float u0 = (float)gx / ATLAS_SIZE;
    float v0 = (float)gy / ATLAS_SIZE;
    float u1 = (float)(gx + FONT_CELL) / ATLAS_SIZE;
    float v1 = (float)(gy + FONT_CELL) / ATLAS_SIZE;
    draw_quad_uv(x, y, FONT_CELL * scale, FONT_CELL * scale, u0, v0, u1, v1, c);
}

static void draw_text(const char *s, float x, float y, float scale, Color c) {
    float cx = x;
    while (*s) {
        draw_char(*s, cx, y, scale, c);
        cx += 8.0f * scale;
        ++s;
    }
}

static void draw_text_centered(const char *s, float center_x, float y, float scale, Color c) {
    int len = (int)strlen(s);
    float w = (float)len * 8.0f * scale;
    draw_text(s, center_x - w * 0.5f, y, scale, c);
}

static void draw_ghost_sprite(float cx, float cy, float size, int frame,
                              Color body_col, Dir dir, bool frightened, bool flash_white, bool eaten) {
    Color sclera = rgba(255, 255, 255, 255);
    Color pupil = rgba(33, 33, 255, 255);

    if (!eaten) {
        Color bc = body_col;
        if (frightened) {
            bc = flash_white ? rgba(245, 245, 255, 255) : rgba(33, 33, 222, 255);
        }
        int sx = (frame & 1) ? SPR_GHOST_B : SPR_GHOST_A;
        draw_sprite_rot(cx, cy, size, sx, SPR_Y, 16, 16, DIR_RIGHT, bc);
    }

    if (frightened && !eaten) {
        /* Frightened arcade eyes & wavy mouth */
        Color face = flash_white ? rgba(255, 0, 0, 255) : rgba(255, 184, 151, 255);
        draw_rect(cx - 3.5f, cy - 2.5f, 2.2f, 2.2f, face);
        draw_rect(cx + 1.3f, cy - 2.5f, 2.2f, 2.2f, face);
        draw_rect(cx - 4.5f, cy + 2.5f, 2.0f, 1.4f, face);
        draw_rect(cx - 2.0f, cy + 1.3f, 2.0f, 1.4f, face);
        draw_rect(cx + 0.5f, cy + 2.5f, 2.0f, 1.4f, face);
        draw_rect(cx + 3.0f, cy + 1.3f, 2.0f, 1.4f, face);
        return;
    }

    /* Classic directional eyes */
    float ox = (float)dir_dx(dir) * 1.4f;
    float oy = (float)dir_dy(dir) * 1.4f;
    float es = size * 0.24f;
    float ps = size * 0.13f;

    draw_disc(cx - size * 0.18f + ox * 0.4f, cy - size * 0.10f + oy * 0.4f, es, sclera);
    draw_disc(cx + size * 0.18f + ox * 0.4f, cy - size * 0.10f + oy * 0.4f, es, sclera);

    draw_disc(cx - size * 0.18f + ox, cy - size * 0.10f + oy, ps, pupil);
    draw_disc(cx + size * 0.18f + ox, cy - size * 0.10f + oy, ps, pupil);
}

static void draw_maze(const GameState *game) {
    bool flash = (game->state == STATE_LEVEL_CLEAR) && (((int)(game->global_time * 8.0f)) & 1);
    Color wall_col = flash ? rgba(255, 255, 255, 255) : rgba(33, 33, 222, 255);
    Color wall_hi  = flash ? rgba(220, 220, 255, 255) : rgba(66, 92, 255, 255);
    Color wall_in  = rgba(0, 0, 18, 255);
    Color gate_col = rgba(255, 184, 255, 255);
    Color pellet_col = rgba(255, 184, 151, 255);

    bool power_visible = (((int)(game->global_time * 4.5f)) & 1) == 0;

    for (int r = 0; r < MAZE_ROWS; ++r) {
        for (int c = 0; c < MAZE_COLS; ++c) {
            char ch = maze_get(&game->maze, c, r);
            float x = (float)(MAZE_OFFSET_X + c * TILE_SIZE);
            float y = (float)(MAZE_OFFSET_Y + r * TILE_SIZE);

            if (ch == TILE_WALL) {
                unsigned int m = maze_wall_mask(&game->maze, c, r);
                /* Dark recessed interior with crisp neon double-edge borders */
                draw_rect(x, y, TILE_SIZE, TILE_SIZE, wall_in);
                float t = 2.2f;
                if (!(m & WALL_N)) {
                    draw_rect(x, y, TILE_SIZE, t, wall_col);
                    draw_rect(x, y + 0.5f, TILE_SIZE, 1.0f, wall_hi);
                }
                if (!(m & WALL_S)) {
                    draw_rect(x, y + TILE_SIZE - t, TILE_SIZE, t, wall_col);
                    draw_rect(x, y + TILE_SIZE - 1.5f, TILE_SIZE, 1.0f, wall_hi);
                }
                if (!(m & WALL_W)) {
                    draw_rect(x, y, t, TILE_SIZE, wall_col);
                    draw_rect(x + 0.5f, y, 1.0f, TILE_SIZE, wall_hi);
                }
                if (!(m & WALL_E)) {
                    draw_rect(x + TILE_SIZE - t, y, t, TILE_SIZE, wall_col);
                    draw_rect(x + TILE_SIZE - 1.5f, y, 1.0f, TILE_SIZE, wall_hi);
                }
            } else if (ch == TILE_GATE) {
                draw_rect(x, y + 4.0f, TILE_SIZE, 2.8f, gate_col);
            } else if (ch == TILE_PELLET) {
                draw_disc(x + TILE_SIZE * 0.5f, y + TILE_SIZE * 0.5f, 3.2f, pellet_col);
            } else if (ch == TILE_POWER && power_visible) {
                draw_disc(x + TILE_SIZE * 0.5f, y + TILE_SIZE * 0.5f, 7.6f, pellet_col);
            }
        }
    }
}

static void draw_quiz_choices(const GameState *game) {
    if (!game->quiz.active) return;

    float pulse = 0.5f + 0.5f * sinf(game->global_time * 7.0f);
    Color border_col = rgba(255, (u8)(190 + (int)(65.0f * pulse)), 0, 255);
    Color bg_col = rgba(12, 22, 68, 240);
    Color text_col = rgba(255, 255, 255, 255);

    for (int i = 0; i < QUIZ_CHOICES; ++i) {
        const QuizChoice *ch = &game->quiz.choices[i];
        float cx = (float)(MAZE_OFFSET_X + ch->col * TILE_SIZE) + TILE_SIZE * 0.5f;
        float cy = (float)(MAZE_OFFSET_Y + ch->row * TILE_SIZE) + TILE_SIZE * 0.5f;

        char buf[16];
        snprintf(buf, sizeof(buf), "%d", ch->value);
        int len = (int)strlen(buf);
        float scale = (len >= 3) ? 1.15f : 1.45f;
        float tw = (float)len * 8.0f * scale;
        float bw = tw + 8.0f;
        float bh = 16.0f;

        float bx = cx - bw * 0.5f;
        float by = cy - bh * 0.5f;

        draw_rect(bx, by, bw, bh, bg_col);
        draw_rect_outline(bx, by, bw, bh, 2.0f, border_col);
        draw_text(buf, cx - tw * 0.5f, cy - 4.0f * scale, scale, text_col);
    }
}

static const char *ctrl_mode_label(const InputState *input) {
    if (input->using_nunchuk) return "NUNCHUK";
    if (input->using_classic) return "CLASSIC";
    if (input->using_gc)      return "GC PAD";
    return input->using_sideways ? "SIDEWAYS" : "VERTICAL";
}

static void draw_pacman_entities(const GameState *game) {
    static const Color player_cols[MAX_PLAYERS] = {
        { 255, 255,   0, 255 }, /* P1: Classic Yellow */
        {  76, 255,  80, 255 }  /* P2: Bright Lime-Green */
    };

    for (int i = 0; i < game->num_players; ++i) {
        const PacMan *p = &game->players[i];
        if (!p->active) continue;

        /* Skip dead player in 2P mode while waiting for respawn */
        if (game->num_players > 1 && !p->alive) continue;

        /* Blink while invulnerable after respawning */
        if (p->invuln_timer > 0.0f && (((int)(game->global_time * 12.0f)) & 1)) {
            continue;
        }

        float px = (float)MAZE_OFFSET_X + p->x * TILE_SIZE;
        float py = (float)MAZE_OFFSET_Y + p->y * TILE_SIZE;
        Color col = player_cols[i];

        if (game->state == STATE_DYING && i == 0) {
            float progress = 1.0f - (game->state_timer / DYING_DURATION);
            if (progress < 0.0f) progress = 0.0f;
            if (progress > 1.0f) progress = 1.0f;
            float size = 13.5f * (1.0f - progress * 0.88f);
            if (size > 1.5f) {
                int spr = (progress < 0.4f) ? SPR_PAC_HALF : SPR_PAC_WIDE;
                draw_sprite_rot(px, py, size, spr, SPR_Y, 16, 16, DIR_UP, col);
            }
            continue;
        }

        if (p->slow_timer > 0.0f) {
            /* Subtle pulsing ring underneath slowed player */
            draw_disc(px, py, 16.5f, rgba(80, 180, 255, 110));
        }

        int phase = ((int)p->anim_phase) % 4;
        int spr = SPR_PAC_CLOSED;
        if (phase == 1 || phase == 3) spr = SPR_PAC_HALF;
        else if (phase == 2) spr = SPR_PAC_WIDE;

        draw_sprite_rot(px, py, 14.0f, spr, SPR_Y, 16, 16, p->dir, col);
    }
}

static void draw_ghosts(const GameState *game) {
    static const Color ghost_cols[4] = {
        { 255,   0,   0, 255 }, /* Blinky */
        { 255, 184, 255, 255 }, /* Pinky */
        {   0, 255, 255, 255 }, /* Inky */
        { 255, 184,  82, 255 }  /* Clyde */
    };

    int frame = ((int)(game->global_time * 8.0f)) & 1;
    bool flash_white = (game->fright_timer > 0.0f && game->fright_timer < 2.2f &&
                        (((int)(game->global_time * 10.0f)) & 1));

    for (int i = 0; i < 4; ++i) {
        const Ghost *g = &game->ghosts[i];
        float gx = (float)MAZE_OFFSET_X + g->x * TILE_SIZE;
        float gy = (float)MAZE_OFFSET_Y + g->y * TILE_SIZE;
        bool fright = (g->mode == GHOST_FRIGHTENED);
        bool eaten = (g->mode == GHOST_EATEN);
        draw_ghost_sprite(gx, gy, 14.0f, frame, ghost_cols[i], g->dir, fright, flash_white, eaten);
    }
}

static void draw_hud(const GameState *game, const MultiInput *input) {
    Color white  = rgba(255, 255, 255, 255);
    Color yellow = rgba(255, 224, 0, 255);
    Color lime   = rgba(76, 255, 80, 255);
    Color cyan   = rgba(0, 255, 255, 255);
    Color green  = rgba(80, 255, 120, 255);
    Color red    = rgba(255, 70, 70, 255);
    Color muted  = rgba(170, 170, 200, 255);

    char buf[48];

    /* Top Center: Multiplication Banner or Bonus/Malus Feedback */
    float banner_x = 188.0f;
    float banner_w = 264.0f;
    if (game->quiz.active) {
        draw_rect(banner_x, 32, banner_w, 34, rgba(16, 26, 84, 255));
        draw_rect_outline(banner_x, 32, banner_w, 34, 2.0f, yellow);
        snprintf(buf, sizeof(buf), "%d %c %d = ?",
                 game->quiz.a, math_quiz_op_char(game->quiz.op), game->quiz.b);
        draw_text_centered(buf, SCREEN_W * 0.5f, 39, 2.2f, yellow);

        float frac = game->quiz.timer / QUIZ_TIMEOUT;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        draw_rect(banner_x + 4, 62, (banner_w - 8) * frac, 3, (frac < 0.25f) ? red : cyan);
    } else if (game->quiz.feedback_timer > 0.0f) {
        Color fc = game->quiz.feedback_positive ? green : red;
        draw_rect(banner_x, 32, banner_w, 34, rgba(20, 12, 32, 255));
        draw_rect_outline(banner_x, 32, banner_w, 34, 2.0f, fc);
        draw_text_centered(game->quiz.feedback_text, SCREEN_W * 0.5f, 41, 1.7f, fc);
    } else {
        draw_text_centered("PAC-MATH", SCREEN_W * 0.5f, 40, 2.0f, yellow);
    }

    if (game->num_players == 1) {
        /* Top Left: Score */
        draw_text("SCORE", 40, 34, 1.3f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->score);
        draw_text(buf, 40, 48, 1.5f, white);

        /* Top Right: High Score */
        draw_text("HIGH", 516, 34, 1.3f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->high_score);
        draw_text(buf, 504, 48, 1.5f, white);

        /* Left margin: Table mode & Quiz score */
        draw_text("MODE", 40, 100, 1.2f, muted);
        draw_text(math_quiz_mode_label(game->table_mode), 40, 116, 1.25f, yellow);

        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "OK:%d", game->correct_count);
            draw_text(buf, 40, 156, 1.3f, green);
            snprintf(buf, sizeof(buf), "ERR:%d", game->wrong_count);
            draw_text(buf, 40, 176, 1.3f, red);
        }

        /* Right margin: Active Bonus / Malus timers */
        if (game->fright_timer > 0.0f) {
            draw_text("BONUS!", 494, 100, 1.5f, green);
            draw_text("EAT", 494, 120, 1.2f, cyan);
            draw_text("GHOSTS", 494, 136, 1.2f, cyan);
            float frac = game->fright_timer / FRIGHT_DURATION;
            draw_rect(494, 154, 96, 8, rgba(30, 30, 50, 255));
            draw_rect(494, 154, 96 * frac, 8, green);
        }
        if (game->malus_timer > 0.0f) {
            bool blink = (((int)(game->global_time * 8.0f)) & 1) == 0;
            Color mc = blink ? red : yellow;
            draw_text("MALUS!", 494, 188, 1.5f, mc);
            draw_text("FAST", 494, 208, 1.2f, red);
            draw_text("GHOSTS", 494, 224, 1.2f, red);
            float frac = game->malus_timer / MALUS_DURATION;
            draw_rect(494, 242, 96, 8, rgba(50, 16, 16, 255));
            draw_rect(494, 242, 96 * frac, 8, red);
        }

        /* Bottom HUD: Lives, Level, Controller Mode */
        for (int i = 0; i < game->lives - 1; ++i) {
            draw_sprite_rot(176.0f + (float)i * 20.0f, 432.0f, 13.5f,
                            SPR_PAC_HALF, SPR_Y, 16, 16, DIR_LEFT, yellow);
        }
        snprintf(buf, sizeof(buf), "LVL %d", game->level);
        draw_text_centered(buf, SCREEN_W * 0.5f, 425, 1.5f, white);
        draw_text(ctrl_mode_label(&input->p[0]), 404, 426, 1.25f, muted);
    } else {
        /* 2-Player HUD */
        const PacMan *p1 = &game->players[0];
        const PacMan *p2 = &game->players[1];

        /* Top corners: High score label + table mode */
        draw_text("HIGH", 40, 34, 1.15f, cyan);
        snprintf(buf, sizeof(buf), "%06d", game->high_score);
        draw_text(buf, 40, 48, 1.25f, white);

        draw_text("MODE", 494, 34, 1.15f, muted);
        draw_text(math_quiz_mode_label(game->table_mode), 494, 48, 1.15f, yellow);

        /* Left margin: Player 1 */
        draw_text("P1", 40, 96, 1.8f, yellow);
        snprintf(buf, sizeof(buf), "%06d", p1->score);
        draw_text(buf, 40, 118, 1.45f, white);
        for (int i = 0; i < p1->lives; ++i) {
            draw_sprite_rot(48.0f + (float)i * 19.0f, 146.0f, 13.0f,
                            SPR_PAC_HALF, SPR_Y, 16, 16, DIR_LEFT, yellow);
        }
        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "OK:%d", p1->correct_count);
            draw_text(buf, 40, 168, 1.2f, green);
            snprintf(buf, sizeof(buf), "ERR:%d", p1->wrong_count);
            draw_text(buf, 40, 186, 1.2f, red);
        }
        if (p1->slow_timer > 0.0f) {
            draw_text("SLOW!", 40, 222, 1.4f, cyan);
            float frac = p1->slow_timer / PLAYER_SLOW_DURATION;
            draw_rect(40, 240, 96, 8, rgba(20, 40, 60, 255));
            draw_rect(40, 240, 96 * frac, 8, cyan);
        }

        /* Right margin: Player 2 */
        draw_text("P2", 494, 96, 1.8f, lime);
        snprintf(buf, sizeof(buf), "%06d", p2->score);
        draw_text(buf, 494, 118, 1.45f, white);
        for (int i = 0; i < p2->lives; ++i) {
            draw_sprite_rot(502.0f + (float)i * 19.0f, 146.0f, 13.0f,
                            SPR_PAC_HALF, SPR_Y, 16, 16, DIR_LEFT, lime);
        }
        if (game->table_mode != TABLE_MODE_NO_MATH) {
            snprintf(buf, sizeof(buf), "OK:%d", p2->correct_count);
            draw_text(buf, 494, 168, 1.2f, green);
            snprintf(buf, sizeof(buf), "ERR:%d", p2->wrong_count);
            draw_text(buf, 494, 186, 1.2f, red);
        }
        if (p2->slow_timer > 0.0f) {
            draw_text("SLOW!", 494, 222, 1.4f, cyan);
            float frac = p2->slow_timer / PLAYER_SLOW_DURATION;
            draw_rect(494, 240, 96, 8, rgba(20, 40, 60, 255));
            draw_rect(494, 240, 96 * frac, 8, cyan);
        }

        if (game->fright_timer > 0.0f) {
            float frac = game->fright_timer / FRIGHT_DURATION;
            draw_text("BONUS!", 40, 274, 1.25f, green);
            draw_rect(40, 290, 96, 6, rgba(30, 30, 50, 255));
            draw_rect(40, 290, 96 * frac, 6, green);
        }

        /* Bottom HUD: P1 ctrl, Level, P2 ctrl */
        snprintf(buf, sizeof(buf), "P1:%s", ctrl_mode_label(&input->p[0]));
        draw_text(buf, 110, 426, 1.15f, yellow);
        snprintf(buf, sizeof(buf), "LVL %d", game->level);
        draw_text_centered(buf, SCREEN_W * 0.5f, 425, 1.45f, white);
        snprintf(buf, sizeof(buf), "P2:%s", ctrl_mode_label(&input->p[1]));
        draw_text(buf, 404, 426, 1.15f, lime);
    }
}

static void draw_title_screen(const GameState *game, const MultiInput *input) {
    Color yellow = rgba(255, 224, 0, 255);
    Color lime   = rgba(76, 255, 80, 255);
    Color white  = rgba(255, 255, 255, 255);
    Color cyan   = rgba(0, 255, 255, 255);
    Color blue   = rgba(33, 33, 222, 255);
    Color green  = rgba(80, 255, 120, 255);
    Color red    = rgba(255, 70, 70, 255);
    Color muted  = rgba(175, 175, 205, 255);

    /* Arcade cabinet frame (inside TV overscan safe area) */
    draw_rect_outline(44, 36, SCREEN_W - 88, SCREEN_H - 72, 4.0f, blue);
    draw_rect_outline(52, 44, SCREEN_W - 104, SCREEN_H - 88, 2.0f, rgba(66, 92, 255, 255));

    /* Title */
    draw_text_centered("PAC-MATH", SCREEN_W * 0.5f, 58, 3.6f, yellow);
    draw_text_centered("MULTIPLICATION ARCADE", SCREEN_W * 0.5f, 100, 1.45f, cyan);

    /* Animated ghost parade */
    int frame = ((int)(game->global_time * 6.0f)) & 1;
    int pac_spr = frame ? SPR_PAC_WIDE : SPR_PAC_HALF;
    if (game->num_players == 2) {
        draw_sprite_rot(182, 148, 24, pac_spr, SPR_Y, 16, 16, DIR_RIGHT, yellow);
        draw_sprite_rot(216, 148, 24, pac_spr, SPR_Y, 16, 16, DIR_RIGHT, lime);
    } else {
        draw_sprite_rot(200, 148, 24, pac_spr, SPR_Y, 16, 16, DIR_RIGHT, yellow);
    }
    draw_ghost_sprite(276, 148, 24, frame, rgba(255, 0, 0, 255), DIR_LEFT, false, false, false);
    draw_ghost_sprite(324, 148, 24, frame, rgba(255, 184, 255, 255), DIR_LEFT, false, false, false);
    draw_ghost_sprite(372, 148, 24, frame, rgba(0, 255, 255, 255), DIR_LEFT, false, false, false);
    draw_ghost_sprite(420, 148, 24, frame, rgba(255, 184, 82, 255), DIR_LEFT, false, false, false);

    /* Row 0: Players selector */
    bool sel_players = (game->title_row == 0);
    draw_rect(170, 182, 300, 38, rgba(16, 24, 72, 255));
    draw_rect_outline(170, 182, 300, 38, sel_players ? 3.0f : 1.5f, sel_players ? yellow : muted);
    const char *plabel = (game->num_players == 2) ? "<  2 PLAYERS  >" : "<  1 PLAYER  >";
    draw_text_centered(plabel, SCREEN_W * 0.5f, 193, 1.85f, sel_players ? yellow : white);

    /* Row 1: Tables selector */
    bool sel_tables = (game->title_row == 1);
    draw_rect(170, 232, 300, 38, rgba(16, 24, 72, 255));
    draw_rect_outline(170, 232, 300, 38, sel_tables ? 3.0f : 1.5f, sel_tables ? yellow : muted);
    char sel[40];
    snprintf(sel, sizeof(sel), "<  %s  >", math_quiz_mode_label(game->table_mode));
    draw_text_centered(sel, SCREEN_W * 0.5f, 243, 1.85f, sel_tables ? yellow : white);

    /* Quick rules */
    if (game->table_mode == TABLE_MODE_NO_MATH) {
        if (game->no_math_games_left > 0) {
            char msg[48];
            snprintf(msg, sizeof(msg), "NO MATH (%d %s LEFT)",
                     game->no_math_games_left,
                     (game->no_math_games_left == 1) ? "GAME" : "GAMES");
            draw_text_centered(msg, SCREEN_W * 0.5f, 298, 1.35f, cyan);
        } else {
            draw_text_centered("LOCKED! PLAY MATH TO UNLOCK", SCREEN_W * 0.5f, 288, 1.25f, red);
            draw_text_centered("PRESS A/2 FOR ALL 2-10", SCREEN_W * 0.5f, 310, 1.25f, yellow);
        }
    } else if (game->num_players == 2) {
        draw_text_centered("RIGHT: +500 AND EDIBLE GHOSTS", SCREEN_W * 0.5f, 288, 1.25f, green);
        draw_text_centered("WRONG: -200 AND SLOWS ONLY YOU", SCREEN_W * 0.5f, 310, 1.25f, red);
    } else {
        draw_text_centered("CORRECT: +500 AND EDIBLE GHOSTS", SCREEN_W * 0.5f, 288, 1.25f, green);
        draw_text_centered("WRONG:   -200 AND FAST GHOSTS", SCREEN_W * 0.5f, 310, 1.25f, red);
    }

    /* Persisted high score */
    if (game->high_score > 0) {
        char hbuf[40];
        snprintf(hbuf, sizeof(hbuf), "HIGH SCORE: %06d", game->high_score);
        draw_text_centered(hbuf, SCREEN_W * 0.5f, 333, 1.3f, cyan);
    }

    /* Blinking start prompt */
    if ((((int)(game->global_time * 3.0f)) & 1) == 0) {
        draw_text_centered("PRESS A OR 2 TO START", SCREEN_W * 0.5f, 360, 1.75f, white);
    }

    const char *hint = input->p[0].using_nunchuk
        ? "UP/DN ROW | L/R CHANGE | + PAUSE | HOME EXIT"
        : (input->p[0].using_sideways
            ? "SIDEWAYS (- VERTICAL) | UP/DN ROW | + PAUSE"
            : "VERTICAL (- SIDEWAYS) | UP/DN ROW | + PAUSE");
    draw_text_centered(hint, SCREEN_W * 0.5f, 402, 1.15f, muted);
}

void gfx_render(const GameState *game, const MultiInput *input) {
    GX_SetViewport(0, 0, g_rmode->fbWidth, g_rmode->efbHeight, 0, 1);
    GX_InvVtxCache();
    GX_LoadTexObj(&g_tex_obj, GX_TEXMAP0);

    Mtx mv;
    guMtxIdentity(mv);
    guMtxTransApply(mv, mv, 0.0f, 0.0f, -5.0f);
    GX_LoadPosMtxImm(mv, GX_PNMTX0);

    if (game->state == STATE_TITLE) {
        draw_title_screen(game, input);
    } else {
        draw_maze(game);
        draw_quiz_choices(game);
        draw_pacman_entities(game);
        draw_ghosts(game);
        draw_hud(game, input);

        if (game->state == STATE_READY) {
            draw_text_centered("READY!", SCREEN_W * 0.5f, MAZE_OFFSET_Y + 17 * TILE_SIZE + 1,
                               1.6f, rgba(255, 255, 0, 255));
        } else if (game->state == STATE_PAUSED) {
            draw_rect(220, 210, 200, 60, rgba(0, 0, 20, 235));
            draw_rect_outline(220, 210, 200, 60, 3.0f, rgba(255, 224, 0, 255));
            draw_text_centered("PAUSED", SCREEN_W * 0.5f, 228, 2.2f, rgba(255, 224, 0, 255));
        } else if (game->state == STATE_GAME_OVER) {
            const char *prompt = (game->table_mode == TABLE_MODE_NO_MATH &&
                                  game->no_math_games_left <= 0)
                ? "A/2: MATH GAME"
                : "PRESS A OR 2";
            if (game->num_players == 2) {
                int s1 = game->players[0].score;
                int s2 = game->players[1].score;
                const char *title = (s1 > s2) ? "P1 WINS!" : ((s2 > s1) ? "P2 WINS!" : "TIE GAME!");
                Color tc = (s1 > s2) ? rgba(255, 224, 0, 255)
                         : ((s2 > s1) ? rgba(76, 255, 80, 255) : rgba(0, 255, 255, 255));
                char sbuf[40];
                snprintf(sbuf, sizeof(sbuf), "P1:%06d P2:%06d", s1, s2);

                draw_rect(170, 188, 300, 108, rgba(0, 0, 20, 240));
                draw_rect_outline(170, 188, 300, 108, 3.0f, tc);
                draw_text_centered(title, SCREEN_W * 0.5f, 204, 2.2f, tc);
                draw_text_centered(sbuf, SCREEN_W * 0.5f, 240, 1.35f, rgba(255, 255, 255, 255));
                draw_text_centered(prompt, SCREEN_W * 0.5f, 266, 1.3f, rgba(180, 180, 210, 255));
            } else {
                draw_rect(190, 194, 260, 92, rgba(0, 0, 20, 240));
                draw_rect_outline(190, 194, 260, 92, 3.0f, rgba(255, 70, 70, 255));
                draw_text_centered("GAME OVER", SCREEN_W * 0.5f, 210, 2.2f, rgba(255, 70, 70, 255));
                draw_text_centered(prompt, SCREEN_W * 0.5f, 250, 1.4f, rgba(255, 255, 255, 255));
            }
        }
    }

    GX_DrawDone();
    GX_CopyDisp(g_frameBuffer[g_fb], GX_TRUE);
    VIDEO_SetNextFramebuffer(g_frameBuffer[g_fb]);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    g_fb ^= 1;
}
