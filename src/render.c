#include "render.h"
#include "font.h"
#include "world.h"
#include "logo_assets.h"

#include <pspdisplay.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <pspctrl.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <math.h>
#include <stdio.h>
#include <string.h>

#define BUF_WIDTH 512
#define PIXEL_SIZE 4
#define FRAME_SIZE (BUF_WIDTH * SCREEN_H * PIXEL_SIZE)

#define FONT_ATLAS_W 128
#define FONT_ATLAS_H 64
#define FT_ATLAS_SIZE 512
#define FT_CACHE_CAP 512
#define FT_BASE_PX 12

static unsigned int __attribute__((aligned(16))) g_gu_list[262144];
static uint32_t __attribute__((aligned(16))) g_font_tex[FONT_ATLAS_W * FONT_ATLAS_H];
static uint32_t __attribute__((aligned(16))) g_ft_atlas[FT_ATLAS_SIZE * FT_ATLAS_SIZE];
static uint32_t __attribute__((aligned(16))) g_cover_tex[COVER_ART_SIZE * COVER_ART_SIZE];
static int g_has_cover_tex = 0;

/* Logo atlas GPU buffer (copy of k_logo_atlas, 16-byte aligned for DMA) */
static uint32_t __attribute__((aligned(16))) g_logo_tex[LOGO_ATLAS_W * LOGO_ATLAS_H];
static int g_logo_tex_ready = 0;

/* 3-slot cache for PS4-style Album Carousel: [0]=left, [1]=center, [2]=right */
static AlbumPreview g_carousel_prev[3];
static uint32_t __attribute__((aligned(16))) g_carousel_tex[3][COVER_ART_SIZE * COVER_ART_SIZE];
static int g_carousel_cached_idx = -999;
static int g_carousel_cached_count = -1;

typedef struct {
    uint32_t cp;
    uint16_t u, v;
    uint8_t w, h;
    int8_t left, top;
    uint8_t adv;
    uint8_t used;
} CachedGlyph;

static FT_Library g_ft_lib = NULL;
static FT_Face g_ft_face = NULL;
static int g_ft_ready = 0;
static CachedGlyph g_ft_cache[FT_CACHE_CAP];
static int g_atlas_x = 1;
static int g_atlas_y = 1;
static int g_atlas_row_h = 0;
static int g_ft_dirty = 0;

static void build_font_atlas(void) {
    memset(g_font_tex, 0, sizeof(g_font_tex));
    for (int ch = 0; ch < 96; ch++) {
        int gx = (ch % 16) * 8;
        int gy = (ch / 16) * 8;
        for (int row = 0; row < 8; row++) {
            uint8_t bits = k_font8x8[ch][row];
            for (int col = 0; col < 8; col++) {
                if ((bits >> (7 - col)) & 1) {
                    g_font_tex[(gy + row) * FONT_ATLAS_W + (gx + col)] = 0xFFFFFFFFu;
                }
            }
        }
    }
    sceKernelDcacheWritebackInvalidateAll();
}

static void reset_ft_atlas(void);
static const CachedGlyph *get_ft_glyph(uint32_t cp);

static void warm_ft_ascii(void) {
    if (!g_ft_ready) return;
    for (uint32_t cp = 0x20u; cp <= 0x7Eu; cp++) {
        (void)get_ft_glyph(cp);
    }
    if (g_ft_dirty) {
        sceKernelDcacheWritebackInvalidateAll();
        g_ft_dirty = 0;
    }
}

static void init_freetype_font(void) {
    memset(g_ft_cache, 0, sizeof(g_ft_cache));
    memset(g_ft_atlas, 0, sizeof(g_ft_atlas));
    if (FT_Init_FreeType(&g_ft_lib) != 0) { g_ft_lib = NULL; return; }
    char app_font[288];
    config_app_path(app_font, sizeof(app_font), "font.ttf");
    const char *paths[2] = { app_font, "font.ttf" };
    for (int i = 0; i < 2; i++) {
        if (FT_New_Face(g_ft_lib, paths[i], 0, &g_ft_face) == 0) {
            FT_Select_Charmap(g_ft_face, FT_ENCODING_UNICODE);
            FT_Set_Pixel_Sizes(g_ft_face, 0, FT_BASE_PX);
            g_ft_ready = 1;
            warm_ft_ascii();
            return;
        }
    }
    FT_Done_FreeType(g_ft_lib);
    g_ft_lib = NULL;
}

void render_init(void) {
    build_font_atlas();
    init_freetype_font();

    sceGuInit();
    sceGuStart(GU_DIRECT, g_gu_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_WIDTH);
    sceGuDispBuffer(SCREEN_W, SCREEN_H, (void *)FRAME_SIZE, BUF_WIDTH);
    sceGuDepthBuffer((void *)(FRAME_SIZE * 2), BUF_WIDTH);

    sceGuOffset(2048 - (SCREEN_W / 2), 2048 - (SCREEN_H / 2));
    sceGuViewport(2048, 2048, SCREEN_W, SCREEN_H);
    sceGuScissor(0, 0, SCREEN_W, SCREEN_H);
    sceGuEnable(GU_SCISSOR_TEST);

    sceGuDisable(GU_DEPTH_TEST);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void render_shutdown(void) {
    if (g_ft_face) {
        FT_Done_Face(g_ft_face);
        g_ft_face = NULL;
    }
    if (g_ft_lib) {
        FT_Done_FreeType(g_ft_lib);
        g_ft_lib = NULL;
    }
    g_ft_ready = 0;
    sceGuTerm();
}

void render_upload_cover(const TrackMetadata *meta) {
    if (!meta || !meta->has_cover) {
        g_has_cover_tex = 0;
        return;
    }
    memcpy(g_cover_tex, meta->cover_pixels, sizeof(g_cover_tex));
    sceKernelDcacheWritebackInvalidateAll();
    g_has_cover_tex = 1;
}

/* ---- Logo atlas helpers ---- */
static void ensure_logo_tex(void) {
    if (!g_logo_tex_ready) {
        memcpy(g_logo_tex, k_logo_atlas, sizeof(g_logo_tex));
        /* Convert subtitle strip to pure luminance white so theme gradients tint cleanly */
        for (int y = LOGO_SUB_V; y < LOGO_SUB_V + LOGO_SUB_H; y++) {
            for (int x = LOGO_SUB_U; x < LOGO_SUB_U + LOGO_SUB_W; x++) {
                uint32_t c = g_logo_tex[y * LOGO_ATLAS_W + x];
                uint8_t a = (uint8_t)(c >> 24);
                if (a == 0) continue;
                uint8_t r = (uint8_t)(c & 0xFF);
                uint8_t g = (uint8_t)((c >> 8) & 0xFF);
                uint8_t b = (uint8_t)((c >> 16) & 0xFF);
                uint8_t lum = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
                if (lum > 120) lum = 255;
                g_logo_tex[y * LOGO_ATLAS_W + x] = ((uint32_t)a << 24) | ((uint32_t)lum << 16) | ((uint32_t)lum << 8) | lum;
            }
        }
        sceKernelDcacheWritebackInvalidateAll();
        g_logo_tex_ready = 1;
    }
}

/* Draw one glyph from the logo atlas at screen (dx,dy), tinted by col.
   atlas_u/v = top-left texel in the 512x128 atlas, gw/gh = glyph pixel size. */
static void draw_logo_glyph(float dx, float dy,
                             int atlas_u, int atlas_v, int gw, int gh,
                             uint32_t col) {
    ensure_logo_tex();
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, LOGO_ATLAS_W, LOGO_ATLAS_H, LOGO_ATLAS_W, g_logo_tex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    TexVertex *v = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
    v[0].u = (float)atlas_u;        v[0].v = (float)atlas_v;
    v[0].color = col;               v[0].x = floorf(dx);
    v[0].y = floorf(dy);            v[0].z = 0.0f;

    v[1].u = (float)(atlas_u + gw); v[1].v = (float)(atlas_v + gh);
    v[1].color = col;               v[1].x = floorf(dx) + (float)gw;
    v[1].y = floorf(dy) + (float)gh; v[1].z = 0.0f;

    sceGuDrawArray(GU_SPRITES,
                   GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   2, 0, v);
    sceGuDisable(GU_TEXTURE_2D);
}

/* Crisp 4-point 80s chrome star sparkle (crossed tapered spikes + center bloom) */
static void draw_star_glint(float cx, float cy, float r, uint8_t alpha) {
    if (alpha < 6 || r < 2.0f) return;
    uint32_t core = abgr(255, 255, 255, alpha);
    uint32_t rim  = abgr(140, 240, 255, (uint8_t)(alpha * 0.72f));
    draw_circle_glow(cx, cy, r * 0.65f, abgr(220, 245, 255, (uint8_t)(alpha * 0.75f)), abgr(0, 0, 0, 0));
    draw_glow_line(cx - r, cy, cx + r, cy, core, rim, 0.9f);
    draw_glow_line(cx, cy - r * 1.15f, cx, cy + r * 1.15f, core, rim, 0.9f);
    float dr = r * 0.48f;
    draw_line(cx - dr, cy - dr, cx + dr, cy + dr, abgr(255, 220, 250, (uint8_t)(alpha * 0.85f)));
    draw_line(cx - dr, cy + dr, cx + dr, cy - dr, abgr(255, 220, 250, (uint8_t)(alpha * 0.85f)));
}

/* Draw all title glyphs scaled around (shift_x, shift_y).
   SYNTHRACER (!gl->is_neon): crisp shadow pop + reflective sheen + diagonal shimmer + star sparkles.
   3000       ( gl->is_neon): crisp shadow pop + glowing neon aura + pulse boost (zero shimmer). */
static void draw_chrome_title(float shift_x, float shift_y, float scale,
                              const float *glyph_ox, const float *glyph_oy,
                              uint8_t alpha, float shimmer_x, float shimmer_w,
                              float ambient_phase, float glow_3k) {
    ensure_logo_tex();
    float af = (float)alpha / 255.0f;

    /* 1. Soft neon glow halos behind "3000" ONLY */
    if (glow_3k > 0.01f) {
        for (int i = 0; i < LOGO_GLYPH_COUNT; i++) {
            const LogoGlyph *gl = &k_logo_glyphs[i];
            if (!gl->is_neon) continue;
            float dx = shift_x + (gl->target_x - LOGO_REF_X) * scale + (glyph_ox ? glyph_ox[i] : 0.0f);
            float dy = shift_y + (gl->target_y - LOGO_REF_Y) * scale + (glyph_oy ? glyph_oy[i] : 0.0f);
            float dw = gl->disp_w * scale;
            float dh = gl->disp_h * scale;
            uint8_t ga = (uint8_t)(fminf(1.0f, glow_3k) * 185.0f * af);
            uint8_t ca = (uint8_t)(fminf(1.0f, glow_3k) * 95.0f * af);
            draw_circle_glow(dx + dw * 0.5f, dy + dh * 0.5f, dw * 0.96f,
                             abgr(255, 65, 215, ga), abgr(0, 0, 0, 0));
            draw_circle_glow(dx + dw * 0.5f, dy + dh * 0.5f, dw * 0.58f,
                             abgr(70, 235, 255, ca), abgr(0, 0, 0, 0));
        }
    }

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, LOGO_ATLAS_W, LOGO_ATLAS_H, LOGO_ATLAS_W, g_logo_tex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    /* 2. Crisp dark drop-shadow pass using letter alpha mask so SVG pops off background */
    {
        uint32_t sh_col = abgr(0, 0, 0, (uint8_t)(195.0f * af));
        float sh_off = fmaxf(1.5f, 2.2f * scale);
        for (int i = 0; i < LOGO_GLYPH_COUNT; i++) {
            const LogoGlyph *gl = &k_logo_glyphs[i];
            float dx = shift_x + (gl->target_x - LOGO_REF_X) * scale + (glyph_ox ? glyph_ox[i] : 0.0f) + sh_off;
            float dy = shift_y + (gl->target_y - LOGO_REF_Y) * scale + (glyph_oy ? glyph_oy[i] : 0.0f) + sh_off;
            float dw = gl->disp_w * scale;
            float dh = gl->disp_h * scale;

            TexVertex *v = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
            v[0].u = (float)gl->u;          v[0].v = (float)gl->v;
            v[0].color = sh_col;            v[0].x = floorf(dx);
            v[0].y = floorf(dy);            v[0].z = 0.0f;
            v[1].u = (float)(gl->u + gl->w); v[1].v = (float)(gl->v + gl->h);
            v[1].color = sh_col;            v[1].x = floorf(dx + dw);
            v[1].y = floorf(dy + dh);       v[1].z = 0.0f;
            sceGuDrawArray(GU_SPRITES,
                           GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                           2, 0, v);
        }
    }

    /* 3. Base SVG artwork pass */
    uint32_t base_col = abgr(255, 255, 255, alpha);
    for (int i = 0; i < LOGO_GLYPH_COUNT; i++) {
        const LogoGlyph *gl = &k_logo_glyphs[i];
        float dx = shift_x + (gl->target_x - LOGO_REF_X) * scale + (glyph_ox ? glyph_ox[i] : 0.0f);
        float dy = shift_y + (gl->target_y - LOGO_REF_Y) * scale + (glyph_oy ? glyph_oy[i] : 0.0f);
        float dw = gl->disp_w * scale;
        float dh = gl->disp_h * scale;

        TexVertex *v = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
        v[0].u = (float)gl->u;          v[0].v = (float)gl->v;
        v[0].color = base_col;          v[0].x = floorf(dx);
        v[0].y = floorf(dy);            v[0].z = 0.0f;
        v[1].u = (float)(gl->u + gl->w); v[1].v = (float)(gl->v + gl->h);
        v[1].color = base_col;          v[1].x = floorf(dx + dw);
        v[1].y = floorf(dy + dh);       v[1].z = 0.0f;
        sceGuDrawArray(GU_SPRITES,
                       GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       2, 0, v);
    }

    /* 4. Additive text-masked effects:
          - SYNTHRACER (!is_neon): bold reflective chrome sweep (NO shimmer on 3000!)
          - 3000       ( is_neon): neon pulse glow */
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0x00FFFFFF);

    for (int i = 0; i < LOGO_GLYPH_COUNT; i++) {
        const LogoGlyph *gl = &k_logo_glyphs[i];
        float dx = shift_x + (gl->target_x - LOGO_REF_X) * scale + (glyph_ox ? glyph_ox[i] : 0.0f);
        float dy = shift_y + (gl->target_y - LOGO_REF_Y) * scale + (glyph_oy ? glyph_oy[i] : 0.0f);
        float dw = gl->disp_w * scale;
        float dh = gl->disp_h * scale;

        if (gl->is_neon) {
            if (glow_3k > 0.01f) {
                uint8_t ga = (uint8_t)(fminf(1.0f, glow_3k) * 160.0f * af);
                TexVertex *nv = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
                nv[0].u = (float)gl->u;          nv[0].v = (float)gl->v;
                nv[0].color = abgr(255, 175, 255, ga); nv[0].x = floorf(dx);
                nv[0].y = floorf(dy);            nv[0].z = 0.0f;
                nv[1].u = (float)(gl->u + gl->w); nv[1].v = (float)(gl->v + gl->h);
                nv[1].color = abgr(255, 175, 255, ga); nv[1].x = floorf(dx + dw);
                nv[1].y = floorf(dy + dh);       nv[1].z = 0.0f;
                sceGuDrawArray(GU_SPRITES,
                               GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                               2, 0, nv);
            }
            continue;
        }

        /* Subtle continuous metallic chrome sheen on SYNTHRACER letters */
        if (ambient_phase >= 0.0f) {
            float wave = 0.5f + 0.5f * sinf(ambient_phase * 2.2f + dx * 0.042f);
            uint8_t top_a = (uint8_t)((16.0f + wave * 36.0f) * af);
            uint8_t bot_a = (uint8_t)((6.0f + (1.0f - wave) * 18.0f) * af);
            TexVertex *sv = (TexVertex *)sceGuGetMemory(4 * sizeof(TexVertex));
            sv[0].u = (float)gl->u;          sv[0].v = (float)gl->v;
            sv[0].color = abgr(255, 235, 255, top_a); sv[0].x = dx;      sv[0].y = dy;      sv[0].z = 0.0f;
            sv[1].u = (float)(gl->u + gl->w); sv[1].v = (float)gl->v;
            sv[1].color = abgr(255, 235, 255, top_a); sv[1].x = dx + dw; sv[1].y = dy;      sv[1].z = 0.0f;
            sv[2].u = (float)gl->u;          sv[2].v = (float)(gl->v + gl->h);
            sv[2].color = abgr(120, 245, 255, bot_a); sv[2].x = dx;      sv[2].y = dy + dh; sv[2].z = 0.0f;
            sv[3].u = (float)(gl->u + gl->w); sv[3].v = (float)(gl->v + gl->h);
            sv[3].color = abgr(120, 245, 255, bot_a); sv[3].x = dx + dw; sv[3].y = dy + dh; sv[3].z = 0.0f;
            sceGuDrawArray(GU_TRIANGLE_STRIP,
                           GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                           4, 0, sv);
        }

        /* Crisp high-contrast diagonal chrome shimmer strictly masked to SYNTHRACER letters */
        if (shimmer_w > 0.0f &&
            dx + dw >= shimmer_x - shimmer_w - 14.0f &&
            dx <= shimmer_x + shimmer_w + 14.0f) {
            const int cols = 7;
            TexVertex *gv = (TexVertex *)sceGuGetMemory((size_t)(cols * 2) * sizeof(TexVertex));
            float bx_top = shimmer_x + 9.0f;
            float bx_bot = shimmer_x - 9.0f;
            for (int c = 0; c < cols; c++) {
                float ft = (float)c / (float)(cols - 1);
                float sx = dx + dw * ft;
                float u  = (float)gl->u + (float)gl->w * ft;
                float dt = fmaxf(0.0f, 1.0f - fabsf(sx - bx_top) / shimmer_w);
                float db = fmaxf(0.0f, 1.0f - fabsf(sx - bx_bot) / shimmer_w);
                uint8_t ta = (uint8_t)(fminf(1.0f, dt * 1.15f) * 255.0f * af);
                uint8_t ba = (uint8_t)(fminf(1.0f, db * 1.15f) * 245.0f * af);
                gv[c * 2 + 0].u = u; gv[c * 2 + 0].v = (float)gl->v;
                gv[c * 2 + 0].color = abgr(255, 255, 255, ta);
                gv[c * 2 + 0].x = sx; gv[c * 2 + 0].y = dy; gv[c * 2 + 0].z = 0.0f;
                gv[c * 2 + 1].u = u; gv[c * 2 + 1].v = (float)(gl->v + gl->h);
                gv[c * 2 + 1].color = abgr(235, 250, 255, ba);
                gv[c * 2 + 1].x = sx; gv[c * 2 + 1].y = dy + dh; gv[c * 2 + 1].z = 0.0f;
            }
            sceGuDrawArray(GU_TRIANGLE_STRIP,
                           GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                           cols * 2, 0, gv);
        }
    }

    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuDisable(GU_TEXTURE_2D);

    /* 5. 4-point chrome star sparkles popping strictly on SYNTHRACER corners when shimmer hits */
    if (shimmer_w > 0.0f) {
        static const int k_star_idx[4] = { 0, 3, 6, 9 }; /* S, T, A, R */
        for (int si = 0; si < 4; si++) {
            const LogoGlyph *gl = &k_logo_glyphs[k_star_idx[si]];
            float dx = shift_x + (gl->target_x - LOGO_REF_X) * scale + (glyph_ox ? glyph_ox[k_star_idx[si]] : 0.0f);
            float dy = shift_y + (gl->target_y - LOGO_REF_Y) * scale + (glyph_oy ? glyph_oy[k_star_idx[si]] : 0.0f);
            float dw = gl->disp_w * scale;
            float dh = gl->disp_h * scale;
            float sx = dx + ((si & 1) ? dw * 0.80f : dw * 0.24f);
            float sy = dy + ((si & 1) ? dh * 0.16f : dh * 0.22f);
            float d  = fabsf(sx - shimmer_x);
            if (d < shimmer_w * 0.85f) {
                float p = 1.0f - d / (shimmer_w * 0.85f);
                draw_star_glint(sx, sy, (7.0f + p * 7.0f) * scale, (uint8_t)(p * 245.0f * af));
            }
        }
    }
}

/* Draw the subtitle strip (PSP SYNTHWAVE CRUISER) centered at cx, cy with active theme gradient */
static void draw_logo_subtitle(float cx, float cy, uint8_t alpha, const ZonePalette *pal) {
    ensure_logo_tex();
    float dx = floorf(cx - (float)LOGO_SUB_W * 0.5f);
    float dy = floorf(cy);
    float w = (float)LOGO_SUB_W;
    float h = (float)LOGO_SUB_H;

    draw_logo_glyph(dx + 1.5f, dy + 1.5f, LOGO_SUB_U, LOGO_SUB_V, LOGO_SUB_W, LOGO_SUB_H,
                    abgr(0, 0, 0, (uint8_t)(alpha * 0.72f)));

    uint32_t top_col = lerp_col(pal->sun_top, pal->ui_text, 0.18f, alpha);
    uint32_t bot_col = lerp_col(pal->ui_accent, pal->grid_color, 0.28f, alpha);

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, LOGO_ATLAS_W, LOGO_ATLAS_H, LOGO_ATLAS_W, g_logo_tex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    TexVertex *v = (TexVertex *)sceGuGetMemory(4 * sizeof(TexVertex));
    v[0].u = (float)LOGO_SUB_U;              v[0].v = (float)LOGO_SUB_V;              v[0].color = top_col; v[0].x = dx;     v[0].y = dy;     v[0].z = 0.0f;
    v[1].u = (float)(LOGO_SUB_U + LOGO_SUB_W); v[1].v = (float)LOGO_SUB_V;            v[1].color = top_col; v[1].x = dx + w; v[1].y = dy;     v[1].z = 0.0f;
    v[2].u = (float)LOGO_SUB_U;              v[2].v = (float)(LOGO_SUB_V + LOGO_SUB_H); v[2].color = bot_col; v[2].x = dx;     v[2].y = dy + h; v[2].z = 0.0f;
    v[3].u = (float)(LOGO_SUB_U + LOGO_SUB_W); v[3].v = (float)(LOGO_SUB_V + LOGO_SUB_H); v[3].color = bot_col; v[3].x = dx + w; v[3].y = dy + h; v[3].z = 0.0f;
    sceGuDrawArray(GU_TRIANGLE_STRIP,
                   GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   4, 0, v);
    sceGuDisable(GU_TEXTURE_2D);
}

/* Simple ease-out cubic: t in [0,1] */
static float ease_out_cubic(float t) {
    float t1 = 1.0f - t;
    return 1.0f - t1 * t1 * t1;
}

/* Looping top-down CRT scanlines + soft downward-sweeping scan bar */
static void draw_scanlines(float y0, float y1, uint8_t alpha, float t) {
    float step = 3.0f;
    float roll = fmodf(t * 28.0f, step);
    if (roll < 0.0f) roll += step;
    for (float y = y0 + roll; y < y1; y += step) {
        ColorVertex *cv = (ColorVertex *)sceGuGetMemory(2 * sizeof(ColorVertex));
        cv[0].color = abgr(0, 0, 0, alpha); cv[0].x = 0.0f;     cv[0].y = y;        cv[0].z = 0.0f;
        cv[1].color = abgr(0, 0, 0, alpha); cv[1].x = SCREEN_W; cv[1].y = y + 1.0f; cv[1].z = 0.0f;
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, cv);
    }
    /* Soft CRT refresh bar scrolling continuously from top to bottom */
    float span = y1 - y0;
    if (span > 20.0f) {
        float bar_y = y0 + fmodf(t * 90.0f, span);
        draw_rect_grad_v(0.0f, bar_y - 10.0f, SCREEN_W, 10.0f,
                         abgr(120, 235, 255, 0), abgr(120, 235, 255, (uint8_t)(alpha / 3)));
    }
}

/* Pronounced double-bevel neon synthwave panel border so UI stands out over bright gridlines */
static void draw_synth_panel_fade(float x, float y, float w, float h, uint8_t bg_a, float fade, const ZonePalette *pal) {
    if (fade <= 0.01f) return;
    /* Subtle dark halo buffer behind outer frame */
    draw_rect(x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, abgr(4, 2, 12, (uint8_t)(165.0f * fade)));
    draw_rect(x, y, w, h, abgr(8, 4, 22, (uint8_t)((float)bg_a * fade)));

    /* Bold outer glowing neon border */
    uint32_t acc = rgb_col(pal->ui_accent, (uint8_t)(255.0f * fade));
    uint32_t acc_glow = rgb_col(pal->ui_accent, (uint8_t)(145.0f * fade));
    draw_glow_line(x, y, x + w, y, acc, acc_glow, 1.5f);
    draw_glow_line(x + w, y, x + w, y + h, acc, acc_glow, 1.5f);
    draw_glow_line(x + w, y + h, x, y + h, acc, acc_glow, 1.5f);
    draw_glow_line(x, y + h, x, y, acc, acc_glow, 1.5f);

    /* Crisp recessed cyan/grid inner border + top accent strip */
    draw_rect_outline(x + 3.0f, y + 3.0f, w - 6.0f, h - 6.0f, rgb_col(pal->grid_color, (uint8_t)(185.0f * fade)));
    draw_rect(x + 4.0f, y + 4.0f, (w - 8.0f) * 0.55f, 2.0f, rgb_col(pal->grid_color, (uint8_t)(235.0f * fade)));
    draw_rect(x + 4.0f + (w - 8.0f) * 0.55f, y + 4.0f, (w - 8.0f) * 0.45f, 2.0f, acc);

    /* Bold glowing L-corner brackets */
    uint32_t cor = rgb_col(pal->sun_top, (uint8_t)(255.0f * fade));
    uint32_t cg  = rgb_col(pal->sun_top, (uint8_t)(140.0f * fade));
    float cl = 10.0f;
    draw_glow_line(x - 2.0f, y - 2.0f, x + cl, y - 2.0f, cor, cg, 1.2f);
    draw_glow_line(x - 2.0f, y - 2.0f, x - 2.0f, y + cl, cor, cg, 1.2f);
    draw_glow_line(x + w + 2.0f - cl, y - 2.0f, x + w + 2.0f, y - 2.0f, cor, cg, 1.2f);
    draw_glow_line(x + w + 2.0f, y - 2.0f, x + w + 2.0f, y + cl, cor, cg, 1.2f);
    draw_glow_line(x - 2.0f, y + h + 2.0f, x + cl, y + h + 2.0f, cor, cg, 1.2f);
    draw_glow_line(x - 2.0f, y + h + 2.0f - cl, x - 2.0f, y + h + 2.0f, cor, cg, 1.2f);
    draw_glow_line(x + w + 2.0f - cl, y + h + 2.0f, x + w + 2.0f, y + h + 2.0f, cor, cg, 1.2f);
    draw_glow_line(x + w + 2.0f, y + h + 2.0f - cl, x + w + 2.0f, y + h + 2.0f, cor, cg, 1.2f);
}

static void draw_synth_panel(float x, float y, float w, float h, uint8_t bg_a, const ZonePalette *pal) {
    draw_synth_panel_fade(x, y, w, h, bg_a, 1.0f, pal);
}

static void draw_synth_divider_fade(float x, float y, float w, float fade, const ZonePalette *pal) {
    if (fade <= 0.01f) return;
    draw_glow_line(x, y, x + w * 0.5f, y, rgb_col(pal->grid_color, (uint8_t)(210.0f * fade)), rgb_col(pal->grid_color, (uint8_t)(75.0f * fade)), 1.0f);
    draw_glow_line(x + w * 0.5f, y, x + w, y, rgb_col(pal->ui_accent, (uint8_t)(235.0f * fade)), rgb_col(pal->ui_accent, (uint8_t)(85.0f * fade)), 1.0f);
}

static void draw_synth_divider(float x, float y, float w, const ZonePalette *pal) {
    draw_synth_divider_fade(x, y, w, 1.0f, pal);
}

static void draw_synth_row_bar_fade(float x, float y, float w, float h, float fade, const ZonePalette *pal) {
    if (fade <= 0.01f) return;
    draw_rect_grad_v(x, y, w, h, rgb_col(pal->ui_accent, (uint8_t)(145.0f * fade)), rgb_col(pal->grid_color, (uint8_t)(65.0f * fade)));
    draw_rect_outline(x, y, w, h, rgb_col(pal->ui_accent, (uint8_t)(245.0f * fade)));
    draw_rect(x + 2.0f, y + 2.0f, 3.0f, h - 4.0f, rgb_col(pal->grid_color, (uint8_t)(255.0f * fade)));
}

static void draw_synth_row_bar(float x, float y, float w, float h, const ZonePalette *pal) {
    draw_synth_row_bar_fade(x, y, w, h, 1.0f, pal);
}

static void proj_cas_3d(float cx, float cy,
                        float cyaw, float syaw, float cpitch, float spitch,
                        float lx, float ly, float lz, float *sx, float *sy) {
    float x1 = lx * cyaw + lz * syaw;
    float z1 = -lx * syaw + lz * cyaw;
    float y2 = ly * cpitch - z1 * spitch;
    float z2 = ly * spitch + z1 * cpitch;
    float persp = 215.0f / (215.0f - z2);
    *sx = cx + x1 * persp;
    *sy = cy - y2 * persp;
}

static float cas_normal_z(float cyaw, float syaw, float cpitch, float spitch,
                          float nx, float ny, float nz) {
    float z1 = -nx * syaw + nz * cyaw;
    return ny * spitch + z1 * cpitch;
}

static void fill_cas_quad(float x0, float y0, float x1, float y1,
                          float x2, float y2, float x3, float y3, uint32_t col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    v[0].color = col; v[0].x = x0; v[0].y = y0; v[0].z = 0.0f;
    v[1].color = col; v[1].x = x1; v[1].y = y1; v[1].z = 0.0f;
    v[2].color = col; v[2].x = x3; v[2].y = y3; v[2].z = 0.0f;
    v[3].color = col; v[3].x = x2; v[3].y = y2; v[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
}

static void draw_cas_quad_3d(float cx, float cy,
                             float cyaw, float syaw, float cpitch, float spitch,
                             float x0, float y0, float z0,
                             float x1, float y1, float z1,
                             float x2, float y2, float z2,
                             float x3, float y3, float z3,
                             uint32_t fill_col, uint32_t edge_col) {
    float sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3;
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, x0, y0, z0, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, x1, y1, z1, &sx1, &sy1);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, x2, y2, z2, &sx2, &sy2);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, x3, y3, z3, &sx3, &sy3);
    fill_cas_quad(sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3, fill_col);
    if (edge_col) {
        draw_line(sx0, sy0, sx1, sy1, edge_col);
        draw_line(sx1, sy1, sx2, sy2, edge_col);
        draw_line(sx2, sy2, sx3, sy3, edge_col);
        draw_line(sx3, sy3, sx0, sy0, edge_col);
    }
}

/* Draws detailed front/back face content strictly inside face z = +/-hd in 3D space */
static void draw_cassette_face_detail(float cx, float cy, float time_sec,
                                      float cyaw, float syaw, float cpitch, float spitch,
                                      float hw, float hh, float z_face, int is_front, float cs,
                                      uint32_t cyan_rim, uint32_t pink_acc, uint32_t gold_acc,
                                      uint32_t label_bg) {
    float sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3;
    float s = is_front ? 1.0f : -1.0f; /* flip X symmetrically on Side B */

    /* Inner shell recess molding step */
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, -hw + 1.8f * cs,  hh - 1.6f * cs, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch,  hw - 1.8f * cs,  hh - 1.6f * cs, z_face, &sx1, &sy1);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch,  hw - 1.8f * cs, -hh + 6.4f * cs, z_face, &sx2, &sy2);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, -hw + 1.8f * cs, -hh + 6.4f * cs, z_face, &sx3, &sy3);
    uint32_t seam_c = (cyan_rim & 0x00FFFFFFu) | (95u << 24);
    draw_line(sx0, sy0, sx1, sy1, seam_c);
    draw_line(sx1, sy1, sx2, sy2, seam_c);
    draw_line(sx3, sy3, sx0, sy0, seam_c);

    /* Label sticker rect + top accent header band */
    draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                     s * (-hw + 3.5f * cs),  hh - 3.0f * cs, z_face,
                     s * ( hw - 3.5f * cs),  hh - 3.0f * cs, z_face,
                     s * ( hw - 3.5f * cs), -hh + 7.2f * cs, z_face,
                     s * (-hw + 3.5f * cs), -hh + 7.2f * cs, z_face,
                     label_bg, 0);
    draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                     s * (-hw + 3.5f * cs),  hh - 3.0f * cs, z_face,
                     s * ( hw - 3.5f * cs),  hh - 3.0f * cs, z_face,
                     s * ( hw - 3.5f * cs),  hh - 5.1f * cs, z_face,
                     s * (-hw + 3.5f * cs),  hh - 5.1f * cs, z_face,
                     (is_front ? (pink_acc & 0x00FFFFFFu) : (cyan_rim & 0x00FFFFFFu)) | (85u << 24), 0);

    /* Retro Side A / B badge (top-left of sticker) */
    {
        float bx = s * (-hw + 6.0f * cs);
        float by = hh - 4.1f * cs;
        float bw = 1.6f * cs;
        float bh = 1.1f * cs;
        if (is_front) {
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx - s * bw, by - bh, z_face, &sx0, &sy0);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx,          by + bh, z_face, &sx1, &sy1);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx + s * bw, by - bh, z_face, &sx2, &sy2);
            draw_line(sx0, sy0, sx1, sy1, gold_acc);
            draw_line(sx1, sy1, sx2, sy2, gold_acc);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx - s * bw * 0.55f, by - bh * 0.25f, z_face, &sx0, &sy0);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx + s * bw * 0.55f, by - bh * 0.25f, z_face, &sx1, &sy1);
            draw_line(sx0, sy0, sx1, sy1, gold_acc);
        } else {
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx - s * bw * 0.7f, by - bh, z_face, &sx0, &sy0);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx - s * bw * 0.7f, by + bh, z_face, &sx1, &sy1);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx + s * bw * 0.6f, by + bh * 0.5f, z_face, &sx2, &sy2);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, bx + s * bw * 0.6f, by - bh * 0.5f, z_face, &sx3, &sy3);
            draw_line(sx0, sy0, sx1, sy1, gold_acc);
            draw_line(sx1, sy1, sx2, sy2, gold_acc);
            draw_line(sx2, sy2, sx3, sy3, gold_acc);
            draw_line(sx3, sy3, sx0, sy0, gold_acc);
        }
    }

    /* Fast-forward chevrons >>> on top-right of label */
    for (int chv = 0; chv < 3; chv++) {
        float cxv = s * (hw - (6.0f + (float)chv * 2.2f) * cs);
        float cyv = hh - 4.1f * cs;
        proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, cxv - s * 0.8f * cs, cyv + 0.8f * cs, z_face, &sx0, &sy0);
        proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, cxv + s * 0.7f * cs, cyv,             z_face, &sx1, &sy1);
        proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, cxv - s * 0.8f * cs, cyv - 0.8f * cs, z_face, &sx2, &sy2);
        draw_line(sx0, sy0, sx1, sy1, cyan_rim);
        draw_line(sx1, sy1, sx2, sy2, cyan_rim);
    }

    /* Accent stripes & ruled handwriting lines */
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * (-hw + 4.5f * cs), hh - 5.5f * cs, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * ( hw - 4.5f * cs), hh - 5.5f * cs, z_face, &sx1, &sy1);
    draw_line(sx0, sy0, sx1, sy1, is_front ? gold_acc : cyan_rim);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * (-hw + 5.5f * cs), hh - 7.8f * cs, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * ( hw - 5.5f * cs), hh - 7.8f * cs, z_face, &sx1, &sy1);
    draw_line(sx0, sy0, sx1, sy1, (cyan_rim & 0x00FFFFFFu) | (115u << 24));
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * (-hw + 5.5f * cs), hh - 9.8f * cs, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * ( hw - 5.5f * cs), hh - 9.8f * cs, z_face, &sx1, &sy1);
    draw_line(sx0, sy0, sx1, sy1, (pink_acc & 0x00FFFFFFu) | (105u << 24));
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * (-hw + 4.5f * cs), -hh + 9.0f * cs, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * ( hw - 4.5f * cs), -hh + 9.0f * cs, z_face, &sx1, &sy1);
    draw_line(sx0, sy0, sx1, sy1, is_front ? pink_acc : gold_acc);

    /* Central tape window with dark magnetic spool visibility */
    draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                     s * (-hw * 0.62f),  4.8f * cs, z_face,
                     s * ( hw * 0.62f),  4.8f * cs, z_face,
                     s * ( hw * 0.62f), -4.5f * cs, z_face,
                     s * (-hw * 0.62f), -4.5f * cs, z_face,
                     abgr(6, 4, 16, 255), cyan_rim);

    /* Center tape ruler ticks along top of tape window */
    for (int t = -2; t <= 2; t++) {
        float tx = s * ((float)t * 2.4f * cs);
        proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, tx, 4.4f * cs, z_face, &sx0, &sy0);
        proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, tx, 3.2f * cs, z_face, &sx1, &sy1);
        draw_line(sx0, sy0, sx1, sy1, gold_acc);
    }

    /* Wound dark magnetic tape spools behind left (fuller) & right (leaner) reels + tape ribbon routing */
    float rxs[2] = { s * (-10.5f * cs), s * (10.5f * cs) };
    float spool_r[2] = { 5.7f * cs, 4.4f * cs };
    for (int r = 0; r < 2; r++) {
        float rx = rxs[r];
        float sr = spool_r[r];
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         rx - sr,  sr * 0.72f, z_face,
                         rx + sr,  sr * 0.72f, z_face,
                         rx + sr, -sr * 0.72f, z_face,
                         rx - sr, -sr * 0.72f, z_face,
                         abgr(26, 12, 34, 240), (pink_acc & 0x00FFFFFFu) | (90u << 24));
    }

    /* Magnetic ribbon routed between reels & down past corner tape guides */
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * (-10.5f * cs), 0.2f * cs, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * ( 10.5f * cs), 0.2f * cs, z_face, &sx1, &sy1);
    draw_line(sx0, sy0, sx1, sy1, pink_acc);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * (-14.8f * cs), -3.2f * cs, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, s * ( 14.8f * cs), -3.2f * cs, z_face, &sx1, &sy1);
    draw_line(sx0, sy0, sx1, sy1, (pink_acc & 0x00FFFFFFu) | (175u << 24));

    /* Dual 3D-projected rotating multi-tooth tape reels */
    float sp = time_sec * 5.2f * s;
    for (int r = 0; r < 2; r++) {
        float rx = rxs[r];
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         rx - 3.6f * cs,  3.6f * cs, z_face,
                         rx + 3.6f * cs,  3.6f * cs, z_face,
                         rx + 3.6f * cs, -3.6f * cs, z_face,
                         rx - 3.6f * cs, -3.6f * cs, z_face,
                         abgr(230, 245, 255, 240), cyan_rim);
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         rx - 1.5f * cs,  1.5f * cs, z_face,
                         rx + 1.5f * cs,  1.5f * cs, z_face,
                         rx + 1.5f * cs, -1.5f * cs, z_face,
                         rx - 1.5f * cs, -1.5f * cs, z_face,
                         abgr(12, 8, 28, 255), 0);
        for (int th = 0; th < 3; th++) {
            float a = sp + (float)th * 2.0943951f;
            float dx0 = cosf(a) * 1.4f * cs, dy0 = sinf(a) * 1.4f * cs;
            float dx1 = cosf(a) * 3.1f * cs, dy1 = sinf(a) * 3.1f * cs;
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, rx + dx0, 0.2f * cs + dy0, z_face, &sx0, &sy0);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, rx + dx1, 0.2f * cs + dy1, z_face, &sx1, &sy1);
            draw_line(sx0, sy0, sx1, sy1, (th == 0) ? gold_acc : pink_acc);
        }
    }

    /* Trapezoidal bottom tape-head bridge + 3 read/capstan slots + alignment guide pins */
    draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                     s * (-hw * 0.56f), -hh + 5.5f * cs, z_face,
                     s * ( hw * 0.56f), -hh + 5.5f * cs, z_face,
                     s * ( hw * 0.72f), -hh,             z_face,
                     s * (-hw * 0.72f), -hh,             z_face,
                     abgr(26, 30, 78, 250), cyan_rim);
    for (int k = -1; k <= 1; k++) {
        float hx = s * ((float)k * 8.0f * cs);
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         hx - 1.5f * cs, -hh + 3.6f * cs, z_face,
                         hx + 1.5f * cs, -hh + 3.6f * cs, z_face,
                         hx + 1.5f * cs, -hh + 1.0f * cs, z_face,
                         hx - 1.5f * cs, -hh + 1.0f * cs, z_face,
                         abgr(5, 3, 12, 255), 0);
    }
    /* Brass capstan & silver tape roller pins */
    {
        float pxs[2] = { s * (-4.2f * cs), s * (4.2f * cs) };
        for (int p = 0; p < 2; p++) {
            draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                             pxs[p] - 0.7f * cs, -hh + 3.2f * cs, z_face,
                             pxs[p] + 0.7f * cs, -hh + 3.2f * cs, z_face,
                             pxs[p] + 0.7f * cs, -hh + 1.8f * cs, z_face,
                             pxs[p] - 0.7f * cs, -hh + 1.8f * cs, z_face,
                             gold_acc, 0);
        }
    }

    /* Four corner screws (plus center bottom housing screw) */
    for (int sc = 0; sc < 5; sc++) {
        float qx = (sc == 4) ? 0.0f : (((sc & 1) ? 1.0f : -1.0f) * (hw - 2.2f * cs));
        float qy = (sc == 4) ? (-hh + 4.4f * cs) : (((sc & 2) ? 1.0f : -1.0f) * (hh - 2.2f * cs));
        proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, qx - 0.8f * cs, qy, z_face, &sx0, &sy0);
        proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, qx + 0.8f * cs, qy, z_face, &sx1, &sy1);
        draw_line(sx0, sy0, sx1, sy1, gold_acc);
    }

    /* Outer glowing wireframe perimeter */
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, -hw,  hh, z_face, &sx0, &sy0);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch,  hw,  hh, z_face, &sx1, &sy1);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch,  hw, -hh, z_face, &sx2, &sy2);
    proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, -hw, -hh, z_face, &sx3, &sy3);
    draw_glow_line(sx0, sy0, sx1, sy1, cyan_rim, (cyan_rim & 0x00FFFFFFu) | (110u << 24), 1.1f);
    draw_glow_line(sx1, sy1, sx2, sy2, cyan_rim, (cyan_rim & 0x00FFFFFFu) | (110u << 24), 1.1f);
    draw_glow_line(sx2, sy2, sx3, sy3, pink_acc, (pink_acc & 0x00FFFFFFu) | (110u << 24), 1.1f);
    draw_glow_line(sx3, sy3, sx0, sy0, cyan_rim, (cyan_rim & 0x00FFFFFFu) | (110u << 24), 1.1f);
}

static RgbColor lerp_rgb_val(RgbColor a, RgbColor b, float t) {
    if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
    RgbColor out;
    out.r = (uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t);
    out.g = (uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t);
    out.b = (uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t);
    return out;
}

/* Full 6-face 3D spinning & joystick-rotatable retro-synthwave cassette with palette morph + edge ridges */
static void draw_synth_cassette_icon(float cx, float cy, float cs, const RenderState *st, const ZonePalette *pal) {
    float swap_s = sinf(st->cas_swap_anim * 3.1415926f);
    float anim_spin = 0.0f;
    if (st->cas_swap_anim > 0.0f) {
        float p = 1.0f - st->cas_swap_anim;
        if (p < 0.0f) p = 0.0f; else if (p > 1.0f) p = 1.0f;
        float sm = p * p * (3.0f - 2.0f * p);
        anim_spin = (float)st->cas_swap_dir * sm * 6.2831853f;
    }
    float yaw = st->sky_time * 1.15f + st->cas_yaw_off + anim_spin;
    float pitch = 0.28f + st->cas_pitch_off + swap_s * 0.14f;
    float cyaw = cosf(yaw),   syaw = sinf(yaw);
    float cpitch = cosf(pitch), spitch = sinf(pitch);

    cs *= (1.0f + 0.16f * swap_s);
    float hw = 27.0f * cs;
    float hh = 17.0f * cs;
    float hd = 4.8f  * cs;

    RgbColor dark_shell = { 18, 22, 62 };
    RgbColor dark_label = { 24, 14, 52 };
    uint32_t shell_front = rgb_col(lerp_rgb_val(dark_shell, pal->sky_horizon, 0.24f), 248);
    uint32_t shell_back  = rgb_col(lerp_rgb_val(dark_shell, pal->sky_top,     0.20f), 248);
    uint32_t shell_side  = rgb_col(lerp_rgb_val(dark_shell, pal->ui_accent,   0.16f), 248);
    uint32_t shell_top   = rgb_col(lerp_rgb_val(dark_shell, pal->grid_color,  0.22f), 248);
    uint32_t shell_bot   = rgb_col(lerp_rgb_val(dark_shell, pal->sky_top,     0.18f), 248);
    uint32_t label_bg    = rgb_col(lerp_rgb_val(dark_label, pal->ui_accent,   0.18f), 245);
    uint32_t cyan_rim    = rgb_col(pal->grid_color, 245);
    uint32_t pink_acc    = rgb_col(pal->ui_accent, 250);
    uint32_t gold_acc    = rgb_col(pal->sun_top, 235);

    float glow_r = (38.0f + 18.0f * swap_s) * (cs / 1.75f);
    uint8_t glow_a = (uint8_t)(75.0f + 95.0f * swap_s);
    draw_circle_glow(cx, cy + hh + 7.0f, glow_r, rgb_col(pal->ui_accent, glow_a), abgr(0, 0, 0, 0));
    if (st->cas_swap_anim > 0.02f) {
        draw_circle_glow(cx, cy, 48.0f * (cs / 1.75f),
                         rgb_col(pal->grid_color, (uint8_t)(120.0f * swap_s)), abgr(0, 0, 0, 0));
    }

    /* All 6 faces checked via exact camera-space normal (convex prism => visible faces never overlap!) */
    if (cas_normal_z(cyaw, syaw, cpitch, spitch, 0.0f, 1.0f, 0.0f) > 0.01f) {
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         -hw, hh, -hd,  hw, hh, -hd,  hw, hh, hd,  -hw, hh, hd,
                         shell_top, cyan_rim);
        /* Twin write-protect notch recesses on top edge */
        for (int n = -1; n <= 1; n += 2) {
            float nx = (float)n * (hw - 7.0f * cs);
            draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                             nx - 2.4f * cs, hh, -1.8f * cs,  nx + 2.4f * cs, hh, -1.8f * cs,
                             nx + 2.4f * cs, hh,  1.8f * cs,  nx - 2.4f * cs, hh,  1.8f * cs,
                             abgr(5, 3, 14, 240), pink_acc);
        }
    }
    if (cas_normal_z(cyaw, syaw, cpitch, spitch, 0.0f, -1.0f, 0.0f) > 0.01f) {
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         -hw, -hh, hd,  hw, -hh, hd,  hw, -hh, -hd,  -hw, -hh, -hd,
                         shell_bot, pink_acc);
        for (int k = -1; k <= 1; k++) {
            float hx = (float)k * 8.0f * cs;
            draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                             hx - 2.2f * cs, -hh, -2.0f * cs,  hx + 2.2f * cs, -hh, -2.0f * cs,
                             hx + 2.2f * cs, -hh,  2.0f * cs,  hx - 2.2f * cs, -hh,  2.0f * cs,
                             abgr(4, 2, 10, 255), 0);
        }
    }
    if (cas_normal_z(cyaw, syaw, cpitch, spitch, 1.0f, 0.0f, 0.0f) > 0.01f) {
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         hw, hh, hd,  hw, hh, -hd,  hw, -hh, -hd,  hw, -hh, hd,
                         shell_side, cyan_rim);
        for (int g = 0; g < 3; g++) {
            float gy = hh * 0.45f - (float)g * 3.0f * cs;
            float gx0, gy0, gx1, gy1;
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, hw, gy, -hd * 0.7f, &gx0, &gy0);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, hw, gy,  hd * 0.7f, &gx1, &gy1);
            draw_line(gx0, gy0, gx1, gy1, pink_acc);
        }
    }
    if (cas_normal_z(cyaw, syaw, cpitch, spitch, -1.0f, 0.0f, 0.0f) > 0.01f) {
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         -hw, hh, -hd,  -hw, hh, hd,  -hw, -hh, hd,  -hw, -hh, -hd,
                         shell_side, cyan_rim);
        for (int g = 0; g < 3; g++) {
            float gy = hh * 0.45f - (float)g * 3.0f * cs;
            float gx0, gy0, gx1, gy1;
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, -hw, gy, -hd * 0.7f, &gx0, &gy0);
            proj_cas_3d(cx, cy, cyaw, syaw, cpitch, spitch, -hw, gy,  hd * 0.7f, &gx1, &gy1);
            draw_line(gx0, gy0, gx1, gy1, pink_acc);
        }
    }
    if (cas_normal_z(cyaw, syaw, cpitch, spitch, 0.0f, 0.0f, -1.0f) > 0.01f) {
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         hw, hh, -hd,  -hw, hh, -hd,  -hw, -hh, -hd,  hw, -hh, -hd,
                         shell_back, 0);
        draw_cassette_face_detail(cx, cy, st->sky_time, cyaw, syaw, cpitch, spitch,
                                  hw, hh, -hd, 0, cs, cyan_rim, pink_acc, gold_acc, label_bg);
    }
    if (cas_normal_z(cyaw, syaw, cpitch, spitch, 0.0f, 0.0f, 1.0f) > 0.01f) {
        draw_cas_quad_3d(cx, cy, cyaw, syaw, cpitch, spitch,
                         -hw, hh, hd,  hw, hh, hd,  hw, -hh, hd,  -hw, -hh, hd,
                         shell_front, 0);
        draw_cassette_face_detail(cx, cy, st->sky_time, cyaw, syaw, cpitch, spitch,
                                  hw, hh, hd, 1, cs, cyan_rim, pink_acc, gold_acc, label_bg);
    }
}

static uint32_t utf8_next_cp(const char **p) {
    const unsigned char *s = (const unsigned char *)(*p);
    if (!s || !*s) return 0;
    uint32_t cp;
    if (s[0] < 0x80) {
        cp = s[0];
        *p += 1;
    } else if ((s[0] & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x1F) << 6) | (uint32_t)(s[1] & 0x3F);
        *p += 2;
    } else if ((s[0] & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (uint32_t)(s[2] & 0x3F);
        *p += 3;
    } else if ((s[0] & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
             ((uint32_t)(s[2] & 0x3F) << 6) | (uint32_t)(s[3] & 0x3F);
        *p += 4;
    } else {
        cp = '?';
        *p += 1;
    }
    return cp;
}

static void reset_ft_atlas(void) {
    memset(g_ft_cache, 0, sizeof(g_ft_cache));
    memset(g_ft_atlas, 0, sizeof(g_ft_atlas));
    g_atlas_x = 1;
    g_atlas_y = 1;
    g_atlas_row_h = 0;
    g_ft_dirty = 1;
}

static const CachedGlyph *get_ft_glyph(uint32_t cp) {
    uint32_t h = (cp * 2654435761u) & (FT_CACHE_CAP - 1);
    for (int probe = 0; probe < FT_CACHE_CAP; probe++) {
        CachedGlyph *e = &g_ft_cache[(h + (uint32_t)probe) & (FT_CACHE_CAP - 1)];
        if (!e->used) {
            if (FT_Load_Char(g_ft_face, cp, FT_LOAD_RENDER) != 0) return NULL;
            FT_GlyphSlot slot = g_ft_face->glyph;
            int gw = (int)slot->bitmap.width;
            int gh = (int)slot->bitmap.rows;
            if (gw > 64) gw = 64;
            if (gh > 64) gh = 64;

            if (g_atlas_x + gw + 2 > FT_ATLAS_SIZE) {
                g_atlas_x = 1;
                g_atlas_y += g_atlas_row_h + 2;
                g_atlas_row_h = 0;
            }
            if (g_atlas_y + gh + 2 > FT_ATLAS_SIZE) {
                reset_ft_atlas();
                e = &g_ft_cache[h];
            }

            for (int row = 0; row < gh; row++) {
                const uint8_t *src = slot->bitmap.buffer + row * slot->bitmap.pitch;
                for (int col = 0; col < gw; col++) {
                    uint8_t a = (slot->bitmap.pixel_mode == FT_PIXEL_MODE_MONO)
                        ? (((src[col >> 3] >> (7 - (col & 7))) & 1) ? 255 : 0)
                        : src[col];
                    if (a > 0) {
                        g_ft_atlas[(g_atlas_y + row) * FT_ATLAS_SIZE + (g_atlas_x + col)] =
                            ((uint32_t)a << 24) | 0x00FFFFFFu;
                    }
                }
            }

            e->cp = cp;
            e->u = (uint16_t)g_atlas_x;
            e->v = (uint16_t)g_atlas_y;
            e->w = (uint8_t)gw;
            e->h = (uint8_t)gh;
            e->left = (int8_t)slot->bitmap_left;
            e->top = (int8_t)slot->bitmap_top;
            int adv = (int)((slot->advance.x + 32) >> 6);
            e->adv = (uint8_t)(adv > 0 ? adv : (gw > 0 ? gw + 1 : 6));
            e->used = 1;

            g_atlas_x += gw + 2;
            if (gh > g_atlas_row_h) g_atlas_row_h = gh;
            g_ft_dirty = 1;
            return e;
        }
        if (e->cp == cp) return e;
    }
    reset_ft_atlas();
    return NULL;
}

static float measure_text_w(float scale, const char *str) {
    if (!str || !str[0]) return 0.0f;
    if (!g_ft_ready) {
        int cps = 0;
        const char *p = str;
        while (utf8_next_cp(&p) != 0) cps++;
        return (float)cps * 8.0f * scale;
    }
    float w = 0.0f;
    const char *p = str;
    uint32_t cp;
    while ((cp = utf8_next_cp(&p)) != 0) {
        const CachedGlyph *g = get_ft_glyph(cp);
        w += (float)(g ? g->adv : 6) * scale;
    }
    return w;
}

static void draw_text_fallback(float x, float y, float scale, uint32_t col, const char *str) {
    int len = (int)strlen(str);
    if (len > 128) len = 128;

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, FONT_ATLAS_W, FONT_ATLAS_H, FONT_ATLAS_W, g_font_tex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);

    TexVertex *v = (TexVertex *)sceGuGetMemory((size_t)(len * 2) * sizeof(TexVertex));
    int count = 0;
    float cx = floorf(x);
    float cy = floorf(y);
    float step = 8.0f * scale;
    const char *p = str;
    uint32_t cp;

    while ((cp = utf8_next_cp(&p)) != 0 && count < len) {
        uint32_t c = (cp >= 0x20 && cp <= 0x7F) ? cp : '?';
        int idx = (int)(c - 0x20);
        float u0 = (float)((idx % 16) * 8);
        float v0 = (float)((idx / 16) * 8);

        v[count * 2 + 0].u = u0;        v[count * 2 + 0].v = v0;
        v[count * 2 + 0].color = col;   v[count * 2 + 0].x = cx;
        v[count * 2 + 0].y = cy;        v[count * 2 + 0].z = 0.0f;

        v[count * 2 + 1].u = u0 + 8.0f; v[count * 2 + 1].v = v0 + 8.0f;
        v[count * 2 + 1].color = col;   v[count * 2 + 1].x = cx + step;
        v[count * 2 + 1].y = cy + step; v[count * 2 + 1].z = 0.0f;

        count++;
        cx += step;
    }

    if (count > 0) {
        sceGuDrawArray(GU_SPRITES,
                       GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       count * 2, 0, v);
    }
    sceGuDisable(GU_TEXTURE_2D);
}

static void draw_text_ex(float x, float y, float scale, uint32_t col, const char *str, int italic) {
    if (!str || !str[0]) return;
    if (!g_ft_ready) {
        draw_text_fallback(x, y, scale, col, str);
        return;
    }

    const CachedGlyph *glyphs[128];
    int n = 0;
    const char *p = str;
    uint32_t cp;
    while ((cp = utf8_next_cp(&p)) != 0 && n < 128) {
        glyphs[n++] = get_ft_glyph(cp);
    }
    if (n == 0) return;

    if (g_ft_dirty) {
        sceKernelDcacheWritebackInvalidateAll();
        g_ft_dirty = 0;
    }

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, FT_ATLAS_SIZE, FT_ATLAS_SIZE, FT_ATLAS_SIZE, g_ft_atlas);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter((scale == 1.0f && !italic) ? GU_NEAREST : GU_LINEAR,
                   (scale == 1.0f && !italic) ? GU_NEAREST : GU_LINEAR);

    int verts_per = italic ? 6 : 2;
    TexVertex *v = (TexVertex *)sceGuGetMemory((size_t)(n * verts_per) * sizeof(TexVertex));
    int count = 0;
    float cx = floorf(x);
    float base_y = floorf(y + 10.0f * scale);

    for (int i = 0; i < n; i++) {
        const CachedGlyph *g = glyphs[i];
        if (!g) {
            cx += 6.0f * scale;
            continue;
        }
        if (g->w > 0 && g->h > 0) {
            float gx = floorf(cx + (float)g->left * scale);
            float gy = floorf(base_y - (float)g->top * scale);
            float gw = floorf((float)g->w * scale + 0.5f);
            float gh = floorf((float)g->h * scale + 0.5f);
            float u0 = (float)g->u;
            float v0 = (float)g->v;
            float u1 = (float)(g->u + g->w);
            float v1 = (float)(g->v + g->h);

            if (italic) {
                /* Forward typographic italic shear across top vertices */
                float sh = gh * 0.27f;
                int base = count * 6;
                v[base + 0].u = u0; v[base + 0].v = v0; v[base + 0].color = col; v[base + 0].x = gx + sh;      v[base + 0].y = gy;      v[base + 0].z = 0.0f;
                v[base + 1].u = u1; v[base + 1].v = v0; v[base + 1].color = col; v[base + 1].x = gx + gw + sh; v[base + 1].y = gy;      v[base + 1].z = 0.0f;
                v[base + 2].u = u0; v[base + 2].v = v1; v[base + 2].color = col; v[base + 2].x = gx;           v[base + 2].y = gy + gh; v[base + 2].z = 0.0f;
                v[base + 3].u = u1; v[base + 3].v = v0; v[base + 3].color = col; v[base + 3].x = gx + gw + sh; v[base + 3].y = gy;      v[base + 3].z = 0.0f;
                v[base + 4].u = u1; v[base + 4].v = v1; v[base + 4].color = col; v[base + 4].x = gx + gw;      v[base + 4].y = gy + gh; v[base + 4].z = 0.0f;
                v[base + 5].u = u0; v[base + 5].v = v1; v[base + 5].color = col; v[base + 5].x = gx;           v[base + 5].y = gy + gh; v[base + 5].z = 0.0f;
            } else {
                v[count * 2 + 0].u = u0;  v[count * 2 + 0].v = v0;
                v[count * 2 + 0].color = col;
                v[count * 2 + 0].x = gx;  v[count * 2 + 0].y = gy;  v[count * 2 + 0].z = 0.0f;

                v[count * 2 + 1].u = u1;  v[count * 2 + 1].v = v1;
                v[count * 2 + 1].color = col;
                v[count * 2 + 1].x = gx + gw; v[count * 2 + 1].y = gy + gh; v[count * 2 + 1].z = 0.0f;
            }
            count++;
        }
        cx += (float)g->adv * scale;
    }

    if (count > 0) {
        sceGuDrawArray(italic ? GU_TRIANGLES : GU_SPRITES,
                       GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       count * verts_per, 0, v);
    }
    sceGuDisable(GU_TEXTURE_2D);
}

static void draw_text(float x, float y, float scale, uint32_t col, const char *str) {
    draw_text_ex(x, y, scale, col, str, 0);
}

static void draw_text_shadow(float x, float y, float scale, uint32_t col, const char *str) {
    draw_text_ex(x + 1.0f, y + 1.0f, scale, abgr(0, 0, 0, (uint8_t)((col >> 24) * 3 / 4)), str, 0);
    draw_text_ex(x, y, scale, col, str, 0);
}

static void draw_text_italic_shadow(float x, float y, float scale, uint32_t col, const char *str) {
    draw_text_ex(x + 1.0f, y + 1.0f, scale, abgr(0, 0, 0, (uint8_t)((col >> 24) * 3 / 4)), str, 1);
    draw_text_ex(x, y, scale, col, str, 1);
}

static void draw_creator_credit(float cx, float y, float scale, uint8_t alpha,
                                const ZonePalette *pal, int inline_side_by_side) {
    if (alpha < 6) return;
    static const char k_by[] = "Created by: Diego Guerra";
    static const char k_at[] = "@diegoatwar";
    uint32_t col_by = rgb_col(pal->ui_text, alpha);
    uint32_t col_at = rgb_col(pal->grid_color, alpha);
    float s_at = scale * 0.84f;

    if (inline_side_by_side) {
        static const char k_by_pad[] = "Created by: Diego Guerra  ";
        float w1 = measure_text_w(scale, k_by_pad);
        float w2 = measure_text_w(s_at, k_at);
        float x0 = cx - (w1 + w2) * 0.5f;
        draw_text_shadow(x0, y, scale, col_by, k_by_pad);
        draw_text_italic_shadow(x0 + w1, y + 1.2f * scale, s_at, col_at, k_at);
    } else {
        float w1 = measure_text_w(scale, k_by);
        float w2 = measure_text_w(s_at, k_at);
        draw_text_shadow(cx - w1 * 0.5f, y, scale, col_by, k_by);
        draw_text_italic_shadow(cx - w2 * 0.5f, y + 14.0f * scale, s_at, col_at, k_at);
    }
}

/* Helper: draw filled regular dark circle cap for PlayStation face buttons */
static void draw_ps_cap_circle(float cx, float cy, float r, uint8_t alpha) {
    const int segs = 12;
    ColorVertex *v = (ColorVertex *)sceGuGetMemory((size_t)(segs + 2) * sizeof(ColorVertex));
    uint32_t c_mid = abgr(14, 16, 26, (uint8_t)((float)alpha * 0.92f));
    uint32_t c_edge = abgr(28, 32, 48, (uint8_t)((float)alpha * 0.88f));
    v[0].color = c_mid; v[0].x = cx; v[0].y = cy; v[0].z = 0.0f;
    for (int i = 0; i <= segs; i++) {
        float a = (float)i * (6.2831853f / (float)segs);
        v[i + 1].color = c_edge;
        v[i + 1].x = cx + cosf(a) * r;
        v[i + 1].y = cy + sinf(a) * r;
        v[i + 1].z = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, segs + 2, 0, v);
    uint32_t rim = abgr(110, 120, 150, (uint8_t)((float)alpha * 0.72f));
    for (int i = 0; i < segs; i++) {
        draw_line(v[i + 1].x, v[i + 1].y, v[i + 2].x, v[i + 2].y, rim);
    }
}

/* Draws crisp PlayStation hardware buttons ({T}, {S}, {X}, {O}, {<}, {>}, {U}, {D}, {L}, {R}) inline */
static void draw_ps_icon(float x, float y, float sz, char kind, uint8_t alpha) {
    float cx = x + sz * 0.5f;
    float cy = y + sz * 0.5f;
    if (kind == 'T' || kind == 'S' || kind == 'X' || kind == 'O') {
        float cap_r = sz * 0.52f;
        float r = sz * 0.34f;
        draw_ps_cap_circle(cx, cy, cap_r, alpha);
        if (kind == 'T') {
            uint32_t c = abgr(42, 232, 162, alpha); /* PlayStation Emerald Green */
            float ty = cy - r * 0.92f, by = cy + r * 0.82f, hw = r * 0.96f;
            draw_line(cx, ty, cx - hw, by, c);
            draw_line(cx - hw, by, cx + hw, by, c);
            draw_line(cx + hw, by, cx, ty, c);
            draw_line(cx, ty + 0.8f, cx - hw + 0.9f, by - 0.6f, c);
            draw_line(cx + hw - 0.9f, by - 0.6f, cx, ty + 0.8f, c);
        } else if (kind == 'S') {
            uint32_t c = abgr(255, 114, 204, alpha); /* PlayStation Hot Pink */
            float sr = r * 0.82f;
            draw_rect_outline(cx - sr, cy - sr, sr * 2.0f, sr * 2.0f, c);
            draw_rect_outline(cx - sr + 0.6f, cy - sr + 0.6f, sr * 2.0f - 1.2f, sr * 2.0f - 1.2f, c);
        } else if (kind == 'X') {
            uint32_t c = abgr(88, 178, 255, alpha); /* PlayStation Azure Blue */
            float xr = r * 0.82f;
            draw_line(cx - xr, cy - xr, cx + xr, cy + xr, c);
            draw_line(cx + xr, cy - xr, cx - xr, cy + xr, c);
            draw_line(cx - xr + 0.7f, cy - xr, cx + xr, cy + xr - 0.7f, c);
            draw_line(cx + xr - 0.7f, cy - xr, cx - xr, cy + xr - 0.7f, c);
        } else {
            uint32_t c = abgr(255, 84, 88, alpha); /* PlayStation Coral Red */
            const int segs = 14;
            for (int i = 0; i < segs; i++) {
                float a0 = (float)i * (6.2831853f / (float)segs);
                float a1 = (float)(i + 1) * (6.2831853f / (float)segs);
                draw_line(cx + cosf(a0) * r * 0.88f, cy + sinf(a0) * r * 0.88f,
                          cx + cosf(a1) * r * 0.88f, cy + sinf(a1) * r * 0.88f, c);
                draw_line(cx + cosf(a0) * r * 0.74f, cy + sinf(a0) * r * 0.74f,
                          cx + cosf(a1) * r * 0.74f, cy + sinf(a1) * r * 0.74f, c);
            }
        }
        return;
    }

    if (kind == '<' || kind == '>' || kind == 'U' || kind == 'D') {
        /* Real PSP D-Pad arrow key cap housing + crisp < / > / ^ / v directional arrow */
        float hr = sz * 0.48f;
        uint32_t fill_c = abgr(18, 22, 36, (uint8_t)((float)alpha * 0.90f));
        uint32_t rim_c  = abgr(140, 215, 255, (uint8_t)((float)alpha * 0.85f));
        uint32_t arr_c  = abgr(236, 246, 255, alpha);
        draw_rect(cx - hr, cy - hr, hr * 2.0f, hr * 2.0f, fill_c);
        draw_rect_outline(cx - hr, cy - hr, hr * 2.0f, hr * 2.0f, rim_c);
        float ar = sz * 0.27f;
        if (kind == '<') {
            draw_line(cx - ar, cy, cx + ar * 0.85f, cy - ar * 0.95f, arr_c);
            draw_line(cx - ar, cy, cx + ar * 0.85f, cy + ar * 0.95f, arr_c);
            draw_line(cx - ar + 0.8f, cy, cx + ar * 0.85f, cy - ar * 0.65f, arr_c);
            draw_line(cx - ar + 0.8f, cy, cx + ar * 0.85f, cy + ar * 0.65f, arr_c);
        } else if (kind == '>') {
            draw_line(cx + ar, cy, cx - ar * 0.85f, cy - ar * 0.95f, arr_c);
            draw_line(cx + ar, cy, cx - ar * 0.85f, cy + ar * 0.95f, arr_c);
            draw_line(cx + ar - 0.8f, cy, cx - ar * 0.85f, cy - ar * 0.65f, arr_c);
            draw_line(cx + ar - 0.8f, cy, cx - ar * 0.85f, cy + ar * 0.65f, arr_c);
        } else if (kind == 'U') {
            draw_line(cx, cy - ar, cx - ar * 0.95f, cy + ar * 0.85f, arr_c);
            draw_line(cx, cy - ar, cx + ar * 0.95f, cy + ar * 0.85f, arr_c);
            draw_line(cx, cy - ar + 0.8f, cx - ar * 0.65f, cy + ar * 0.85f, arr_c);
            draw_line(cx, cy - ar + 0.8f, cx + ar * 0.65f, cy + ar * 0.85f, arr_c);
        } else {
            draw_line(cx, cy + ar, cx - ar * 0.95f, cy - ar * 0.85f, arr_c);
            draw_line(cx, cy + ar, cx + ar * 0.95f, cy - ar * 0.85f, arr_c);
            draw_line(cx, cy + ar - 0.8f, cx - ar * 0.65f, cy - ar * 0.85f, arr_c);
            draw_line(cx, cy + ar - 0.8f, cx + ar * 0.65f, cy - ar * 0.85f, arr_c);
        }
        return;
    }

    if (kind == 'L' || kind == 'R') {
        /* Rounded PSP L / R shoulder trigger pill */
        float pw = sz * 1.12f, ph = sz * 0.82f;
        float bx = cx - pw * 0.5f, by = cy - ph * 0.5f;
        draw_rect(bx, by, pw, ph, abgr(20, 24, 38, (uint8_t)((float)alpha * 0.90f)));
        draw_rect_outline(bx, by, pw, ph, abgr(165, 225, 255, (uint8_t)((float)alpha * 0.90f)));
        char txt[2] = { kind, '\0' };
        draw_text(cx - 2.6f * (sz / 10.0f), cy - 4.2f * (sz / 10.0f), 0.72f * (sz / 10.0f),
                  abgr(236, 246, 255, alpha), txt);
    }
}

static int is_ps_icon_token(const char *p) {
    if (!p || p[0] != '{' || p[2] != '}') return 0;
    char k = p[1];
    return (k == 'T' || k == 'S' || k == 'X' || k == 'O' ||
            k == '<' || k == '>' || k == 'U' || k == 'D' ||
            k == 'L' || k == 'R');
}

/* Parses strings with {T}, {S}, {X}, {O}, {<}, {>}, {U}, {D}, {L}, {R} tokens */
static void draw_text_with_icons(float x, float y, float scale, uint32_t col, const char *str) {
    char seg[128];
    float cx = x;
    float icon_sz = 10.0f * scale;
    uint8_t a = (uint8_t)(col >> 24);
    const char *p = str;

    while (*p) {
        if (is_ps_icon_token(p)) {
            draw_ps_icon(cx + 0.5f, y + 0.6f * scale, icon_sz, p[1], a);
            cx += icon_sz + ((p[1] == 'L' || p[1] == 'R') ? 3.5f : 2.0f);
            p += 3;
            continue;
        }
        size_t si = 0;
        while (*p && !is_ps_icon_token(p) && si < sizeof(seg) - 1) {
            seg[si++] = *p++;
        }
        seg[si] = '\0';
        draw_text_shadow(cx, y, scale, col, seg);
        cx += measure_text_w(scale, seg);
    }
}

static void draw_custom_media_scene(const AppConfig *cfg, const RenderState *st,
                                    const ZonePalette *pal, const LoopingMedia *media) {
    const uint32_t *px = media_get_current_pixels(media);
    if (!px) {
        draw_rect(0, 0, SCREEN_W, SCREEN_H, rgb_col(pal->sky_top, 255));
        draw_text_shadow(96, 120, 1.0f, rgb_col(pal->ui_text, 255), "No custom media loaded (Settings)");
        return;
    }

    sceKernelDcacheWritebackInvalidateAll();
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, MEDIA_TEX_W, MEDIA_TEX_H, MEDIA_TEX_W, px);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    uint32_t tint = cfg->custom_tint_enabled
        ? lerp_col(pal->ui_accent, pal->grid_color, 0.5f, 255)
        : 0xFFFFFFFFu;

    float zoom = 1.0f + fabsf(st->stick_y) * 0.08f + st->bass * 0.025f * cfg->glow_intensity;
    float w = SCREEN_W * zoom;
    float h = SCREEN_H * zoom;
    float x0 = (SCREEN_W - w) * 0.5f - st->stick_x * 16.0f;
    float y0 = (SCREEN_H - h) * 0.5f - st->stick_y * 10.0f;

    TexVertex *v = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
    v[0].u = 0.0f;               v[0].v = 0.0f;
    v[0].color = tint;           v[0].x = x0;     v[0].y = y0;     v[0].z = 0.0f;
    v[1].u = (float)MEDIA_TEX_W; v[1].v = (float)MEDIA_TEX_H;
    v[1].color = tint;           v[1].x = x0 + w; v[1].y = y0 + h; v[1].z = 0.0f;
    sceGuDrawArray(GU_SPRITES,
                   GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   2, 0, v);
    sceGuDisable(GU_TEXTURE_2D);

    if (cfg->glow_intensity > 0.05f) {
        uint8_t ga = (uint8_t)fminf(180.0f, (30.0f + st->bass * 120.0f) * cfg->glow_intensity);
        uint32_t gc = rgb_col(pal->ui_accent, ga);
        draw_rect(0, 0, SCREEN_W, 3.0f, gc);
        draw_rect(0, SCREEN_H - 3.0f, SCREEN_W, 3.0f, gc);
    }
}

static void draw_vinyl_placeholder(float x, float y, float sz, const ZonePalette *pal, float time_sec) {
    draw_rect(x, y, sz, sz, abgr(18, 10, 32, 235));
    draw_rect_outline(x, y, sz, sz, rgb_col(pal->ui_accent, 210));
    float cx = x + sz * 0.5f;
    float cy = y + sz * 0.5f;
    draw_circle_glow(cx, cy, sz * 0.36f, rgb_col(pal->ui_accent, 140), rgb_col(pal->grid_color, 40));
    float a = time_sec * 2.5f;
    draw_line(cx, cy, cx + cosf(a) * (sz * 0.32f), cy + sinf(a) * (sz * 0.32f), rgb_col(pal->ui_text, 220));
    draw_rect(cx - 3.0f, cy - 3.0f, 6.0f, 6.0f, rgb_col(pal->sun_top, 255));
}

static void draw_cover_art(float x, float y, float sz, const ZonePalette *pal, float time_sec) {
    if (!g_has_cover_tex) {
        draw_vinyl_placeholder(x, y, sz, pal, time_sec);
        return;
    }
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, COVER_ART_SIZE, COVER_ART_SIZE, COVER_ART_SIZE, g_cover_tex);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    TexVertex *v = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
    v[0].u = 0.0f; v[0].v = 0.0f; v[0].color = 0xFFFFFFFFu; v[0].x = x;      v[0].y = y;      v[0].z = 0.0f;
    v[1].u = (float)COVER_ART_SIZE; v[1].v = (float)COVER_ART_SIZE;
    v[1].color = 0xFFFFFFFFu; v[1].x = x + sz; v[1].y = y + sz; v[1].z = 0.0f;
    sceGuDrawArray(GU_SPRITES,
                   GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   2, 0, v);
    sceGuDisable(GU_TEXTURE_2D);
    draw_rect_outline(x, y, sz, sz, rgb_col(pal->ui_accent, 200));
}

static void format_time(float sec, char *out, size_t out_sz) {
    if (sec < 0.0f) sec = 0.0f;
    int s = (int)sec;
    snprintf(out, out_sz, "%02d:%02d", s / 60, s % 60);
}

static void place_hud_rect(const AppConfig *cfg, const RenderState *st,
                           HudPlacementPreset preset, int custom_x, int custom_y,
                           float w, float h, int is_secondary_tr, float *ox, float *oy) {
    int hint_vis = (cfg->show_controls_hint || st->ui_mode == UI_MODE_PAUSE);
    float top_y = hint_vis ? 16.0f : 4.0f;
    float tr_y  = top_y + (is_secondary_tr ? 26.0f : 0.0f);
    float bot_y = (SCREEN_H - 12.0f) - h;
    float x = 14.0f;
    float y = bot_y;

    switch (preset) {
        case HUD_BOTTOM_LEFT:   x = 14.0f; y = bot_y; break;
        case HUD_BOTTOM_CENTER: x = (SCREEN_W - w) * 0.5f; y = bot_y; break;
        case HUD_BOTTOM_RIGHT:  x = SCREEN_W - w - 14.0f; y = bot_y; break;
        case HUD_TOP_LEFT:      x = 14.0f; y = top_y; break;
        case HUD_TOP_RIGHT:     x = SCREEN_W - w - 14.0f; y = tr_y; break;
        case HUD_CENTER_CARD:   x = (SCREEN_W - w) * 0.5f; y = (SCREEN_H - h) * 0.5f; break;
        case HUD_CUSTOM:
            x = (float)custom_x;
            y = (float)custom_y;
            if (!hint_vis && y <= 24.0f) {
                y = fmaxf(4.0f, y - 12.0f);
            } else if (hint_vis && y < 14.0f) {
                y = 14.0f;
            }
            if (x < 0.0f) x = 0.0f;
            if (x > SCREEN_W - w) x = SCREEN_W - w;
            if (y > SCREEN_H - h) y = SCREEN_H - h;
            break;
        default: break;
    }
    *ox = x; *oy = y;
}

static void compute_hud_box(const AppConfig *cfg, const RenderState *st, float *ox, float *oy, float *ow, float *oh) {
    float w = cfg->hud_minimal ? 260.0f : 300.0f;
    float h = cfg->hud_minimal ? 52.0f : 80.0f;
    *ow = w; *oh = h;
    place_hud_rect(cfg, st, cfg->hud_preset, cfg->hud_x, cfg->hud_y, w, h, 1, ox, oy);
}

static void utf8_trunc_copy(const char *src, char *dst, size_t dst_sz, float max_w, float scale) {
    if (!src || dst_sz == 0) return;
    size_t di = 0;
    float w = 0.0f;
    const char *p = src;
    while (*p) {
        const char *prev = p;
        uint32_t cp = utf8_next_cp(&p);
        if (cp == 0) break;
        size_t bytes = (size_t)(p - prev);
        float cw = g_ft_ready
            ? (float)(get_ft_glyph(cp) ? get_ft_glyph(cp)->adv : 6) * scale
            : 8.0f * scale;
        if (w + cw > max_w || di + bytes + 1 > dst_sz) break;
        memcpy(dst + di, prev, bytes);
        di += bytes;
        w += cw;
    }
    dst[di] = '\0';
}

static void scroll_copy(const char *src, char *dst, size_t dst_sz, float max_w, float time_sec) {
    if (!src || dst_sz == 0) return;
    if (measure_text_w(1.0f, src) <= max_w) {
        utf8_trunc_copy(src, dst, dst_sz, max_w, 1.0f);
        return;
    }

    const char *starts[128];
    int ends[128];
    int n_cp = 0;
    const char *p = src;
    while (*p && n_cp < 128) {
        const char *s0 = p;
        if (utf8_next_cp(&p) == 0) break;
        starts[n_cp] = s0;
        ends[n_cp] = (int)(p - s0);
        n_cp++;
    }
    if (n_cp == 0) {
        dst[0] = '\0';
        return;
    }

    int span = n_cp + 4;
    int offset = ((int)(time_sec * 3.5f)) % span;
    size_t di = 0;
    float w = 0.0f;
    for (int i = 0; i < n_cp && di + 4 < dst_sz; i++) {
        int idx = (offset + i) % span;
        if (idx < n_cp) {
            char tmp[8];
            int bl = ends[idx];
            if (bl > 4) bl = 4;
            memcpy(tmp, starts[idx], (size_t)bl);
            tmp[bl] = '\0';
            float cw = measure_text_w(1.0f, tmp);
            if (w + cw > max_w || di + (size_t)bl + 1 > dst_sz) break;
            memcpy(dst + di, tmp, (size_t)bl);
            di += (size_t)bl;
            w += cw;
        } else {
            float cw = 6.0f;
            if (w + cw > max_w || di + 2 > dst_sz) break;
            dst[di++] = ' ';
            w += cw;
        }
    }
    dst[di] = '\0';
}

static void draw_track_hud(const AppConfig *cfg, const RenderState *st,
                           const ZonePalette *pal, const TrackMetadata *meta) {
    if (!cfg->show_hud) return;

    float hx, hy, hw, hh;
    compute_hud_box(cfg, st, &hx, &hy, &hw, &hh);

    draw_rect(hx, hy, hw, hh, abgr(10, 6, 22, 188));
    draw_rect_outline(hx, hy, hw, hh, rgb_col(pal->ui_accent, 215));

    float tx = hx + 10.0f;
    float ty = hy + (cfg->hud_minimal ? 6.0f : 7.0f);
    float art_sz = hh - 16.0f;
    float meter_pad = cfg->show_audio_meter ? 26.0f : 0.0f;
    float text_max_w = hw - 20.0f - meter_pad;

    if (cfg->show_album_art && !cfg->hud_minimal) {
        draw_cover_art(hx + 8.0f, hy + 8.0f, art_sz, pal, st->time_sec);
        tx = hx + art_sz + 16.0f;
        text_max_w = hw - art_sz - 28.0f - meter_pad;
    }
    if (text_max_w < 64.0f) text_max_w = 64.0f;

    char line[160];
    scroll_copy(meta->title, line, sizeof(line), text_max_w, st->time_sec);
    draw_text_shadow(tx, ty, 1.0f, rgb_col(pal->ui_text, 255), line);
    ty += 13.0f;

    scroll_copy(meta->artist, line, sizeof(line), text_max_w, st->time_sec);
    draw_text_shadow(tx, ty, 1.0f, rgb_col(pal->grid_color, 235), line);
    ty += 13.0f;

    if (!cfg->hud_minimal && cfg->show_album_name && meta->has_album) {
        scroll_copy(meta->album, line, sizeof(line), text_max_w, st->time_sec);
        draw_text_shadow(tx, ty, 1.0f, rgb_col(pal->ui_accent, 220), line);
    }

    if (cfg->show_progress_bar) {
        float bar_y = hy + hh - 19.0f;
        float bar_w = (hx + hw - 10.0f) - tx;
        float pos = audio_get_position_sec();
        float dur = audio_get_duration_sec();
        float frac = (dur > 0.1f) ? (pos / dur) : 0.0f;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;

        draw_rect(tx, bar_y, bar_w, 4.0f, abgr(45, 35, 70, 210));
        draw_rect(tx, bar_y, bar_w * frac, 4.0f, rgb_col(pal->ui_accent, 255));

        char t1[16], t2[16], status[64];
        format_time(pos, t1, sizeof(t1));
        format_time(dur, t2, sizeof(t2));
        const char *play_tag = audio_is_paused() ? "II" : (audio_is_playing() ? ">" : "-");
        const char *shf_tag = audio_get_shuffle() ? " SHF" : "";
        RepeatMode rpt = audio_get_repeat();
        const char *rpt_tag = (rpt == REPEAT_ONE) ? " R1" : (rpt == REPEAT_ALL ? " RA" : "");
        if (cfg->bpm_sync_enabled && audio_is_playing()) {
            snprintf(status, sizeof(status), "%s %s/%s %dBPM%s%s",
                     play_tag, t1, t2, (int)(audio_get_bpm() + 0.5f), shf_tag, rpt_tag);
        } else {
            snprintf(status, sizeof(status), "%s %s/%s%s%s", play_tag, t1, t2, shf_tag, rpt_tag);
        }
        draw_text(tx, bar_y + 6.0f, 1.0f, rgb_col(pal->ui_text, 215), status);
    }

    if (cfg->show_audio_meter) {
        float mx = hx + hw - 25.0f;
        float my = hy + (cfg->hud_minimal ? 6.0f : 8.0f);
        float max_bh = cfg->hud_minimal ? 14.0f : 21.0f;
        for (int b = 0; b < 4; b++) {
            float lvl = st->energy * (0.65f + 0.35f * sinf(st->time_sec * 11.0f + (float)b * 1.5f));
            if (b == 0) lvl = st->bass;
            if (lvl > 1.0f) lvl = 1.0f;
            float bh = 2.0f + lvl * (max_bh - 2.0f);
            draw_rect(mx + (float)b * 5.0f, my + (max_bh - bh), 3.0f, bh,
                      lerp_col(pal->grid_color, pal->ui_accent, (float)b / 3.0f, 230));
        }
    }
}

static void draw_speedometer_hud(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    if (!cfg->show_speedo) return;
    float sw = 104.0f, sh = 51.0f;
    float sx, sy;
    place_hud_rect(cfg, st, cfg->speedo_preset, cfg->speedo_x, cfg->speedo_y, sw, sh, 1, &sx, &sy);

    draw_rect(sx, sy, sw, sh, abgr(10, 6, 22, 196));
    draw_rect_outline(sx, sy, sw, sh, rgb_col(pal->grid_color, 225));
    draw_rect(sx + 1.0f, sy + 1.0f, 3.0f, sh - 2.0f, rgb_col(pal->ui_accent, 235));

    int mph = (int)(62.0f * powf(fmaxf(0.05f, st->current_speed), 0.45f) + 0.5f);
    char spdbuf[24];
    snprintf(spdbuf, sizeof(spdbuf), "%3d MPH", mph);
    uint32_t spd_col = st->braking
        ? abgr(255, 75, 95, 255)
        : ((st->boost_timer > 0.0f) ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 255));
    draw_text_shadow(sx + 8.0f, sy + 5.0f, 1.25f, spd_col, spdbuf);

    const int segs = 12;
    float bar_x = sx + 8.0f, bar_w = sw - 14.0f;
    float seg_w = (bar_w - (float)(segs - 1) * 1.5f) / (float)segs;

    /* Bar 1: Live vehicle speed tach */
    float bar1_y = sy + 21.0f;
    float sfrac = fminf(1.0f, fmaxf(0.0f, (float)mph / 280.0f));
    draw_rect(bar_x, bar1_y, bar_w, 4.5f, abgr(28, 20, 48, 220));
    int lit1 = (int)(sfrac * (float)segs + 0.45f);
    for (int i = 0; i < segs; i++) {
        float px = bar_x + (float)i * (seg_w + 1.5f);
        if (i < lit1) {
            uint32_t col = lerp_col(pal->grid_color, (i >= segs - 3) ? pal->sun_top : pal->ui_accent,
                                    (float)i / (float)(segs - 1), 245);
            draw_rect(px, bar1_y + 0.5f, seg_w, 3.5f, col);
        }
    }

    /* Bar 2: Live joystick / brake throttle meter (-1 brake .. 0 idle .. +1 full gas) */
    float bar2_y = sy + 27.0f;
    draw_rect(bar_x, bar2_y, bar_w, 4.5f, abgr(24, 16, 40, 220));
    if (st->braking || st->throttle_input < -0.05f) {
        float bamt = st->braking ? fmaxf(0.45f, -st->throttle_input) : -st->throttle_input;
        int bl = (int)(fminf(1.0f, bamt) * (float)(segs / 2) + 0.5f);
        if (bl < 2) bl = 2;
        for (int i = 0; i < bl && i < segs; i++) {
            float px = bar_x + (float)i * (seg_w + 1.5f);
            draw_rect(px, bar2_y + 0.5f, seg_w, 3.5f, abgr(255, 68, 92, 245));
        }
    } else {
        float tfrac = 0.22f + fmaxf(0.0f, fminf(1.0f, st->throttle_input)) * 0.78f;
        int lit2 = (int)(tfrac * (float)segs + 0.45f);
        if (lit2 < 2) lit2 = 2;
        for (int i = 0; i < lit2 && i < segs; i++) {
            float px = bar_x + (float)i * (seg_w + 1.5f);
            uint32_t col = (i < 2 && st->throttle_input <= 0.05f)
                ? rgb_col(pal->grid_color, 165)
                : lerp_col(pal->grid_color, pal->sun_top, (float)i / (float)(segs - 1), 245);
            draw_rect(px, bar2_y + 0.5f, seg_w, 3.5f, col);
        }
    }

    /* Current song BPM underneath both bars */
    int bpm = audio_is_playing() ? (int)(audio_get_bpm() + 0.5f) : 0;
    char bpmbuf[24];
    if (bpm > 0) snprintf(bpmbuf, sizeof(bpmbuf), "%d BPM", bpm);
    else strcpy(bpmbuf, "--- BPM");
    draw_text(sx + 8.0f, sy + 35.0f, 0.90f, rgb_col(pal->grid_color, 235), bpmbuf);

    /* Pulsing bass beat indicator dot */
    uint8_t beat_a = (uint8_t)(80.0f + fminf(1.0f, st->bass * 1.4f) * 175.0f);
    draw_rect(sx + sw - 12.0f, sy + 37.0f, 5.0f, 5.0f, rgb_col(pal->ui_accent, beat_a));
}

static void draw_score_badge(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    int hint_vis = (cfg->show_controls_hint || st->ui_mode == UI_MODE_PAUSE);
    float top_y = hint_vis ? 16.0f : 4.0f;

    char sbuf[24];
    snprintf(sbuf, sizeof(sbuf), "SCR %06d", st->score);
    draw_rect(388.0f, top_y, 82.0f, 15.0f, abgr(10, 6, 22, 195));
    draw_rect_outline(388.0f, top_y, 82.0f, 15.0f, rgb_col(pal->ui_accent, 225));
    draw_text_shadow(393.0f, top_y + 3.0f, 0.85f, rgb_col(pal->sun_top, 255), sbuf);

    float chip_y = top_y + 17.0f;
    if (st->boost_timer > 0.0f) {
        char bbuf[24];
        snprintf(bbuf, sizeof(bbuf), "1.65x  %.1fs", st->boost_timer);
        float frac = fminf(1.0f, st->boost_timer / 2.5f);
        draw_rect(388.0f, chip_y, 82.0f, 14.0f, abgr(18, 10, 26, 200));
        draw_rect(389.0f, chip_y + 11.5f, 80.0f * frac, 2.0f, rgb_col(pal->sun_top, 255));
        draw_rect_outline(388.0f, chip_y, 82.0f, 14.0f, rgb_col(pal->sun_top, 245));
        draw_text_shadow(392.0f, chip_y + 2.0f, 0.78f, rgb_col(pal->sun_top, 255), bbuf);
        chip_y += 16.0f;
    } else if (st->stun_timer > 0.0f) {
        draw_text_shadow(393.0f, chip_y, 0.85f, abgr(255, 65, 85, 255), "STUNNED!");
        chip_y += 12.0f;
    }

    if (st->mult_timer > 0.0f) {
        int secs = (int)(st->mult_timer + 0.5f);
        char mbuf[16];
        snprintf(mbuf, sizeof(mbuf), "2X %ds", secs);
        uint64_t now_us = sceKernelGetSystemTimeWide();
        float pulse = 0.5f + 0.5f * sinf((float)(now_us / 150000ull));
        uint8_t ma = (uint8_t)(200.0f + pulse * 55.0f);

        draw_rect(388.0f, chip_y, 82.0f, 13.0f, abgr(10, 4, 20, 190));
        draw_rect_outline(388.0f, chip_y, 82.0f, 13.0f, abgr(0x00, 0xe5, 0xff, ma));
        draw_text_shadow(393.0f, chip_y + 2.0f, 0.85f, abgr(0x00, 0xe5, 0xff, 255), mbuf);
        chip_y += 15.0f;
    }

    if (st->has_shield) {
        uint32_t shcol = (st->shield_hit_fx > 0.0f)
            ? abgr(255, 255, 100, 255)
            : abgr(0xff, 0x2e, 0x93, 240);
        draw_rect(388.0f, chip_y, 82.0f, 13.0f, abgr(10, 4, 20, 190));
        draw_rect_outline(388.0f, chip_y, 82.0f, 13.0f, shcol);
        draw_text_shadow(393.0f, chip_y + 2.0f, 0.85f, shcol, "SHIELD");
    }

    /* Pickup popup (floating text, crisp half-length fade) */
    if (st->pickup_popup_timer > 0.0f && st->pickup_popup[0]) {
        float alpha_f = fminf(1.0f, st->pickup_popup_timer * 2.8f);
        if (st->pickup_popup_timer < 0.25f) alpha_f = st->pickup_popup_timer / 0.25f;
        uint8_t pa = (uint8_t)(alpha_f * 240.0f);
        float rise = (1.0f - alpha_f) * 20.0f;
        float pw = measure_text_w(1.0f, st->pickup_popup);
        float px = 240.0f - pw * 0.5f;
        float py = 194.0f - rise;
        draw_rect(px - 6.0f, py - 2.0f, pw + 12.0f, 15.0f, abgr(8, 4, 20, (uint8_t)(pa * 0.7f)));
        draw_rect_outline(px - 6.0f, py - 2.0f, pw + 12.0f, 15.0f, abgr(0xff, 0x2e, 0x93, pa));
        draw_text_shadow(px, py, 1.0f, abgr(0xff, 0xff, 0xdd, pa), st->pickup_popup);
    }
}

static void draw_zone_splash(const RenderState *st, const ZonePalette *pal) {
    if (st->zone_splash_timer <= 0.0f || !st->zone_splash_name[0]) return;
    float alpha_f = fminf(1.0f, st->zone_splash_timer * 3.0f);
    if (st->zone_splash_timer > 1.2f) alpha_f = (1.5f - st->zone_splash_timer) / 0.3f;
    if (alpha_f < 0.0f) alpha_f = 0.0f;
    uint8_t a = (uint8_t)(alpha_f * 235.0f);

    draw_rect(100.0f, 44.0f, 280.0f, 34.0f, abgr(12, 6, 28, (uint8_t)(a * 0.85f)));
    draw_rect_outline(100.0f, 44.0f, 280.0f, 34.0f, rgb_col(pal->ui_accent, a));
    const char *sub = "NOW ENTERING";
    float sw = measure_text_w(1.0f, sub);
    draw_text(240.0f - sw * 0.5f, 47.0f, 1.0f, rgb_col(pal->grid_color, a), sub);
    float zw = measure_text_w(1.25f, st->zone_splash_name);
    draw_text_shadow(240.0f - zw * 0.5f, 60.0f, 1.25f, rgb_col(pal->sun_top, a), st->zone_splash_name);
}

static void draw_volume_bar(const RenderState *st, const ZonePalette *pal) {
    if (st->vol_bar_timer <= 0.0f) return;
    float alpha_f = fminf(1.0f, st->vol_bar_timer * 2.0f);
    uint8_t a = (uint8_t)(alpha_f * 245.0f);

    const int segs = 15;
    float seg_w = 12.0f;
    float gap = 3.0f;
    float total_w = (float)segs * seg_w + (float)(segs - 1) * gap;
    float x0 = (SCREEN_W - total_w) * 0.5f;
    float y0 = SCREEN_H - 9.0f;

    draw_rect(x0 - 8.0f, y0 - 3.0f, total_w + 16.0f, 10.0f, abgr(8, 4, 18, (uint8_t)(a * 0.8f)));
    for (int i = 0; i < segs; i++) {
        float sx = x0 + (float)i * (seg_w + gap);
        uint32_t col = (i < st->vol_level)
            ? rgb_col(pal->ui_accent, a)
            : abgr(45, 35, 65, (uint8_t)(a * 0.6f));
        draw_rect(sx, y0, seg_w, 5.0f, col);
    }
}

static void draw_bottom_theme_badge(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    if (st->theme_badge_timer <= 0.0f) return;
    float alpha = (st->theme_badge_timer < 0.35f) ? (st->theme_badge_timer / 0.35f) : 1.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    uint8_t bg_a = (uint8_t)(190.0f * alpha);
    uint8_t bd_a = (uint8_t)(200.0f * alpha);
    uint8_t tx_a = (uint8_t)(245.0f * alpha);
    if (tx_a < 4) return;
    char tbuf[48];
    snprintf(tbuf, sizeof(tbuf), "THEME: %.26s", config_theme_name(cfg->theme_preset));
    float tw = measure_text_w(0.78f, tbuf) + 12.0f;
    float tx = (SCREEN_W - tw) * 0.5f;
    float ty = (st->vol_bar_timer > 0.0f) ? 245.0f : 256.0f;
    draw_rect(tx, ty, tw, 12.0f, abgr(8, 4, 18, bg_a));
    draw_rect_outline(tx, ty, tw, 12.0f, rgb_col(pal->ui_accent, bd_a));
    draw_text_shadow(tx + 6.0f, ty + 2.0f, 0.78f, rgb_col(pal->sun_top, tx_a), tbuf);
}

static void draw_controls_hint(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    if (!cfg->show_controls_hint && st->ui_mode != UI_MODE_PAUSE) return;
    const char *hint = (st->ui_mode == UI_MODE_PAUSE)
        ? "PAUSED:  {U}{D}:Nav   {X}:Select   START / {O}:Resume"
        : ((cfg->game_mode == GAME_MODE_NORMAL)
            ? "{X}:Theme  {S}:Brake  {T}:HUD  START:Pause"
            : "{X}:Theme  {L}/{R}:Skip  {S}:Albums  {T}:HUD  START:Pause");
    draw_rect(0, 0, SCREEN_W, 13.0f, abgr(6, 4, 16, 185));
    draw_text_with_icons(8.0f, 2.0f, (st->ui_mode == UI_MODE_PAUSE) ? 1.0f : 0.90f,
                         rgb_col(pal->ui_text, 225), hint);
}

/* ==================== MENUS, DIFFICULTY & PS4 ALBUM CAROUSEL ==================== */

int render_menu_visible_rows(const AppConfig *cfg) {
    return cfg->settings_ui_large ? 9 : 13;
}

static void draw_main_menu(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    (void)cfg;
    float afk = st->menu_afk_blend;
    if (afk < 0.0f) afk = 0.0f; else if (afk > 1.0f) afk = 1.0f;
    float smooth_afk = afk * afk * (3.0f - 2.0f * afk);
    float ui_alpha = 1.0f - smooth_afk;

    if (ui_alpha > 0.01f) {
        draw_synth_panel_fade(40.0f, 22.0f, 400.0f, 226.0f, 214, ui_alpha, pal);

        /* Large tight SVG SYNTHRACER 3000 title: shimmer + star sparkles on SYNTHRACER, neon glow on 3000 */
        {
            uint64_t now_us = sceKernelGetSystemTimeWide();
            float anim_t = (float)(now_us / 10000ull) * 0.01f;
            float cyc = fmodf(anim_t, 3.8f);
            float scale = 0.80f;
            float shift_x = (SCREEN_W - LOGO_REF_W * scale) * 0.5f;
            float shift_y = 31.0f;
            float syn_end_x = shift_x + LOGO_SYN_W * scale;
            float shimmer_w = (cyc < 1.15f) ? 30.0f : 0.0f;
            float shimmer_x = (cyc < 1.15f) ? (shift_x - 22.0f + (cyc / 1.15f) * (syn_end_x - shift_x + 44.0f)) : -999.0f;
            float base_glow = 0.40f + 0.22f * sinf(anim_t * 3.4f);
            float surge = (cyc >= 0.82f && cyc < 1.90f) ? sinf(((cyc - 0.82f) / 1.08f) * 3.1415926f) * 0.65f : 0.0f;

            draw_chrome_title(shift_x, shift_y, scale, NULL, NULL, (uint8_t)(255.0f * ui_alpha),
                              shimmer_x, shimmer_w, anim_t, fminf(1.0f, base_glow + surge));
            draw_logo_subtitle(240.0f, 57.0f, (uint8_t)(245.0f * ui_alpha), pal);
            draw_synth_divider_fade(62.0f, 92.0f, 356.0f, ui_alpha, pal);
        }

        static const char *const k_items[4] = {
            "Play: Normal Mode",
            "Play: Freeplay Mode",
            "Play: Display Mode",
            "Settings"
        };

        for (int i = 0; i < 4; i++) {
            float ry = 102.0f + (float)i * 25.0f;
            if (i == st->main_cursor) {
                draw_synth_row_bar_fade(56.0f, ry - 2.0f, 226.0f, 20.0f, ui_alpha, pal);
            }
            uint8_t ta = (uint8_t)((i == st->main_cursor ? 255.0f : 245.0f) * ui_alpha);
            uint32_t col = (i == st->main_cursor) ? rgb_col(pal->sun_top, ta) : rgb_col(pal->ui_text, ta);
            draw_text_shadow(68.0f, ry + 2.0f, 1.08f, col, k_items[i]);
        }

        draw_text_with_icons(52.0f, 208.0f, 0.88f, rgb_col(pal->grid_color, (uint8_t)(235.0f * ui_alpha)),
                             "{U}{D}:Menu   {<}{>}:Tape Color   {X}/START:Select");
        draw_creator_credit(240.0f, 228.0f, 0.82f, (uint8_t)(220.0f * ui_alpha), pal, 1);
    }

    /* Spinning & joystick-rotatable 3D synthwave cassette with smooth palette crossfade */
    int n_themes = THEME_CUSTOM - THEME_OUTRUN_NEON;
    ThemePreset cur_tp  = (ThemePreset)(THEME_OUTRUN_NEON + ((st->cas_theme_idx % n_themes + n_themes) % n_themes));
    ThemePreset prev_tp = (ThemePreset)(THEME_OUTRUN_NEON + ((st->cas_prev_theme_idx % n_themes + n_themes) % n_themes));
    ZonePalette prev_pal, cur_pal, cas_pal;
    config_get_theme_palette(cur_tp, &cur_pal);
    if (st->cas_color_blend < 0.999f && prev_tp != cur_tp) {
        config_get_theme_palette(prev_tp, &prev_pal);
        float cb = st->cas_color_blend;
        if (cb < 0.0f) cb = 0.0f;
        float scb = cb * cb * (3.0f - 2.0f * cb);
        cas_pal = cur_pal;
        cas_pal.sky_top     = lerp_rgb_val(prev_pal.sky_top,     cur_pal.sky_top,     scb);
        cas_pal.sky_horizon = lerp_rgb_val(prev_pal.sky_horizon, cur_pal.sky_horizon, scb);
        cas_pal.sun_top     = lerp_rgb_val(prev_pal.sun_top,     cur_pal.sun_top,     scb);
        cas_pal.grid_color  = lerp_rgb_val(prev_pal.grid_color,  cur_pal.grid_color,  scb);
        cas_pal.ui_accent   = lerp_rgb_val(prev_pal.ui_accent,   cur_pal.ui_accent,   scb);
    } else {
        cas_pal = cur_pal;
    }

    float cas_x = 362.0f + (240.0f - 362.0f) * smooth_afk;
    float cas_y = 148.0f + (132.0f - 148.0f) * smooth_afk;
    float cas_scale = 1.56f + (2.60f - 1.56f) * smooth_afk;
    draw_synth_cassette_icon(cas_x, cas_y, cas_scale, st, &cas_pal);
}

static void draw_difficulty_overlay(const RenderState *st, const ZonePalette *pal) {
    draw_rect(26.0f, 34.0f, 428.0f, 206.0f, abgr(10, 6, 26, 232));
    draw_rect_outline(26.0f, 34.0f, 428.0f, 206.0f, rgb_col(pal->ui_accent, 255));

    const char *hdr = (st->pending_mode == GAME_MODE_FREEPLAY)
        ? "SELECT DIFFICULTY [FREEPLAY]"
        : ((st->pending_mode == GAME_MODE_DISPLAY)
            ? "SELECT DIFFICULTY [DISPLAY]"
            : "SELECT DIFFICULTY [NORMAL]");
    draw_text_shadow(40.0f, 44.0f, 1.12f, rgb_col(pal->sun_top, 255), hdr);

    /* Global High Score on Top Right */
    int gtop = st->scores ? st->scores->global_top_score : 0;
    char gbuf[32];
    snprintf(gbuf, sizeof(gbuf), "TOP SCORE: %04d", gtop);
    float gtw = measure_text_w(1.0f, gbuf);
    draw_text_shadow(442.0f - gtw, 45.0f, 1.0f, rgb_col(pal->grid_color, 250), gbuf);

    /* Scrollable 4-card viewport cycling seamlessly across all 8 difficulties */
    for (int slot = 0; slot < 4; slot++) {
        int i = st->diff_scroll + slot;
        if (i >= DIFF_COUNT) break;
        DifficultyLevel df = (DifficultyLevel)i;
        float cw = 94.0f;
        float ch = 92.0f;
        float cx = 40.0f + (float)slot * 102.0f;
        float cy = 72.0f;
        int sel = (i == st->diff_cursor);

        draw_rect(cx, cy, cw, ch, sel ? rgb_col(pal->ui_accent, 110) : abgr(16, 10, 36, 220));
        draw_rect_outline(cx, cy, cw, ch, sel ? rgb_col(pal->sun_top, 255) : rgb_col(pal->grid_color, 175));

        const char *dname = config_difficulty_name(df);
        float nw = measure_text_w(1.12f, dname);
        draw_text_shadow(cx + (cw - nw) * 0.5f, cy + 12.0f, 1.12f,
                         sel ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 240), dname);

        char spd_str[24], pts_str[24];
        snprintf(spd_str, sizeof(spd_str), "%.2fx Speed", config_difficulty_speed_mult(df));
        snprintf(pts_str, sizeof(pts_str), "%.2fx Score", config_difficulty_score_mult(df));
        float sw = measure_text_w(1.0f, spd_str);
        float pw = measure_text_w(1.0f, pts_str);
        draw_text(cx + (cw - sw) * 0.5f, cy + 44.0f, 1.0f, rgb_col(pal->grid_color, 240), spd_str);
        draw_text(cx + (cw - pw) * 0.5f, cy + 62.0f, 1.0f, rgb_col(pal->ui_accent, 250), pts_str);
    }

    draw_text(29.0f, 112.0f, 1.15f, rgb_col(pal->grid_color, 225), "<");
    draw_text(445.0f, 112.0f, 1.15f, rgb_col(pal->grid_color, 225), ">");

    /* Skinny summary box now shows retro splash text for the highlighted difficulty */
    draw_rect(40.0f, 174.0f, 400.0f, 34.0f, abgr(16, 10, 38, 230));
    draw_rect_outline(40.0f, 174.0f, 400.0f, 34.0f, rgb_col(pal->grid_color, 190));
    const char *desc = config_difficulty_desc((DifficultyLevel)st->diff_cursor);
    float dw = measure_text_w(0.95f, desc);
    draw_text_shadow(240.0f - dw * 0.5f, 185.0f, 0.95f, rgb_col(pal->ui_text, 248), desc);

    char dfoot[72];
    snprintf(dfoot, sizeof(dfoot), "{<}{>}:Diff (%d/%d)   {X}:Choose Album   {O}:Back",
             st->diff_cursor + 1, DIFF_COUNT);
    draw_text_with_icons(44.0f, 219.0f, 1.0f, rgb_col(pal->grid_color, 230), dfoot);
}

static void draw_pause_menu(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    draw_synth_panel(106.0f, 44.0f, 268.0f, 180.0f, 232, pal);
    draw_text_shadow(124.0f, 55.0f, 1.25f, rgb_col(pal->ui_accent, 255), "PAUSED");

    const char *mode_tag = (cfg->game_mode == GAME_MODE_FREEPLAY)
        ? "FREEPLAY"
        : ((cfg->game_mode == GAME_MODE_DISPLAY) ? "DISPLAY" : "NORMAL");
    draw_text(286.0f, 57.0f, 1.0f, rgb_col(pal->sun_top, 235), mode_tag);
    draw_synth_divider(120.0f, 75.0f, 240.0f, pal);

    static const char *const k_pause[6] = {
        "Resume",
        "Albums",
        "Song List",
        "Zones",
        "Settings",
        "Quit to Main Menu"
    };

    for (int i = 0; i < 6; i++) {
        float ry = 85.0f + (float)i * 21.0f;
        if (i == st->pause_cursor) {
            draw_synth_row_bar(120.0f, ry - 2.0f, 240.0f, 17.0f, pal);
        }
        int locked = ((i >= 1 && i <= 3) && cfg->game_mode == GAME_MODE_NORMAL);
        uint32_t col = locked ? abgr(140, 130, 160, 180)
                              : ((i == st->pause_cursor) ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 245));
        draw_text_shadow(130.0f, ry + 1.0f, 1.1f, col, k_pause[i]);
        if (locked) {
            draw_text(254.0f, ry + 2.0f, 1.0f, abgr(160, 145, 180, 190), "[Locked]");
        }
    }
}

static void draw_zones_overlay(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    float scale = cfg->settings_ui_large ? 1.25f : 1.0f;
    float bx = cfg->settings_ui_large ? 20.0f : 56.0f;
    float by = 22.0f;
    float bw = cfg->settings_ui_large ? 440.0f : 368.0f;
    float bh = 228.0f;
    float row_h = cfg->settings_ui_large ? 19.0f : 15.0f;
    int visible = cfg->settings_ui_large ? 9 : 11;

    draw_rect(bx, by, bw, bh, abgr(10, 6, 24, 232));
    draw_rect_outline(bx, by, bw, bh, rgb_col(pal->ui_accent, 255));
    draw_text_shadow(bx + 14.0f, by + 10.0f, scale, rgb_col(pal->ui_accent, 255), "SELECT ZONE (FREEPLAY)");

    for (int i = 0; i < visible; i++) {
        int idx = st->zone_scroll + i;
        if (idx >= ZONE_COUNT) break;
        float ry = by + 32.0f + (float)i * row_h;
        if (idx == st->zone_cursor) {
            draw_rect(bx + 10.0f, ry - 1.0f, bw - 20.0f, row_h - 2.0f, rgb_col(pal->ui_accent, 100));
        }
        uint32_t col = (idx == (int)cfg->freeplay_zone) ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 245);
        draw_text(bx + 18.0f, ry + 1.0f, scale, col, config_zone_name((ZoneId)idx));
    }
    draw_text_with_icons(bx + 14.0f, by + bh - 18.0f, scale, rgb_col(pal->grid_color, 225),
                         "{X}:Jump to Zone   {O}:Back");
}

static void draw_playlist_overlay(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    float scale = cfg->settings_ui_large ? 1.25f : 1.0f;
    float bx = cfg->settings_ui_large ? 12.0f : 28.0f;
    float by = cfg->settings_ui_large ? 14.0f : 22.0f;
    float bw = cfg->settings_ui_large ? 456.0f : 424.0f;
    float bh = cfg->settings_ui_large ? 244.0f : 228.0f;
    float row_h = cfg->settings_ui_large ? 19.0f : 14.0f;
    int visible = render_menu_visible_rows(cfg);

    draw_rect(bx, by, bw, bh, abgr(10, 6, 24, 228));
    draw_rect_outline(bx, by, bw, bh, rgb_col(pal->ui_accent, 255));
    draw_text_shadow(bx + 12.0f, by + 8.0f, scale, rgb_col(pal->ui_accent, 255), "SONG LIST");

    int count = audio_get_track_count();
    if (count == 0) {
        draw_text(bx + 14.0f, by + 44.0f, scale, rgb_col(pal->ui_text, 230), "No .mp3 files found.");
        draw_text_with_icons(bx + 14.0f, by + 64.0f, scale, rgb_col(pal->grid_color, 220),
                             "Use USB Upload in Settings or {S}:Albums");
    } else {
        int cur_playing = audio_get_current_index();
        for (int i = 0; i < visible; i++) {
            int idx = st->playlist_scroll + i;
            if (idx >= count) break;
            float ry = by + (cfg->settings_ui_large ? 30.0f : 28.0f) + (float)i * row_h;
            if (idx == st->playlist_cursor) {
                draw_rect(bx + 8.0f, ry - 1.0f, bw - 16.0f, row_h - 2.0f, rgb_col(pal->ui_accent, 95));
            }
            const TrackEntry *t = audio_get_track(idx);
            char row[160], clipped[144];
            utf8_trunc_copy(t ? t->filename : "", clipped, sizeof(clipped), bw - 38.0f, scale);
            snprintf(row, sizeof(row), "%c %s", (idx == cur_playing) ? '>' : ' ', clipped);
            uint32_t col = (idx == cur_playing) ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 240);
            draw_text(bx + 12.0f, ry + 1.0f, scale, col, row);
        }
    }
    draw_text_with_icons(bx + 12.0f, by + bh - (cfg->settings_ui_large ? 18.0f : 16.0f),
                         scale, rgb_col(pal->grid_color, 220), "{U}{D}:Nav  {X}:Play  {O}:Back");
}

static void sync_carousel_previews(int cursor, int count) {
    if (count <= 0) {
        g_carousel_cached_idx = -1;
        g_carousel_cached_count = 0;
        return;
    }
    if (cursor == g_carousel_cached_idx && count == g_carousel_cached_count) return;
    g_carousel_cached_idx = cursor;
    g_carousel_cached_count = count;

    int indices[3] = {
        (cursor - 1 + count) % count,
        cursor,
        (cursor + 1) % count
    };
    for (int s = 0; s < 3; s++) {
        const AlbumPreview *cached = audio_get_cached_album(indices[s]);
        if (cached) {
            g_carousel_prev[s] = *cached;
            if (cached->has_cover && cached->cover_pixels) {
                memcpy(g_carousel_tex[s], cached->cover_pixels, sizeof(g_carousel_tex[s]));
            }
        } else {
            memset(&g_carousel_prev[s], 0, sizeof(g_carousel_prev[s]));
        }
    }
    sceKernelDcacheWritebackInvalidateAll();
}

static void draw_carousel_cover_slot(int slot, float x, float y, float sz,
                                     const ZonePalette *pal, const char *fallback_label,
                                     float time_sec, int focused) {
    const AlbumPreview *pv = &g_carousel_prev[slot];
    uint8_t dim = focused ? 255 : 135;
    if (pv->has_cover) {
        sceGuEnable(GU_TEXTURE_2D);
        sceGuTexMode(GU_PSM_8888, 0, 0, 0);
        sceGuTexImage(0, COVER_ART_SIZE, COVER_ART_SIZE, COVER_ART_SIZE, g_carousel_tex[slot]);
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);

        uint32_t tint = abgr(dim, dim, dim, 255);
        TexVertex *v = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
        v[0].u = 0.0f; v[0].v = 0.0f; v[0].color = tint; v[0].x = x;      v[0].y = y;      v[0].z = 0.0f;
        v[1].u = (float)COVER_ART_SIZE; v[1].v = (float)COVER_ART_SIZE;
        v[1].color = tint; v[1].x = x + sz; v[1].y = y + sz; v[1].z = 0.0f;
        sceGuDrawArray(GU_SPRITES,
                       GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       2, 0, v);
        sceGuDisable(GU_TEXTURE_2D);
    } else {
        draw_vinyl_placeholder(x, y, sz, pal, focused ? time_sec : 0.0f);
        if (fallback_label && fallback_label[0]) {
            char init[6];
            utf8_trunc_copy(fallback_label, init, sizeof(init), sz - 12.0f, 1.15f);
            float iw = measure_text_w(1.15f, init);
            draw_text_shadow(x + (sz - iw) * 0.5f, y + sz * 0.65f, 1.15f,
                             rgb_col(pal->ui_text, dim), init);
        }
        if (!focused) {
            draw_rect(x, y, sz, sz, abgr(6, 4, 16, 115));
        }
    }

    uint32_t border = focused ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_accent, 140);
    draw_rect_outline(x, y, sz, sz, border);
    if (focused) {
        draw_rect_outline(x - 2.0f, y - 2.0f, sz + 4.0f, sz + 4.0f, rgb_col(pal->ui_accent, 190));
    }
}

static int g_cov_want_armed = 0;
static int g_cov_want_album = -1;
static int g_cov_want_track = -1;
static uint64_t g_cov_debounce_until = 0;

void render_reset_carousel_cache(void) {
    g_carousel_cached_idx = -1;
    g_cov_want_armed = 0;
}

void render_refresh_album_song_cover(int album_index, int track_index) {
    int has_cov = 0;
    /* 0ms hit if this song's cover was already cached in RAM */
    if (audio_try_get_cached_song_cover(album_index, track_index, g_carousel_tex[1], &has_cov)) {
        g_carousel_prev[1].has_cover = has_cov;
        g_cov_want_armed = 0;
        sceKernelDcacheWritebackInvalidateAll();
        return;
    }
    /* Instantly show album's cached cover without freezing, and queue debounced async song cover decode */
    const AlbumPreview *apv = (album_index >= 0) ? audio_get_cached_album(album_index) : NULL;
    if (apv && apv->has_cover && apv->cover_pixels) {
        memcpy(g_carousel_tex[1], apv->cover_pixels, sizeof(g_carousel_tex[1]));
        g_carousel_prev[1].has_cover = 1;
        sceKernelDcacheWritebackInvalidateAll();
    } else if (album_index < 0) {
        g_carousel_prev[1].has_cover = 0;
    }
    g_cov_want_album = album_index;
    g_cov_want_track = track_index;
    g_cov_debounce_until = (uint64_t)sceKernelGetSystemTimeWide() + 90000ull; /* ~90ms debounce when mashing Up/Down */
    g_cov_want_armed = 1;
}

static void draw_shuffle_pill(float x, float y, const ZonePalette *pal) {
    int shf = audio_get_shuffle();
    uint32_t bg = shf ? rgb_col(pal->ui_accent, 210) : abgr(18, 12, 38, 220);
    uint32_t bd = shf ? rgb_col(pal->sun_top, 255) : rgb_col(pal->grid_color, 175);
    uint32_t tc = shf ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 220);
    draw_rect(x, y, 108.0f, 14.0f, bg);
    draw_rect_outline(x, y, 108.0f, 14.0f, bd);
    draw_text_with_icons(x + 5.0f, y + 2.0f, 0.92f, tc,
                         shf ? "{S} SHUFFLE: ON" : "{S} SHUFFLE: OFF");
}

static void draw_albums_overlay(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    /* PS4-style Coverflow Album Selector with Shuffle toggle, starting song picker & per-song cover art */
    draw_rect(14.0f, 14.0f, 452.0f, 246.0f, abgr(8, 4, 22, 224));
    draw_rect_outline(14.0f, 14.0f, 452.0f, 246.0f, rgb_col(pal->ui_accent, 235));

    int count = audio_get_album_count();
    sync_carousel_previews(st->album_cursor, count);

    int expect_al = (count > 0) ? st->album_cursor : -1;
    if (g_cov_want_armed && (uint64_t)sceKernelGetSystemTimeWide() >= g_cov_debounce_until) {
        audio_request_song_cover_async(g_cov_want_album, g_cov_want_track);
        g_cov_want_armed = 0;
    }
    int async_has = 0;
    if (audio_poll_song_cover_async(expect_al, st->album_track_cursor, g_carousel_tex[1], &async_has)) {
        if (async_has) {
            g_carousel_prev[1].has_cover = 1;
            sceKernelDcacheWritebackInvalidateAll();
        }
    }

    /* Top header + Shuffle button pill + Top Score + difficulty pill */
    draw_text_shadow(24.0f, 19.0f, 1.1f, rgb_col(pal->ui_accent, 255), "SELECT ALBUM");
    draw_shuffle_pill(126.0f, 18.0f, pal);

    const char *al_key = (count > 0 && audio_get_album(st->album_cursor))
        ? audio_get_album(st->album_cursor)->name
        : "All Tracks";
    int atop = st->scores ? config_get_album_top_score(st->scores, al_key) : 0;
    char topbuf[32];
    snprintf(topbuf, sizeof(topbuf), "TOP SCORE: %04d", atop);
    float atw = measure_text_w(0.98f, topbuf);
    draw_text_shadow(456.0f - atw, 18.0f, 0.98f, rgb_col(pal->grid_color, 255), topbuf);

    if (st->return_mode == UI_MODE_DIFFICULTY) {
        char dpill[48];
        snprintf(dpill, sizeof(dpill), "%s  %.2fx SPD  %.2fx PTS",
                 config_difficulty_name(cfg->difficulty),
                 config_difficulty_speed_mult(cfg->difficulty),
                 config_difficulty_score_mult(cfg->difficulty));
        float dw = measure_text_w(0.84f, dpill);
        draw_text(456.0f - dw, 31.0f, 0.84f, rgb_col(pal->sun_top, 235), dpill);
    }

    if (count == 0) {
        /* Fallback card if all MP3s sit directly in root ms0:/MUSIC without album folders */
        draw_carousel_cover_slot(1, 188.0f, 34.0f, 104.0f, pal, "ALL", st->time_sec, 1);
        const char *all_lbl = "All Tracks";
        float aw = measure_text_w(1.1f, all_lbl);
        draw_text_shadow(240.0f - aw * 0.5f, 142.0f, 1.1f, rgb_col(pal->sun_top, 255), all_lbl);

        draw_rect(24.0f, 160.0f, 432.0f, 78.0f, abgr(12, 8, 28, 225));
        draw_rect_outline(24.0f, 160.0f, 432.0f, 78.0f, rgb_col(pal->grid_color, 180));
        int tc = audio_get_track_count();
        if (tc == 0) {
            draw_text(34.0f, 174.0f, 1.0f, rgb_col(pal->ui_text, 235), "No MP3 files found in ms0:/MUSIC/");
        } else {
            for (int i = 0; i < 4; i++) {
                int ti = st->album_track_scroll + i;
                if (ti >= tc) break;
                const TrackEntry *t = audio_get_track(ti);
                if (!t) break;
                float ry = 165.0f + (float)i * 17.0f;
                if (ti == st->album_track_cursor) {
                    draw_rect(28.0f, ry - 1.0f, 424.0f, 15.0f, rgb_col(pal->ui_accent, 95));
                }
                char row[160], cname[130];
                utf8_trunc_copy(t->filename, cname, sizeof(cname), 370.0f, 1.0f);
                snprintf(row, sizeof(row), "%02d. %s", ti + 1, cname);
                draw_text(34.0f, ry + 1.0f, 1.0f,
                          (ti == st->album_track_cursor) ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 245),
                          row);
            }
        }
        draw_text_with_icons(24.0f, 243.0f, 1.0f, rgb_col(pal->grid_color, 230),
                             "{U}{D}:Song   {S}:Shuffle   {X}:Drive Now   {O}:Back");
        return;
    }

    /* Far edge peek cards behind left/right when >= 5 albums exist */
    if (count >= 5) {
        draw_rect(26.0f, 54.0f, 54.0f, 54.0f, abgr(16, 10, 32, 185));
        draw_rect_outline(26.0f, 54.0f, 54.0f, 54.0f, rgb_col(pal->grid_color, 95));
        draw_rect(400.0f, 54.0f, 54.0f, 54.0f, abgr(16, 10, 32, 185));
        draw_rect_outline(400.0f, 54.0f, 54.0f, 54.0f, rgb_col(pal->grid_color, 95));
    }

    /* Neighbor albums positioned behind and to Left & Right like PS4 tiles */
    if (count >= 2) {
        int prev_idx = (st->album_cursor - 1 + count) % count;
        int next_idx = (st->album_cursor + 1) % count;
        const FolderEntry *prev_al = audio_get_album(prev_idx);
        const FolderEntry *next_al = audio_get_album(next_idx);

        draw_carousel_cover_slot(0, 62.0f, 46.0f, 74.0f, pal, prev_al ? prev_al->name : "", st->time_sec, 0);
        if (prev_al) {
            char pnl[48];
            utf8_trunc_copy(prev_al->name, pnl, sizeof(pnl), 84.0f, 0.9f);
            float pw = measure_text_w(0.9f, pnl);
            draw_text(100.0f - pw * 0.5f, 124.0f, 0.9f, rgb_col(pal->ui_text, 165), pnl);
        }

        if (count >= 3 || next_idx != prev_idx) {
            draw_carousel_cover_slot(2, 342.0f, 46.0f, 74.0f, pal, next_al ? next_al->name : "", st->time_sec, 0);
            if (next_al) {
                char nnl[48];
                utf8_trunc_copy(next_al->name, nnl, sizeof(nnl), 84.0f, 0.9f);
                float nw = measure_text_w(0.9f, nnl);
                draw_text(380.0f - nw * 0.5f, 124.0f, 0.9f, rgb_col(pal->ui_text, 165), nnl);
            }
        }
    }

    /* Large center focused album/song cover (updates to respective song cover when scrolling) */
    const FolderEntry *cur_al = audio_get_album(st->album_cursor);
    draw_carousel_cover_slot(1, 188.0f, 34.0f, 104.0f, pal, cur_al ? cur_al->name : "", st->time_sec, 1);

    /* Album title + track/parts count centered beneath large cover */
    const AlbumPreview *cpv = &g_carousel_prev[1];
    char title_buf[180], clipped_t[120];
    utf8_trunc_copy(cur_al ? cur_al->name : "", clipped_t, sizeof(clipped_t), 310.0f, 1.05f);
    if (cpv->part_count > 1) {
        snprintf(title_buf, sizeof(title_buf), "%.100s  (%d Parts / %d Tracks)",
                 clipped_t, cpv->part_count, cpv->track_count);
    } else {
        snprintf(title_buf, sizeof(title_buf), "%.100s  (%d Tracks)", clipped_t, cpv->track_count);
    }
    float ctw = measure_text_w(1.0f, title_buf);
    draw_text_shadow(240.0f - ctw * 0.5f, 142.0f, 1.0f, rgb_col(pal->sun_top, 255), title_buf);

    /* Bottom tracklist drawer */
    draw_rect(24.0f, 160.0f, 432.0f, 78.0f, abgr(12, 8, 28, 228));
    draw_rect_outline(24.0f, 160.0f, 432.0f, 78.0f, rgb_col(pal->grid_color, 185));

    int shown_tracks = (cpv->track_count < MAX_PREVIEW_TRACKS) ? cpv->track_count : MAX_PREVIEW_TRACKS;
    if (shown_tracks == 0) {
        draw_text(34.0f, 174.0f, 1.0f, rgb_col(pal->ui_text, 220), "No previewable MP3 tracks found inside folder.");
    } else {
        const int rows = 4;
        for (int i = 0; i < rows; i++) {
            int ti = st->album_track_scroll + i;
            if (ti >= shown_tracks) break;
            float ry = 165.0f + (float)i * 17.0f;
            if (ti == st->album_track_cursor) {
                draw_rect(28.0f, ry - 1.0f, 424.0f, 15.0f, rgb_col(pal->ui_accent, 95));
            }
            char line[160], cname[130];
            utf8_trunc_copy(cpv->track_names[ti], cname, sizeof(cname), 355.0f, 1.0f);
            snprintf(line, sizeof(line), "%02d. %s", ti + 1, cname);
            uint32_t col = (ti == st->album_track_cursor) ? rgb_col(pal->sun_top, 255) : rgb_col(pal->ui_text, 235);
            draw_text(34.0f, ry + 1.0f, 1.0f, col, line);
        }
        char idx_tag[24];
        snprintf(idx_tag, sizeof(idx_tag), "%d/%d", st->album_track_cursor + 1, shown_tracks);
        float iw = measure_text_w(0.85f, idx_tag);
        draw_text(448.0f - iw, 163.0f, 0.85f, rgb_col(pal->grid_color, 210), idx_tag);
    }

    draw_text_with_icons(20.0f, 243.0f, 0.95f, rgb_col(pal->grid_color, 235),
                         "{<}{>}:Album  {U}{D}:Song  {S}:Shuffle  {X}:Play  {O}:Back");
}

static void draw_album_parts_overlay(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    float scale = cfg->settings_ui_large ? 1.25f : 1.0f;
    float bx = cfg->settings_ui_large ? 12.0f : 28.0f;
    float by = cfg->settings_ui_large ? 14.0f : 22.0f;
    float bw = cfg->settings_ui_large ? 456.0f : 424.0f;
    float bh = cfg->settings_ui_large ? 244.0f : 228.0f;
    float row_h = cfg->settings_ui_large ? 19.0f : 14.0f;
    int visible = render_menu_visible_rows(cfg);

    const FolderEntry *parent = audio_get_album(st->selected_album_idx);
    char hdr[160];
    utf8_trunc_copy(parent ? parent->name : "ALBUM PARTS", hdr, sizeof(hdr), bw - 24.0f, scale);

    draw_rect(bx, by, bw, bh, abgr(10, 6, 24, 228));
    draw_rect_outline(bx, by, bw, bh, rgb_col(pal->ui_accent, 255));
    draw_text_shadow(bx + 12.0f, by + 8.0f, scale, rgb_col(pal->ui_accent, 255), hdr);

    int count = audio_get_part_count();
    for (int i = 0; i < visible; i++) {
        int idx = st->part_scroll + i;
        if (idx >= count) break;
        float ry = by + (cfg->settings_ui_large ? 30.0f : 28.0f) + (float)i * row_h;
        if (idx == st->part_cursor) {
            draw_rect(bx + 8.0f, ry - 1.0f, bw - 16.0f, row_h - 2.0f, rgb_col(pal->ui_accent, 95));
        }
        const FolderEntry *pt = audio_get_part(idx);
        char row[160];
        utf8_trunc_copy(pt ? pt->name : "", row, sizeof(row), bw - 28.0f, scale);
        draw_text(bx + 14.0f, ry + 1.0f, scale, rgb_col(pal->ui_text, 245), row);
    }
    draw_text_with_icons(bx + 12.0f, by + bh - (cfg->settings_ui_large ? 18.0f : 16.0f),
                         scale, rgb_col(pal->grid_color, 220), "{>}/{X}:Select  {<}/{O}:Albums");
}

static const SettingId k_root_list[] = {
    SETTING_CAT_GAMEPLAY,
    SETTING_CAT_COLORS,
    SETTING_CAT_UI,
    SETTING_CAT_AUDIO,
    SETTING_USB_UPLOAD,
    SETTING_RESCAN,
    SETTING_SAVE
};

static const SettingId k_gp_norm[] = {
    SETTING_ZONE,
    SETTING_ZONE_CYCLE,
    SETTING_SKIP_ZONE,
    SETTING_CAR,
    SETTING_CAR_THEME,
    SETTING_CURVES
};

static const SettingId k_gp_free[] = {
    SETTING_SCENE,
    SETTING_ZONE,
    SETTING_ZONE_CYCLE,
    SETTING_SKIP_ZONE,
    SETTING_CAR,
    SETTING_CAR_THEME,
    SETTING_ENV,
    SETTING_OBS,
    SETTING_BUFFS,
    SETTING_CURVES,
    SETTING_SPEED,
    SETTING_STEER_SPEED,
    SETTING_MAX_ACCEL
};

static const SettingId k_col_norm[] = {
    SETTING_THEME,
    SETTING_GLOW,
    SETTING_ACCENT_R,
    SETTING_ACCENT_G,
    SETTING_ACCENT_B,
    SETTING_GRID_R,
    SETTING_GRID_G,
    SETTING_GRID_B
};

static const SettingId k_col_free[] = {
    SETTING_THEME,
    SETTING_GLOW,
    SETTING_WAVE,
    SETTING_WAVE_AMT,
    SETTING_MEDIA,
    SETTING_TINT,
    SETTING_ACCENT_R,
    SETTING_ACCENT_G,
    SETTING_ACCENT_B,
    SETTING_GRID_R,
    SETTING_GRID_G,
    SETTING_GRID_B
};

static const SettingId k_ui_list[] = {
    SETTING_UI_SIZE,
    SETTING_SHOW_HUD,
    SETTING_HUD_SIZE,
    SETTING_HUD_LAYOUT,
    SETTING_HUD_X,
    SETTING_HUD_Y,
    SETTING_SHOW_SPEEDO,
    SETTING_SPEEDO_LAYOUT,
    SETTING_SPEEDO_X,
    SETTING_SPEEDO_Y,
    SETTING_SHOW_ART,
    SETTING_SHOW_ALBUM,
    SETTING_SHOW_BAR,
    SETTING_SHOW_METER,
    SETTING_SHOW_HINT
};

static const SettingId k_audio_list[] = {
    SETTING_MENU_BGM,
    SETTING_SFX_VOL,
    SETTING_SFX_BUFF_VOL,
    SETTING_SFX_STUN_VOL,
    SETTING_SFX_PAUSE_VOL,
    SETTING_BPM_SYNC,
    SETTING_ALBUM_END
};

static void get_settings_list(const AppConfig *cfg, int cat, const SettingId **out_list, int *out_count) {
    int is_free = (cfg && (cfg->game_mode == GAME_MODE_FREEPLAY || cfg->game_mode == GAME_MODE_DISPLAY));
    switch (cat) {
        case 1:
            *out_list = is_free ? k_gp_free : k_gp_norm;
            *out_count = is_free ? (int)(sizeof(k_gp_free) / sizeof(k_gp_free[0]))
                                 : (int)(sizeof(k_gp_norm) / sizeof(k_gp_norm[0]));
            break;
        case 2:
            *out_list = is_free ? k_col_free : k_col_norm;
            *out_count = is_free ? (int)(sizeof(k_col_free) / sizeof(k_col_free[0]))
                                 : (int)(sizeof(k_col_norm) / sizeof(k_col_norm[0]));
            break;
        case 3:
            *out_list = k_ui_list;
            *out_count = (int)(sizeof(k_ui_list) / sizeof(k_ui_list[0]));
            break;
        case 4:
            *out_list = k_audio_list;
            *out_count = (int)(sizeof(k_audio_list) / sizeof(k_audio_list[0]));
            break;
        case 0:
        default:
            *out_list = k_root_list;
            *out_count = (int)(sizeof(k_root_list) / sizeof(k_root_list[0]));
            break;
    }
}

int render_settings_item_count(const AppConfig *cfg, int cat) {
    const SettingId *list = NULL;
    int count = 0;
    get_settings_list(cfg, cat, &list, &count);
    return count;
}

SettingId render_get_setting_id(const AppConfig *cfg, int cat, int idx) {
    const SettingId *list = NULL;
    int count = 0;
    get_settings_list(cfg, cat, &list, &count);
    if (!list || idx < 0 || idx >= count) return SETTING_SAVE;
    return list[idx];
}

static void format_sfx_vol_str(char *val, float vol) {
    if (vol <= 0.01f) strcpy(val, "< OFF >");
    else snprintf(val, 28, "< %d%% >", (int)(vol * 100.0f + 0.5f));
}

static void format_setting_row(const AppConfig *cfg, SettingId sid, char *label, char *val) {
    const MediaEntry *me = media_get_entry(cfg->custom_media_index);
    switch (sid) {
        case SETTING_SCENE:      strcpy(label, "Visual Scene");      snprintf(val, 28, "< %.18s >", config_scene_name(cfg->scene_mode)); break;
        case SETTING_ZONE:       strcpy(label, "Active Zone");       snprintf(val, 28, "< %.18s >", config_zone_name(cfg->freeplay_zone)); break;
        case SETTING_CAR:        strcpy(label, "Cruiser Car");       snprintf(val, 28, "< %.18s >", config_car_name(cfg->car_model)); break;
        case SETTING_CAR_THEME:  strcpy(label, "Car Match Theme");   snprintf(val, 28, "< %s >", cfg->car_match_theme ? "Yes" : "No"); break;
        case SETTING_ENV:        strcpy(label, "Buildings & Props"); snprintf(val, 28, "< %s >", cfg->env_objects_enabled ? "ON" : "OFF"); break;
        case SETTING_OBS:        strcpy(label, "Road Obstacles");    snprintf(val, 28, "< %s >", cfg->obstacles_enabled ? "ON" : "OFF"); break;
        case SETTING_BUFFS:      strcpy(label, "Road Buff Rate");    snprintf(val, 28, "< %.18s >", config_buff_rate_name(cfg->buff_rate)); break;
        case SETTING_CURVES:     strcpy(label, "Road Curves");       snprintf(val, 28, "< %s >", cfg->road_curves_enabled ? "ON" : "OFF"); break;
        case SETTING_MEDIA:      strcpy(label, "Uploaded Media");    snprintf(val, 28, "< %.18s >", me ? me->name : "(none)"); break;
        case SETTING_THEME:      strcpy(label, "Theme Preset");      snprintf(val, 28, "< %.18s >", config_theme_name(cfg->theme_preset)); break;
        case SETTING_UI_SIZE:    strcpy(label, "Settings UI Size");  snprintf(val, 28, "< %s >", cfg->settings_ui_large ? "LARGE" : "COMPACT"); break;
        case SETTING_GLOW:       strcpy(label, "Pulse / Glow Power");snprintf(val, 28, "< %.1fx >", cfg->glow_intensity); break;
        case SETTING_SPEED:      strcpy(label, "Grid Scroll Speed"); snprintf(val, 28, "< %.1fx >", cfg->grid_speed); break;
        case SETTING_STEER_SPEED:strcpy(label, "Steering Speed");    snprintf(val, 28, "< %.1fx >", cfg->steer_speed); break;
        case SETTING_MAX_ACCEL:
            strcpy(label, "Max Accel Mult");
            if (cfg->max_accel_mult <= 0.0f) strcpy(val, "< Unlimited >");
            else snprintf(val, 28, "< %.1fx >", cfg->max_accel_mult);
            break;
        case SETTING_SFX_VOL:       strcpy(label, "Menu & UI SFX");       format_sfx_vol_str(val, cfg->sfx_volume); break;
        case SETTING_SFX_BUFF_VOL:  strcpy(label, "Buff / Pickup SFX");   format_sfx_vol_str(val, cfg->sfx_buff_volume); break;
        case SETTING_SFX_STUN_VOL:  strcpy(label, "Stun Hit SFX");        format_sfx_vol_str(val, cfg->sfx_stun_volume); break;
        case SETTING_SFX_PAUSE_VOL: strcpy(label, "Pause / Resume SFX");  format_sfx_vol_str(val, cfg->sfx_pause_volume); break;
        case SETTING_MENU_BGM:      strcpy(label, "Main Menu Music");     snprintf(val, 28, "< %s >", cfg->menu_music_enabled ? "ON" : "OFF"); break;
        case SETTING_BPM_SYNC:      strcpy(label, "BPM Sync Speed");      snprintf(val, 28, "< %s >", cfg->bpm_sync_enabled ? "ON" : "OFF"); break;
        case SETTING_ZONE_CYCLE:
            strcpy(label, "Zone Change Rate");
            if (cfg->zone_switch_songs <= 0) strcpy(val, "< OFF >");
            else snprintf(val, 28, "< Every %d %s >", cfg->zone_switch_songs,
                          (cfg->zone_switch_songs == 1) ? "Song" : "Songs");
            break;
        case SETTING_SKIP_ZONE:     strcpy(label, "Skip Changes Zone");   snprintf(val, 28, "< %s >", cfg->skip_changes_zone ? "ON" : "OFF"); break;
        case SETTING_WAVE:       strcpy(label, "Grid Wave Effect");  snprintf(val, 28, "< %s >", cfg->wave_enabled ? "ON" : "OFF"); break;
        case SETTING_WAVE_AMT:   strcpy(label, "Grid Wave Amount");  snprintf(val, 28, "< %.1fx >", cfg->wave_amount); break;
        case SETTING_TINT:       strcpy(label, "Tint Custom Media"); snprintf(val, 28, "< %s >", cfg->custom_tint_enabled ? "ON" : "OFF"); break;
        case SETTING_ALBUM_END:  strcpy(label, "At End of Album");   snprintf(val, 28, "< %s >", cfg->album_end_mode == ALBUM_END_FADE_MENU ? "FADE TO MENU" : "NEXT ALBUM"); break;
        case SETTING_SHOW_HUD:   strcpy(label, "Show Track HUD");    snprintf(val, 28, "< %s >", cfg->show_hud ? "ON" : "OFF"); break;
        case SETTING_HUD_SIZE:   strcpy(label, "Track HUD Size");    snprintf(val, 28, "< %s >", cfg->hud_minimal ? "Minimal" : "Normal"); break;
        case SETTING_HUD_LAYOUT: strcpy(label, "Track HUD Place");   snprintf(val, 28, "< %s >", config_hud_preset_name(cfg->hud_preset)); break;
        case SETTING_HUD_X:      strcpy(label, "HUD Custom X");      snprintf(val, 28, "< %d >", cfg->hud_x); break;
        case SETTING_HUD_Y:      strcpy(label, "HUD Custom Y");      snprintf(val, 28, "< %d >", cfg->hud_y); break;
        case SETTING_SHOW_SPEEDO:   strcpy(label, "Show Speed");       snprintf(val, 28, "< %s >", cfg->show_speedo ? "ON" : "OFF"); break;
        case SETTING_SPEEDO_LAYOUT: strcpy(label, "Speed Place");      snprintf(val, 28, "< %s >", config_hud_preset_name(cfg->speedo_preset)); break;
        case SETTING_SPEEDO_X:      strcpy(label, "Speed Custom X");   snprintf(val, 28, "< %d >", cfg->speedo_x); break;
        case SETTING_SPEEDO_Y:      strcpy(label, "Speed Custom Y");   snprintf(val, 28, "< %d >", cfg->speedo_y); break;
        case SETTING_SHOW_ART:   strcpy(label, "Show Album Art");    snprintf(val, 28, "< %s >", cfg->show_album_art ? "ON" : "OFF"); break;
        case SETTING_SHOW_ALBUM: strcpy(label, "Show Album Name");   snprintf(val, 28, "< %s >", cfg->show_album_name ? "ON" : "OFF"); break;
        case SETTING_SHOW_BAR:   strcpy(label, "Show Progress Bar"); snprintf(val, 28, "< %s >", cfg->show_progress_bar ? "ON" : "OFF"); break;
        case SETTING_SHOW_METER: strcpy(label, "Show Audio Meter");  snprintf(val, 28, "< %s >", cfg->show_audio_meter ? "ON" : "OFF"); break;
        case SETTING_SHOW_HINT:  strcpy(label, "Show Top Hint Bar"); snprintf(val, 28, "< %s >", cfg->show_controls_hint ? "ON" : "OFF"); break;
        case SETTING_ACCENT_R:   strcpy(label, "UI Accent Red");     snprintf(val, 28, "< %d >", cfg->ui_accent.r); break;
        case SETTING_ACCENT_G:   strcpy(label, "UI Accent Green");   snprintf(val, 28, "< %d >", cfg->ui_accent.g); break;
        case SETTING_ACCENT_B:   strcpy(label, "UI Accent Blue");    snprintf(val, 28, "< %d >", cfg->ui_accent.b); break;
        case SETTING_GRID_R:     strcpy(label, "Grid Neon Red");     snprintf(val, 28, "< %d >", cfg->grid_color.r); break;
        case SETTING_GRID_G:     strcpy(label, "Grid Neon Green");   snprintf(val, 28, "< %d >", cfg->grid_color.g); break;
        case SETTING_GRID_B:     strcpy(label, "Grid Neon Blue");    snprintf(val, 28, "< %d >", cfg->grid_color.b); break;
        case SETTING_USB_UPLOAD:   strcpy(label, "USB Drive Upload");   strcpy(val, "Open"); break;
        case SETTING_RESCAN:       strcpy(label, "Rescan Drive");       strcpy(val, "Run"); break;
        case SETTING_SAVE:         strcpy(label, "Save Settings");      strcpy(val, "Save"); break;
        case SETTING_CAT_GAMEPLAY: strcpy(label, "Gameplay & Driving"); strcpy(val, "[Open >]"); break;
        case SETTING_CAT_COLORS:   strcpy(label, "Colors & Themes");    strcpy(val, "[Open >]"); break;
        case SETTING_CAT_UI:       strcpy(label, "HUD & Display UI");   strcpy(val, "[Open >]"); break;
        case SETTING_CAT_AUDIO:    strcpy(label, "Audio & SFX");        strcpy(val, "[Open >]"); break;
        default: label[0] = '\0'; val[0] = '\0'; break;
    }
}

static void draw_settings_overlay(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    float scale = cfg->settings_ui_large ? 1.25f : 1.0f;
    float bx = cfg->settings_ui_large ? 10.0f : 22.0f;
    float by = cfg->settings_ui_large ? 10.0f : 16.0f;
    float bw = cfg->settings_ui_large ? 460.0f : 436.0f;
    float bh = cfg->settings_ui_large ? 252.0f : 240.0f;
    float row_h = cfg->settings_ui_large ? 19.0f : 14.0f;
    float val_x = cfg->settings_ui_large ? 232.0f : 230.0f;

    uint8_t bg_alpha = (st->settings_cat == 3) ? 145 : 215;
    draw_rect(bx, by, bw, bh, abgr(10, 6, 24, bg_alpha));
    draw_rect_outline(bx, by, bw, bh, rgb_col(pal->ui_accent, 255));

    const char *hdr = "SETTINGS";
    if (st->settings_cat == 1)      hdr = "SETTINGS > GAMEPLAY & DRIVING";
    else if (st->settings_cat == 2) hdr = "SETTINGS > COLORS & THEMES";
    else if (st->settings_cat == 3) hdr = "SETTINGS > HUD & DISPLAY UI";
    else if (st->settings_cat == 4) hdr = "SETTINGS > AUDIO & SFX";
    else if (cfg->game_mode == GAME_MODE_FREEPLAY) hdr = "SETTINGS (FREEPLAY)";
    else if (cfg->game_mode == GAME_MODE_DISPLAY)  hdr = "SETTINGS (DISPLAY)";
    else                                           hdr = "SETTINGS (NORMAL)";
    draw_text_shadow(bx + 12.0f, by + 7.0f, scale, rgb_col(pal->ui_accent, 255), hdr);

    int visible = render_menu_visible_rows(cfg);
    int total = render_settings_item_count(cfg, st->settings_cat);
    for (int i = 0; i < visible; i++) {
        int idx = st->settings_scroll + i;
        if (idx >= total) break;
        float ry = by + (cfg->settings_ui_large ? 29.0f : 26.0f) + (float)i * row_h;
        if (idx == st->settings_cursor) {
            draw_rect(bx + 8.0f, ry - 1.0f, bw - 16.0f, row_h - 2.0f, rgb_col(pal->ui_accent, 100));
        }
        char label[32], val[32];
        format_setting_row(cfg, render_get_setting_id(cfg, st->settings_cat, idx), label, val);
        draw_text(bx + 12.0f, ry + 1.0f, scale, rgb_col(pal->ui_text, 245), label);
        draw_text(val_x, ry + 1.0f, scale, rgb_col(pal->grid_color, 255), val);
    }
    const char *foot = (st->settings_cat == 0)
        ? "{X}/{>}:Open   {T}/{O}:Save & Back"
        : "{<}{>}:Adjust   {X}:Save   {T}/{O}:Categories";
    draw_text_with_icons(bx + 12.0f, by + bh - (cfg->settings_ui_large ? 29.0f : 26.0f),
                         cfg->settings_ui_large ? 1.12f : 0.96f, rgb_col(pal->sun_top, 230), foot);
    draw_creator_credit(bx + bw * 0.5f, by + bh - (cfg->settings_ui_large ? 14.0f : 13.0f),
                        cfg->settings_ui_large ? 0.86f : 0.78f, 220, pal, 1);
}

static void draw_usb_overlay(const RenderState *st, const ZonePalette *pal) {
    draw_rect(44, 68, 392, 134, abgr(10, 6, 24, 235));
    draw_rect_outline(44, 68, 392, 134, rgb_col(pal->ui_accent, 255));
    draw_text_shadow(58, 80, 1.0f, rgb_col(pal->ui_accent, 255), "USB DRIVE UPLOAD MODE");
    draw_text(58, 104, 1.0f, rgb_col(pal->ui_text, 245), st->usb_status);
    draw_text(58, 128, 1.0f, rgb_col(pal->grid_color, 230), "Songs: ms0:/MUSIC/");
    char media_msg[300];
    snprintf(media_msg, sizeof(media_msg), "Media: %s/media/", config_get_app_dir());
    draw_text(58, 142, 1.0f, rgb_col(pal->grid_color, 230), media_msg);
    draw_text_with_icons(58, 174, 1.0f, rgb_col(pal->sun_top, 235), "Press {O} or {X} to disconnect & refresh");
}

/* ============================================================
 *  STARTUP INTRO  — fly-in logo + shimmer + fade to boot
 * ============================================================ */
void render_run_startup_intro(const AppConfig *cfg) {
    ensure_logo_tex();
    warm_ft_ascii();

    ZonePalette pal;
    config_get_effective_palette(cfg, cfg->freeplay_zone, &pal);

    RenderState intro_st;
    memset(&intro_st, 0, sizeof(intro_st));
    intro_st.active_zone = cfg->freeplay_zone;
    intro_st.bass = 0.25f;

    /* Total intro timeline (matches dark synthwave game artstyle):
     *   0.0 – 0.4s   : dark starry sky + sliced sun + grid settle in
     *   0.0 – 1.75s  : separated SVG letters fly in along diagonal arcs at 0.98x large scale
     *   1.55 – 2.0s  : impact shockwave
     *   2.0 – 2.80s  : bright shimmer + 4-point star sparkles sweep strictly on SYNTHRACER
     *   2.6 – 3.30s  : 3000 surges with pink/cyan neon glow (zero shimmer)
     *   3.15 – 3.55s : smooth fade out into Loading Screen
     */

    uint64_t t0 = sceKernelGetSystemTimeWide();
    float glyph_ox[LOGO_GLYPH_COUNT];
    float glyph_oy[LOGO_GLYPH_COUNT];
    for (int i = 0; i < LOGO_GLYPH_COUNT; i++) {
        glyph_ox[i] = 0.0f;
        glyph_oy[i] = -210.0f;
    }

    float intro_dur = 3.55f;
    float scale = 0.98f;
    float shift_x = (SCREEN_W - LOGO_REF_W * scale) * 0.5f;
    float shift_y = 74.0f;
    float syn_end_x = shift_x + LOGO_SYN_W * scale;
    int chime_played = 0;
    int impact_played = 0;

    while (1) {
        uint64_t now = sceKernelGetSystemTimeWide();
        float t = (float)(now - t0) * 1e-6f;
        if (t > intro_dur) break;

        if (!chime_played && t >= 0.04f) {
            audio_play_sfx(SFX_STARTUP_CHIME);
            chime_played = 1;
        }
        if (!impact_played && t >= 1.52f) {
            audio_play_sfx(SFX_STARTUP_IMPACT);
            impact_played = 1;
        }

        SceCtrlData pad;
        sceCtrlPeekBufferPositive(&pad, 1);
        if (pad.Buttons & (PSP_CTRL_CROSS | PSP_CTRL_START)) break;

        intro_st.sky_time = t;
        sceGuStart(GU_DIRECT, g_gu_list);
        sceGuClearColor(rgb_col(pal.sky_top, 255));
        sceGuClear(GU_COLOR_BUFFER_BIT);

        /* 1. Dark game-style synthwave starry sky, sun, zone skyline & grid */
        world_render_main_menu_bg(cfg, &intro_st, cfg->freeplay_zone, &pal);
        draw_scanlines(0.0f, SCREEN_H, 28, t);

        /* Subtle dark fade-in veil during first 0.4s */
        if (t < 0.40f) {
            draw_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, abgr(0, 0, 0, (uint8_t)((1.0f - t / 0.40f) * 210.0f)));
        }

        /* 2. Separated per-letter fly-in arcs */
        for (int i = 0; i < LOGO_GLYPH_COUNT; i++) {
            float delay = (float)i * 0.085f;
            float fly_t = t - delay;
            float start_ox = ((i & 1) ? 1.0f : -1.0f) * (28.0f + (float)(i % 4) * 16.0f);
            float start_oy = -185.0f - (float)(i % 3) * 28.0f;
            if (fly_t <= 0.0f) {
                glyph_ox[i] = start_ox;
                glyph_oy[i] = start_oy;
            } else {
                float p = ease_out_cubic(fminf(1.0f, fly_t / 0.36f));
                glyph_ox[i] = start_ox * (1.0f - p);
                glyph_oy[i] = start_oy * (1.0f - p);
            }
        }

        float glob_alpha = 1.0f;
        if (t > 3.15f) {
            glob_alpha = fmaxf(0.0f, 1.0f - (t - 3.15f) / 0.40f);
        }
        uint8_t base_a = (uint8_t)(glob_alpha * 255.0f);

        /* Shimmer + star sparkles strictly over SYNTHRACER during 2.00s..2.80s */
        float shimmer_w = 0.0f, shimmer_x = -999.0f;
        if (t > 2.00f && t < 2.80f) {
            float sw_t = (t - 2.00f) / 0.80f;
            shimmer_w = 34.0f;
            shimmer_x = shift_x - 20.0f + sw_t * (syn_end_x - shift_x + 40.0f);
        }

        /* 3000 glows steadily once landed, surging bright when shimmer hits end of SYNTHRACER */
        float glow_3k = (t > 1.45f) ? 0.38f : 0.0f;
        if (t > 2.55f && t < 3.25f) {
            float gf = (t - 2.55f) / 0.70f;
            glow_3k = 0.38f + sinf(gf * 3.1415926f) * 0.65f;
        }

        draw_chrome_title(shift_x, shift_y, scale, glyph_ox, glyph_oy,
                          base_a, shimmer_x, shimmer_w, t, glow_3k);

        if (t > 1.65f) {
            float sa = fminf(1.0f, (t - 1.65f) / 0.4f) * glob_alpha;
            draw_logo_subtitle(240.0f, 113.0f, (uint8_t)(sa * 240.0f), &pal);
            draw_creator_credit(240.0f, 214.0f, 0.98f, (uint8_t)(sa * 235.0f), &pal, 0);
        }

        if (t > 1.52f && t < 1.98f) {
            float st2 = (t - 1.52f) / 0.46f;
            float star_r = 26.0f + st2 * 165.0f;
            uint8_t wa = (uint8_t)((1.0f - st2) * 235.0f);
            /* Bold expanding 8-point star-shaped impact flash */
            const int pts = 16; /* 8 outer star tips + 8 inner notches */
            ColorVertex *sv = (ColorVertex *)sceGuGetMemory((size_t)(pts * 3) * sizeof(ColorVertex));
            uint32_t c_core = abgr(255, 252, 235, wa);
            uint32_t c_tip  = rgb_col(pal.sun_top, (uint8_t)(wa * 0.25f));
            float rot = st2 * 0.22f;
            for (int p = 0; p < pts; p++) {
                float a0 = rot + (float)p * (6.2831853f / (float)pts);
                float a1 = rot + (float)(p + 1) * (6.2831853f / (float)pts);
                float r0 = (p & 1) ? (star_r * 0.34f) : star_r;
                float r1 = ((p + 1) & 1) ? (star_r * 0.34f) : star_r;
                sv[p * 3 + 0].color = c_core; sv[p * 3 + 0].x = 240.0f;                        sv[p * 3 + 0].y = 92.0f;                        sv[p * 3 + 0].z = 0.0f;
                sv[p * 3 + 1].color = c_tip;  sv[p * 3 + 1].x = 240.0f + cosf(a0) * r0;        sv[p * 3 + 1].y = 92.0f + sinf(a0) * r0 * 0.62f; sv[p * 3 + 1].z = 0.0f;
                sv[p * 3 + 2].color = c_tip;  sv[p * 3 + 2].x = 240.0f + cosf(a1) * r1;        sv[p * 3 + 2].y = 92.0f + sinf(a1) * r1 * 0.62f; sv[p * 3 + 2].z = 0.0f;
            }
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, pts * 3, 0, sv);
            draw_star_glint(240.0f, 92.0f, star_r * 0.72f, wa);
        }

        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }

    for (int f = 0; f < 16; f++) {
        uint8_t fa = (uint8_t)(f * 16);
        sceGuStart(GU_DIRECT, g_gu_list);
        sceGuClearColor(rgb_col(pal.sky_top, 255));
        sceGuClear(GU_COLOR_BUFFER_BIT);
        world_render_main_menu_bg(cfg, &intro_st, cfg->freeplay_zone, &pal);
        draw_scanlines(0.0f, SCREEN_H, 28, intro_dur + (float)f * 0.02f);
        draw_chrome_title(shift_x, shift_y, scale, NULL, NULL,
                          (255 - fa > 0) ? (uint8_t)(255 - fa) : 0,
                          -999.0f, 0.0f, -1.0f, 0.25f);
        draw_creator_credit(240.0f, 214.0f, 0.98f, (255 - fa > 0) ? (uint8_t)(255 - fa) : 0, &pal, 0);
        draw_rect(0, 0, SCREEN_W, SCREEN_H, abgr(0, 0, 0, fa));
        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }
}

void render_draw_boot_screen(float progress, const char *status, const AppConfig *cfg) {
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    ZonePalette pal;
    config_get_effective_palette(cfg, cfg->freeplay_zone, &pal);

    uint64_t now_us = sceKernelGetSystemTimeWide();
    float anim_t = (float)(now_us / 10000ull) * 0.01f;

    sceGuStart(GU_DIRECT, g_gu_list);
    sceGuClearColor(rgb_col(pal.sky_top, 255));
    sceGuClear(GU_COLOR_BUFFER_BIT);

    /* Match game synthwave aesthetic: starry sky, sliced sun, scrolling wireframe mountains & grid + wireframe car */
    world_render_loading_bg(cfg, progress, anim_t, &pal);

    /* Larger tight SVG SYNTHRACER 3000 title: shimmer + stars on SYNTHRACER only, glow on 3000 */
    float scale = 0.90f;
    float shift_x = (SCREEN_W - LOGO_REF_W * scale) * 0.5f;
    float shift_y = 20.0f;
    float syn_end_x = shift_x + LOGO_SYN_W * scale;
    float cyc = fmodf(anim_t, 3.6f);
    float shimmer_w = (cyc < 1.10f) ? 30.0f : 0.0f;
    float shimmer_x = (cyc < 1.10f) ? (shift_x - 20.0f + (cyc / 1.10f) * (syn_end_x - shift_x + 40.0f)) : -999.0f;
    float base_glow = 0.40f + 0.22f * sinf(anim_t * 3.6f);
    float surge = (cyc >= 0.78f && cyc < 1.80f) ? sinf(((cyc - 0.78f) / 1.02f) * 3.1415926f) * 0.65f : 0.0f;
    draw_chrome_title(shift_x, shift_y, scale, NULL, NULL, 255, shimmer_x, shimmer_w, anim_t,
                      fminf(1.0f, base_glow + surge));
    draw_logo_subtitle(240.0f, 52.0f, 240, &pal);

    /* Cohesive synthwave double-framed footer panel for caching status + progress bar */
    draw_synth_panel(14.0f, 224.0f, SCREEN_W - 28.0f, 40.0f, 215, &pal);

    if (status && status[0]) {
        char clipped[96];
        utf8_trunc_copy(status, clipped, sizeof(clipped), 424.0f, 1.0f);
        float sw = measure_text_w(1.0f, clipped);
        draw_text_shadow(240.0f - sw * 0.5f, 230.0f, 1.0f, rgb_col(pal.ui_text, 245), clipped);
    }

    float bx = 26.0f, by = 247.0f, bw = SCREEN_W - 52.0f, bh = 10.0f;
    draw_rect(bx, by, bw, bh, abgr(14, 8, 32, 235));
    if (progress > 0.01f) {
        draw_rect_grad_v(bx + 1.0f, by + 1.0f, (bw - 2.0f) * progress, bh - 2.0f,
                         rgb_col(pal.grid_color, 255), rgb_col(pal.ui_accent, 235));
    }
    draw_rect_outline(bx, by, bw, bh, rgb_col(pal.ui_accent, 235));

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

void render_frame(const AppConfig *cfg,
                  RenderState *st,
                  const TrackMetadata *meta,
                  const LoopingMedia *custom_media) {
    int in_title_flow = (st->ui_mode == UI_MODE_MAIN_MENU ||
                         st->ui_mode == UI_MODE_DIFFICULTY ||
                         ((st->ui_mode == UI_MODE_ALBUMS || st->ui_mode == UI_MODE_ALBUM_PARTS ||
                           st->ui_mode == UI_MODE_SETTINGS || st->ui_mode == UI_MODE_USB) &&
                          (st->return_mode == UI_MODE_MAIN_MENU || st->return_mode == UI_MODE_DIFFICULTY)));

    ZoneId zone = (in_title_flow || cfg->game_mode == GAME_MODE_FREEPLAY)
        ? cfg->freeplay_zone
        : st->active_zone;
    ZonePalette pal;
    if (!in_title_flow && st->zone_transitioning) {
        ZonePalette p_a, p_b;
        config_get_effective_palette(cfg, st->prev_zone, &p_a);
        config_get_effective_palette(cfg, st->target_zone, &p_b);
        config_blend_palettes(&p_a, &p_b, st->zone_blend, &pal);
    } else {
        config_get_effective_palette(cfg, zone, &pal);
    }

    sceGuStart(GU_DIRECT, g_gu_list);
    sceGuClearColor(rgb_col(pal.sky_top, 255));
    sceGuClear(GU_COLOR_BUFFER_BIT);

    int use_custom = (!in_title_flow &&
                      cfg->game_mode != GAME_MODE_NORMAL &&
                      cfg->scene_mode == SCENE_CUSTOM_MEDIA &&
                      custom_media && custom_media->loaded);
    if (in_title_flow) {
        world_render_main_menu_bg(cfg, st, zone, &pal);
    } else if (use_custom) {
        draw_custom_media_scene(cfg, st, &pal, custom_media);
    } else {
        world_render_scene(cfg, st, &pal);
    }

    if (!in_title_flow) {
        draw_track_hud(cfg, st, &pal, meta);
        if (!use_custom) {
            draw_speedometer_hud(cfg, st, &pal);
            draw_score_badge(cfg, st, &pal);
        }
        draw_controls_hint(cfg, st, &pal);
        draw_zone_splash(st, &pal);
    }

    if (st->ui_mode == UI_MODE_MAIN_MENU) {
        draw_main_menu(cfg, st, &pal);
    } else if (st->ui_mode == UI_MODE_DIFFICULTY) {
        draw_difficulty_overlay(st, &pal);
    } else if (st->ui_mode == UI_MODE_PAUSE) {
        draw_rect(0.0f, 13.0f, SCREEN_W, SCREEN_H - 13.0f, abgr(4, 2, 16, 95));
        draw_scanlines(13.0f, SCREEN_H, 86, st->sky_time);
        draw_pause_menu(cfg, st, &pal);
    } else if (st->ui_mode == UI_MODE_PLAYLIST) {
        draw_playlist_overlay(cfg, st, &pal);
    } else if (st->ui_mode == UI_MODE_ALBUMS) {
        draw_albums_overlay(cfg, st, &pal);
    } else if (st->ui_mode == UI_MODE_ALBUM_PARTS) {
        draw_album_parts_overlay(cfg, st, &pal);
    } else if (st->ui_mode == UI_MODE_ZONES) {
        draw_zones_overlay(cfg, st, &pal);
    } else if (st->ui_mode == UI_MODE_SETTINGS) {
        draw_settings_overlay(cfg, st, &pal);
    } else if (st->ui_mode == UI_MODE_USB) {
        draw_usb_overlay(st, &pal);
    }

    draw_volume_bar(st, &pal);
    if (!in_title_flow) {
        draw_bottom_theme_badge(cfg, st, &pal);
    }

    if (st->toast_timer > 0.0f && st->toast_msg[0]) {
        float tw = measure_text_w(1.0f, st->toast_msg) + 16.0f;
        if (tw > 440.0f) tw = 440.0f;
        float tx = (SCREEN_W - tw) * 0.5f;
        draw_rect(tx, 18.0f, tw, 18.0f, abgr(12, 8, 28, 225));
        draw_rect_outline(tx, 18.0f, tw, 18.0f, rgb_col(pal.sun_top, 255));
        draw_text(tx + 8.0f, 23.0f, 1.0f, rgb_col(pal.ui_text, 255), st->toast_msg);
    }

    if (st->fade_alpha > 0.01f) {
        uint8_t fa = (uint8_t)fminf(255.0f, st->fade_alpha * 255.0f);
        draw_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, abgr(0, 0, 0, fa));
    }

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}
