#include "world.h"
#include "constellations.h"

#include <pspgu.h>
#include <pspkernel.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define ROAD_HALF_W 1.18f
#define SIDEWALK_OUTER_W 1.58f
#define CAR_DEPTH_Z 0.273f

static int obj_is_collected(const RenderState *st, int obj_id) {
    for (int i = 0; i < 8; i++) {
        if (st->collected_ids[i] == obj_id) return 1;
    }
    return 0;
}

static void mark_obj_collected(RenderState *st, int obj_id) {
    st->collected_ids[st->collected_head & 7] = obj_id;
    st->collected_head = (st->collected_head + 1) & 7;
}

static void draw_quad_fill(float x0, float y0, float x1, float y1,
                           float x2, float y2, float x3, float y3, uint32_t col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    v[0].color = col; v[0].x = x0; v[0].y = y0; v[0].z = 0.0f;
    v[1].color = col; v[1].x = x1; v[1].y = y1; v[1].z = 0.0f;
    v[2].color = col; v[2].x = x3; v[2].y = y3; v[2].z = 0.0f;
    v[3].color = col; v[3].x = x2; v[3].y = y2; v[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
}

static void draw_quad_outline(float x0, float y0, float x1, float y1,
                              float x2, float y2, float x3, float y3, uint32_t col) {
    draw_line(x0, y0, x1, y1, col);
    draw_line(x1, y1, x2, y2, col);
    draw_line(x2, y2, x3, y3, col);
    draw_line(x3, y3, x0, y0, col);
}

uint32_t lerp_col(RgbColor a, RgbColor b, float t, uint8_t alpha) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    uint8_t r = (uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t);
    uint8_t g = (uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t);
    uint8_t bl = (uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t);
    return abgr(r, g, bl, alpha);
}

RgbColor boost_rgb(RgbColor c, float factor) {
    int r = (int)((float)c.r * factor);
    int g = (int)((float)c.g * factor);
    int b = (int)((float)c.b * factor);
    RgbColor out = {
        (uint8_t)(r > 255 ? 255 : (r < 0 ? 0 : r)),
        (uint8_t)(g > 255 ? 255 : (g < 0 ? 0 : g)),
        (uint8_t)(b > 255 ? 255 : (b < 0 ? 0 : b))
    };
    return out;
}

void draw_rect(float x, float y, float w, float h, uint32_t col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(2 * sizeof(ColorVertex));
    v[0].color = col; v[0].x = x;     v[0].y = y;     v[0].z = 0.0f;
    v[1].color = col; v[1].x = x + w; v[1].y = y + h; v[1].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}

void draw_rect_grad_v(float x, float y, float w, float h, uint32_t top_col, uint32_t bot_col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    v[0].color = top_col; v[0].x = x;     v[0].y = y;     v[0].z = 0.0f;
    v[1].color = top_col; v[1].x = x + w; v[1].y = y;     v[1].z = 0.0f;
    v[2].color = bot_col; v[2].x = x;     v[2].y = y + h; v[2].z = 0.0f;
    v[3].color = bot_col; v[3].x = x + w; v[3].y = y + h; v[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
}

static void draw_rect_grad_h(float x, float y, float w, float h, uint32_t left_col, uint32_t right_col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    v[0].color = left_col;  v[0].x = x;     v[0].y = y;     v[0].z = 0.0f;
    v[1].color = right_col; v[1].x = x + w; v[1].y = y;     v[1].z = 0.0f;
    v[2].color = left_col;  v[2].x = x;     v[2].y = y + h; v[2].z = 0.0f;
    v[3].color = right_col; v[3].x = x + w; v[3].y = y + h; v[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
}

void draw_rect_outline(float x, float y, float w, float h, uint32_t col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(5 * sizeof(ColorVertex));
    v[0].color = col; v[0].x = x;     v[0].y = y;     v[0].z = 0.0f;
    v[1].color = col; v[1].x = x + w; v[1].y = y;     v[1].z = 0.0f;
    v[2].color = col; v[2].x = x + w; v[2].y = y + h; v[2].z = 0.0f;
    v[3].color = col; v[3].x = x;     v[3].y = y + h; v[3].z = 0.0f;
    v[4].color = col; v[4].x = x;     v[4].y = y;     v[4].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_LINE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 5, 0, v);
}

void draw_line(float x0, float y0, float x1, float y1, uint32_t col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(2 * sizeof(ColorVertex));
    v[0].color = col; v[0].x = x0; v[0].y = y0; v[0].z = 0.0f;
    v[1].color = col; v[1].x = x1; v[1].y = y1; v[1].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}

void draw_glow_line(float x0, float y0, float x1, float y1, uint32_t core_col, uint32_t glow_col, float half_w) {
    draw_line(x0, y0, x1, y1, core_col);
    if (half_w <= 0.2f || (glow_col >> 24) == 0) return;

    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float nx = (-dy / len) * half_w;
    float ny = (dx / len) * half_w;

    ColorVertex *v = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    v[0].color = glow_col; v[0].x = x0 + nx; v[0].y = y0 + ny; v[0].z = 0.0f;
    v[1].color = glow_col; v[1].x = x0 - nx; v[1].y = y0 - ny; v[1].z = 0.0f;
    v[2].color = glow_col; v[2].x = x1 + nx; v[2].y = y1 + ny; v[2].z = 0.0f;
    v[3].color = glow_col; v[3].x = x1 - nx; v[3].y = y1 - ny; v[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0x00FFFFFF);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
}

void draw_circle_glow(float cx, float cy, float radius, uint32_t center_col, uint32_t edge_col) {
    const int segs = 32;
    ColorVertex *v = (ColorVertex *)sceGuGetMemory((size_t)(segs + 2) * sizeof(ColorVertex));
    v[0].color = center_col; v[0].x = cx; v[0].y = cy; v[0].z = 0.0f;
    for (int i = 0; i <= segs; i++) {
        float ang = (float)i * (6.2831853f / (float)segs);
        v[i + 1].color = edge_col;
        v[i + 1].x = cx + cosf(ang) * radius;
        v[i + 1].y = cy + sinf(ang) * radius;
        v[i + 1].z = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0x00FFFFFF);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, segs + 2, 0, v);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
}

/* ==================== SKY: STARS, CONSTELLATIONS & SHOOTING STARS ==================== */

static void draw_constellation_edges(float ox, float oy, float scale, float time_sec, float fade,
                                     const StarEdge *edges, int n_edges,
                                     uint32_t star_col, uint32_t line_col,
                                     uint32_t glow_col, int glow_special) {
    if (fade <= 0.02f) return;
    if (fade > 1.0f) fade = 1.0f;

    uint32_t l_col = (line_col & 0x00FFFFFFu) | ((uint32_t)((float)(line_col >> 24) * fade) << 24);
    uint32_t g_col = (glow_col & 0x00FFFFFFu) | ((uint32_t)((float)(glow_col >> 24) * fade) << 24);
    for (int i = 0; i < n_edges; i++) {
        float x0 = ox + edges[i].x0 * scale;
        float y0 = oy + edges[i].y0 * scale;
        float x1 = ox + edges[i].x1 * scale;
        float y1 = oy + edges[i].y1 * scale;
        float tw = 0.65f + 0.35f * sinf(time_sec * 3.0f + (float)i * 1.1f);
        if (glow_special) {
            draw_glow_line(x0, y0, x1, y1, l_col, g_col, 1.3f);
            uint8_t ha = (uint8_t)(115.0f * tw * fade);
            draw_circle_glow(x0, y0, 4.5f, (glow_col & 0x00FFFFFFu) | ((uint32_t)ha << 24), abgr(0, 0, 0, 0));
            draw_circle_glow(x1, y1, 4.5f, (glow_col & 0x00FFFFFFu) | ((uint32_t)ha << 24), abgr(0, 0, 0, 0));
        } else {
            draw_line(x0, y0, x1, y1, l_col);
        }
        uint32_t sc = (star_col & 0x00FFFFFFu) | ((uint32_t)((float)(star_col >> 24) * tw * fade) << 24);
        draw_rect(x0 - 1.0f, y0 - 1.0f, 2.0f, 2.0f, sc);
        draw_rect(x1 - 1.0f, y1 - 1.0f, 2.0f, 2.0f, sc);
    }
}

static void draw_natural_constellation_slot(float t_offset, float period, float base_x, float x_span,
                                            float pan, const RenderState *st) {
    float t = st->sky_time + t_offset;
    if (t < 0.0f) return;
    uint32_t epoch = (uint32_t)(t / period);
    float u = (t - (float)epoch * period) / period;

    /* Smooth natural celestial fade-in -> linger -> fade-out -> brief empty sky */
    float fade = 0.0f;
    if (u < 0.16f) fade = u / 0.16f;
    else if (u < 0.74f) fade = 1.0f;
    else if (u < 0.90f) fade = (0.90f - u) / 0.16f;
    else return;
    fade = fade * fade * (3.0f - 2.0f * fade);

    uint32_t h = (epoch + 1u) * 2654435761u ^ (uint32_t)(base_x * 131.0f);
    h ^= h >> 15;
    h *= 2246822519u;

    float cx = base_x + (float)((h >> 8) % (uint32_t)x_span) + pan + (u - 0.45f) * 10.0f;
    float cy = 14.0f + (float)((h >> 14) % 18u);

    /* ~22% chance for a colored glowing reference constellation, otherwise 1 of 43 real constellations */
    if (((h >> 2) % 9u) < 2u) {
        int rid = (int)((h >> 6) % (uint32_t)REF_CONSTELLATION_COUNT);
        const RefConstellationDef *rf = &k_ref_constellations[rid];
        draw_constellation_edges(cx, cy, rf->scale, st->sky_time, fade,
                                 rf->edges, rf->count,
                                 abgr(rf->sr, rf->sg, rf->sb, 255),
                                 abgr(rf->lr, rf->lg, rf->lb, 205),
                                 abgr(rf->gr, rf->gg, rf->gb, 120), 1);
    } else {
        int aid = (int)((h >> 6) % (uint32_t)REAL_CONSTELLATION_COUNT);
        const RealConstellationDef *rc = &k_real_constellations[aid];
        draw_constellation_edges(cx, cy, rc->scale, st->sky_time, fade,
                                 rc->edges, rc->count,
                                 abgr(255, 250, 255, 220),
                                 abgr(200, 225, 255, 68), 0, 0);
    }
}

/* Draws a 4-point starburst sparkle (plus optional diagonal rays) for sky stars */
static void draw_star_flare(float sx, float sy, float arm_len, uint32_t core_col, uint32_t ray_col, int eight_point) {
    draw_glow_line(sx - arm_len, sy, sx + arm_len, sy, ray_col, ray_col, 0.5f);
    draw_glow_line(sx, sy - arm_len, sx, sy + arm_len, ray_col, ray_col, 0.5f);
    if (eight_point && arm_len >= 2.2f) {
        float d = arm_len * 0.55f;
        draw_line(sx - d, sy - d, sx + d, sy + d, ray_col);
        draw_line(sx - d, sy + d, sx + d, sy - d, ray_col);
    }
    draw_rect(sx - 0.9f, sy - 0.9f, 1.8f, 1.8f, core_col);
}

/* Main-menu-only easter egg star twinkling "I hope you enjoy" in ITU Morse code. */
static float morse_star_intensity(float t) {
    static const char k_morse[] = ".. / .... --- .--. . / -.-- --- ..- / . -. .--- --- -.--";
    const float u = 0.14f;
    float total = 0.0f;
    for (int i = 0; k_morse[i]; i++) {
        char c = k_morse[i];
        if (c == '.') total += 2.0f * u;
        else if (c == '-') total += 4.0f * u;
        else if (c == ' ' || c == '/') total += 2.0f * u;
    }
    total += 14.0f * u;
    float phase = fmodf(t, total);
    float cur = 0.0f;
    for (int i = 0; k_morse[i]; i++) {
        char c = k_morse[i];
        if (c == '.' || c == '-') {
            float on_len = (c == '.') ? u : (3.0f * u);
            if (phase >= cur && phase < cur + on_len) {
                float p = (phase - cur) / on_len;
                if (p < 0.15f) return p / 0.15f;
                if (p > 0.85f) return (1.0f - p) / 0.15f;
                return 1.0f;
            }
            cur += on_len + u;
        } else if (c == ' ' || c == '/') {
            cur += 2.0f * u;
            if (phase < cur) return 0.0f;
        }
    }
    return 0.0f;
}

static void draw_sky_constellations_and_meteors(const ZonePalette *pal, const RenderState *st) {
    /* Rich multi-layer twinkling background stars + star-shaped sparkles */
    for (int i = 0; i < 76; i++) {
        uint32_t h = (uint32_t)(i * 2654435761u ^ 0x9E3779B9u);
        float sx = (float)(h % 480) - st->stick_x * (6.0f + (float)(i % 3) * 3.0f);
        if (sx < 0.0f) sx += 480.0f;
        if (sx >= 480.0f) sx -= 480.0f;
        float sy = (float)((h >> 9) % (int)(HORIZON_Y - 14.0f)) + 5.0f;
        float spd = 1.6f + (float)((h >> 20) % 7) * 0.48f;
        float raw = 0.5f + 0.5f * sinf(st->sky_time * spd + (float)i * 1.73f);
        float tw = 0.22f + 0.78f * raw * raw;
        uint8_t a = (uint8_t)fminf(255.0f, (115.0f + st->energy * 110.0f) * tw);

        uint32_t col;
        switch ((h >> 4) & 3u) {
            case 0:  col = abgr(255, 248, 255, a); break;
            case 1:  col = abgr(175, 235, 255, a); break;
            case 2:  col = abgr(255, 226, 175, a); break;
            default: col = abgr(255, 196, 235, a); break;
        }

        if ((i % 4) == 0) {
            float arm = 2.0f + tw * 2.4f;
            uint32_t ray = (col & 0x00FFFFFFu) | ((uint32_t)(a * 3u / 4u) << 24);
            draw_star_flare(sx, sy, arm, col, ray, (h & 8u) != 0);
        } else if ((i & 1) == 0) {
            draw_rect(sx, sy, 1.6f, 1.6f, col);
        } else {
            draw_rect(sx, sy, 1.1f, 1.1f, col);
        }
    }

    /* Secret star visible only in Main Menu: twinkles "I hope you enjoy" in Morse code */
    if (st->ui_mode == UI_MODE_MAIN_MENU) {
        float pulse = morse_star_intensity(st->sky_time);
        float mx = 456.0f - st->stick_x * 10.0f;
        float my = 38.0f;
        uint8_t core_a = (uint8_t)(42.0f + 213.0f * pulse);
        uint8_t ray_a  = (uint8_t)(28.0f + 195.0f * pulse);
        if (pulse > 0.05f) {
            draw_circle_glow(mx, my, 4.5f + pulse * 5.0f, abgr(255, 235, 175, (uint8_t)(85.0f * pulse)), abgr(0, 0, 0, 0));
        }
        draw_star_flare(mx, my, 1.8f + pulse * 4.4f,
                        abgr(255, 250, 225, core_a), abgr(255, 225, 145, ray_a), 1);
    }

    /* Independent drifting constellations that fade in and out naturally regardless of songs or zones */
    float pan = -st->stick_x * 14.0f;
    draw_natural_constellation_slot(4.0f,  22.0f,  28.0f, 88.0f, pan, st);
    draw_natural_constellation_slot(15.5f, 25.0f, 326.0f, 82.0f, pan, st);

    /* Periodic shooting star streaking across sky every ~7.5 seconds */
    float cyc = fmodf(st->sky_time, 7.5f);
    if (cyc < 0.75f) {
        float p = cyc / 0.75f;
        int idx = (int)(st->sky_time / 7.5f);
        float sx0 = (idx & 1) ? (380.0f - p * 170.0f) : (70.0f + p * 170.0f);
        float sy0 = 18.0f + p * 48.0f;
        float tx = (idx & 1) ? (sx0 + 36.0f) : (sx0 - 36.0f);
        float ty = sy0 - 11.0f;
        uint8_t a = (uint8_t)((1.0f - fabsf(p * 2.0f - 1.0f)) * 240.0f);
        draw_glow_line(tx, ty, sx0, sy0, abgr(255, 255, 255, a), rgb_col(pal->sun_top, (uint8_t)(a * 0.7f)), 1.3f);
        draw_star_flare(sx0, sy0, 2.8f, abgr(255, 255, 255, a), rgb_col(pal->sun_top, (uint8_t)(a * 0.8f)), 1);
    }
}

/* ==================== SUN & ZONE HORIZON LANDMARKS ==================== */

#define SUN_TEX_SIZE 128
#define SUN_PIX_RES  80
static uint32_t __attribute__((aligned(16))) g_sun_tex[SUN_TEX_SIZE * SUN_TEX_SIZE];

static void draw_synthwave_sun(const AppConfig *cfg, const ZonePalette *pal,
                               float cx, float horizon_y, float time_sec, float bass) {
    float radius = 58.0f + bass * 4.5f * cfg->glow_intensity;
    float cy = horizon_y - 16.0f;

    float glow_alpha = (0.28f + bass * 0.55f) * cfg->glow_intensity;
    if (glow_alpha > 1.0f) glow_alpha = 1.0f;
    uint8_t ga = (uint8_t)(glow_alpha * 140.0f);
    if (ga > 4) {
        draw_circle_glow(cx, cy, radius * 1.95f,
                         lerp_col(pal->sun_bottom, pal->sun_top, 0.4f, ga), abgr(0, 0, 0, 0));
        draw_circle_glow(cx, cy, radius * 1.38f,
                         rgb_col(pal->sun_top, (uint8_t)(ga * 0.85f)), abgr(0, 0, 0, 0));
    }

    /* Finer retro Bayer-dithered gradient texture (80x80 mapped onto smooth vector circle) */
    RgbColor ctop = boost_rgb(pal->sun_top, 1.0f + bass * 0.22f * cfg->glow_intensity);
    RgbColor cbot = boost_rgb(pal->sun_bottom, 1.0f + bass * 0.25f * cfg->glow_intensity);
    RgbColor cmid = {
        (uint8_t)(((int)ctop.r + (int)cbot.r) / 2 + 28 > 255 ? 255 : ((int)ctop.r + (int)cbot.r) / 2 + 28),
        (uint8_t)(((int)ctop.g + (int)cbot.g) / 2),
        (uint8_t)(((int)ctop.b + (int)cbot.b) / 2)
    };
    uint32_t bands[6] = {
        rgb_col(ctop, 255),
        lerp_col(ctop, cmid, 0.35f, 255),
        lerp_col(ctop, cmid, 0.72f, 255),
        rgb_col(cmid, 255),
        lerp_col(cmid, cbot, 0.52f, 255),
        rgb_col(cbot, 255)
    };

    static const float k_bayer2[2][2] = { { -0.34f, 0.20f }, { 0.34f, -0.16f } };
    for (int py = 0; py < SUN_PIX_RES; py++) {
        float yf = (float)py / (float)(SUN_PIX_RES - 1);
        float grad_pos = yf * 5.0f;
        for (int px = 0; px < SUN_PIX_RES; px++) {
            int idx = (int)floorf(grad_pos + 0.5f + k_bayer2[py & 1][px & 1]);
            if (idx < 0) idx = 0;
            if (idx > 5) idx = 5;
            g_sun_tex[py * SUN_TEX_SIZE + px] = bands[idx];
        }
    }
    sceKernelDcacheWritebackInvalidateAll();

    float y_top = cy - radius;
    float y_vis_bot = fminf(horizon_y, cy + radius);
    if (y_vis_bot <= y_top + 1.0f) return;

    /* Classic synthwave sun: 5 horizontal cutouts rising from horizon and tapering cleanly to 0 */
    float frac = fmodf(time_sec * 0.45f, 1.0f);
    float dome_end = y_top + (y_vis_bot - y_top) * 0.42f;
    typedef struct { float y0, y1; } SunBand;
    SunBand segs[8];
    int n_segs = 1;
    segs[0].y0 = y_top;
    segs[0].y1 = y_vis_bot;

    for (int b = 4; b >= 0; b--) {
        float u = ((float)b + frac) / 5.0f; /* 0 at horizon -> 1 at upper dome */
        float cut_cy = y_vis_bot - u * (y_vis_bot - dome_end);
        float gap_h = (1.0f - u) * (1.0f - u) * 5.2f;
        if (gap_h <= 0.35f) continue;

        float c0 = cut_cy - gap_h;
        float c1 = cut_cy + gap_h;
        SunBand next[8];
        int nn = 0;
        for (int s = 0; s < n_segs && nn < 7; s++) {
            if (c1 <= segs[s].y0 || c0 >= segs[s].y1) {
                next[nn++] = segs[s];
            } else {
                if (c0 > segs[s].y0 + 0.4f) {
                    next[nn].y0 = segs[s].y0;
                    next[nn].y1 = c0;
                    nn++;
                }
                if (c1 < segs[s].y1 - 0.4f && nn < 8) {
                    next[nn].y0 = c1;
                    next[nn].y1 = segs[s].y1;
                    nn++;
                }
            }
        }
        for (int s = 0; s < nn; s++) segs[s] = next[s];
        n_segs = nn;
    }

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, SUN_TEX_SIZE, SUN_TEX_SIZE, SUN_TEX_SIZE, g_sun_tex);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);

    float inv_d = (float)SUN_PIX_RES / (2.0f * radius);
    float r2 = radius * radius;
    for (int s = 0; s < n_segs; s++) {
        float ya = segs[s].y0;
        float yb = segs[s].y1;
        if (yb <= ya + 0.3f) continue;
        int sub = (int)ceilf((yb - ya) / 2.5f);
        if (sub < 1) sub = 1;
        if (sub > 28) sub = 28;
        TexVertex *sv = (TexVertex *)sceGuGetMemory((size_t)((sub + 1) * 2) * sizeof(TexVertex));
        for (int i = 0; i <= sub; i++) {
            float y = ya + (yb - ya) * ((float)i / (float)sub);
            float dy = y - cy;
            float dx = sqrtf(fmaxf(0.0f, r2 - dy * dy));
            float xl = cx - dx;
            float xr = cx + dx;
            float u0 = (xl - (cx - radius)) * inv_d;
            float u1 = (xr - (cx - radius)) * inv_d;
            float v  = (y - y_top) * inv_d;
            sv[i * 2 + 0].u = u0; sv[i * 2 + 0].v = v; sv[i * 2 + 0].color = 0xFFFFFFFFu;
            sv[i * 2 + 0].x = xl; sv[i * 2 + 0].y = y; sv[i * 2 + 0].z = 0.0f;
            sv[i * 2 + 1].u = u1; sv[i * 2 + 1].v = v; sv[i * 2 + 1].color = 0xFFFFFFFFu;
            sv[i * 2 + 1].x = xr; sv[i * 2 + 1].y = y; sv[i * 2 + 1].z = 0.0f;
        }
        sceGuDrawArray(GU_TRIANGLE_STRIP,
                       GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       (sub + 1) * 2, 0, sv);
    }
    sceGuDisable(GU_TEXTURE_2D);
}

static void draw_wireframe_mountains(const AppConfig *cfg, const ZonePalette *pal,
                                     float pan_x, float horizon_y, float bass, float scale_h) {
    static const float k_peaks[21] = {
        6, 18, 10, 28, 14, 7, 22, 34, 12, 21, 8, 31, 18, 11, 25, 14, 20, 9, 26, 12, 6
    };
    uint32_t far_fill = lerp_col(pal->sky_top, pal->ui_accent, 0.10f, 220);
    uint32_t far_rim  = rgb_col(pal->ui_accent, 90);
    float far_shift = fmodf(-pan_x * 13.0f - 90.0f, 520.0f);
    if (far_shift > 0.0f) far_shift -= 520.0f;
    for (int i = 0; i < 24; i++) {
        float x0 = (float)i * 34.0f + far_shift;
        float x1 = x0 + 34.0f;
        if (x1 < -4.0f || x0 > (float)SCREEN_W + 4.0f) continue;
        float y0 = horizon_y - k_peaks[(i + 5) % 20] * scale_h * 1.28f;
        float y1 = horizon_y - k_peaks[(i + 6) % 20] * scale_h * 1.28f;
        ColorVertex *fv = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
        fv[0].color = far_fill; fv[0].x = x0; fv[0].y = y0;        fv[0].z = 0.0f;
        fv[1].color = far_fill; fv[1].x = x1; fv[1].y = y1;        fv[1].z = 0.0f;
        fv[2].color = far_fill; fv[2].x = x0; fv[2].y = horizon_y; fv[2].z = 0.0f;
        fv[3].color = far_fill; fv[3].x = x1; fv[3].y = horizon_y; fv[3].z = 0.0f;
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, fv);
        draw_line(x0, y0, x1, y1, far_rim);
    }

    uint32_t fill_col = lerp_col(pal->sky_top, pal->grid_color, 0.14f, 255);
    uint8_t wire_a = (uint8_t)fminf(245.0f, 145.0f + bass * 95.0f * fminf(cfg->glow_intensity, 1.2f));
    uint32_t wire_col = rgb_col(pal->grid_color, wire_a);
    uint32_t glow_col = rgb_col(pal->grid_color, (uint8_t)(wire_a / 2));

    float shift = fmodf(-pan_x * 26.0f, 520.0f);
    if (shift > 0.0f) shift -= 520.0f;
    for (int i = 0; i < 40; i++) {
        float x0 = (float)i * 26.0f + shift;
        float x1 = x0 + 26.0f;
        if (x1 < -4.0f || x0 > (float)SCREEN_W + 4.0f) continue;

        int pi = i % 20;
        float y0 = horizon_y - k_peaks[pi] * scale_h;
        float y1 = horizon_y - k_peaks[pi + 1] * scale_h;
        float xm = x0 + 13.0f;
        float ym = (y0 + y1) * 0.5f + 4.0f * scale_h;

        ColorVertex *v = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
        v[0].color = fill_col; v[0].x = x0; v[0].y = y0;        v[0].z = 0.0f;
        v[1].color = fill_col; v[1].x = x1; v[1].y = y1;        v[1].z = 0.0f;
        v[2].color = fill_col; v[2].x = x0; v[2].y = horizon_y; v[2].z = 0.0f;
        v[3].color = fill_col; v[3].x = x1; v[3].y = horizon_y; v[3].z = 0.0f;
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);

        draw_glow_line(x0, y0, x1, y1, wire_col, glow_col, 1.0f);
        draw_line(x0, y0, xm, horizon_y, rgb_col(pal->grid_color, (uint8_t)(wire_a * 0.50f)));
        draw_line(x1, y1, xm, horizon_y, rgb_col(pal->grid_color, (uint8_t)(wire_a * 0.35f)));
        draw_line(x0, (y0 + horizon_y) * 0.5f, x1, ym, rgb_col(pal->grid_color, (uint8_t)(wire_a * 0.30f)));
    }
}

static void draw_skyline_blocks(const ZonePalette *pal, float pan_x, float horizon_y, int count, float max_h) {
    uint32_t sil = lerp_col(pal->sky_top, pal->ui_accent, 0.12f, 245);
    uint32_t rim = rgb_col(pal->grid_color, 175);
    uint32_t win_a = rgb_col(pal->sun_top, 145);
    uint32_t win_b = rgb_col(pal->ui_accent, 155);
    float shift = -pan_x * 20.0f;
    for (int i = 0; i < count; i++) {
        uint32_t h = (uint32_t)(i * 1103515245u + 12345u);
        float bw = 16.0f + (float)(h % 16);
        float bh = 12.0f + (float)((h >> 6) % (int)max_h);
        float bx = (float)i * (480.0f / (float)count) + shift;
        float top_y = horizon_y - bh;
        draw_rect(bx, top_y, bw, bh, sil);
        draw_rect_outline(bx, top_y, bw, bh, rim);
        /* Lit horizon skyline window bands & rooftop spires */
        for (int wy = 4; wy + 3 < (int)bh; wy += 6) {
            if (((h >> (wy & 15)) & 3u) != 0u) {
                draw_line(bx + 3.0f, top_y + (float)wy, bx + bw - 3.0f, top_y + (float)wy,
                          ((wy + i) & 1) ? win_a : win_b);
            }
        }
        if ((i % 3) == 0 && bh > 20.0f) {
            float sx = bx + bw * 0.5f;
            draw_line(sx, top_y, sx, top_y - 8.0f, rim);
            draw_rect(sx - 1.0f, top_y - 9.0f, 2.0f, 2.0f, win_b);
        }
    }
}

/* Iconic "Welcome to Fabulous New Vegas" diamond marquee sign for the horizon backdrop */
static void draw_new_vegas_sign(float cx, float base_y, const ZonePalette *pal, float time_sec) {
    /* Twin support steel poles + crossbar */
    float lw = 34.0f, dh = 24.0f;
    float mid_y = base_y - 36.0f;
    draw_line(cx - 11.0f, base_y, cx - 11.0f, mid_y + dh * 0.45f, abgr(110, 96, 80, 240));
    draw_line(cx + 11.0f, base_y, cx + 11.0f, mid_y + dh * 0.45f, abgr(110, 96, 80, 240));
    draw_line(cx - 11.0f, base_y - 12.0f, cx + 11.0f, base_y - 12.0f, abgr(85, 72, 58, 220));

    /* Golden/amber metal starburst topper above top point */
    float st_y = mid_y - dh - 4.0f;
    uint32_t star_c = rgb_col(pal->ui_accent, 235);
    draw_glow_line(cx - 9.0f, st_y, cx + 9.0f, st_y, star_c, star_c, 0.8f);
    draw_glow_line(cx, st_y - 8.0f, cx, st_y + 7.0f, star_c, star_c, 0.8f);
    draw_line(cx - 5.0f, st_y - 5.0f, cx + 5.0f, st_y + 5.0f, star_c);
    draw_line(cx - 5.0f, st_y + 5.0f, cx + 5.0f, st_y - 5.0f, star_c);

    /* Diamond steel backing + outer neon border */
    ColorVertex *dm = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    dm[0].color = abgr(238, 226, 198, 242); dm[0].x = cx;      dm[0].y = mid_y - dh; dm[0].z = 0.0f;
    dm[1].color = abgr(206, 192, 162, 242); dm[1].x = cx + lw; dm[1].y = mid_y;      dm[1].z = 0.0f;
    dm[2].color = abgr(178, 162, 134, 242); dm[2].x = cx;      dm[2].y = mid_y + dh; dm[2].z = 0.0f;
    dm[3].color = abgr(198, 184, 152, 242); dm[3].x = cx - lw; dm[3].y = mid_y;      dm[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, dm);

    uint32_t border_c = rgb_col(pal->grid_color, 235);
    draw_glow_line(cx, mid_y - dh, cx + lw, mid_y, border_c, border_c, 0.9f);
    draw_glow_line(cx + lw, mid_y, cx, mid_y + dh, border_c, border_c, 0.9f);
    draw_glow_line(cx, mid_y + dh, cx - lw, mid_y, border_c, border_c, 0.9f);
    draw_glow_line(cx - lw, mid_y, cx, mid_y - dh, border_c, border_c, 0.9f);

    /* Marquee perimeter bulbs (some burned out, some flickering warm amber) */
    for (int e = 0; e < 4; e++) {
        float x0 = (e == 0) ? cx : ((e == 1) ? cx + lw : ((e == 2) ? cx : cx - lw));
        float y0 = (e == 0) ? mid_y - dh : ((e == 1) ? mid_y : ((e == 2) ? mid_y + dh : mid_y));
        float x1 = (e == 0) ? cx + lw : ((e == 1) ? cx : ((e == 2) ? cx - lw : cx));
        float y1 = (e == 0) ? mid_y : ((e == 1) ? mid_y + dh : ((e == 2) ? mid_y : mid_y - dh));
        for (int b = 1; b <= 3; b++) {
            float f = (float)b / 4.0f;
            int idx = e * 3 + b;
            if ((idx % 5) == 0) continue; /* dead bulb */
            int on = ((idx % 4) != 2) || (fmodf(time_sec * 4.5f + (float)idx, 2.0f) < 1.3f);
            if (on) {
                draw_rect(x0 + (x1 - x0) * f - 1.0f, y0 + (y1 - y0) * f - 1.0f,
                          2.2f, 2.2f, abgr(255, 225, 85, 255));
            }
        }
    }

    /* Inner red "NEW" oval strip + Pip-Boy/neon "VEGAS" marquee block */
    int buzz = (fmodf(time_sec * 7.0f, 5.0f) > 0.25f);
    draw_rect(cx - 15.0f, mid_y - 10.0f, 30.0f, 7.0f, abgr(175, 28, 22, 248));
    draw_rect_outline(cx - 15.0f, mid_y - 10.0f, 30.0f, 7.0f, abgr(255, 195, 65, 240));
    /* Crisp micro vector "N E W" */
    draw_line(cx - 10.0f, mid_y - 4.5f, cx - 10.0f, mid_y - 8.5f, abgr(255, 245, 210, 255));
    draw_line(cx - 10.0f, mid_y - 8.5f, cx - 6.5f,  mid_y - 4.5f, abgr(255, 245, 210, 255));
    draw_line(cx - 6.5f,  mid_y - 4.5f, cx - 6.5f,  mid_y - 8.5f, abgr(255, 245, 210, 255));
    draw_line(cx + 4.5f,  mid_y - 8.5f, cx + 6.0f,  mid_y - 4.5f, abgr(255, 245, 210, 255));
    draw_line(cx + 6.0f,  mid_y - 4.5f, cx + 7.5f,  mid_y - 8.5f, abgr(255, 245, 210, 255));
    draw_line(cx + 7.5f,  mid_y - 8.5f, cx + 9.0f,  mid_y - 4.5f, abgr(255, 245, 210, 255));
    draw_line(cx + 9.0f,  mid_y - 4.5f, cx + 10.5f, mid_y - 8.5f, abgr(255, 245, 210, 255));

    /* "VEGAS" neon underline & stylized V G S strokes */
    draw_rect(cx - 21.0f, mid_y + 1.0f, 42.0f, 9.0f, abgr(20, 32, 34, 240));
    uint32_t vcol = buzz ? rgb_col(pal->grid_color, 255) : abgr(90, 140, 120, 160);
    draw_glow_line(cx - 17.0f, mid_y + 5.5f, cx + 17.0f, mid_y + 5.5f, vcol, border_c, 1.3f);
    draw_line(cx - 16.0f, mid_y + 2.5f, cx - 13.0f, mid_y + 8.5f, abgr(255, 232, 130, 255));
    draw_line(cx - 13.0f, mid_y + 8.5f, cx - 10.0f, mid_y + 2.5f, abgr(255, 232, 130, 255));
    draw_rect_outline(cx + 9.0f, mid_y + 2.5f, 6.0f, 6.0f, abgr(255, 232, 130, 255));
}

static void draw_zone_landmarks(const AppConfig *cfg, const ZonePalette *pal,
                                ZoneId zone, float pan_x, float horizon_y, float bass, float time_sec) {
    uint32_t wire = rgb_col(pal->grid_color, 215);
    uint32_t acc = rgb_col(pal->ui_accent, 225);
    uint32_t glow = rgb_col(pal->ui_accent, (uint8_t)fminf(200.0f, 95.0f + bass * 90.0f));
    float shift = -pan_x * 22.0f;

    switch (zone) {
        case ZONE_DESERT:
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 1.15f);
            /* Distant desert sandstone buttes & saguaro silhouettes */
            for (int b = 0; b < 3; b++) {
                float bx = (b == 0 ? 74.0f : (b == 1 ? 336.0f : 422.0f)) + shift;
                float bh = 16.0f + (float)((b * 7) % 10);
                draw_rect(bx - 16.0f, horizon_y - bh, 32.0f, bh, abgr(24, 10, 26, 235));
                draw_glow_line(bx - 21.0f, horizon_y, bx - 15.0f, horizon_y - bh, wire, glow, 0.8f);
                draw_glow_line(bx - 15.0f, horizon_y - bh, bx + 15.0f, horizon_y - bh, acc, glow, 0.9f);
                draw_glow_line(bx + 15.0f, horizon_y - bh, bx + 21.0f, horizon_y, wire, glow, 0.8f);
            }
            for (int c = 0; c < 4; c++) {
                float cx = (c < 2 ? (34.0f + (float)c * 88.0f) : (292.0f + (float)(c - 2) * 104.0f)) + shift;
                draw_line(cx, horizon_y, cx, horizon_y - 12.0f, wire);
                draw_line(cx - 3.0f, horizon_y - 7.0f, cx + 3.0f, horizon_y - 7.0f, wire);
            }
            break;

        case ZONE_CANYON:
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 1.35f);
            /* Striated flat-top canyon mesas along the horizon */
            for (int m = 0; m < 4; m++) {
                float mx = 55.0f + (float)m * 112.0f + shift;
                float mh = 22.0f + (float)((m * 13) % 14);
                draw_rect(mx - 24.0f, horizon_y - mh, 48.0f, mh, abgr(26, 10, 22, 235));
                draw_line(mx - 24.0f, horizon_y - mh * 0.65f, mx + 24.0f, horizon_y - mh * 0.65f, wire);
                draw_line(mx - 25.0f, horizon_y - mh * 0.35f, mx + 25.0f, horizon_y - mh * 0.35f, rgb_col(pal->sun_bottom, 165));
                draw_glow_line(mx - 32.0f, horizon_y, mx - 22.0f, horizon_y - mh, acc, glow, 1.0f);
                draw_glow_line(mx - 22.0f, horizon_y - mh, mx + 22.0f, horizon_y - mh, acc, glow, 1.0f);
                draw_glow_line(mx + 22.0f, horizon_y - mh, mx + 32.0f, horizon_y, acc, glow, 1.0f);
            }
            break;

        case ZONE_FOREST:
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 0.85f);
            /* Multi-layer misty evergreen ridgelines + subtle fireflies */
            for (int i = 0; i < 28; i++) {
                float px = (float)i * 18.0f + shift - 6.0f;
                float ph = 24.0f + (float)((i * 29) % 16);
                draw_line(px, horizon_y - ph, px - 10.0f, horizon_y, rgb_col(pal->grid_color, 95));
                draw_line(px, horizon_y - ph, px + 10.0f, horizon_y, rgb_col(pal->grid_color, 95));
            }
            for (int i = 0; i < 36; i++) {
                float px = (float)i * 14.0f + shift - 12.0f;
                float ph = 18.0f + (float)((i * 37) % 18);
                draw_line(px, horizon_y - ph, px - 9.0f, horizon_y, wire);
                draw_line(px, horizon_y - ph, px + 9.0f, horizon_y, wire);
            }
            for (int f = 0; f < 10; f++) {
                float fx = 28.0f + (float)((f * 47) % 424) + sinf(time_sec * 1.4f + (float)f) * 8.0f + shift;
                float fy = horizon_y - 5.0f - (float)((f * 19) % 16) + cosf(time_sec * 2.1f + (float)f) * 3.0f;
                uint8_t fa = (uint8_t)(110.0f + 120.0f * (0.5f + 0.5f * sinf(time_sec * 3.2f + (float)f * 1.7f)));
                draw_rect(fx, fy, 1.5f, 1.5f, rgb_col(pal->sun_top, fa));
            }
            break;

        case ZONE_HIGHWAY:
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 0.92f);
            /* Distant highway truss overpass + radar masts with blinking beacons */
            draw_glow_line(145.0f + shift, horizon_y - 11.0f, 335.0f + shift, horizon_y - 11.0f, acc, glow, 1.0f);
            draw_line(145.0f + shift, horizon_y - 8.0f, 335.0f + shift, horizon_y - 8.0f, wire);
            for (int p = 0; p < 5; p++) {
                float px = 160.0f + (float)p * 40.0f + shift;
                draw_line(px, horizon_y - 8.0f, px, horizon_y, wire);
            }
            for (int t = 0; t < 3; t++) {
                float rx = 85.0f + (float)t * 155.0f + shift;
                draw_line(rx - 4.0f, horizon_y, rx, horizon_y - 38.0f, wire);
                draw_line(rx + 4.0f, horizon_y, rx, horizon_y - 38.0f, wire);
                draw_line(rx - 2.5f, horizon_y - 18.0f, rx + 2.5f, horizon_y - 18.0f, wire);
                draw_glow_line(rx - 6.0f, horizon_y - 30.0f, rx + 6.0f, horizon_y - 30.0f, acc, glow, 0.9f);
                if (fmodf(time_sec * 2.2f + (float)t * 0.6f, 2.0f) < 1.0f) {
                    draw_rect(rx - 1.5f, horizon_y - 40.0f, 3.0f, 3.0f, abgr(255, 65, 85, 255));
                }
            }
            break;

        case ZONE_COAST:
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 0.55f);
            /* Ocean horizon waves + animated moonlight water shimmer + Lighthouse with sweeping beam */
            for (int w = 0; w < 8; w++) {
                float wy = horizon_y - 1.5f - (float)w * 2.0f;
                float wob = sinf(time_sec * 1.9f + (float)w * 0.8f) * 6.0f;
                draw_line(16.0f + (float)w * 30.0f + shift + wob, wy,
                          160.0f + (float)w * 38.0f + shift + wob, wy, rgb_col(pal->grid_color, 145));
                draw_glow_line(212.0f + wob * 0.5f - (float)(8 - w) * 3.0f, wy,
                               268.0f + wob * 0.5f + (float)(8 - w) * 3.0f, wy,
                               rgb_col(pal->sun_top, (uint8_t)(85 + w * 12)), glow, 0.6f);
            }
            {
                float lx = 390.0f + shift;
                draw_rect(lx - 18.0f, horizon_y - 8.0f, 36.0f, 8.0f, abgr(14, 14, 34, 235));
                draw_line(lx - 22.0f, horizon_y, lx - 14.0f, horizon_y - 8.0f, wire);
                draw_line(lx + 14.0f, horizon_y - 8.0f, lx + 22.0f, horizon_y, wire);
                draw_glow_line(lx - 6.0f, horizon_y - 8.0f, lx - 3.0f, horizon_y - 44.0f, wire, glow, 1.0f);
                draw_glow_line(lx + 6.0f, horizon_y - 8.0f, lx + 3.0f, horizon_y - 44.0f, wire, glow, 1.0f);
                draw_line(lx - 4.5f, horizon_y - 26.0f, lx + 4.5f, horizon_y - 26.0f, acc);
                draw_rect(lx - 4.0f, horizon_y - 50.0f, 8.0f, 6.0f, rgb_col(pal->sun_top, 255));
                draw_circle_glow(lx, horizon_y - 47.0f, 10.0f, rgb_col(pal->sun_top, 120), abgr(0, 0, 0, 0));
                float beam_dx = cosf(time_sec * 1.4f) * 95.0f;
                draw_glow_line(lx, horizon_y - 47.0f, lx + beam_dx, horizon_y - 72.0f, rgb_col(pal->sun_top, 175), glow, 3.2f);
            }
            break;

        case ZONE_INDUSTRIAL:
            draw_skyline_blocks(pal, pan_x, horizon_y, 14, 24.0f);
            /* Overhead pipe gantry + Twin refinery smokestacks with rising vapor rings */
            draw_glow_line(98.0f + shift, horizon_y - 22.0f, 382.0f + shift, horizon_y - 22.0f, wire, glow, 0.8f);
            draw_line(98.0f + shift, horizon_y - 26.0f, 382.0f + shift, horizon_y - 26.0f, acc);
            for (int c = 0; c < 2; c++) {
                float sx = (c == 0 ? 105.0f : 375.0f) + shift;
                draw_rect(sx - 5.0f, horizon_y - 54.0f, 10.0f, 54.0f, abgr(18, 14, 22, 240));
                draw_rect_outline(sx - 5.0f, horizon_y - 54.0f, 10.0f, 54.0f, wire);
                draw_glow_line(sx - 6.0f, horizon_y - 44.0f, sx + 6.0f, horizon_y - 44.0f, acc, glow, 1.1f);
                draw_line(sx - 5.0f, horizon_y - 34.0f, sx + 5.0f, horizon_y - 34.0f, rgb_col(pal->sun_top, 190));
                for (int p = 0; p < 3; p++) {
                    float age = fmodf(time_sec * 0.7f + (float)p * 0.33f + (float)c * 0.4f, 1.0f);
                    float px = sx + age * 14.0f + sinf(time_sec * 2.0f + (float)p) * 3.0f;
                    float py = horizon_y - 58.0f - age * 26.0f;
                    uint8_t pa = (uint8_t)((1.0f - age) * 145.0f);
                    draw_rect_outline(px - 3.0f - age * 3.0f, py - 2.0f, 6.0f + age * 6.0f, 4.0f + age * 3.0f, rgb_col(pal->sun_top, pa));
                }
            }
            break;

        case ZONE_MIAMI:
            /* Art-deco skyline + glowing ocean horizon shimmer */
            draw_skyline_blocks(pal, pan_x, horizon_y, 16, 26.0f);
            for (int w = 0; w < 5; w++) {
                float wy = horizon_y - 2.0f - (float)w * 2.5f;
                draw_line(30.0f + (float)w * 24.0f + shift, wy, 120.0f + (float)w * 30.0f + shift, wy, rgb_col(pal->grid_color, 130));
            }
            break;

        case ZONE_SEATTLE: {
            draw_skyline_blocks(pal, pan_x, horizon_y, 18, 28.0f);
            /* Space Needle wireframe monument */
            float nx = 115.0f + shift;
            float ny = horizon_y;
            draw_rect(nx - 8.0f, ny - 44.0f, 16.0f, 44.0f, abgr(10, 12, 28, 210));
            draw_glow_line(nx - 10.0f, ny, nx - 3.0f, ny - 46.0f, wire, glow, 1.0f);
            draw_glow_line(nx + 10.0f, ny, nx + 3.0f, ny - 46.0f, wire, glow, 1.0f);
            draw_glow_line(nx, ny, nx, ny - 46.0f, acc, glow, 0.8f);
            /* Saucer observation deck + spire */
            draw_rect(nx - 18.0f, ny - 51.0f, 36.0f, 6.0f, abgr(18, 22, 46, 240));
            draw_rect_outline(nx - 18.0f, ny - 51.0f, 36.0f, 6.0f, acc);
            draw_glow_line(nx, ny - 51.0f, nx, ny - 74.0f, acc, glow, 1.0f);
            if (fmodf(time_sec * 2.5f, 2.0f) < 1.0f) {
                draw_rect(nx - 1.5f, ny - 76.0f, 3.0f, 3.0f, abgr(255, 60, 80, 255));
            }
            break;
        }

        case ZONE_VEGAS: {
            draw_skyline_blocks(pal, pan_x, horizon_y, 18, 30.0f);
            /* Luxor Pyramid + vertical sky laser beam */
            float lx = 105.0f + shift;
            ColorVertex *pyr = (ColorVertex *)sceGuGetMemory(3 * sizeof(ColorVertex));
            pyr[0].color = abgr(28, 12, 38, 240); pyr[0].x = lx;         pyr[0].y = horizon_y - 34.0f; pyr[0].z = 0.0f;
            pyr[1].color = abgr(14, 6, 22, 240);  pyr[1].x = lx - 30.0f; pyr[1].y = horizon_y;         pyr[1].z = 0.0f;
            pyr[2].color = abgr(14, 6, 22, 240);  pyr[2].x = lx + 30.0f; pyr[2].y = horizon_y;         pyr[2].z = 0.0f;
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, 0, pyr);
            draw_glow_line(lx - 30.0f, horizon_y, lx, horizon_y - 34.0f, acc, glow, 1.0f);
            draw_glow_line(lx + 30.0f, horizon_y, lx, horizon_y - 34.0f, acc, glow, 1.0f);
            draw_glow_line(lx, horizon_y - 34.0f, lx, 6.0f, rgb_col(pal->sun_top, 165), glow, 2.2f);
            /* Stratosphere tower on right */
            float sx = 375.0f + shift;
            draw_glow_line(sx - 4.0f, horizon_y, sx, horizon_y - 56.0f, wire, glow, 1.0f);
            draw_glow_line(sx + 4.0f, horizon_y, sx, horizon_y - 56.0f, wire, glow, 1.0f);
            draw_rect_outline(sx - 10.0f, horizon_y - 62.0f, 20.0f, 6.0f, acc);
            draw_line(sx, horizon_y - 62.0f, sx, horizon_y - 78.0f, acc);
            break;
        }

        case ZONE_NEW_VEGAS: {
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 0.72f);
            draw_skyline_blocks(pal, pan_x, horizon_y, 14, 24.0f);
            /* Damaged cracked Luxor Pyramid on left (chipped flat capstone + sputtering amber beam) */
            float lx = 78.0f + shift;
            ColorVertex *pyr = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
            pyr[0].color = abgr(24, 14, 10, 242); pyr[0].x = lx - 10.0f; pyr[0].y = horizon_y - 25.0f; pyr[0].z = 0.0f;
            pyr[1].color = abgr(20, 12,  8, 242); pyr[1].x = lx +  7.0f; pyr[1].y = horizon_y - 29.0f; pyr[1].z = 0.0f;
            pyr[2].color = abgr(14,  8,  6, 242); pyr[2].x = lx + 30.0f; pyr[2].y = horizon_y;         pyr[2].z = 0.0f;
            pyr[3].color = abgr(14,  8,  6, 242); pyr[3].x = lx - 30.0f; pyr[3].y = horizon_y;         pyr[3].z = 0.0f;
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, pyr);
            draw_glow_line(lx - 30.0f, horizon_y, lx - 10.0f, horizon_y - 25.0f, acc, glow, 0.9f);
            draw_line(lx - 10.0f, horizon_y - 25.0f, lx + 7.0f, horizon_y - 29.0f, wire);
            draw_glow_line(lx + 7.0f, horizon_y - 29.0f, lx + 30.0f, horizon_y, acc, glow, 0.9f);
            if (fmodf(time_sec * 3.8f, 3.0f) < 2.2f) {
                draw_glow_line(lx - 2.0f, horizon_y - 27.0f, lx - 2.0f, 18.0f,
                               rgb_col(pal->sun_top, 110), glow, 1.5f);
            }

            /* Iconic Welcome to New Vegas Diamond Sign in mid-right horizon */
            draw_new_vegas_sign(324.0f + shift, horizon_y, pal, time_sec);

            /* Lucky-38 / damaged Strip tower on far right (sheared spire + broken pod) */
            float sx = 418.0f + shift;
            draw_glow_line(sx - 4.0f, horizon_y, sx - 1.0f, horizon_y - 54.0f, wire, glow, 0.9f);
            draw_glow_line(sx + 4.0f, horizon_y, sx + 2.0f, horizon_y - 54.0f, wire, glow, 0.9f);
            draw_rect(sx - 12.0f, horizon_y - 60.0f, 18.0f, 5.5f, abgr(20, 14, 10, 235));
            draw_rect_outline(sx - 12.0f, horizon_y - 60.0f, 18.0f, 5.5f, acc);
            draw_line(sx + 1.0f, horizon_y - 60.0f, sx + 5.0f, horizon_y - 72.0f, acc);
            break;
        }

        case ZONE_SF: {
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 0.55f);
            /* Transamerica Pyramid */
            float tx = 385.0f + shift;
            draw_line(tx - 12.0f, horizon_y, tx, horizon_y - 58.0f, wire);
            draw_line(tx + 12.0f, horizon_y, tx, horizon_y - 58.0f, wire);
            /* Golden Gate Bridge twin towers + sweeping suspension cables */
            float t1 = 80.0f + shift;
            float t2 = 190.0f + shift;
            float th = 52.0f;
            draw_glow_line(t1, horizon_y, t1, horizon_y - th, acc, glow, 1.3f);
            draw_glow_line(t1 + 6.0f, horizon_y, t1 + 6.0f, horizon_y - th, acc, glow, 1.3f);
            draw_line(t1, horizon_y - th * 0.7f, t1 + 6.0f, horizon_y - th * 0.7f, acc);
            draw_glow_line(t2, horizon_y, t2, horizon_y - th, acc, glow, 1.3f);
            draw_glow_line(t2 + 6.0f, horizon_y, t2 + 6.0f, horizon_y - th, acc, glow, 1.3f);
            draw_line(t2, horizon_y - th * 0.7f, t2 + 6.0f, horizon_y - th * 0.7f, acc);
            /* Bridge deck + parabolic cables */
            draw_glow_line(t1 - 45.0f, horizon_y - 14.0f, t2 + 52.0f, horizon_y - 14.0f, acc, glow, 1.1f);
            float mid = (t1 + 3.0f + t2 + 3.0f) * 0.5f;
            draw_glow_line(t1 - 45.0f, horizon_y - 14.0f, t1, horizon_y - th, acc, glow, 0.8f);
            draw_glow_line(t1 + 6.0f, horizon_y - th, mid, horizon_y - 22.0f, acc, glow, 0.8f);
            draw_glow_line(mid, horizon_y - 22.0f, t2, horizon_y - th, acc, glow, 0.8f);
            draw_glow_line(t2 + 6.0f, horizon_y - th, t2 + 52.0f, horizon_y - 14.0f, acc, glow, 0.8f);
            break;
        }

        case ZONE_CDMX: {
            draw_wireframe_mountains(cfg, pal, pan_x, horizon_y, bass, 0.65f);
            draw_skyline_blocks(pal, pan_x, horizon_y, 14, 24.0f);
            /* Angel of Independence column + Palacio de Bellas Artes dome */
            float ax = 112.0f + shift;
            draw_rect(ax - 8.0f, horizon_y - 12.0f, 16.0f, 12.0f, abgr(24, 12, 32, 230));
            draw_rect_outline(ax - 8.0f, horizon_y - 12.0f, 16.0f, 12.0f, wire);
            draw_glow_line(ax - 2.0f, horizon_y - 12.0f, ax - 2.0f, horizon_y - 54.0f, acc, glow, 1.0f);
            draw_glow_line(ax + 2.0f, horizon_y - 12.0f, ax + 2.0f, horizon_y - 54.0f, acc, glow, 1.0f);
            /* Winged Angel top */
            draw_glow_line(ax - 7.0f, horizon_y - 60.0f, ax, horizon_y - 55.0f, rgb_col(pal->sun_top, 245), glow, 1.0f);
            draw_glow_line(ax + 7.0f, horizon_y - 60.0f, ax, horizon_y - 55.0f, rgb_col(pal->sun_top, 245), glow, 1.0f);
            draw_rect(ax - 2.0f, horizon_y - 60.0f, 4.0f, 6.0f, rgb_col(pal->sun_top, 255));
            /* Bellas Artes dome on right */
            float bx = 370.0f + shift;
            draw_rect(bx - 22.0f, horizon_y - 16.0f, 44.0f, 16.0f, abgr(20, 10, 28, 230));
            draw_rect_outline(bx - 22.0f, horizon_y - 16.0f, 44.0f, 16.0f, wire);
            draw_glow_line(bx - 14.0f, horizon_y - 16.0f, bx, horizon_y - 30.0f, rgb_col(pal->sun_top, 235), glow, 1.0f);
            draw_glow_line(bx + 14.0f, horizon_y - 16.0f, bx, horizon_y - 30.0f, rgb_col(pal->sun_top, 235), glow, 1.0f);
            break;
        }

        case ZONE_TOKYO: {
            draw_skyline_blocks(pal, pan_x, horizon_y, 22, 34.0f);
            /* Tokyo Tower glowing lattice spire + observation decks */
            float tx = 112.0f + shift;
            draw_glow_line(tx - 16.0f, horizon_y, tx - 2.0f, horizon_y - 68.0f, acc, glow, 1.2f);
            draw_glow_line(tx + 16.0f, horizon_y, tx + 2.0f, horizon_y - 68.0f, acc, glow, 1.2f);
            draw_line(tx, horizon_y - 68.0f, tx, horizon_y - 82.0f, rgb_col(pal->sun_top, 255));
            draw_rect(tx - 10.0f, horizon_y - 28.0f, 20.0f, 4.0f, rgb_col(pal->ui_text, 240));
            draw_rect(tx - 6.0f,  horizon_y - 52.0f, 12.0f, 3.0f, rgb_col(pal->ui_text, 240));
            /* Tokyo Skytree / Shinjuku twin spire on right */
            float sx = 382.0f + shift;
            draw_glow_line(sx - 5.0f, horizon_y, sx, horizon_y - 76.0f, wire, glow, 1.0f);
            draw_glow_line(sx + 5.0f, horizon_y, sx, horizon_y - 76.0f, wire, glow, 1.0f);
            draw_rect_outline(sx - 7.0f, horizon_y - 48.0f, 14.0f, 5.0f, acc);
            break;
        }

        case ZONE_NYC: {
            draw_skyline_blocks(pal, pan_x, horizon_y, 24, 38.0f);
            /* Empire State Building stepped spire + Statue of Liberty torch silhouette */
            float ex = 368.0f + shift;
            draw_rect(ex - 12.0f, horizon_y - 44.0f, 24.0f, 44.0f, abgr(12, 12, 30, 240));
            draw_rect_outline(ex - 12.0f, horizon_y - 44.0f, 24.0f, 44.0f, wire);
            draw_rect(ex - 7.0f, horizon_y - 58.0f, 14.0f, 14.0f, abgr(16, 16, 38, 240));
            draw_rect_outline(ex - 7.0f, horizon_y - 58.0f, 14.0f, 14.0f, acc);
            draw_glow_line(ex, horizon_y - 58.0f, ex, horizon_y - 80.0f, acc, glow, 1.3f);
            /* Lady Liberty torch on left harbor */
            float lx = 88.0f + shift;
            draw_rect(lx - 7.0f, horizon_y - 16.0f, 14.0f, 16.0f, abgr(14, 18, 32, 235));
            draw_rect_outline(lx - 7.0f, horizon_y - 16.0f, 14.0f, 16.0f, wire);
            draw_glow_line(lx, horizon_y - 16.0f, lx, horizon_y - 42.0f, rgb_col(pal->grid_color, 230), glow, 1.0f);
            draw_glow_line(lx, horizon_y - 34.0f, lx + 7.0f, horizon_y - 50.0f, rgb_col(pal->grid_color, 230), glow, 0.9f);
            draw_circle_glow(lx + 7.0f, horizon_y - 52.0f, 7.0f, rgb_col(pal->sun_top, 230), abgr(0, 0, 0, 0));
            break;
        }

        case ZONE_CITY:
        default:
            draw_skyline_blocks(pal, pan_x, horizon_y, 20, 38.0f);
            /* Iconic Synth City glowing skyway arch & monorail beam */
            draw_glow_line(56.0f + shift, horizon_y - 16.0f, 424.0f + shift, horizon_y - 16.0f, acc, glow, 1.0f);
            draw_line(56.0f + shift, horizon_y - 13.0f, 424.0f + shift, horizon_y - 13.0f, wire);
            for (int a = 0; a < 2; a++) {
                float ax = (a == 0 ? 112.0f : 368.0f) + shift;
                draw_glow_line(ax - 22.0f, horizon_y, ax, horizon_y - 46.0f, acc, glow, 1.0f);
                draw_glow_line(ax + 22.0f, horizon_y, ax, horizon_y - 46.0f, acc, glow, 1.0f);
                draw_line(ax - 12.0f, horizon_y - 24.0f, ax + 12.0f, horizon_y - 24.0f, wire);
            }
            break;
    }
}

/* ==================== CURVED ROAD PROJECTION ==================== */

static float curve_wx_offset(float wz, const RenderState *st, int curves_enabled) {
    if (!curves_enabled) return 0.0f;
    float dz = fmaxf(0.0f, wz - 0.17f);
    /* Quadratic world offset so horizon visually bends ~105px after 1/wz projection */
    return st->curve_amp * dz * dz * 0.28f;
}

static void project_grid_pt(float wx, float wz, float wy,
                            float vanish_x, float horizon_y,
                            const RenderState *st, int curves_enabled,
                            float *out_x, float *out_y) {
    float c_wx = wx + curve_wx_offset(wz, st, curves_enabled);
    float inv_z = 1.0f / wz;
    *out_x = vanish_x + c_wx * inv_z * 28.0f;
    *out_y = horizon_y + (24.0f - wy) * inv_z;
}

static void draw_wireframe_box(float x0, float y0, float x1, float y1, uint32_t col, uint32_t glow) {
    draw_glow_line(x0, y0, x1, y0, col, glow, 0.8f);
    draw_glow_line(x1, y0, x1, y1, col, glow, 0.8f);
    draw_glow_line(x1, y1, x0, y1, col, glow, 0.8f);
    draw_glow_line(x0, y1, x0, y0, col, glow, 0.8f);
}

/* Extrudes a 3D prism block facing the road with shaded sidewall, roof & ground shadow */
static void draw_box_3d(float wx, float wz, float width_w, float height_w, float depth_w,
                        float vanish_x, float horizon_y, const RenderState *st, int curves_on,
                        uint32_t front_fill, uint32_t side_fill, uint32_t roof_fill,
                        uint32_t wire_col, uint32_t glow_col, uint32_t accent_col, int side_details,
                        float *out_sx0, float *out_sy0, float *out_sx1, float *out_sy1) {
    float sx0, sy0, sx1, sy1, bx0, by0, bx1, by1;
    float hw = width_w * 0.5f;
    float clamped_depth = fminf(depth_w, wz * 0.24f);
    project_grid_pt(wx - hw, wz, height_w, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + hw, wz, 0.0f,     vanish_x, horizon_y, st, curves_on, &sx1, &sy1);

    float wz_back = wz + clamped_depth;
    project_grid_pt(wx - hw, wz_back, height_w, vanish_x, horizon_y, st, curves_on, &bx0, &by0);
    project_grid_pt(wx + hw, wz_back, 0.0f,     vanish_x, horizon_y, st, curves_on, &bx1, &by1);

    float bw = sx1 - sx0;
    float bh = sy1 - sy0;
    if (out_sx0) *out_sx0 = sx0;
    if (out_sy0) *out_sy0 = sy0;
    if (out_sx1) *out_sx1 = sx1;
    if (out_sy1) *out_sy1 = sy1;
    if (wz < 0.23f || bw < 2.0f || bh < 2.0f || bw > 190.0f || bh > 215.0f ||
        sx1 < -30.0f || sx0 > (float)SCREEN_W + 30.0f) return;

    /* Ground contact shadow strip */
    draw_rect(sx0 - 2.0f, sy1 - 1.0f, bw + 4.0f, 3.0f, abgr(4, 2, 10, 185));

    /* 3D roof cap quad */
    ColorVertex *roof = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    roof[0].color = roof_fill; roof[0].x = bx0; roof[0].y = by0; roof[0].z = 0.0f;
    roof[1].color = roof_fill; roof[1].x = bx1; roof[1].y = by0; roof[1].z = 0.0f;
    roof[2].color = roof_fill; roof[2].x = sx0; roof[2].y = sy0; roof[2].z = 0.0f;
    roof[3].color = roof_fill; roof[3].x = sx1; roof[3].y = sy0; roof[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, roof);

    /* 3D side wall facing toward the road (wx < 0 exposes right wall; wx >= 0 exposes left wall) */
    ColorVertex *side_wall = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    float sw_x0 = (wx < 0.0f) ? sx1 : bx0;
    float sw_x1 = (wx < 0.0f) ? bx1 : sx0;
    if (wx < 0.0f) {
        side_wall[0].color = side_fill; side_wall[0].x = sx1; side_wall[0].y = sy0; side_wall[0].z = 0.0f;
        side_wall[1].color = side_fill; side_wall[1].x = bx1; side_wall[1].y = by0; side_wall[1].z = 0.0f;
        side_wall[2].color = side_fill; side_wall[2].x = sx1; side_wall[2].y = sy1; side_wall[2].z = 0.0f;
        side_wall[3].color = side_fill; side_wall[3].x = bx1; side_wall[3].y = by1; side_wall[3].z = 0.0f;
    } else {
        side_wall[0].color = side_fill; side_wall[0].x = bx0; side_wall[0].y = by0; side_wall[0].z = 0.0f;
        side_wall[1].color = side_fill; side_wall[1].x = sx0; side_wall[1].y = sy0; side_wall[1].z = 0.0f;
        side_wall[2].color = side_fill; side_wall[2].x = bx0; side_wall[2].y = by1; side_wall[2].z = 0.0f;
        side_wall[3].color = side_fill; side_wall[3].x = sx0; side_wall[3].y = sy1; side_wall[3].z = 0.0f;
    }
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, side_wall);

    float sw_w = fabsf(sw_x1 - sw_x0);
    if (side_details && sw_w > 3.5f && bh > 12.0f) {
        for (int f = 1; f <= 4; f++) {
            float t = (float)f * 0.20f;
            float fy0 = sy0 + bh * t;
            float fy1 = by0 + (by1 - by0) * t;
            if (wx < 0.0f) draw_line(sx1, fy0, bx1, fy1, wire_col);
            else           draw_line(bx0, fy1, sx0, fy0, wire_col);
        }
        float sign_x = (wx < 0.0f) ? (sx1 + sw_w * 0.28f) : (sx0 - sw_w * 0.28f);
        draw_glow_line(sign_x, sy0 + bh * 0.20f, sign_x, sy0 + bh * 0.64f, accent_col, glow_col, 1.2f);
    }

    draw_rect(sx0, sy0, bw, bh, front_fill);
    draw_line(sx0, sy0, bx0, by0, wire_col);
    draw_line(sx1, sy0, bx1, by0, wire_col);
    if (wx < 0.0f) draw_line(sx1, sy1, bx1, by1, wire_col);
    else           draw_line(sx0, sy1, bx0, by1, wire_col);
    draw_line(bx0, by0, bx1, by0, wire_col);
    draw_wireframe_box(sx0, sy0, sx1, sy1, wire_col, glow_col);
}

/* ==================== PROPS, SIGNS, OBSTACLES & ITEMS ==================== */

static void draw_prop_building(float wx, float wz, float vanish_x, float horizon_y,
                               const RenderState *st, int curves_on, int variant,
                               float height_w, float width_w, float depth_w,
                               uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float sx0, sy0, sx1, sy1, bx0, by0, bx1, by1;
    float hw = width_w * 0.5f;
    project_grid_pt(wx - hw, wz, height_w, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + hw, wz, 0.0f,     vanish_x, horizon_y, st, curves_on, &sx1, &sy1);

    float wz_back = wz + depth_w;
    project_grid_pt(wx - hw, wz_back, height_w, vanish_x, horizon_y, st, curves_on, &bx0, &by0);
    project_grid_pt(wx + hw, wz_back, 0.0f,     vanish_x, horizon_y, st, curves_on, &bx1, &by1);

    float bw = sx1 - sx0;
    float bh = sy1 - sy0;
    if (bw < 2.0f || bh < 3.0f) return;

    /* 3D side wall (facing road) with side windows & neon billboard! */
    ColorVertex *side_wall = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    uint32_t side_col = abgr(18, 12, 38, 232);
    float sw_x0 = (wx < 0.0f) ? sx1 : bx0;
    float sw_x1 = (wx < 0.0f) ? bx1 : sx0;
    if (wx < 0.0f) {
        side_wall[0].color = side_col; side_wall[0].x = sx1; side_wall[0].y = sy0; side_wall[0].z = 0.0f;
        side_wall[1].color = side_col; side_wall[1].x = bx1; side_wall[1].y = by0; side_wall[1].z = 0.0f;
        side_wall[2].color = side_col; side_wall[2].x = sx1; side_wall[2].y = sy1; side_wall[2].z = 0.0f;
        side_wall[3].color = side_col; side_wall[3].x = bx1; side_wall[3].y = by1; side_wall[3].z = 0.0f;
    } else {
        side_wall[0].color = side_col; side_wall[0].x = bx0; side_wall[0].y = by0; side_wall[0].z = 0.0f;
        side_wall[1].color = side_col; side_wall[1].x = sx0; side_wall[1].y = sy0; side_wall[1].z = 0.0f;
        side_wall[2].color = side_col; side_wall[2].x = bx0; side_wall[2].y = by1; side_wall[2].z = 0.0f;
        side_wall[3].color = side_col; side_wall[3].x = sx0; side_wall[3].y = sy1; side_wall[3].z = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, side_wall);

    /* Side wall window strips & vertical neon sign */
    float sw_w = fabsf(sw_x1 - sw_x0);
    if (sw_w > 4.0f && bh > 14.0f) {
        for (int f = 1; f <= 4; f++) {
            float t = (float)f * 0.20f;
            float fy0 = sy0 + bh * t;
            float fy1 = by0 + (by1 - by0) * t;
            draw_line(sx1, fy0, bx1, fy1, (wx < 0.0f) ? wire_col : 0);
            if (wx >= 0.0f) draw_line(bx0, fy1, sx0, fy0, wire_col);
        }
        /* Vertical neon side sign facing the road */
        float sign_x = (wx < 0.0f) ? (sx1 + sw_w * 0.28f) : (sx0 - sw_w * 0.28f);
        draw_glow_line(sign_x, sy0 + bh * 0.22f, sign_x, sy0 + bh * 0.65f, accent_col, glow_col, 1.3f);
    }

    draw_rect(sx0, sy0, bw, bh, abgr(6, 4, 16, 235));
    uint32_t dim_wire = rgb_col((RgbColor){ (uint8_t)(wire_col & 0xFF), (uint8_t)((wire_col >> 8) & 0xFF), (uint8_t)((wire_col >> 16) & 0xFF) }, (uint8_t)((wire_col >> 24) / 2));
    draw_wireframe_box(bx0, by0, bx1, by1, dim_wire, 0);
    draw_line(sx0, sy0, bx0, by0, wire_col);
    draw_line(sx1, sy0, bx1, by0, wire_col);
    draw_line(sx0, sy1, bx0, by1, wire_col);
    draw_line(sx1, sy1, bx1, by1, wire_col);
    draw_wireframe_box(sx0, sy0, sx1, sy1, wire_col, glow_col);

    if (bw > 10.0f && bh > 14.0f) {
        if (variant == 0) {
            /* Stepped penthouse + blinking radio spire */
            float top_w = bw * 0.56f;
            float top_h = bh * 0.14f;
            float tx0 = sx0 + (bw - top_w) * 0.5f;
            draw_rect(tx0, sy0 - top_h, top_w, top_h, abgr(10, 6, 24, 230));
            draw_wireframe_box(tx0, sy0 - top_h, tx0 + top_w, sy0, accent_col, glow_col);
            float ant_x = sx0 + bw * 0.5f;
            draw_line(ant_x, sy0 - top_h, ant_x, sy0 - top_h * 2.1f, wire_col);
            if (fmodf(st->time_sec * 3.0f, 2.0f) < 1.0f) {
                draw_rect(ant_x - 1.5f, sy0 - top_h * 2.1f - 1.5f, 3.0f, 3.0f, abgr(255, 45, 70, 255));
            }
        } else if (variant == 2) {
            /* Cyberpunk X-braced exoskeleton + twin spires */
            draw_glow_line(sx0, sy0, sx1, sy1, accent_col, glow_col, 0.8f);
            draw_glow_line(sx1, sy0, sx0, sy1, accent_col, glow_col, 0.8f);
            draw_line(sx0 + bw * 0.25f, sy0, sx0 + bw * 0.25f, sy0 - bh * 0.22f, accent_col);
            draw_line(sx0 + bw * 0.75f, sy0, sx0 + bw * 0.75f, sy0 - bh * 0.22f, accent_col);
        } else {
            /* Rooftop neon billboard sign */
            float bx = sx0 + bw * 0.12f;
            float rbw = bw * 0.76f;
            float rbh = fmaxf(5.0f, bh * 0.16f);
            draw_rect(bx, sy0 - rbh - 2.0f, rbw, rbh, abgr(16, 6, 30, 235));
            draw_wireframe_box(bx, sy0 - rbh - 2.0f, bx + rbw, sy0 - 2.0f, accent_col, glow_col);
            draw_glow_line(bx + 2.0f, sy0 - rbh * 0.5f - 2.0f, bx + rbw - 2.0f, sy0 - rbh * 0.5f - 2.0f, accent_col, glow_col, 1.0f);
        }

        for (int f = 1; f <= 5; f++) {
            float fy = sy0 + bh * ((float)f * 0.16f);
            draw_line(sx0 + 2.0f, fy, sx1 - 2.0f, fy, dim_wire);
        }
        for (int c = 1; c <= 3; c++) {
            float fx = sx0 + bw * ((float)c * 0.25f);
            draw_line(fx, sy0 + 2.0f, fx, sy1 - bh * 0.16f, dim_wire);
        }
        if (bw > 15.0f) {
            float win_w = fmaxf(2.0f, bw * 0.14f);
            float win_h = fmaxf(2.0f, bh * 0.075f);
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 4; c++) {
                    if (((r * 5 + c * 3 + variant) % 3) != 0) {
                        uint32_t wc = ((r + c + variant) & 1) ? accent_col : wire_col;
                        draw_rect(sx0 + bw * (0.09f + (float)c * 0.22f),
                                  sy0 + bh * (0.18f + (float)r * 0.17f),
                                  win_w, win_h, wc);
                    }
                }
            }
            draw_glow_line(sx0 + 1.0f, sy0 + bh * 0.14f, sx1 - 1.0f, sy0 + bh * 0.14f, accent_col, glow_col, 0.7f);
            draw_rect(sx0 + bw * 0.28f, sy1 - bh * 0.14f, bw * 0.44f, bh * 0.14f, abgr(20, 12, 42, 240));
            draw_wireframe_box(sx0 + bw * 0.28f, sy1 - bh * 0.14f, sx0 + bw * 0.72f, sy1, accent_col, glow_col);
        }
    }
}

static void draw_prop_motel(float wx, float wz, float vanish_x, float horizon_y,
                            const RenderState *st, int curves_on, float h_scale,
                            uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 2.7f, 24.0f * h_scale, 0.45f, vanish_x, horizon_y, st, curves_on,
                abgr(10, 5, 24, 235), abgr(18, 12, 38, 235), abgr(24, 14, 48, 235),
                wire_col, glow_col, accent_col, 1, &sx0, &sy0, &sx1, &sy1);

    float w = sx1 - sx0;
    float h = sy1 - sy0;
    if (w < 3.0f || h < 3.0f) return;

    if (w > 12.0f) {
        draw_glow_line(sx0 - 4.0f, sy0, sx1 + 4.0f, sy0, accent_col, glow_col, 1.0f);
        float mid_y = sy0 + h * 0.50f;
        draw_glow_line(sx0 - 2.0f, mid_y, sx1 + 2.0f, mid_y, accent_col, glow_col, 0.7f);
        draw_line(sx0 - 2.0f, mid_y - h * 0.12f, sx1 + 2.0f, mid_y - h * 0.12f, wire_col);

        for (int r = 0; r < 4; r++) {
            float rx = sx0 + w * (0.10f + (float)r * 0.22f);
            float rw = w * 0.14f;
            draw_rect(rx, sy0 + h * 0.12f, rw, h * 0.26f, (r % 2 == 0) ? accent_col : abgr(18, 12, 34, 240));
            draw_rect_outline(rx, sy0 + h * 0.12f, rw, h * 0.26f, wire_col);
            draw_rect(rx, mid_y + h * 0.10f, rw, h * 0.36f, (r == 1) ? accent_col : abgr(16, 10, 30, 240));
            draw_rect_outline(rx, mid_y + h * 0.10f, rw, h * 0.36f, wire_col);
        }

        /* Detailed neon MOTEL sign with diamond star */
        float sign_x = sx0 + w * 0.14f;
        float sign_w = w * 0.72f;
        float sign_h = fmaxf(7.0f, h * 0.42f);
        draw_line(sign_x + sign_w * 0.5f, sy0, sign_x + sign_w * 0.5f, sy0 - sign_h * 0.45f, accent_col);
        draw_rect(sign_x, sy0 - sign_h * 1.45f, sign_w, sign_h, abgr(16, 6, 32, 238));
        draw_wireframe_box(sign_x, sy0 - sign_h * 1.45f, sign_x + sign_w, sy0 - sign_h * 0.45f, accent_col, glow_col);
        draw_glow_line(sign_x + 3.0f, sy0 - sign_h * 1.10f, sign_x + sign_w - 3.0f, sy0 - sign_h * 1.10f, accent_col, glow_col, 1.0f);
        draw_glow_line(sign_x + 5.0f, sy0 - sign_h * 0.75f, sign_x + sign_w - 5.0f, sy0 - sign_h * 0.75f, wire_col, glow_col, 0.8f);
        if (fmodf(st->time_sec * 4.0f, 2.0f) < 1.2f) {
            float scx = sign_x + sign_w * 0.5f;
            float scy = sy0 - sign_h * 1.68f;
            draw_glow_line(scx - 4.0f, scy, scx + 4.0f, scy, abgr(255, 220, 80, 255), glow_col, 1.0f);
            draw_glow_line(scx, scy - 4.0f, scx, scy + 4.0f, abgr(255, 220, 80, 255), glow_col, 1.0f);
        }
    }
}

static void draw_prop_pine(float wx, float wz, float vanish_x, float horizon_y,
                           const RenderState *st, int curves_on, float h_scale,
                           uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    if (wz < 0.25f) return;
    float bx, by, tx, ty;
    project_grid_pt(wx, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &bx, &by);
    project_grid_pt(wx, wz, h_scale, vanish_x, horizon_y, st, curves_on, &tx, &ty);
    float h = by - ty;
    if (h < 4.0f || h > 165.0f) return;

    float max_hw = h * 0.36f;
    if (bx + max_hw < -12.0f || bx - max_hw > (float)SCREEN_W + 12.0f) return;

    float bw = fmaxf(1.8f, h * 0.08f);
    draw_rect(bx - bw * 1.3f, by - 1.0f, bw * 2.6f, 2.5f, abgr(4, 2, 10, 175));
    draw_rect(bx - bw, by - h * 0.24f, bw * 2.0f, h * 0.24f, abgr(34, 18, 20, 244));
    draw_line(bx - bw * 0.3f, by - h * 0.22f, bx - bw * 0.3f, by, abgr(64, 34, 28, 220));
    for (int tier = 0; tier < 4; tier++) {
        float t_top = ty + h * ((float)tier * 0.14f);
        float t_bot = ty + h * (0.30f + (float)tier * 0.17f);
        float hw = h * (0.14f + (float)tier * 0.075f);
        ColorVertex *tri = (ColorVertex *)sceGuGetMemory(3 * sizeof(ColorVertex));
        tri[0].color = abgr(16, 68, 42, 240); tri[0].x = bx;      tri[0].y = t_top; tri[0].z = 0.0f;
        tri[1].color = abgr(9, 40, 28, 240);  tri[1].x = bx - hw; tri[1].y = t_bot; tri[1].z = 0.0f;
        tri[2].color = abgr(6, 26, 18, 240);  tri[2].x = bx + hw; tri[2].y = t_bot; tri[2].z = 0.0f;
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, 0, tri);
        draw_glow_line(bx, t_top, bx - hw, t_bot, wire_col, glow_col, 0.7f);
        draw_glow_line(bx, t_top, bx + hw, t_bot, wire_col, glow_col, 0.7f);
        draw_line(bx - hw, t_bot, bx + hw, t_bot, (tier == 3) ? accent_col : wire_col);
    }
}

static void draw_prop_bush(float wx, float wz, float vanish_x, float horizon_y,
                           const RenderState *st, int curves_on,
                           uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    if (wz < 0.25f) return;
    float bx, by, tx, ty;
    project_grid_pt(wx, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &bx, &by);
    project_grid_pt(wx, wz, 10.0f, vanish_x, horizon_y, st, curves_on, &tx, &ty);
    float h = by - ty;
    if (h < 3.0f || h > 64.0f) return;
    float hw = h * 0.85f;
    if (bx + hw < -8.0f || bx - hw > (float)SCREEN_W + 8.0f) return;
    draw_rect(bx - hw, by - h * 0.65f, hw * 2.0f, h * 0.65f, abgr(10, 44, 28, 235));
    draw_rect(bx - hw * 0.85f, by - h * 0.48f, hw * 0.65f, h * 0.42f, abgr(14, 56, 35, 235));
    draw_rect(bx + hw * 0.20f, by - h * 0.48f, hw * 0.65f, h * 0.42f, abgr(14, 56, 35, 235));
    draw_rect(bx - hw * 0.6f, ty, hw * 1.2f, h * 0.45f, abgr(18, 68, 42, 235));
    draw_rect_outline(bx - hw, by - h * 0.65f, hw * 2.0f, h * 0.65f, wire_col);
    draw_glow_line(bx - hw * 0.6f, ty, bx + hw * 0.6f, ty, accent_col, glow_col, 0.7f);
    if (hw > 7.0f) {
        draw_rect(bx - hw * 0.35f, by - h * 0.42f, 2.0f, 2.0f, accent_col);
        draw_rect(bx + hw * 0.28f, by - h * 0.30f, 2.0f, 2.0f, accent_col);
    }
}

static void draw_prop_mesa(float wx, float wz, float vanish_x, float horizon_y,
                           const RenderState *st, int curves_on, float height_w,
                           uint32_t wire_col, uint32_t glow_col, uint32_t acc_col) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 2.6f, height_w, 0.90f, vanish_x, horizon_y, st, curves_on,
                abgr(34, 12, 22, 240), abgr(22, 8, 16, 240), abgr(52, 20, 32, 240),
                wire_col, glow_col, acc_col, 0, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w > 8.0f && h > 8.0f) {
        /* Stepped upper rock cap + sedimentary canyon strata lines */
        draw_rect(sx0 + w * 0.18f, sy0 - h * 0.14f, w * 0.64f, h * 0.14f, abgr(42, 16, 26, 240));
        draw_wireframe_box(sx0 + w * 0.18f, sy0 - h * 0.14f, sx0 + w * 0.82f, sy0, acc_col, glow_col);
        draw_line(sx0 + 2.0f, sy0 + h * 0.32f, sx1 - 2.0f, sy0 + h * 0.32f, acc_col);
        draw_line(sx0 + 2.0f, sy0 + h * 0.66f, sx1 - 2.0f, sy0 + h * 0.66f, wire_col);
    }
}

static void draw_prop_industrial(float wx, float wz, float vanish_x, float horizon_y,
                                 const RenderState *st, int curves_on, float height_w,
                                 uint32_t wire_col, uint32_t glow_col, uint32_t acc_col) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 1.95f, height_w, 0.58f, vanish_x, horizon_y, st, curves_on,
                abgr(16, 14, 24, 238), abgr(24, 18, 34, 238), abgr(32, 24, 44, 238),
                wire_col, glow_col, acc_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w > 10.0f && h > 10.0f) {
        /* Twin industrial chimneys + diagonal pipe truss + pressure tank & hazard band */
        draw_rect(sx0 + w * 0.16f, sy0 - h * 0.38f, w * 0.18f, h * 0.38f, abgr(26, 20, 32, 240));
        draw_rect_outline(sx0 + w * 0.16f, sy0 - h * 0.38f, w * 0.18f, h * 0.38f, acc_col);
        draw_rect(sx0 + w * 0.66f, sy0 - h * 0.38f, w * 0.18f, h * 0.38f, abgr(26, 20, 32, 240));
        draw_rect_outline(sx0 + w * 0.66f, sy0 - h * 0.38f, w * 0.18f, h * 0.38f, acc_col);
        draw_line(sx0 + w * 0.34f, sy0 - h * 0.20f, sx0 + w * 0.66f, sy0 - h * 0.20f, wire_col);
        draw_glow_line(sx0 + 2.0f, sy0 + h * 0.28f, sx1 - 2.0f, sy0 + h * 0.28f, acc_col, glow_col, 1.0f);
        draw_rect(sx0 + w * 0.14f, sy0 + h * 0.44f, w * 0.72f, h * 0.14f, abgr(255, 195, 45, 210));
        draw_line(sx0 + 2.0f, sy0 + h * 0.72f, sx1 - 2.0f, sy0 + h * 0.90f, wire_col);
        draw_line(sx1 - 2.0f, sy0 + h * 0.72f, sx0 + 2.0f, sy0 + h * 0.90f, wire_col);
        if (fmodf(st->time_sec * 3.0f, 2.0f) < 1.0f) {
            draw_rect(sx0 + w * 0.22f, sy0 - h * 0.42f, 2.5f, 2.5f, abgr(255, 70, 50, 255));
        }
    }
}

static void draw_prop_cactus(float wx, float wz, float vanish_x, float horizon_y,
                             const RenderState *st, int curves_on,
                             uint32_t wire_col, uint32_t glow_col, uint32_t accent_col, float height_w) {
    float cx, base_y, top_x, top_y;
    project_grid_pt(wx, wz, 0.0f,     vanish_x, horizon_y, st, curves_on, &cx, &base_y);
    project_grid_pt(wx, wz, height_w, vanish_x, horizon_y, st, curves_on, &top_x, &top_y);
    float h = base_y - top_y;
    if (h < 3.0f) return;
    float w = fmaxf(1.6f, h * 0.18f);

    draw_rect(cx - w * 1.4f, base_y - 1.0f, w * 2.8f, 2.5f, abgr(4, 2, 10, 175));
    uint32_t body_fill = abgr(14, 68, 38, 240);
    draw_rect(cx - w, top_y, w * 2.0f, h, body_fill);
    draw_rect_outline(cx - w, top_y, w * 2.0f, h, wire_col);
    draw_line(cx, top_y + 1.0f, cx, base_y, accent_col);
    if (w > 2.5f) {
        draw_line(cx - w * 0.45f, top_y + 2.0f, cx - w * 0.45f, base_y, abgr(28, 110, 62, 220));
        draw_line(cx + w * 0.45f, top_y + 2.0f, cx + w * 0.45f, base_y, abgr(10, 48, 28, 220));
    }

    if (h > 7.0f) {
        float arm_l_y = top_y + h * 0.48f;
        float arm_r_y = top_y + h * 0.34f;
        float reach = w * 2.3f;
        float arm_t = fmaxf(1.5f, w * 0.72f);

        draw_rect(cx - w - reach, arm_l_y - arm_t * 0.5f, reach, arm_t, body_fill);
        draw_rect(cx - w - reach, arm_l_y - h * 0.28f, arm_t, h * 0.28f, body_fill);
        draw_glow_line(cx - w, arm_l_y, cx - w - reach, arm_l_y, wire_col, glow_col, 0.6f);
        draw_glow_line(cx - w - reach, arm_l_y, cx - w - reach, arm_l_y - h * 0.28f, wire_col, glow_col, 0.6f);

        draw_rect(cx + w, arm_r_y - arm_t * 0.5f, reach, arm_t, body_fill);
        draw_rect(cx + w + reach - arm_t, arm_r_y - h * 0.30f, arm_t, h * 0.30f, body_fill);
        draw_glow_line(cx + w, arm_r_y, cx + w + reach, arm_r_y, wire_col, glow_col, 0.6f);
        draw_glow_line(cx + w + reach, arm_r_y, cx + w + reach, arm_r_y - h * 0.30f, wire_col, glow_col, 0.6f);
        draw_rect(cx - 1.5f, top_y - 2.0f, 3.0f, 2.0f, abgr(255, 95, 180, 255));
    }
}

static void draw_prop_palm(float wx, float wz, float vanish_x, float horizon_y,
                           const RenderState *st, int curves_on,
                           uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float bx, by, mx, my, tx, ty;
    project_grid_pt(wx, wz, 0.0f,  vanish_x, horizon_y, st, curves_on, &bx, &by);
    project_grid_pt(wx + 0.14f, wz, 20.0f, vanish_x, horizon_y, st, curves_on, &mx, &my);
    project_grid_pt(wx + 0.28f, wz, 40.0f, vanish_x, horizon_y, st, curves_on, &tx, &ty);
    float h = by - ty;
    if (h < 4.0f) return;

    float bw = fmaxf(1.5f, h * 0.07f);
    ColorVertex *trunk = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    uint32_t tr_col = abgr(28, 16, 46, 238);
    trunk[0].color = tr_col; trunk[0].x = tx - bw * 0.4f; trunk[0].y = ty; trunk[0].z = 0.0f;
    trunk[1].color = tr_col; trunk[1].x = tx + bw * 0.4f; trunk[1].y = ty; trunk[1].z = 0.0f;
    trunk[2].color = tr_col; trunk[2].x = bx - bw;        trunk[2].y = by; trunk[2].z = 0.0f;
    trunk[3].color = tr_col; trunk[3].x = bx + bw;        trunk[3].y = by; trunk[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, trunk);

    draw_glow_line(bx - bw * 0.7f, by, mx - bw * 0.5f, my, wire_col, glow_col, 0.7f);
    draw_glow_line(mx - bw * 0.5f, my, tx, ty, wire_col, glow_col, 0.7f);
    draw_glow_line(bx + bw * 0.7f, by, mx + bw * 0.5f, my, wire_col, glow_col, 0.7f);
    draw_glow_line(mx + bw * 0.5f, my, tx, ty, wire_col, glow_col, 0.7f);

    if (h > 14.0f) {
        for (int r = 1; r <= 5; r++) {
            float t = (float)r / 6.0f;
            float rx = bx + (tx - bx) * t;
            float ry = by + (ty - by) * t;
            float rw = bw * (1.0f - t * 0.55f);
            draw_line(rx - rw, ry, rx + rw, ry, accent_col);
        }
    }

    if (h > 8.0f) {
        float span = h * 0.48f;
        draw_rect(tx - 2.5f, ty - 1.0f, 2.5f, 2.5f, accent_col);
        draw_rect(tx + 0.5f, ty - 1.0f, 2.5f, 2.5f, accent_col);
        for (int side = -1; side <= 1; side += 2) {
            float sx = (float)side * span;
            draw_glow_line(tx, ty, tx + sx * 0.65f, ty - span * 0.34f, accent_col, glow_col, 0.8f);
            draw_glow_line(tx + sx * 0.65f, ty - span * 0.34f, tx + sx * 0.95f, ty - span * 0.10f, accent_col, glow_col, 0.7f);
            draw_glow_line(tx, ty, tx + sx * 0.85f, ty - span * 0.05f, accent_col, glow_col, 0.8f);
            draw_glow_line(tx + sx * 0.85f, ty - span * 0.05f, tx + sx * 1.08f, ty + span * 0.26f, wire_col, glow_col, 0.6f);
            draw_glow_line(tx, ty, tx + sx * 0.62f, ty + span * 0.14f, wire_col, glow_col, 0.7f);
            draw_glow_line(tx + sx * 0.62f, ty + span * 0.14f, tx + sx * 0.80f, ty + span * 0.48f, wire_col, glow_col, 0.6f);
            draw_line(tx, ty, tx + sx * 0.32f, ty - span * 0.44f, accent_col);
        }
    }
}

static void draw_prop_diner(float wx, float wz, float vanish_x, float horizon_y,
                            const RenderState *st, int curves_on, float h_scale,
                            uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    /* Desert Route-66 3D Retro Diner & Gas Canopy */
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 2.75f, 22.0f * h_scale, 0.48f, vanish_x, horizon_y, st, curves_on,
                abgr(14, 10, 30, 236), abgr(22, 14, 42, 236), abgr(28, 18, 52, 236),
                wire_col, glow_col, accent_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 4.0f || h < 4.0f) return;

    /* Cantilevered neon canopy roof + retro sign fin */
    draw_rect(sx0 - 3.0f, sy0, w + 6.0f, h * 0.24f, abgr(24, 10, 42, 242));
    draw_wireframe_box(sx0 - 3.0f, sy0, sx1 + 3.0f, sy0 + h * 0.24f, accent_col, glow_col);
    draw_glow_line(sx0 - 4.0f, sy0 + h * 0.12f, sx1 + 4.0f, sy0 + h * 0.12f, abgr(255, 220, 80, 255), glow_col, 1.0f);
    if (w > 14.0f) {
        draw_rect(sx0 + w * 0.18f, sy0 - h * 0.22f, w * 0.64f, h * 0.22f, abgr(18, 6, 36, 238));
        draw_wireframe_box(sx0 + w * 0.18f, sy0 - h * 0.22f, sx0 + w * 0.82f, sy0, accent_col, glow_col);
        draw_glow_line(sx0 + w * 0.24f, sy0 - h * 0.11f, sx0 + w * 0.76f, sy0 - h * 0.11f, abgr(255, 110, 200, 255), glow_col, 0.9f);
        draw_rect(sx0 + w * 0.12f, sy0 + h * 0.36f, w * 0.76f, h * 0.30f, abgr(255, 205, 90, 225));
        draw_wireframe_box(sx0 + w * 0.12f, sy0 + h * 0.36f, sx0 + w * 0.88f, sy0 + h * 0.66f, accent_col, 0);
        draw_rect(sx0 + w * 0.22f, sy0 + h * 0.72f, w * 0.10f, h * 0.28f, wire_col);
        draw_rect(sx0 + w * 0.68f, sy0 + h * 0.72f, w * 0.10f, h * 0.28f, wire_col);
    }
}

static void draw_prop_lodge(float wx, float wz, float vanish_x, float horizon_y,
                            const RenderState *st, int curves_on, float h_scale,
                            uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    /* Compact Forest / PNW 3D A-Frame Cabin (kept cleanly off-road with clamped depth) */
    if (wz < 0.25f) return;
    float bx, by, tx, ty, lx, ly, rx, ry, bbx, bby;
    float cab_h = 20.0f * h_scale;
    float half_w = 0.78f;
    float clamped_d = fminf(0.32f, wz * 0.22f);
    project_grid_pt(wx, wz, cab_h, vanish_x, horizon_y, st, curves_on, &tx, &ty);
    project_grid_pt(wx, wz + clamped_d, cab_h, vanish_x, horizon_y, st, curves_on, &bbx, &bby);
    project_grid_pt(wx - half_w, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &lx, &ly);
    project_grid_pt(wx + half_w, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &rx, &ry);
    bx = (lx + rx) * 0.5f;
    by = ly;
    float w = rx - lx, h = by - ty;
    if (w < 4.0f || h < 5.0f || w > 175.0f || h > 135.0f) return;

    draw_rect(lx - 2.0f, by - 1.0f, w + 4.0f, 3.0f, abgr(4, 2, 10, 180));
    /* 3D sloped roof extrusion toward road */
    float sx_back = (wx < 0.0f) ? (rx + (bbx - tx)) : (lx + (bbx - tx));
    ColorVertex *slope = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    uint32_t sc = abgr(18, 28, 30, 236);
    slope[0].color = sc; slope[0].x = tx;      slope[0].y = ty;  slope[0].z = 0.0f;
    slope[1].color = sc; slope[1].x = bbx;     slope[1].y = bby; slope[1].z = 0.0f;
    slope[2].color = sc; slope[2].x = (wx < 0.0f) ? rx : lx; slope[2].y = by; slope[2].z = 0.0f;
    slope[3].color = sc; slope[3].x = sx_back; slope[3].y = by - 3.0f; slope[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, slope);
    draw_line(tx, ty, bbx, bby, wire_col);

    ColorVertex *tri = (ColorVertex *)sceGuGetMemory(3 * sizeof(ColorVertex));
    tri[0].color = abgr(24, 16, 32, 238); tri[0].x = tx; tri[0].y = ty; tri[0].z = 0.0f;
    tri[1].color = abgr(14, 10, 22, 238); tri[1].x = lx; tri[1].y = by; tri[1].z = 0.0f;
    tri[2].color = abgr(14, 10, 22, 238); tri[2].x = rx; tri[2].y = by; tri[2].z = 0.0f;
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, 0, tri);

    draw_glow_line(tx, ty, lx, by, wire_col, glow_col, 0.9f);
    draw_glow_line(tx, ty, rx, by, wire_col, glow_col, 0.9f);
    draw_line(lx, by, rx, by, accent_col);
    if (w > 12.0f) {
        /* Loft window, timber beam, warm porch glow & stone chimney */
        draw_rect(bx + w * 0.24f, ty + h * 0.14f, w * 0.10f, h * 0.26f, abgr(34, 24, 34, 240));
        draw_line(lx + w * 0.22f, by - h * 0.45f, rx - w * 0.22f, by - h * 0.45f, wire_col);
        draw_rect(bx - w * 0.18f, by - h * 0.34f, w * 0.36f, h * 0.26f, abgr(255, 190, 65, 240));
        draw_rect_outline(bx - w * 0.18f, by - h * 0.34f, w * 0.36f, h * 0.26f, abgr(110, 65, 28, 255));
        draw_rect(bx - w * 0.10f, ty + h * 0.26f, w * 0.20f, h * 0.18f, accent_col);
    }
}

static void draw_prop_deco_hotel(float wx, float wz, float vanish_x, float horizon_y,
                                 const RenderState *st, int curves_on, float h_scale,
                                 uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 1.85f, 44.0f * h_scale, 0.48f, vanish_x, horizon_y, st, curves_on,
                abgr(14, 14, 38, 238), abgr(22, 20, 52, 238), abgr(30, 26, 66, 238),
                wire_col, glow_col, accent_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 4.0f || h < 6.0f) return;

    draw_rect(sx0 + w * 0.16f, sy0 - h * 0.12f, w * 0.68f, h * 0.12f, abgr(22, 16, 48, 240));
    draw_wireframe_box(sx0 + w * 0.16f, sy0 - h * 0.12f, sx0 + w * 0.84f, sy0, accent_col, glow_col);
    float mx = sx0 + w * 0.5f;
    draw_glow_line(mx, sy0 - h * 0.12f, mx, sy0 - h * 0.34f, accent_col, glow_col, 1.4f);
    if (w > 12.0f) {
        draw_glow_line(sx0 - 2.0f, sy1 - h * 0.18f, sx1 + 2.0f, sy1 - h * 0.18f, accent_col, glow_col, 1.0f);
        draw_rect(sx0 + w * 0.18f, sy0 + h * 0.22f, w * 0.22f, h * 0.50f, wire_col);
        draw_rect(sx0 + w * 0.60f, sy0 + h * 0.22f, w * 0.22f, h * 0.50f, wire_col);
    }
}

static void draw_prop_casino(float wx, float wz, float vanish_x, float horizon_y,
                             const RenderState *st, int curves_on, float h_scale,
                             uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 2.55f, 38.0f * h_scale, 0.50f, vanish_x, horizon_y, st, curves_on,
                abgr(18, 6, 30, 238), abgr(28, 12, 42, 238), abgr(36, 16, 52, 238),
                accent_col, glow_col, wire_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 5.0f || h < 6.0f) return;

    float mx = sx0 + w * 0.5f;
    float my = sy0 - h * 0.08f;
    draw_glow_line(mx - w * 0.34f, my, mx + w * 0.34f, my, abgr(255, 225, 70, 255), glow_col, 1.2f);
    draw_glow_line(mx, sy0 - h * 0.24f, mx, sy0 + h * 0.08f, abgr(255, 225, 70, 255), glow_col, 1.2f);
    if (w > 14.0f) {
        draw_rect(sx0 + w * 0.26f, sy1 - h * 0.34f, w * 0.48f, h * 0.34f, abgr(255, 195, 55, 210));
        draw_wireframe_box(sx0 + w * 0.26f, sy1 - h * 0.34f, sx0 + w * 0.74f, sy1, wire_col, glow_col);
        for (int s = 0; s < 4; s++) {
            float px = sx0 + w * (0.10f + (float)s * 0.26f);
            draw_glow_line(px, sy0 + h * 0.20f, px, sy0 + h * 0.52f,
                           ((s + (int)(st->time_sec * 5.0f)) & 1) ? abgr(255, 220, 75, 255) : accent_col,
                           glow_col, 0.9f);
        }
    }
}

/* Bombed-out ruined New Vegas casino with missing top corner, exposed rebar & sputtering neon */
static void draw_prop_ruined_casino(float wx, float wz, float vanish_x, float horizon_y,
                                    const RenderState *st, int curves_on, float h_scale,
                                    uint32_t wire_col, uint32_t glow_col, uint32_t accent_col, uint32_t h) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 2.45f, 34.0f * h_scale, 0.48f, vanish_x, horizon_y, st, curves_on,
                abgr(22, 16, 14, 240), abgr(30, 22, 18, 240), abgr(38, 28, 22, 240),
                accent_col, glow_col, wire_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h_px = sy1 - sy0;
    if (w < 5.0f || h_px < 6.0f) return;

    /* Jagged blown-out upper corner on left or right side + exposed rebar */
    int cut_right = ((h >> 12) & 1);
    float cx0 = cut_right ? (sx0 + w * 0.44f) : sx0;
    float cx1 = cut_right ? sx1 : (sx0 + w * 0.56f);
    ColorVertex *hole = (ColorVertex *)sceGuGetMemory(3 * sizeof(ColorVertex));
    hole[0].color = abgr(24, 14, 10, 252); hole[0].x = cx0;                     hole[0].y = sy0;               hole[0].z = 0.0f;
    hole[1].color = abgr(24, 14, 10, 252); hole[1].x = cx1;                     hole[1].y = sy0;               hole[1].z = 0.0f;
    hole[2].color = abgr(14,  8,  6, 252); hole[2].x = cut_right ? cx1 : cx0;   hole[2].y = sy0 + h_px * 0.38f; hole[2].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, 0, hole);
    draw_line(cx0, sy0, cut_right ? cx1 : cx0, sy0 + h_px * 0.38f, abgr(140, 100, 62, 235));
    /* Exposed jagged steel rebar sticking out of roof break */
    draw_line(cx0 + w * 0.08f, sy0 + h_px * 0.14f, cx0 + w * 0.16f, sy0 - h_px * 0.08f, abgr(180, 130, 82, 225));
    draw_line(cx0 + w * 0.22f, sy0 + h_px * 0.18f, cx0 + w * 0.28f, sy0 - h_px * 0.04f, abgr(180, 130, 82, 225));

    /* Sputtering half-lit broken neon cross marquee */
    float mx = cut_right ? (sx0 + w * 0.28f) : (sx0 + w * 0.72f);
    if (fmodf(st->time_sec * 6.5f + (float)(h % 7), 2.5f) < 1.5f) {
        draw_glow_line(mx - w * 0.18f, sy0 - h_px * 0.06f, mx + w * 0.18f, sy0 - h_px * 0.06f,
                       accent_col, glow_col, 1.0f);
        draw_line(mx, sy0 - h_px * 0.16f, mx, sy0 + h_px * 0.06f, accent_col);
    }

    if (w > 12.0f) {
        /* Cracked dark lobby + sparse Pip-Boy/amber lit rooms */
        draw_rect(sx0 + w * 0.28f, sy1 - h_px * 0.30f, w * 0.44f, h_px * 0.30f, abgr(12, 8, 8, 240));
        draw_rect(sx0 + w * 0.18f, sy0 + h_px * 0.46f, w * 0.16f, h_px * 0.12f, wire_col);
        if ((h & 2) == 0) {
            draw_rect(sx0 + w * 0.62f, sy0 + h_px * 0.56f, w * 0.16f, h_px * 0.12f, accent_col);
        }
    }
}

/* Sheared ruined concrete hotel/building for New Vegas Strip */
static void draw_prop_ruined_building(float wx, float wz, float vanish_x, float horizon_y,
                                      const RenderState *st, int curves_on, float bh,
                                      uint32_t wire_col, uint32_t glow_col, uint32_t accent_col, uint32_t h) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 1.65f, bh, 0.44f, vanish_x, horizon_y, st, curves_on,
                abgr(20, 15, 12, 238), abgr(28, 20, 16, 238), abgr(34, 24, 18, 238),
                wire_col, glow_col, accent_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h_px = sy1 - sy0;
    if (w < 4.0f || h_px < 6.0f) return;

    /* Diagonal collapsed roof slab */
    ColorVertex *bite = (ColorVertex *)sceGuGetMemory(3 * sizeof(ColorVertex));
    bite[0].color = abgr(24, 14, 10, 250); bite[0].x = sx0;            bite[0].y = sy0;               bite[0].z = 0.0f;
    bite[1].color = abgr(24, 14, 10, 250); bite[1].x = sx1;            bite[1].y = sy0;               bite[1].z = 0.0f;
    bite[2].color = abgr(16, 10,  8, 250); bite[2].x = (h & 1) ? sx1 : sx0; bite[2].y = sy0 + h_px * 0.34f; bite[2].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, 0, bite);
    draw_line(sx0 + w * 0.25f, sy0 + h_px * 0.16f, sx0 + w * 0.32f, sy0 - h_px * 0.08f, abgr(170, 120, 72, 230));
    draw_line(sx0 + w * 0.58f, sy0 + h_px * 0.22f, sx0 + w * 0.54f, sy0 + h_px * 0.02f, abgr(170, 120, 72, 230));

    if (w > 11.0f) {
        draw_rect(sx0 + w * 0.22f, sy0 + h_px * 0.44f, w * 0.20f, h_px * 0.12f, abgr(8, 6, 6, 240));
        draw_rect(sx0 + w * 0.58f, sy0 + h_px * 0.62f, w * 0.20f, h_px * 0.12f, accent_col);
    }
}

static void draw_prop_victorian(float wx, float wz, float vanish_x, float horizon_y,
                                const RenderState *st, int curves_on, float h_scale,
                                uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 1.75f, 31.0f * h_scale, 0.48f, vanish_x, horizon_y, st, curves_on,
                abgr(14, 10, 30, 238), abgr(22, 16, 44, 238), abgr(28, 20, 56, 238),
                wire_col, glow_col, accent_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 4.0f || h < 5.0f) return;

    float peak_x = sx0 + w * 0.5f;
    float peak_y = sy0 - h * 0.28f;
    ColorVertex *gable = (ColorVertex *)sceGuGetMemory(3 * sizeof(ColorVertex));
    gable[0].color = abgr(26, 16, 48, 238); gable[0].x = peak_x; gable[0].y = peak_y; gable[0].z = 0.0f;
    gable[1].color = abgr(18, 10, 32, 238); gable[1].x = sx0;    gable[1].y = sy0;    gable[1].z = 0.0f;
    gable[2].color = abgr(18, 10, 32, 238); gable[2].x = sx1;    gable[2].y = sy0;    gable[2].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, 0, gable);
    draw_glow_line(sx0, sy0, peak_x, peak_y, accent_col, glow_col, 0.9f);
    draw_glow_line(sx1, sy0, peak_x, peak_y, accent_col, glow_col, 0.9f);
    if (w > 11.0f) {
        draw_rect(sx0 + w * 0.16f, sy0 + h * 0.16f, w * 0.36f, h * 0.36f, abgr(255, 200, 105, 210));
        draw_wireframe_box(sx0 + w * 0.16f, sy0 + h * 0.16f, sx0 + w * 0.52f, sy0 + h * 0.52f, accent_col, 0);
        draw_rect(sx0 + w * 0.62f, sy1 - h * 0.28f, w * 0.22f, h * 0.28f, wire_col);
    }
}

static void draw_prop_colonial(float wx, float wz, float vanish_x, float horizon_y,
                               const RenderState *st, int curves_on, float h_scale,
                               uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float sx0, sy0, sx1, sy1;
    draw_box_3d(wx, wz, 2.30f, 30.0f * h_scale, 0.48f, vanish_x, horizon_y, st, curves_on,
                abgr(26, 12, 26, 238), abgr(34, 18, 36, 238), abgr(42, 22, 46, 238),
                wire_col, glow_col, accent_col, 1, &sx0, &sy0, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 4.0f || h < 5.0f) return;

    draw_rect(sx0 + w * 0.26f, sy0 - h * 0.14f, w * 0.48f, h * 0.14f, abgr(38, 16, 36, 238));
    draw_wireframe_box(sx0 + w * 0.26f, sy0 - h * 0.14f, sx0 + w * 0.74f, sy0, accent_col, glow_col);
    if (w > 12.0f) {
        draw_glow_line(sx0, sy0 + h * 0.46f, sx1, sy0 + h * 0.46f, accent_col, glow_col, 0.8f);
        for (int a = 0; a < 3; a++) {
            float ax = sx0 + w * (0.12f + (float)a * 0.28f);
            draw_rect(ax, sy1 - h * 0.36f, w * 0.18f, h * 0.36f, abgr(10, 4, 16, 240));
            draw_wireframe_box(ax, sy1 - h * 0.36f, ax + w * 0.18f, sy1, wire_col, 0);
            draw_rect(ax, sy0 + h * 0.16f, w * 0.18f, h * 0.18f, abgr(255, 195, 75, 220));
        }
    }
}

static void draw_prop_lamp(float wx, float wz, float vanish_x, float horizon_y,
                           const RenderState *st, int curves_on, int side,
                           uint32_t wire_col, uint32_t glow_col, uint32_t accent_col) {
    float bx, by, tx, ty;
    project_grid_pt(wx, wz, 0.0f,  vanish_x, horizon_y, st, curves_on, &bx, &by);
    project_grid_pt(wx, wz, 26.0f, vanish_x, horizon_y, st, curves_on, &tx, &ty);
    float h = by - ty;
    if (h < 4.0f) return;

    float s = (side > 0) ? -1.0f : 1.0f;
    float arm = h * 0.28f * s;
    float lx = tx + arm;
    float pw = fmaxf(1.5f, h * 0.055f);

    /* Concrete base plinth & tapered metallic pole */
    draw_rect(bx - pw * 1.4f, by - fmaxf(1.5f, h * 0.07f), pw * 2.8f, fmaxf(1.5f, h * 0.07f), abgr(26, 22, 48, 240));
    draw_glow_line(bx, by, tx, ty + h * 0.14f, wire_col, glow_col, 0.8f);
    draw_line(bx + pw * 0.4f, by, tx + pw * 0.3f, ty + h * 0.14f, wire_col);
    /* Curved goose-neck bracket & sculpted lamp head */
    draw_glow_line(tx, ty + h * 0.14f, tx + arm * 0.45f, ty, accent_col, glow_col, 0.9f);
    draw_glow_line(tx + arm * 0.45f, ty, lx, ty, accent_col, glow_col, 1.1f);
    float hood_w = fmaxf(3.0f, h * 0.12f);
    draw_rect(lx - hood_w * 0.5f, ty - 1.2f, hood_w, 2.2f, abgr(34, 28, 60, 245));
    draw_rect(lx - hood_w * 0.35f, ty + 0.8f, hood_w * 0.70f, 2.0f, abgr(255, 242, 180, 255));

    /* Volumetric light cone wash & warm bulb halo */
    if (h > 10.0f) {
        ColorVertex *cone = (ColorVertex *)sceGuGetMemory(3 * sizeof(ColorVertex));
        cone[0].color = abgr(255, 235, 165, 62); cone[0].x = lx;                cone[0].y = ty + 2.0f; cone[0].z = 0.0f;
        cone[1].color = abgr(255, 220, 140,  0); cone[1].x = lx - h * 0.24f;   cone[1].y = by;        cone[1].z = 0.0f;
        cone[2].color = abgr(255, 220, 140,  0); cone[2].x = lx + h * 0.24f;   cone[2].y = by;        cone[2].z = 0.0f;
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, 0, cone);
    }
    draw_circle_glow(lx, ty + 1.5f, fmaxf(3.5f, h * 0.18f), abgr(255, 235, 160, 95), abgr(0, 0, 0, 0));
}

/* 3D Road Obstacles (tailored by zone; cacti live strictly off-road!) */
static void draw_obstacle_barrier(float wx, float wz, float vanish_x, float horizon_y,
                                  const RenderState *st, int curves_on, uint32_t glow_col) {
    float sx0, sy0, sx1, sy1;
    project_grid_pt(wx - 0.36f, wz, 8.5f, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + 0.36f, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 3.0f || h < 3.0f) return;

    float board_h = h * 0.56f;
    float d = fmaxf(2.0f, w * 0.14f);
    draw_rect(sx0 - 1.0f, sy1 - 1.5f, w + d + 2.0f, 3.0f, abgr(4, 2, 10, 195));
    /* 3D top & side depth caps + steel legs with rubber feet */
    draw_rect(sx0 + d * 0.6f, sy0 - d * 0.5f, w, board_h, abgr(175, 58, 14, 240));
    draw_rect(sx0 + w * 0.14f, sy0 + board_h, fmaxf(1.5f, w * 0.12f), h - board_h, abgr(175, 175, 195, 240));
    draw_rect(sx1 - w * 0.26f, sy0 + board_h, fmaxf(1.5f, w * 0.12f), h - board_h, abgr(175, 175, 195, 240));
    draw_rect(sx0 + w * 0.08f, sy1 - 2.0f, w * 0.24f, 2.0f, abgr(45, 45, 65, 245));
    draw_rect(sx1 - w * 0.32f, sy1 - 2.0f, w * 0.24f, 2.0f, abgr(45, 45, 65, 245));
    draw_rect(sx0, sy0, w, board_h, abgr(255, 95, 25, 255));
    draw_rect(sx0 + w * 0.18f, sy0 + 1.0f, w * 0.16f, board_h - 2.0f, abgr(250, 250, 255, 255));
    draw_rect(sx0 + w * 0.44f, sy0 + 1.0f, w * 0.14f, board_h - 2.0f, abgr(255, 210, 40, 255));
    draw_rect(sx0 + w * 0.68f, sy0 + 1.0f, w * 0.16f, board_h - 2.0f, abgr(250, 250, 255, 255));
    draw_rect_outline(sx0, sy0, w, board_h, abgr(255, 240, 180, 255));

    if (fmodf(st->time_sec * 6.0f, 2.0f) < 1.1f) {
        float bw = fmaxf(2.0f, w * 0.14f);
        draw_circle_glow(sx0 + w * 0.19f, sy0 - bw * 0.5f, bw * 1.6f, abgr(255, 230, 60, 120), abgr(0, 0, 0, 0));
        draw_circle_glow(sx1 - w * 0.19f, sy0 - bw * 0.5f, bw * 1.6f, abgr(255, 230, 60, 120), abgr(0, 0, 0, 0));
        draw_rect(sx0 + w * 0.12f, sy0 - bw, bw, bw, abgr(255, 230, 50, 255));
        draw_rect(sx1 - w * 0.26f, sy0 - bw, bw, bw, abgr(255, 230, 50, 255));
        draw_glow_line(sx0, sy0, sx1, sy0, abgr(255, 210, 60, 240), glow_col, 1.0f);
    }
}

static void draw_obstacle_cone(float wx, float wz, float vanish_x, float horizon_y,
                               const RenderState *st, int curves_on, uint32_t glow_col) {
    for (int k = 0; k < 2; k++) {
        float ox = wx + ((k == 0) ? -0.14f : 0.16f);
        float oz = wz + ((k == 0) ? 0.0f : 0.06f);
        float cx, by, tx, ty;
        project_grid_pt(ox, oz, 0.0f, vanish_x, horizon_y, st, curves_on, &cx, &by);
        project_grid_pt(ox, oz, 8.8f, vanish_x, horizon_y, st, curves_on, &tx, &ty);
        float h = by - ty;
        if (h < 3.0f) continue;
        float hw = fmaxf(2.0f, h * 0.40f);

        draw_rect(cx - hw * 1.25f, by - 1.5f, hw * 2.5f, 2.5f, abgr(4, 2, 10, 195));
        draw_rect(cx - hw * 1.15f, by - fmaxf(1.5f, h * 0.15f), hw * 2.30f, fmaxf(1.5f, h * 0.15f), abgr(200, 65, 18, 255));
        ColorVertex *cone = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
        cone[0].color = abgr(255, 145, 45, 255); cone[0].x = cx - hw * 0.22f; cone[0].y = ty; cone[0].z = 0.0f;
        cone[1].color = abgr(215, 95, 22, 255);  cone[1].x = cx + hw * 0.22f; cone[1].y = ty; cone[1].z = 0.0f;
        cone[2].color = abgr(245, 85, 22, 255);  cone[2].x = cx - hw;         cone[2].y = by - h * 0.12f; cone[2].z = 0.0f;
        cone[3].color = abgr(175, 48, 12, 255);  cone[3].x = cx + hw;         cone[3].y = by - h * 0.12f; cone[3].z = 0.0f;
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, cone);
        draw_rect(cx - hw * 0.44f, ty + h * 0.24f, hw * 0.88f, fmaxf(1.3f, h * 0.15f), abgr(250, 252, 255, 255));
        draw_rect(cx - hw * 0.66f, ty + h * 0.50f, hw * 1.32f, fmaxf(1.3f, h * 0.16f), abgr(245, 248, 255, 250));
        draw_glow_line(cx - hw * 0.22f, ty, cx - hw, by - h * 0.12f, abgr(255, 215, 150, 230), glow_col, 0.5f);
        draw_line(cx + hw * 0.22f, ty, cx + hw, by - h * 0.12f, abgr(165, 55, 14, 235));
    }
}

static void draw_car_model_at(CarModel model, float cx, float base_y, float vanish_x,
                              float scale, float yaw, float roll,
                              uint32_t upper_col, uint32_t lower_col,
                              uint32_t wire_col, uint32_t accent_col,
                              const RenderState *st, float boost_mul,
                              int braking, int blinker_dir, uint32_t sun_top_col);

static void draw_obstacle_traffic_car(float wx, float wz, float vanish_x, float horizon_y,
                                      const RenderState *st, const ZonePalette *pal,
                                      int curves_on, uint32_t h, float fade,
                                      int blinker_dir, float obs_yaw) {
    float cx, cy, rx, ry, vx, vy;
    project_grid_pt(wx, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &cx, &cy);
    project_grid_pt(wx + 0.36f, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &rx, &ry);
    project_grid_pt(wx, wz + 1.4f, 0.0f, vanish_x, horizon_y, st, curves_on, &vx, &vy);

    float half_w_px = fabsf(rx - cx);
    float scale = half_w_px / 31.0f;
    if (scale < 0.11f || cy > 300.0f) return;
    if (scale > 1.85f) scale = 1.85f;

    CarModel model = (CarModel)((h >> 23) % CAR_COUNT);
    uint8_t body_a = (uint8_t)(248.0f * fade);
    uint8_t wire_a = (uint8_t)(235.0f * fade);
    uint8_t acc_a  = (uint8_t)(215.0f * fade);
    /* Always match active zone palette */
    uint32_t upper_col  = abgr(24, 14, 44, body_a);
    uint32_t lower_col  = abgr(38, 18, 66, body_a);
    uint32_t wire_col   = rgb_col(pal->grid_color, wire_a);
    uint32_t accent_col = rgb_col(pal->ui_accent, acc_a);
    uint32_t sun_col    = rgb_col(pal->sun_top, wire_a);

    float lane_yaw = atan2f(vx - cx, fmaxf(16.0f, cy - vy)) * 0.45f;
    float total_yaw = obs_yaw + lane_yaw;
    if (total_yaw > 0.55f) total_yaw = 0.55f;
    if (total_yaw < -0.55f) total_yaw = -0.55f;

    draw_car_model_at(model, cx, cy, vx, scale, total_yaw, obs_yaw * 4.5f,
                      upper_col, lower_col, wire_col, accent_col,
                      st, 1.0f, 0, blinker_dir, sun_col);
}

static void draw_obstacle_drums(float wx, float wz, float vanish_x, float horizon_y,
                                const RenderState *st, int curves_on, uint32_t glow_col) {
    float sx0, sy0, sx1, sy1;
    project_grid_pt(wx - 0.32f, wz, 9.5f, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + 0.32f, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 3.0f || h < 3.0f) return;

    draw_rect(sx0 - 1.0f, sy1 - 1.5f, w + 2.0f, 3.0f, abgr(4, 2, 10, 200));
    float dw = w * 0.44f;
    for (int d = 0; d < 2; d++) {
        float dx = (d == 0) ? sx0 : (sx1 - dw);
        draw_rect(dx, sy0, dw * 0.6f, h, abgr(42, 42, 60, 250));
        draw_rect(dx + dw * 0.6f, sy0, dw * 0.4f, h, abgr(20, 20, 32, 250));
        draw_rect(dx, sy0 + h * 0.28f, dw, h * 0.26f, abgr(255, 200, 35, 255));
        draw_line(dx, sy0 + h * 0.24f, dx + dw, sy0 + h * 0.24f, abgr(18, 16, 26, 255));
        draw_line(dx, sy0 + h * 0.68f, dx + dw, sy0 + h * 0.68f, abgr(18, 16, 26, 255));
        if (dw > 5.0f) {
            draw_rect(dx + dw * 0.36f, sy0 + h * 0.35f, dw * 0.28f, fmaxf(1.5f, h * 0.12f), abgr(25, 20, 15, 255));
        }
        draw_rect_outline(dx, sy0, dw, h, abgr(255, 165, 40, 230));
        draw_glow_line(dx, sy0, dx + dw, sy0, abgr(255, 225, 100, 240), glow_col, 0.7f);
    }
}

static void draw_obstacle_deer(float wx, float wz, float vanish_x, float horizon_y,
                               const RenderState *st, int curves_on, float run_dir,
                               uint32_t wire_col, uint32_t glow_col) {
    /* Forest running stag silhouette with animated legs & branched antlers */
    float sx0, sy0, sx1, sy1;
    project_grid_pt(wx - 0.34f, wz, 11.5f, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + 0.34f, wz, 0.0f,  vanish_x, horizon_y, st, curves_on, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 4.0f || h < 4.0f) return;

    float s = (run_dir >= 0.0f) ? 1.0f : -1.0f;
    float cx = (sx0 + sx1) * 0.5f;
    float stride = sinf(st->time_sec * 14.0f) * h * 0.16f;
    uint32_t coat = abgr(175, 110, 48, 250);
    uint32_t belly = abgr(220, 175, 125, 245);
    uint32_t rim  = abgr(255, 205, 120, 255);

    draw_rect(cx - w * 0.45f, sy1 - 1.5f, w * 0.90f, 3.0f, abgr(4, 2, 10, 200));
    /* Torso + pale underbelly + tail flash */
    float body_y = sy0 + h * 0.36f;
    float body_h = h * 0.28f;
    draw_rect(cx - w * 0.38f, body_y, w * 0.76f, body_h, coat);
    draw_rect(cx - w * 0.30f, body_y + body_h * 0.68f, w * 0.60f, body_h * 0.32f, belly);
    draw_rect(cx - s * w * 0.43f, body_y - h * 0.04f, fmaxf(1.5f, w * 0.10f), fmaxf(1.5f, body_h * 0.36f), abgr(250, 245, 235, 250));
    draw_rect_outline(cx - w * 0.38f, body_y, w * 0.76f, body_h, rim);
    /* Animated 4 legs */
    float leg_y = body_y + body_h;
    draw_line(cx - w * 0.30f, leg_y, cx - w * 0.34f + stride, sy1, rim);
    draw_line(cx - w * 0.18f, leg_y, cx - w * 0.16f - stride, sy1, coat);
    draw_line(cx + w * 0.20f, leg_y, cx + w * 0.24f - stride, sy1, coat);
    draw_line(cx + w * 0.32f, leg_y, cx + w * 0.36f + stride, sy1, rim);
    /* Raised neck, head, bright eye glint & multi-tine antlers */
    float head_x = cx + s * w * 0.44f;
    float head_y = sy0 + h * 0.14f;
    draw_glow_line(cx + s * w * 0.26f, body_y, head_x, head_y, rim, glow_col, 1.2f);
    draw_rect(head_x - w * 0.08f, head_y - h * 0.06f, w * 0.18f, h * 0.14f, coat);
    draw_rect(head_x + s * w * 0.04f, head_y - h * 0.03f, 1.5f, 1.5f, abgr(255, 240, 120, 255));
    draw_glow_line(head_x, head_y - h * 0.04f, head_x - s * w * 0.12f, sy0 - h * 0.14f, wire_col, glow_col, 0.8f);
    draw_glow_line(head_x, head_y - h * 0.04f, head_x + s * w * 0.08f, sy0 - h * 0.16f, wire_col, glow_col, 0.8f);
    draw_line(head_x - s * w * 0.05f, sy0 - h * 0.04f, head_x - s * w * 0.16f, sy0 - h * 0.06f, wire_col);
    draw_line(head_x + s * w * 0.03f, sy0 - h * 0.06f, head_x + s * w * 0.14f, sy0 - h * 0.10f, wire_col);
}

static void draw_obstacle_log(float wx, float wz, float vanish_x, float horizon_y,
                              const RenderState *st, int curves_on) {
    /* Forest 3D Fallen Log with bark grain, moss strip & concentric rings */
    float sx0, sy0, sx1, sy1;
    project_grid_pt(wx - 0.46f, wz, 7.2f, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + 0.46f, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 4.0f || h < 3.0f) return;

    draw_rect(sx0 - 1.0f, sy1 - 1.5f, w + 2.0f, 3.0f, abgr(4, 2, 10, 200));
    draw_rect(sx0, sy0 + h * 0.18f, w * 0.82f, h * 0.78f, abgr(92, 54, 28, 250));
    draw_rect(sx0, sy0 + h * 0.18f, w * 0.82f, h * 0.25f, abgr(128, 78, 40, 250));
    draw_rect(sx0 + w * 0.14f, sy0 + h * 0.16f, w * 0.36f, fmaxf(1.5f, h * 0.14f), abgr(38, 130, 62, 235));
    if (h > 6.0f) {
        draw_line(sx0 + w * 0.08f, sy0 + h * 0.56f, sx0 + w * 0.64f, sy0 + h * 0.56f, abgr(62, 34, 16, 240));
        draw_line(sx0 + w * 0.20f, sy0 + h * 0.78f, sx0 + w * 0.74f, sy0 + h * 0.78f, abgr(62, 34, 16, 240));
    }
    draw_rect_outline(sx0, sy0 + h * 0.18f, w * 0.82f, h * 0.78f, abgr(70, 220, 120, 210));
    draw_rect(sx0 + w * 0.80f, sy0 + h * 0.20f, w * 0.20f, h * 0.74f, abgr(205, 165, 105, 255));
    draw_rect_outline(sx0 + w * 0.80f, sy0 + h * 0.20f, w * 0.20f, h * 0.74f, abgr(110, 75, 42, 255));
    if (w > 12.0f) {
        draw_rect_outline(sx0 + w * 0.85f, sy0 + h * 0.36f, w * 0.10f, h * 0.42f, abgr(150, 108, 62, 235));
    }
}

static void draw_obstacle_tumbleweed(float wx, float wz, float vanish_x, float horizon_y,
                                     const RenderState *st, int curves_on, uint32_t glow_col) {
    (void)glow_col;
    /* Grounded rolling desert tumbleweed (matte earthy scrub ball — never looks like a floating neon star) */
    float roll_hop = fabsf(sinf(st->time_sec * 3.5f + wz * 2.0f)) * 0.45f;
    float cx, by, tx, ty;
    project_grid_pt(wx, wz, roll_hop,        vanish_x, horizon_y, st, curves_on, &cx, &by);
    project_grid_pt(wx, wz, roll_hop + 8.5f, vanish_x, horizon_y, st, curves_on, &tx, &ty);
    float h = by - ty;
    if (h < 3.0f) return;
    float r = h * 0.48f;
    float cy = by - r;
    draw_rect(cx - r * 1.1f, by - 1.0f, r * 2.2f, 2.5f, abgr(4, 2, 10, 210));

    /* Solid dark brush core */
    ColorVertex *bush = (ColorVertex *)sceGuGetMemory(7 * sizeof(ColorVertex));
    bush[0].color = abgr(72, 46, 22, 245); bush[0].x = cx; bush[0].y = cy; bush[0].z = 0.0f;
    for (int i = 0; i <= 5; i++) {
        float a = (float)i * (6.2831853f / 5.0f) + st->time_sec * 4.5f;
        float rr = r * ((i & 1) ? 0.94f : 0.80f);
        bush[i + 1].color = abgr(44, 26, 12, 245);
        bush[i + 1].x = cx + cosf(a) * rr;
        bush[i + 1].y = cy + sinf(a) * rr;
        bush[i + 1].z = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 7, 0, bush);

    /* Dusty twig rim & dense layered internal bramble texture (no bright neon glow!) */
    uint32_t twig = abgr(155, 106, 52, 245);
    uint32_t edge = abgr(215, 130, 58, 250);
    float rot = st->time_sec * 4.5f;
    for (int i = 0; i < 8; i++) {
        float a0 = rot + (float)i * (6.2831853f / 8.0f);
        float a1 = rot + (float)(i + 1) * (6.2831853f / 8.0f);
        draw_line(cx + cosf(a0) * r * 0.94f, cy + sinf(a0) * r * 0.94f,
                  cx + cosf(a1) * r * 0.94f, cy + sinf(a1) * r * 0.94f, edge);
        draw_line(cx + cosf(a0) * r * 0.88f, cy + sinf(a0) * r * 0.88f,
                  cx + cosf(a0 + 2.2f) * r * 0.72f, cy + sinf(a0 + 2.2f) * r * 0.72f, twig);
    }
    draw_rect(cx - r * 1.35f, by - 1.5f, r * 0.45f, 1.5f, abgr(140, 96, 55, 135));
}

static void draw_obstacle_boulder(float wx, float wz, float vanish_x, float horizon_y,
                                  const RenderState *st, int curves_on, uint32_t wire_col) {
    /* Multi-faceted 3D canyon/road boulder with sunlit ridge & fissure lines */
    float sx0, sy0, sx1, sy1;
    project_grid_pt(wx - 0.36f, wz, 8.8f, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + 0.36f, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 3.0f || h < 3.0f) return;
    float cx = (sx0 + sx1) * 0.5f;

    draw_rect(sx0 - 1.0f, sy1 - 1.5f, w + 2.0f, 3.0f, abgr(4, 2, 10, 200));
    ColorVertex *rk = (ColorVertex *)sceGuGetMemory(5 * sizeof(ColorVertex));
    rk[0].color = abgr(98, 66, 82, 250); rk[0].x = cx - w * 0.14f; rk[0].y = sy0;            rk[0].z = 0.0f;
    rk[1].color = abgr(66, 44, 58, 250); rk[1].x = cx + w * 0.30f; rk[1].y = sy0 + h * 0.22f; rk[1].z = 0.0f;
    rk[2].color = abgr(38, 24, 36, 250); rk[2].x = sx1;            rk[2].y = sy1;            rk[2].z = 0.0f;
    rk[3].color = abgr(48, 30, 42, 250); rk[3].x = sx0;            rk[3].y = sy1;            rk[3].z = 0.0f;
    rk[4].color = abgr(84, 56, 70, 250); rk[4].x = sx0 + w * 0.12f; rk[4].y = sy0 + h * 0.32f; rk[4].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 5, 0, rk);
    draw_line(cx - w * 0.14f, sy0, cx - w * 0.04f, sy1, abgr(32, 18, 28, 220));
    draw_line(cx - w * 0.04f, sy0 + h * 0.45f, sx1 - w * 0.12f, sy0 + h * 0.72f, abgr(115, 80, 96, 200));
    draw_line(sx0, sy1, sx0 + w * 0.12f, sy0 + h * 0.32f, wire_col);
    draw_line(sx0 + w * 0.12f, sy0 + h * 0.32f, cx - w * 0.14f, sy0, wire_col);
    draw_line(cx - w * 0.14f, sy0, cx + w * 0.30f, sy0 + h * 0.22f, wire_col);
    draw_line(cx + w * 0.30f, sy0 + h * 0.22f, sx1, sy1, wire_col);
}

static void draw_prop_bollard_pair(float wx, float wz, float vanish_x, float horizon_y,
                                   const RenderState *st, int curves_on, uint32_t glow_col, uint32_t acc_col) {
    float sx0, sy0, sx1, sy1;
    project_grid_pt(wx - 0.28f, wz, 9.0f, vanish_x, horizon_y, st, curves_on, &sx0, &sy0);
    project_grid_pt(wx + 0.28f, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &sx1, &sy1);
    float w = sx1 - sx0, h = sy1 - sy0;
    if (w < 3.0f || h < 3.0f) return;

    draw_rect(sx0 - 1.0f, sy1 - 1.5f, w + 2.0f, 2.5f, abgr(4, 2, 10, 195));
    float pw = fmaxf(2.0f, w * 0.24f);
    draw_rect(sx0, sy0, pw, h, abgr(35, 32, 58, 255));
    draw_rect(sx1 - pw, sy0, pw, h, abgr(35, 32, 58, 255));
    draw_rect(sx0, sy0 + h * 0.16f, pw, fmaxf(1.5f, h * 0.20f), acc_col);
    draw_rect(sx1 - pw, sy0 + h * 0.16f, pw, fmaxf(1.5f, h * 0.20f), acc_col);
    draw_rect(sx0, sy0, pw, fmaxf(1.5f, h * 0.10f), abgr(255, 225, 90, 240));
    draw_rect(sx1 - pw, sy0, pw, fmaxf(1.5f, h * 0.10f), abgr(255, 225, 90, 240));
    draw_glow_line(sx0 + pw * 0.5f, sy0 + h * 0.24f, sx1 - pw * 0.5f, sy0 + h * 0.24f, acc_col, glow_col, 0.8f);
    draw_line(sx0 + pw * 0.5f, sy0 + h * 0.56f, sx1 - pw * 0.5f, sy0 + h * 0.56f, abgr(255, 210, 70, 210));
}

/* 3D Raised Neon Speed Boost Ramp + Pulsing Chevrons ("BOOST >>") */
static void draw_boost_pad(float wx, float wz, float vanish_x, float horizon_y,
                           const RenderState *st, int curves_on, const ZonePalette *pal) {
    float lx0, ly0, rx0, ry0, lx1, ly1, rx1, ry1;
    project_grid_pt(wx - 0.42f, wz,        0.0f, vanish_x, horizon_y, st, curves_on, &lx0, &ly0);
    project_grid_pt(wx + 0.42f, wz,        0.0f, vanish_x, horizon_y, st, curves_on, &rx0, &ry0);
    project_grid_pt(wx - 0.34f, wz + 0.22f, 2.8f, vanish_x, horizon_y, st, curves_on, &lx1, &ly1);
    project_grid_pt(wx + 0.34f, wz + 0.22f, 2.8f, vanish_x, horizon_y, st, curves_on, &rx1, &ry1);
    float hw = (rx0 - lx0) * 0.5f;
    if (hw < 3.0f) return;

    float cx = (lx0 + rx0) * 0.5f;
    /* Bright pulsing ground aura + raised 3D ramp surface */
    draw_circle_glow(cx, (ly0 + ry0) * 0.5f, hw * 1.55f, rgb_col(pal->sun_top, 145), abgr(0, 0, 0, 0));
    ColorVertex *ramp = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    uint32_t bot_c = rgb_col(pal->ui_accent, 175);
    uint32_t top_c = rgb_col(pal->sun_top, 240);
    ramp[0].color = top_c; ramp[0].x = lx1; ramp[0].y = ly1; ramp[0].z = 0.0f;
    ramp[1].color = top_c; ramp[1].x = rx1; ramp[1].y = ry1; ramp[1].z = 0.0f;
    ramp[2].color = bot_c; ramp[2].x = lx0; ramp[2].y = ly0; ramp[2].z = 0.0f;
    ramp[3].color = bot_c; ramp[3].x = rx0; ramp[3].y = ry0; ramp[3].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, ramp);

    /* Side neon guide fins so it clearly reads as a powerup ramp */
    uint32_t fin_col = abgr(255, 240, 100, 240);
    draw_glow_line(lx0, ly0, lx1, ly1 - 4.0f, fin_col, top_c, 1.1f);
    draw_glow_line(rx0, ry0, rx1, ry1 - 4.0f, fin_col, top_c, 1.1f);

    float mx = (lx1 + rx1) * 0.5f;
    float pulse = sinf(st->time_sec * 14.0f) * 2.2f;
    uint32_t chev = abgr(255, 250, 140, 255);
    uint32_t glow = rgb_col(pal->ui_accent, 220);
    draw_glow_line(lx0 + hw * 0.12f, ly0, mx, ly1 - 3.5f + pulse, chev, glow, 1.5f);
    draw_glow_line(rx0 - hw * 0.12f, ry0, mx, ry1 - 3.5f + pulse, chev, glow, 1.5f);
    draw_glow_line(cx - hw * 0.55f, ly0 - 5.0f, mx, ly1 - 8.5f + pulse, abgr(255, 255, 255, 250), glow, 1.2f);
    draw_glow_line(cx + hw * 0.55f, ry0 - 5.0f, mx, ry1 - 8.5f + pulse, abgr(255, 255, 255, 250), glow, 1.2f);
}

/* 3D Neon Multiplier Powerup Ring (2X Score for 10s!) */
static void draw_pickup_ring(float wx, float wz, float vanish_x, float horizon_y,
                             const RenderState *st, int curves_on, const ZonePalette *pal) {
    float cx, cy, gx, gy;
    float bob = 6.2f + sinf(st->time_sec * 5.2f + wx) * 1.4f;
    project_grid_pt(wx, wz, bob,  vanish_x, horizon_y, st, curves_on, &cx, &cy);
    project_grid_pt(wx, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &gx, &gy);
    float r = fmaxf(3.6f, 4.4f / wz);
    if (r > 13.0f) r = 13.0f;

    /* Ground target beacon pad + vertical sparkle tether */
    uint32_t gold = abgr(65, 225, 255, 255); /* bright gold/yellow in ABGR? Wait: abgr(r,g,b,a) => abgr(255,220,55,255)! */
    gold = abgr(255, 222, 60, 255);
    uint32_t hot = abgr(255, 95, 225, 235);
    draw_circle_glow(gx, gy, r * 1.55f, abgr(255, 215, 60, 145), abgr(0, 0, 0, 0));
    draw_circle_glow(cx, cy, r * 1.9f, rgb_col(pal->ui_accent, 130), abgr(0, 0, 0, 0));
    draw_line(gx, gy, cx, cy + r * 0.85f, abgr(255, 240, 140, 145));

    /* Spinning 3D torus ring (foreshortened X by cos(rot)) */
    float rot = st->time_sec * 3.8f + (float)wz * 2.0f;
    float x_squash = 0.36f + 0.64f * fabsf(cosf(rot));
    const int segs = 12;
    for (int i = 0; i < segs; i++) {
        float a0 = (float)i * (6.2831853f / (float)segs);
        float a1 = (float)(i + 1) * (6.2831853f / (float)segs);
        float x0 = cx + cosf(a0) * r * x_squash, y0 = cy + sinf(a0) * r;
        float x1 = cx + cosf(a1) * r * x_squash, y1 = cy + sinf(a1) * r;
        draw_glow_line(x0, y0, x1, y1, gold, hot, fmaxf(0.8f, r * 0.14f));
        float ix0 = cx + cosf(a0) * r * 0.62f * x_squash, iy0 = cy + sinf(a0) * r * 0.62f;
        float ix1 = cx + cosf(a1) * r * 0.62f * x_squash, iy1 = cy + sinf(a1) * r * 0.62f;
        draw_line(ix0, iy0, ix1, iy1, abgr(255, 255, 225, 245));
    }

    /* Orbiting powerup sparkle dots */
    for (int k = 0; k < 2; k++) {
        float oa = st->time_sec * 5.0f + (float)k * 3.14159f;
        float sx = cx + cosf(oa) * r * 1.28f;
        float sy = cy + sinf(oa) * r * 0.45f;
        draw_rect(sx - 1.5f, sy - 1.5f, 3.0f, 3.0f, abgr(255, 255, 255, 250));
    }
}

/* 3D Neon Energy Shield Powerup (Absorbs next crash!) */
static void draw_pickup_shield(float wx, float wz, float vanish_x, float horizon_y,
                               const RenderState *st, int curves_on) {
    float cx, cy, gx, gy;
    float bob = 6.2f + sinf(st->time_sec * 4.8f + wx * 1.3f) * 1.4f;
    project_grid_pt(wx, wz, bob,  vanish_x, horizon_y, st, curves_on, &cx, &cy);
    project_grid_pt(wx, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &gx, &gy);
    float r = fmaxf(3.6f, 4.3f / wz);
    if (r > 13.0f) r = 13.0f;

    uint32_t cyan = abgr(40, 240, 255, 255);
    uint32_t core = abgr(215, 252, 255, 245);
    draw_circle_glow(gx, gy, r * 1.5f, abgr(35, 225, 255, 145), abgr(0, 0, 0, 0));
    draw_circle_glow(cx, cy, r * 1.9f, abgr(40, 230, 255, 130), abgr(0, 0, 0, 0));

    /* Shield crest polygon (5-point heraldic energy shield) */
    float s_pts[5][2] = {
        { cx - r * 0.72f, cy - r * 0.72f },
        { cx + r * 0.72f, cy - r * 0.72f },
        { cx + r * 0.68f, cy + r * 0.10f },
        { cx,             cy + r * 0.92f },
        { cx - r * 0.68f, cy + r * 0.10f }
    };
    ColorVertex *sf = (ColorVertex *)sceGuGetMemory(5 * sizeof(ColorVertex));
    for (int i = 0; i < 5; i++) {
        sf[i].color = abgr(20, 165, 245, 210);
        sf[i].x = s_pts[i][0];
        sf[i].y = s_pts[i][1];
        sf[i].z = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 5, 0, sf);
    for (int i = 0; i < 5; i++) {
        int ni = (i + 1) % 5;
        draw_glow_line(s_pts[i][0], s_pts[i][1], s_pts[ni][0], s_pts[ni][1], core, cyan, 1.1f);
    }
    /* Horizontal orbiting halo around shield crest */
    float rot = st->time_sec * 4.5f;
    for (int i = 0; i < 8; i++) {
        float a0 = rot + (float)i * (6.2831853f / 8.0f);
        float a1 = rot + (float)(i + 1) * (6.2831853f / 8.0f);
        draw_line(cx + cosf(a0) * r * 1.15f, cy + sinf(a0) * r * 0.38f,
                  cx + cosf(a1) * r * 1.15f, cy + sinf(a1) * r * 0.38f, cyan);
    }
}

static void draw_zone_prop(ZoneId zone, int side_slot_kind, int obj_id, float wx, float wz, uint32_t h,
                           float vanish_x, float horizon_y, const RenderState *st, int curves_on, float h_scale,
                           uint32_t wire_col, uint32_t glow_col, uint32_t acc_col) {
    if (h_scale <= 0.03f) return;

    if (zone == ZONE_DESERT) {
        /* Desert spaces out man-made buildings widely, mostly open sand + cacti */
        if (side_slot_kind == 0 && (obj_id % 3) == 0) {
            draw_prop_motel(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else if (side_slot_kind == 1 && (obj_id % 4) == 0) {
            draw_prop_diner(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            draw_prop_cactus(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col, 24.0f * h_scale);
        }
    } else if (zone == ZONE_CANYON) {
        if (side_slot_kind == 0 && (obj_id % 3) == 0) {
            draw_prop_diner(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else if (side_slot_kind <= 2) {
            draw_prop_mesa(wx, wz, vanish_x, horizon_y, st, curves_on, (36.0f + (float)((h >> 16) % 24)) * h_scale,
                           wire_col, glow_col, acc_col);
        } else {
            draw_prop_cactus(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col, 22.0f * h_scale);
        }
    } else if (zone == ZONE_FOREST) {
        /* Dense towering evergreens & thick undergrowth ONLY (no palms!) */
        if (side_slot_kind == 0 && (obj_id % 4) == 0) {
            float lodge_wx = wx + ((wx < 0.0f) ? -0.95f : 0.95f);
            draw_prop_lodge(lodge_wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            float tree_h = (28.0f + (float)((h >> 14) % 16)) * h_scale;
            draw_prop_pine(wx, wz, vanish_x, horizon_y, st, curves_on, tree_h, wire_col, glow_col, acc_col);
            draw_prop_bush(wx + ((wx < 0.0f) ? 0.55f : -0.55f), wz + 0.10f,
                           vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_HIGHWAY) {
        if (side_slot_kind == 0 && (obj_id & 1) == 0) {
            draw_prop_diner(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else if (side_slot_kind == 1) {
            draw_prop_motel(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            draw_prop_pine(wx, wz, vanish_x, horizon_y, st, curves_on, 32.0f * h_scale, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_COAST) {
        if (side_slot_kind <= 1) {
            draw_prop_palm(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col);
        } else if (side_slot_kind == 2) {
            draw_prop_pine(wx, wz, vanish_x, horizon_y, st, curves_on, 34.0f * h_scale, wire_col, glow_col, acc_col);
        } else {
            draw_prop_motel(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_INDUSTRIAL) {
        draw_prop_industrial(wx, wz, vanish_x, horizon_y, st, curves_on, (42.0f + (float)((h >> 15) % 28)) * h_scale,
                             wire_col, glow_col, acc_col);
    } else if (zone == ZONE_MIAMI) {
        if (side_slot_kind == 0) {
            draw_prop_palm(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col);
        } else if (side_slot_kind <= 2) {
            draw_prop_deco_hotel(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            float bh = (42.0f + (float)((h >> 16) % 34)) * h_scale;
            draw_prop_building(wx, wz, vanish_x, horizon_y, st, curves_on, (int)(h % 3), bh, 1.6f, 0.45f, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_SEATTLE) {
        if (side_slot_kind == 0) {
            draw_prop_pine(wx, wz, vanish_x, horizon_y, st, curves_on, 46.0f * h_scale, wire_col, glow_col, acc_col);
        } else if (side_slot_kind == 1) {
            draw_prop_lodge(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            float bh = (48.0f + (float)((h >> 16) % 44)) * h_scale;
            draw_prop_building(wx, wz, vanish_x, horizon_y, st, curves_on, (int)(h % 3), bh, 1.55f, 0.45f, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_VEGAS) {
        if (side_slot_kind <= 1) {
            draw_prop_casino(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else if (side_slot_kind == 2) {
            draw_prop_deco_hotel(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            draw_prop_palm(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_NEW_VEGAS) {
        if (side_slot_kind == 0) {
            draw_prop_ruined_casino(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col, h);
        } else if (side_slot_kind == 1) {
            float bh = (34.0f + (float)((h >> 16) % 28)) * h_scale;
            draw_prop_ruined_building(wx, wz, vanish_x, horizon_y, st, curves_on, bh, wire_col, glow_col, acc_col, h);
        } else if (side_slot_kind == 2 && (obj_id % 3) == 0) {
            draw_prop_motel(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            draw_prop_cactus(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col, 24.0f * h_scale);
        }
    } else if (zone == ZONE_SF) {
        if (side_slot_kind <= 1) {
            draw_prop_victorian(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            float bh = (46.0f + (float)((h >> 16) % 44)) * h_scale;
            draw_prop_building(wx, wz, vanish_x, horizon_y, st, curves_on, (int)(h % 3), bh, 1.55f, 0.45f, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_CDMX) {
        if (side_slot_kind <= 1) {
            draw_prop_colonial(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else if (side_slot_kind == 2) {
            draw_prop_palm(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col);
        } else {
            float bh = (44.0f + (float)((h >> 16) % 40)) * h_scale;
            draw_prop_building(wx, wz, vanish_x, horizon_y, st, curves_on, (int)(h % 3), bh, 1.6f, 0.45f, wire_col, glow_col, acc_col);
        }
    } else if (zone == ZONE_TOKYO) {
        float bh = (50.0f + (float)((h >> 16) % 48)) * h_scale;
        draw_prop_building(wx, wz, vanish_x, horizon_y, st, curves_on, (side_slot_kind & 1) ? 2 : 1, bh, 1.65f, 0.48f, wire_col, glow_col, acc_col);
    } else if (zone == ZONE_NYC) {
        if (side_slot_kind == 0) {
            draw_prop_victorian(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            float bh = (52.0f + (float)((h >> 16) % 48)) * h_scale;
            draw_prop_building(wx, wz, vanish_x, horizon_y, st, curves_on, (int)(h % 3), bh, 1.60f, 0.48f, wire_col, glow_col, acc_col);
        }
    } else {
        /* Synth City */
        if (side_slot_kind == 0) {
            draw_prop_motel(wx, wz, vanish_x, horizon_y, st, curves_on, h_scale, wire_col, glow_col, acc_col);
        } else {
            float bh = (48.0f + (float)((h >> 16) % 48)) * h_scale;
            draw_prop_building(wx, wz, vanish_x, horizon_y, st, curves_on, (int)(h % 3), bh, 1.6f, 0.45f, wire_col, glow_col, acc_col);
        }
    }
}

static void draw_roadside_chevron(float wx, float wz, float vanish_x, float horizon_y,
                                  const RenderState *st, int curves_on, int dir,
                                  uint32_t wire_col, uint32_t acc_col) {
    float bx, by, tx, ty;
    project_grid_pt(wx, wz, 0.0f,  vanish_x, horizon_y, st, curves_on, &bx, &by);
    project_grid_pt(wx, wz, 14.0f, vanish_x, horizon_y, st, curves_on, &tx, &ty);
    float h = by - ty;
    if (h < 4.0f) return;
    float bw = fmaxf(3.0f, h * 0.55f);
    draw_line(bx, by, bx, ty + h * 0.40f, wire_col);
    draw_rect(bx - bw * 0.5f, ty, bw, h * 0.44f, abgr(18, 10, 32, 235));
    draw_rect_outline(bx - bw * 0.5f, ty, bw, h * 0.44f, acc_col);
    float s = (dir >= 0) ? 1.0f : -1.0f;
    float cy = ty + h * 0.22f;
    draw_line(bx - bw * 0.22f * s, ty + 2.0f, bx + bw * 0.22f * s, cy, abgr(255, 225, 65, 255));
    draw_line(bx + bw * 0.22f * s, cy, bx - bw * 0.22f * s, ty + h * 0.44f - 2.0f, abgr(255, 225, 65, 255));
}

static inline int world_curves_active(const AppConfig *cfg) {
    return cfg->road_curves_enabled;
}

/* Shared road-slot classifier used by both renderer/collision and Display autopilot. */
static int world_slot_item_type(const AppConfig *cfg, int obj_id, uint32_t h, int *out_is_pickup) {
    if ((obj_id & 1) != 0 || ((h >> 19) % 8u) > 1u) return 0;
    int is_norm    = (cfg->game_mode == GAME_MODE_NORMAL);
    int show_obs   = is_norm ? 1 : cfg->obstacles_enabled;
    int buff_pct   = config_effective_buff_percent(cfg);
    int show_buffs = (buff_pct > 0);
    if (!show_obs && !show_buffs) return 0;

    uint32_t r_mix = ((uint32_t)obj_id * 1103515245u + 12345u) >> 16;
    int is_pickup = ((int)(r_mix % 100u) < buff_pct);
    if ((is_pickup && !show_buffs) || (!is_pickup && !show_obs)) return 0;
    if (out_is_pickup) *out_is_pickup = is_pickup;
    return 1;
}

/* Draws far objects (front_pass == 0) or passed objects (front_pass == 1) with linear Z speed (zero stacking!) */
static void draw_environment_pass(const AppConfig *cfg, RenderState *st, const ZonePalette *pal,
                                  ZoneId zone, float vanish_x, float horizon_y, int front_pass) {
    int is_norm    = (cfg->game_mode == GAME_MODE_NORMAL);
    int show_env   = is_norm ? 1 : cfg->env_objects_enabled;
    int show_obs   = is_norm ? 1 : cfg->obstacles_enabled;
    int show_buffs = (config_effective_buff_percent(cfg) > 0);
    if (cfg->wave_enabled && !is_norm) return;
    if (!show_env && !show_obs && !show_buffs) return;

    int curves_on = world_curves_active(cfg);
    float glow_s = (0.35f + st->energy * 0.65f + st->bass * 0.45f) * cfg->glow_intensity;
    if (glow_s > 2.0f) glow_s = 2.0f;

    /* Smoothly sink outgoing zone buildings down (0..0.5), then rise incoming buildings (0.5..1.0) */
    float prop_scale = 1.0f;
    if (st->zone_transitioning) {
        prop_scale = (st->zone_blend < 0.5f)
            ? (1.0f - st->zone_blend * 2.0f)
            : ((st->zone_blend - 0.5f) * 2.0f);
        if (prop_scale < 0.0f) prop_scale = 0.0f;
        if (prop_scale > 1.0f) prop_scale = 1.0f;
    }

    int base_slot = (int)floorf(st->grid_phase);
    const int span = 11;
    float car_wx = st->car_x * 1.48f;
    int has_sidewalk = config_zone_has_sidewalk(zone);
    float lamp_edge = has_sidewalk ? (SIDEWALK_OUTER_W + 0.12f) : (ROAD_HALF_W + 0.25f);

    /* Geometric Z spacing: uniform screen-space gaps from horizon to camera so buildings never stack */
    for (int k = 0; k < span; k++) {
        int obj_id = base_slot - k;
        float age = st->grid_phase - (float)obj_id;
        float wz = 0.175f * expf(((float)span - age) * 0.37f);
        if (wz > 10.5f || wz < 0.182f) continue;

        if (!front_pass && wz < CAR_DEPTH_Z) continue;
        if (front_pass && wz >= CAR_DEPTH_Z) continue;

        float fade = fminf(1.0f, (10.5f - wz) / 3.5f);
        uint8_t wa = (uint8_t)(235.0f * fade);
        uint32_t wire_col = rgb_col(pal->grid_color, wa);
        uint32_t glow_col = rgb_col(pal->grid_color, (uint8_t)(wa * 0.48f * fminf(glow_s, 1.4f)));
        uint32_t acc_col = rgb_col(pal->ui_accent, wa);

        uint32_t h = (uint32_t)obj_id * 2654435761u;

        if (show_env) {
            if (has_sidewalk && (obj_id & 1) == 0) {
                draw_prop_lamp(-lamp_edge - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, -1, wire_col, glow_col, acc_col);
                draw_prop_lamp( lamp_edge - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on,  1, wire_col, glow_col, acc_col);
            } else if (!has_sidewalk && (obj_id & 1) == 0) {
                if (fabsf(st->curve_amp) > 0.35f) {
                    int dir = (st->curve_amp >= 0.0f) ? 1 : -1;
                    float s_edge = (dir > 0) ? (-ROAD_HALF_W - 0.36f) : (ROAD_HALF_W + 0.36f);
                    draw_roadside_chevron(s_edge - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, dir, wire_col, acc_col);
                } else if (zone == ZONE_HIGHWAY || zone == ZONE_COAST ||
                           ((zone == ZONE_DESERT || zone == ZONE_CANYON || zone == ZONE_FOREST) && (obj_id % 4) == 0)) {
                    draw_prop_lamp(-lamp_edge - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, -1, wire_col, glow_col, acc_col);
                    draw_prop_lamp( lamp_edge - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on,  1, wire_col, glow_col, acc_col);
                }
            }

            if (zone == ZONE_FOREST) {
                /* Lush staggered Forest layers (far outer backdrop + inner pines/undergrowth, zero palms) */
                float l1 = 2.75f + (float)((h >> 8) % 3) * 0.75f;
                float r1 = 2.75f + (float)((h >> 12) % 3) * 0.75f;
                float l2 = 5.15f + (float)((h >> 16) % 3) * 1.15f;
                float r2 = 5.15f + (float)((h >> 20) % 3) * 1.15f;
                draw_zone_prop(zone, 2, obj_id, -l2 - st->stick_x * 0.8f, wz * 1.16f, h ^ 0x5A5A5A5Au,
                               vanish_x, horizon_y, st, curves_on, prop_scale, wire_col, glow_col, acc_col);
                draw_zone_prop(zone, 2, obj_id,  r2 - st->stick_x * 0.8f, wz * 1.16f, h ^ 0x3C3C3C3Cu,
                               vanish_x, horizon_y, st, curves_on, prop_scale, wire_col, glow_col, acc_col);
                draw_zone_prop(zone, (int)((h >> 3) % 4), obj_id, -l1 - st->stick_x * 0.8f, wz, h,
                               vanish_x, horizon_y, st, curves_on, prop_scale, wire_col, glow_col, acc_col);
                draw_zone_prop(zone, (int)((h >> 7) % 4), obj_id,  r1 - st->stick_x * 0.8f, wz, h ^ 0x9E3779B9u,
                               vanish_x, horizon_y, st, curves_on, prop_scale, wire_col, glow_col, acc_col);
            } else {
                int left_kind = (int)((h >> 3) % 4);
                int right_kind = (int)((h >> 7) % 4);
                float base_d = (zone == ZONE_DESERT || zone == ZONE_CANYON) ? 3.55f : 2.85f;
                float step_d = (zone == ZONE_DESERT || zone == ZONE_CANYON) ? 1.55f : 1.15f;
                float left_dist  = base_d + (float)((h >> 11) % 4) * step_d;
                float right_dist = base_d + (float)((h >> 15) % 4) * step_d;
                /* Even slots spawn full left/right zone buildings; odd slots spawn staggered lighter props so buildings never stack */
                if ((obj_id & 1) == 0) {
                    draw_zone_prop(zone, left_kind, obj_id, -left_dist - st->stick_x * 0.8f, wz, h,
                                   vanish_x, horizon_y, st, curves_on, prop_scale, wire_col, glow_col, acc_col);
                    draw_zone_prop(zone, right_kind, obj_id, right_dist - st->stick_x * 0.8f, wz, h ^ 0x9E3779B9u,
                                   vanish_x, horizon_y, st, curves_on, prop_scale, wire_col, glow_col, acc_col);
                } else if (zone == ZONE_DESERT || zone == ZONE_CANYON || zone == ZONE_NEW_VEGAS) {
                    draw_prop_cactus(-left_dist - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col, 22.0f * prop_scale);
                    draw_prop_cactus(right_dist - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col, 22.0f * prop_scale);
                } else if (zone == ZONE_MIAMI || zone == ZONE_VEGAS || zone == ZONE_COAST || zone == ZONE_CDMX) {
                    draw_prop_palm(-left_dist - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col);
                    draw_prop_palm(right_dist - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, wire_col, glow_col, acc_col);
                } else if (zone == ZONE_SEATTLE || zone == ZONE_HIGHWAY) {
                    draw_prop_pine(-left_dist - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, 36.0f * prop_scale, wire_col, glow_col, acc_col);
                    draw_prop_pine(right_dist - st->stick_x * 0.8f, wz, vanish_x, horizon_y, st, curves_on, 36.0f * prop_scale, wire_col, glow_col, acc_col);
                }
            }
        }

        int is_pickup = 0;
        if (!obj_is_collected(st, obj_id) && world_slot_item_type(cfg, obj_id, h, &is_pickup)) {
            int lane_slot = (int)((h >> 22) % 3) - 1;
            int obs_kind = (int)((h >> 25) % 4);
            int is_car_obs = (!is_pickup) &&
                             (((zone == ZONE_NYC || zone == ZONE_TOKYO) && obs_kind <= 1) ||
                              (zone != ZONE_FOREST && zone != ZONE_DESERT && zone != ZONE_CANYON &&
                               zone != ZONE_INDUSTRIAL && obs_kind == 3));

            float wx = (float)lane_slot * 0.74f - st->stick_x * 0.8f;
            float run_dir = ((obj_id & 1) ? 1.0f : -1.0f);
            float score_mult = config_difficulty_score_mult(cfg->difficulty) * ((st->mult_timer > 0.0f) ? 2.0f : 1.0f);

            if (is_pickup) {
                int pkind = (int)((h >> 25) % 3); /* 0 = Boost Ramp, 1 = 2X Ring (10s), 2 = Shield */
                if (pkind == 2 && st->has_shield) pkind = 1;
                if (pkind == 0) {
                    draw_boost_pad(wx, wz, vanish_x, horizon_y, st, curves_on, pal);
                    if (!front_pass && cfg->scene_mode == SCENE_SYNTHWAVE_CRUISER && wz >= 0.27f && wz <= 0.36f) {
                        if (fabsf(wx - (car_wx - st->stick_x * 0.8f)) < 0.56f) {
                            int pts = (int)(50.0f * score_mult);
                            int was_boosting = (st->boost_timer > 0.0f);
                            st->boost_timer = 2.5f;
                            st->score += pts;
                            snprintf(st->pickup_popup, sizeof(st->pickup_popup),
                                     was_boosting ? "+%d BOOST RESET!" : "+%d 1.65x NITRO!", pts);
                            st->pickup_popup_timer = 0.78f;
                            st->sfx_pickup_req = 1;
                            mark_obj_collected(st, obj_id);
                        }
                    }
                } else if (pkind == 1) {
                    draw_pickup_ring(wx, wz, vanish_x, horizon_y, st, curves_on, pal);
                    if (!front_pass && cfg->scene_mode == SCENE_SYNTHWAVE_CRUISER && wz >= 0.27f && wz <= 0.36f) {
                        if (fabsf(wx - (car_wx - st->stick_x * 0.8f)) < 0.52f) {
                            int pts = (int)(25.0f * score_mult);
                            st->mult_timer = 10.0f;
                            st->score += pts;
                            snprintf(st->pickup_popup, sizeof(st->pickup_popup), "2X SCORE 10s!");
                            st->pickup_popup_timer = 0.80f;
                            st->sfx_pickup_req = 1;
                            mark_obj_collected(st, obj_id);
                        }
                    }
                } else {
                    draw_pickup_shield(wx, wz, vanish_x, horizon_y, st, curves_on);
                    if (!front_pass && cfg->scene_mode == SCENE_SYNTHWAVE_CRUISER && wz >= 0.27f && wz <= 0.36f) {
                        if (fabsf(wx - (car_wx - st->stick_x * 0.8f)) < 0.52f) {
                            st->has_shield = 1;
                            st->score += (int)(15.0f * score_mult);
                            snprintf(st->pickup_popup, sizeof(st->pickup_popup), "SHIELD READY!");
                            st->pickup_popup_timer = 0.80f;
                            st->sfx_pickup_req = 1;
                            mark_obj_collected(st, obj_id);
                        }
                    }
                }
            } else if (is_car_obs) {
                /* 3D Traffic cars spawn ONLY in Left (-1) or Right (+1) lane, never in middle, with lane-change blinker */
                int start_lane = ((h >> 22) & 1) ? 1 : -1;
                int will_change = (((h >> 27) % 8) < 3);
                int end_lane = will_change ? -start_lane : start_lane;
                float u = (4.4f - wz) / 2.9f;
                if (u < 0.0f) u = 0.0f;
                if (u > 1.0f) u = 1.0f;
                float smooth = u * u * (3.0f - 2.0f * u);
                float cur_lane_f = (float)start_lane + (float)(end_lane - start_lane) * smooth;
                wx = cur_lane_f * 0.82f - st->stick_x * 0.8f;

                int blinker_dir = (will_change && wz < 6.8f && wz > 1.25f)
                    ? ((end_lane > start_lane) ? 1 : -1)
                    : 0;
                float obs_yaw = will_change ? ((float)(end_lane - start_lane) * 0.22f * 6.0f * u * (1.0f - u)) : 0.0f;

                draw_obstacle_traffic_car(wx, wz, vanish_x, horizon_y, st, pal, curves_on, h, fade, blinker_dir, obs_yaw);

                if (!front_pass && st->boost_timer <= 0.0f &&
                    cfg->scene_mode == SCENE_SYNTHWAVE_CRUISER && wz >= 0.27f && wz <= 0.34f) {
                    if (fabsf(wx - (car_wx - st->stick_x * 0.8f)) < 0.44f) {
                        if (st->has_shield) {
                            st->has_shield = 0;
                            st->shield_hit_fx = 0.55f;
                            st->hit_timer = 0.22f;
                            snprintf(st->pickup_popup, sizeof(st->pickup_popup), "SHIELD SAVED!");
                            st->pickup_popup_timer = 0.80f;
                            st->sfx_pickup_req = 1;
                            mark_obj_collected(st, obj_id);
                        } else if (st->stun_timer <= 0.0f) {
                            st->hit_timer = 0.26f;
                            st->stun_timer = 0.425f;
                            st->sfx_stun_req = 1;
                            if (st->score >= 10) st->score -= 10;
                            mark_obj_collected(st, obj_id);
                        }
                    }
                }
            } else {
                /* Non-car zone obstacles */
                int obs_moves = 0;
                float move_amp = 0.0f;
                if (zone == ZONE_FOREST && obs_kind <= 1) {
                    obs_moves = 1; move_amp = 0.62f; /* Running forest deer */
                } else if ((zone == ZONE_DESERT || zone == ZONE_CANYON) && obs_kind == 0) {
                    obs_moves = 1; move_amp = 0.52f; /* Windblown tumbleweed */
                }

                if (obs_moves) {
                    float sway = sinf(st->time_sec * 2.0f + (float)obj_id);
                    wx += sway * move_amp;
                    run_dir = (cosf(st->time_sec * 2.0f + (float)obj_id) >= 0.0f) ? 1.0f : -1.0f;
                }

                if (zone == ZONE_FOREST) {
                    if (obs_kind <= 1) {
                        draw_obstacle_deer(wx, wz, vanish_x, horizon_y, st, curves_on, run_dir, wire_col, glow_col);
                    } else if (obs_kind == 2) {
                        draw_obstacle_log(wx, wz, vanish_x, horizon_y, st, curves_on);
                    } else {
                        draw_obstacle_boulder(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col);
                    }
                } else if (zone == ZONE_DESERT || zone == ZONE_CANYON) {
                    if (obs_kind == 0) {
                        draw_obstacle_tumbleweed(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else if (obs_kind <= 2) {
                        draw_obstacle_boulder(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col);
                    } else {
                        draw_obstacle_cone(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    }
                } else if (zone == ZONE_NYC || zone == ZONE_TOKYO || zone == ZONE_INDUSTRIAL) {
                    if (obs_kind <= 1 && zone == ZONE_INDUSTRIAL) {
                        draw_obstacle_drums(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else if (obs_kind == 2 && zone != ZONE_TOKYO) {
                        draw_obstacle_barrier(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else if (obs_kind == 2 || (zone == ZONE_INDUSTRIAL && obs_kind == 3)) {
                        draw_prop_bollard_pair(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col, acc_col);
                    } else {
                        draw_obstacle_cone(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    }
                } else if (zone == ZONE_NEW_VEGAS) {
                    if (obs_kind == 0) {
                        draw_obstacle_drums(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else if (obs_kind == 1) {
                        draw_obstacle_boulder(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col);
                    } else {
                        draw_obstacle_barrier(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    }
                } else if (zone == ZONE_COAST || zone == ZONE_HIGHWAY) {
                    if (obs_kind == 0) {
                        draw_obstacle_barrier(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else if (obs_kind == 1) {
                        draw_obstacle_cone(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else {
                        draw_obstacle_boulder(wx, wz, vanish_x, horizon_y, st, curves_on, wire_col);
                    }
                } else {
                    if (obs_kind == 0) {
                        draw_obstacle_barrier(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else if (obs_kind == 1) {
                        draw_obstacle_cone(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col);
                    } else {
                        draw_prop_bollard_pair(wx, wz, vanish_x, horizon_y, st, curves_on, glow_col, acc_col);
                    }
                }

                if (!front_pass && st->boost_timer <= 0.0f &&
                    cfg->scene_mode == SCENE_SYNTHWAVE_CRUISER && wz >= 0.27f && wz <= 0.34f) {
                    if (fabsf(wx - (car_wx - st->stick_x * 0.8f)) < 0.44f) {
                        if (st->has_shield) {
                            st->has_shield = 0;
                            st->shield_hit_fx = 0.55f;
                            st->hit_timer = 0.22f;
                            snprintf(st->pickup_popup, sizeof(st->pickup_popup), "SHIELD SAVED!");
                            st->pickup_popup_timer = 0.80f;
                            st->sfx_pickup_req = 1;
                            mark_obj_collected(st, obj_id);
                        } else if (st->stun_timer <= 0.0f) {
                            st->hit_timer = 0.26f;
                            st->stun_timer = 0.425f;
                            st->sfx_stun_req = 1;
                            if (st->score >= 10) st->score -= 10;
                            mark_obj_collected(st, obj_id);
                        }
                    }
                }
            }
        }
    }
}

/* ==================== GRID & ROAD RENDERING ==================== */

static void draw_grid_span(float wx0, float wx1, float wz, float vanish_x, float horizon_y,
                           const RenderState *st, int curves_on, float wave_amp,
                           int segs, uint32_t core_col, uint32_t glow_col, float glow_hw) {
    float prev_x = 0.0f, prev_y = 0.0f;
    for (int s = 0; s <= segs; s++) {
        float t = (float)s / (float)segs;
        float wx = wx0 + (wx1 - wx0) * t;
        float wy = (wave_amp > 0.0f)
            ? wave_amp * sinf(wz * 4.0f - st->time_sec * 4.5f + wx * 0.45f + st->stick_x * 2.5f)
            : 0.0f;
        float sx, sy;
        project_grid_pt(wx, wz, wy, vanish_x, horizon_y, st, curves_on, &sx, &sy);
        if (s > 0 && !(prev_x < -40.0f && sx < -40.0f) && !(prev_x > 520.0f && sx > 520.0f)) {
            draw_glow_line(prev_x, prev_y, sx, sy, core_col, glow_col, glow_hw);
        }
        prev_x = sx;
        prev_y = sy;
    }
}

static void draw_synthwave_grid(const AppConfig *cfg, RenderState *st, const ZonePalette *pal,
                                ZoneId zone, float horizon_y) {
    uint32_t ground_top = lerp_col(pal->sky_top, pal->grid_color, 0.08f, 255);
    uint32_t ground_bot = abgr(4, 2, 12, 255);
    draw_rect_grad_v(0.0f, horizon_y, SCREEN_W, SCREEN_H - horizon_y, ground_top, ground_bot);

    int wave_on = (cfg->game_mode != GAME_MODE_NORMAL) && cfg->wave_enabled;
    int curves_on = world_curves_active(cfg);
    int has_sidewalk = config_zone_has_sidewalk(zone);

    float vanish_x = 240.0f + st->stick_x * 68.0f;
    float glow_strength = (0.35f + st->energy * 0.65f + st->bass * 0.45f) * cfg->glow_intensity;
    if (glow_strength > 2.2f) glow_strength = 2.2f;

    float rw_off = -st->stick_x * 0.8f;

    /* Draw curved/straight sidewalk strips & asphalt road surface */
    if (!wave_on) {
        const int r_segs = 16;
        for (int s = 0; s < r_segs; s++) {
            float t0 = (float)s / (float)r_segs;
            float t1 = (float)(s + 1) / (float)r_segs;
            float wz0 = 0.16f + powf(t0, 2.5f) * 14.01f;
            float wz1 = 0.16f + powf(t1, 2.5f) * 14.01f;

            if (has_sidewalk) {
                float sl0, sy0, sr0, sl1, sy1, sr1;
                project_grid_pt(-SIDEWALK_OUTER_W + rw_off, wz0, 0.0f, vanish_x, horizon_y, st, curves_on, &sl0, &sy0);
                project_grid_pt( SIDEWALK_OUTER_W + rw_off, wz0, 0.0f, vanish_x, horizon_y, st, curves_on, &sr0, &sy0);
                project_grid_pt(-SIDEWALK_OUTER_W + rw_off, wz1, 0.0f, vanish_x, horizon_y, st, curves_on, &sl1, &sy1);
                project_grid_pt( SIDEWALK_OUTER_W + rw_off, wz1, 0.0f, vanish_x, horizon_y, st, curves_on, &sr1, &sy1);
                ColorVertex *sw = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
                uint32_t sw_c = lerp_col(pal->sky_top, pal->grid_color, 0.15f, 255);
                sw[0].color = sw_c; sw[0].x = sl1; sw[0].y = (s + 1 == r_segs) ? horizon_y : sy1; sw[0].z = 0.0f;
                sw[1].color = sw_c; sw[1].x = sr1; sw[1].y = (s + 1 == r_segs) ? horizon_y : sy1; sw[1].z = 0.0f;
                sw[2].color = sw_c; sw[2].x = sl0; sw[2].y = sy0; sw[2].z = 0.0f;
                sw[3].color = sw_c; sw[3].x = sr0; sw[3].y = sy0; sw[3].z = 0.0f;
                sceGuDisable(GU_TEXTURE_2D);
                sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, sw);
            }

            float rl0, ry0, rr0, rl1, ry1, rr1;
            project_grid_pt(-ROAD_HALF_W + rw_off, wz0, 0.0f, vanish_x, horizon_y, st, curves_on, &rl0, &ry0);
            project_grid_pt( ROAD_HALF_W + rw_off, wz0, 0.0f, vanish_x, horizon_y, st, curves_on, &rr0, &ry0);
            project_grid_pt(-ROAD_HALF_W + rw_off, wz1, 0.0f, vanish_x, horizon_y, st, curves_on, &rl1, &ry1);
            project_grid_pt( ROAD_HALF_W + rw_off, wz1, 0.0f, vanish_x, horizon_y, st, curves_on, &rr1, &ry1);
            ColorVertex *road = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
            uint32_t rc = abgr(9, 6, 18, 255);
            road[0].color = rc; road[0].x = rl1; road[0].y = (s + 1 == r_segs) ? horizon_y : ry1; road[0].z = 0.0f;
            road[1].color = rc; road[1].x = rr1; road[1].y = (s + 1 == r_segs) ? horizon_y : ry1; road[1].z = 0.0f;
            road[2].color = rc; road[2].x = rl0; road[2].y = ry0; road[2].z = 0.0f;
            road[3].color = rc; road[3].x = rr0; road[3].y = ry0; road[3].z = 0.0f;
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, road);
        }
    }

    RgbColor bright_grid = boost_rgb(pal->grid_color, 1.0f + glow_strength * 0.45f);
    uint32_t core_col = rgb_col(bright_grid, 235);
    uint8_t glow_a = (uint8_t)fminf(190.0f, 50.0f + glow_strength * 95.0f);
    uint32_t glow_col = rgb_col(pal->grid_color, glow_a);
    float glow_half_w = 1.0f + glow_strength * 2.1f;

    float wave_amp = wave_on ? (1.8f + st->bass * 3.8f + fabsf(st->stick_x) * 2.2f) * cfg->wave_amount : 0.0f;
    float edge_limit = has_sidewalk ? SIDEWALK_OUTER_W : ROAD_HALF_W;

    /* 1. Longitudinal perspective lines (full corners + fainter lane lines on road) */
    const int z_segs = 16;
    for (int i = -48; i <= 48; i++) {
        float wx_world = (float)i * 1.45f;
        int on_road = (!wave_on && fabsf(wx_world) < ROAD_HALF_W);
        int on_sidewalk = (!wave_on && !on_road && fabsf(wx_world) < edge_limit);
        if (on_sidewalk) continue;

        float wx = wx_world + rw_off;
        float sx_near_test, sy_tmp, sx_far_test;
        project_grid_pt(wx, 0.17f,  0.0f, vanish_x, horizon_y, st, curves_on, &sx_near_test, &sy_tmp);
        project_grid_pt(wx, 14.17f, 0.0f, vanish_x, horizon_y, st, curves_on, &sx_far_test,  &sy_tmp);
        if ((sx_near_test < -20.0f && sx_far_test < -20.0f) ||
            (sx_near_test > 500.0f && sx_far_test > 500.0f)) continue;

        uint32_t l_core = on_road ? rgb_col(pal->grid_color, 85) : core_col;
        uint32_t l_glow = on_road ? 0 : glow_col;
        float prev_x = 0.0f, prev_y = 0.0f;
        for (int s = 0; s <= z_segs; s++) {
            float t = (float)s / (float)z_segs;
            float wz = 0.17f + powf(t, 2.5f) * 14.0f;
            float wy = (s == z_segs) ? 0.0f
                : wave_amp * sinf(wz * 4.0f - st->time_sec * 4.5f + (float)i * 0.6f + st->stick_x * 2.5f);
            float sx, sy;
            project_grid_pt(wx, wz, wy, vanish_x, horizon_y, st, curves_on, &sx, &sy);
            if (s == z_segs) sy = horizon_y;
            if (s > 0 && !(prev_x < -40 && sx < -40) && !(prev_x > 520 && sx > 520)) {
                draw_glow_line(prev_x, prev_y, sx, sy, l_core, l_glow, glow_half_w * (1.1f - t * 0.65f));
            }
            prev_x = sx;
            prev_y = sy;
        }
    }

    if (!wave_on) {
        uint32_t road_long = rgb_col(pal->grid_color, 80);
        for (int lane = -1; lane <= 1; lane += 2) {
            float lwx = (float)lane * (ROAD_HALF_W * 0.5f) + rw_off;
            float prev_x = 0.0f, prev_y = 0.0f;
            for (int s = 0; s <= z_segs; s++) {
                float t = (float)s / (float)z_segs;
                float wz = 0.17f + powf(t, 2.5f) * 14.0f;
                float sx, sy;
                project_grid_pt(lwx, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &sx, &sy);
                if (s == z_segs) sy = horizon_y;
                if (s > 0) draw_line(prev_x, prev_y, sx, sy, road_long);
                prev_x = sx; prev_y = sy;
            }
        }
    }

    /* 2. Scrolling horizontal gridlines clamped strictly at sidewalk & road edges */
    const int h_lines = 16;
    float frac = st->grid_phase - floorf(st->grid_phase);
    for (int k = 0; k < h_lines; k++) {
        float u = ((float)k + frac) / (float)h_lines;
        float wz = 0.17f + powf(1.0f - u, 2.5f) * 14.0f;
        float fade = 0.24f + 0.76f * u;

        uint32_t h_core = rgb_col(bright_grid, (uint8_t)(235.0f * fade));
        uint32_t h_glow = rgb_col(pal->grid_color, (uint8_t)((float)glow_a * fade));
        float wx_span = fmaxf(16.0f, wz * 9.8f);

        if (wave_on) {
            draw_grid_span(-wx_span + rw_off, wx_span + rw_off, wz, vanish_x, horizon_y,
                           st, curves_on, wave_amp, 18, h_core, h_glow, glow_half_w * fade);
        } else {
            uint32_t sw_core   = rgb_col(pal->grid_color, (uint8_t)(165.0f * fade));
            uint32_t road_core = rgb_col(pal->grid_color, (uint8_t)(88.0f * fade));

            draw_grid_span(-wx_span + rw_off, -edge_limit + rw_off, wz, vanish_x, horizon_y,
                           st, curves_on, 0.0f, 6, h_core, h_glow, glow_half_w * fade);
            if (has_sidewalk) {
                draw_grid_span(-SIDEWALK_OUTER_W + rw_off, -ROAD_HALF_W + rw_off, wz, vanish_x, horizon_y,
                               st, curves_on, 0.0f, 1, sw_core, 0, 0.0f);
                draw_grid_span(ROAD_HALF_W + rw_off, SIDEWALK_OUTER_W + rw_off, wz, vanish_x, horizon_y,
                               st, curves_on, 0.0f, 1, sw_core, 0, 0.0f);
            }
            draw_grid_span(-ROAD_HALF_W + rw_off, ROAD_HALF_W + rw_off, wz, vanish_x, horizon_y,
                           st, curves_on, 0.0f, 1, road_core, 0, 0.0f);
            draw_grid_span(edge_limit + rw_off, wx_span + rw_off, wz, vanish_x, horizon_y,
                           st, curves_on, 0.0f, 6, h_core, h_glow, glow_half_w * fade);
        }
    }

    /* 3. Road rails, optional sidewalk borders & center dashes */
    if (!wave_on) {
        uint32_t edge_core = rgb_col(boost_rgb(pal->ui_accent, 1.3f), 255);
        uint32_t edge_glow = rgb_col(pal->ui_accent, glow_a);
        uint32_t curb_col  = rgb_col(pal->grid_color, 210);
        for (int side = -1; side <= 1; side += 2) {
            float prev_x = 0.0f, prev_y = 0.0f;
            float p_sx = 0.0f, p_sy = 0.0f;
            for (int s = 0; s <= z_segs; s++) {
                float t = (float)s / (float)z_segs;
                float wz = 0.16f + powf(t, 2.5f) * 14.01f;
                float ex, ey;
                project_grid_pt((float)side * ROAD_HALF_W + rw_off, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &ex, &ey);
                if (s == z_segs) ey = horizon_y;
                if (s > 0) draw_glow_line(prev_x, prev_y, ex, ey, edge_core, edge_glow, 1.7f + glow_strength);
                prev_x = ex; prev_y = ey;

                if (has_sidewalk) {
                    float sx, sy;
                    project_grid_pt((float)side * SIDEWALK_OUTER_W + rw_off, wz, 0.0f, vanish_x, horizon_y, st, curves_on, &sx, &sy);
                    if (s == z_segs) sy = horizon_y;
                    if (s > 0) draw_glow_line(p_sx, p_sy, sx, sy, curb_col, glow_col, 1.1f);
                    p_sx = sx; p_sy = sy;
                }
            }
        }

        uint32_t dash_col = rgb_col(pal->sun_top, 240);
        uint32_t dash_glow = rgb_col(pal->sun_top, (uint8_t)(glow_a * 0.8f));
        for (int d = 0; d < 12; d++) {
            float u0 = ((float)d + frac) / 12.0f;
            float u1 = ((float)d + frac + 0.45f) / 12.0f;
            if (u1 > 1.0f) u1 = 1.0f;
            float wz0 = 0.17f + powf(1.0f - u0, 2.5f) * 14.0f;
            float wz1 = 0.17f + powf(1.0f - u1, 2.5f) * 14.0f;
            float dx0, dy0, dx1, dy1;
            project_grid_pt(rw_off, wz0, 0.0f, vanish_x, horizon_y, st, curves_on, &dx0, &dy0);
            project_grid_pt(rw_off, wz1, 0.0f, vanish_x, horizon_y, st, curves_on, &dx1, &dy1);
            draw_glow_line(dx0, dy0, dx1, dy1, dash_col, dash_glow, 1.4f * (0.3f + 0.7f * u0));
        }
    }

    draw_glow_line(0.0f, horizon_y, SCREEN_W, horizon_y,
                   rgb_col(boost_rgb(pal->ui_accent, 1.3f), 255),
                   rgb_col(pal->ui_accent, (uint8_t)fminf(220.0f, 80.0f + glow_strength * 100.0f)),
                   2.0f + glow_strength * 2.4f);
}

/* ==================== CRUISER CARS ==================== */

static void get_car_palette(const AppConfig *cfg, const ZonePalette *pal,
                            uint32_t *upper_col, uint32_t *lower_col,
                            uint32_t *wire_col, uint32_t *accent_col) {
    if (cfg->car_match_theme) {
        *upper_col  = abgr(24, 14, 44, 255);
        *lower_col  = abgr(38, 18, 66, 255);
        *wire_col   = rgb_col(pal->grid_color, 235);
        *accent_col = rgb_col(pal->ui_accent, 210);
        return;
    }

    switch (cfg->car_model) {
        case CAR_FUJIWARA_86:
            *upper_col  = abgr(244, 244, 248, 255);
            *lower_col  = abgr(26, 26, 32, 255);
            *wire_col   = abgr(35, 35, 42, 255);
            *accent_col = abgr(255, 165, 35, 255);
            break;
        case CAR_VICE_REDHEAD:
            *upper_col  = abgr(246, 248, 255, 255);
            *lower_col  = abgr(226, 230, 242, 255);
            *wire_col   = abgr(90, 100, 125, 255);
            *accent_col = abgr(255, 65, 175, 255);
            break;
        case CAR_OUTRUN_COUNTX:
            *upper_col  = abgr(245, 195, 25, 255);
            *lower_col  = abgr(200, 150, 18, 255);
            *wire_col   = abgr(30, 28, 32, 255);
            *accent_col = abgr(255, 55, 55, 255);
            break;
        case CAR_OUTATIME_DMC:
            *upper_col  = abgr(198, 206, 218, 255);
            *lower_col  = abgr(148, 156, 168, 255);
            *wire_col   = abgr(42, 46, 56, 255);
            *accent_col = abgr(40, 235, 255, 255);
            break;
        case CAR_SUPRA_MK4:
            *upper_col  = abgr(250, 108, 24, 255);
            *lower_col  = abgr(215, 78, 18, 255);
            *wire_col   = abgr(28, 22, 34, 255);
            *accent_col = abgr(255, 218, 60, 255);
            break;
        case CAR_RB_HONDA_F1:
            *upper_col  = abgr(20, 26, 62, 255);
            *lower_col  = abgr(14, 18, 46, 255);
            *wire_col   = abgr(235, 36, 54, 255);
            *accent_col = abgr(255, 210, 24, 255);
            break;
        case CAR_APEX_NS_ZERO:
        default:
            *upper_col  = abgr(20, 20, 26, 255);
            *lower_col  = abgr(215, 28, 38, 255);
            *wire_col   = abgr(40, 20, 25, 255);
            *accent_col = abgr(255, 70, 50, 255);
            break;
    }
}

static uint32_t scale_abgr(uint32_t col, float f) {
    uint8_t r = (uint8_t)((float)(col & 0xFF) * f);
    uint8_t g = (uint8_t)((float)((col >> 8) & 0xFF) * f);
    uint8_t b = (uint8_t)((float)((col >> 16) & 0xFF) * f);
    uint8_t a = (uint8_t)(col >> 24);
    return abgr(r, g, b, a);
}

typedef struct {
    float cx, base_y, vanish_x;
    float half_w;
    float scale;
    float cos_y, sin_y;
    float roll;
    float steer;
} CarCam;

static void proj_car_pt(const CarCam *cam, float lx, float ly, float lz, float *sx, float *sy) {
    float sc = cam->scale;
    /* Rotate local car point (lx, lz) by car yaw so rear & front swing authentically in 3D */
    float rx_u = lx * cam->cos_y + lz * 54.0f * cam->sin_y;
    float rz_u = -lx * cam->sin_y + lz * 54.0f * cam->cos_y; /* approx [-24 .. +42] */

    float d_norm_u = rz_u + 18.0f;
    float z_dist = 1.0f + d_norm_u * 0.0092f;
    if (z_dist < 0.72f) z_dist = 0.72f;
    float k = 1.0f / z_dist;

    float t_road = d_norm_u * 0.0085f;
    float center_x = cam->cx + (cam->vanish_x - cam->cx) * t_road;
    *sx = center_x + rx_u * sc * k;

    float ground_y = cam->base_y - d_norm_u * sc * 0.96f * k;
    float roll_off = (lx / cam->half_w) * cam->roll * k;
    *sy = ground_y - ly * sc * 0.92f * k + roll_off * sc;
}

static void draw_car_quad_3d(const CarCam *cam,
                             float x0, float y0, float z0,
                             float x1, float y1, float z1,
                             float x2, float y2, float z2,
                             float x3, float y3, float z3,
                             uint32_t fill_col, uint32_t wire_col) {
    float sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3;
    proj_car_pt(cam, x0, y0, z0, &sx0, &sy0);
    proj_car_pt(cam, x1, y1, z1, &sx1, &sy1);
    proj_car_pt(cam, x2, y2, z2, &sx2, &sy2);
    proj_car_pt(cam, x3, y3, z3, &sx3, &sy3);
    draw_quad_fill(sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3, fill_col);
    if ((wire_col >> 24) > 0) {
        draw_quad_outline(sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3, wire_col);
    }
}

static void draw_car_wheel_3d(const CarCam *cam, float side, float lz, float wire_col, float accent_col, float time_sec) {
    float wx = side * (cam->half_w + 1.2f);
    float sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3;
    proj_car_pt(cam, wx, 10.5f, lz - 0.11f, &sx0, &sy0);
    proj_car_pt(cam, wx, 10.5f, lz + 0.11f, &sx1, &sy1);
    proj_car_pt(cam, wx,  0.0f, lz + 0.11f, &sx2, &sy2);
    proj_car_pt(cam, wx,  0.0f, lz - 0.11f, &sx3, &sy3);
    draw_quad_fill(sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3, abgr(14, 12, 22, 255));
    draw_quad_outline(sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3, wire_col);

    /* Alloy hub + rotating neon spoke */
    if (cam->scale > 0.25f) {
        float mx = (sx0 + sx1 + sx2 + sx3) * 0.25f;
        float my = (sy0 + sy1 + sy2 + sy3) * 0.25f;
        float spin = sinf(time_sec * 18.0f) * 2.2f * cam->scale;
        draw_line(mx - 1.5f * cam->scale, my - 2.0f * cam->scale,
                  mx + 1.5f * cam->scale + spin, my + 2.0f * cam->scale, accent_col);
    }
}

static void draw_straight_tracer(float start_x, float start_y, float vanish_x, float horizon_y,
                                 uint32_t col, uint32_t glow_col, float half_w) {
    float dy = fmaxf(12.0f, start_y - horizon_y);
    float end_x = start_x + (start_x - vanish_x) * ((272.0f - start_y) / dy);
    draw_glow_line(start_x, start_y, end_x, 272.0f, col, glow_col, half_w);
}

/* Open-wheel Red Bull / Honda-inspired Formula 1 3D car */
static void draw_f1_car_model(const CarCam *cam,
                              uint32_t upper_col, uint32_t lower_col,
                              uint32_t wire_col, uint32_t accent_col,
                              const RenderState *st, float boost_mul,
                              int braking, int blinker_dir, uint32_t sun_top_col,
                              float vis_s, float scale) {
    /* Wide outboard F1 tire helper + carbon suspension wishbone arms */
    for (int pass = 0; pass < 2; pass++) {
        float side = (pass == 0) ? -vis_s : vis_s;
        if (pass == 1) {
            /* 1. Central monocoque nose, sculpted sidepods, Halo, driver helmet & wings between wheel passes */
            uint32_t pod_top = scale_abgr(upper_col, 1.05f);
            uint32_t pod_side = scale_abgr(lower_col, 0.80f);
            uint32_t carbon = abgr(16, 16, 24, 255);

            /* Low front wing endplates peeking out when cornering */
            draw_car_quad_3d(cam, -26.0f, 3.8f, 0.72f, 26.0f, 3.8f, 0.72f,
                             24.0f, 2.0f, 0.58f, -24.0f, 2.0f, 0.58f, lower_col, wire_col);
            draw_car_quad_3d(cam, -8.5f, 9.2f, 0.70f, 8.5f, 9.2f, 0.70f,
                             12.0f, 12.2f, 0.34f, -12.0f, 12.2f, 0.34f, pod_top, wire_col);
            /* Championship gold/accent nose stripe */
            draw_car_quad_3d(cam, -3.5f, 9.6f, 0.70f, 3.5f, 9.6f, 0.70f,
                             5.0f, 12.6f, 0.34f, -5.0f, 12.6f, 0.34f, accent_col, 0);

            /* Wide floor plank + sculpted aerodynamic sidepods */
            draw_car_quad_3d(cam, -20.0f, 3.0f, 0.28f, 20.0f, 3.0f, 0.28f,
                             17.0f, 3.0f, -0.26f, -17.0f, 3.0f, -0.26f, carbon, wire_col);
            draw_car_quad_3d(cam, -18.5f, 12.5f, 0.28f, 18.5f, 12.5f, 0.28f,
                             13.5f, 12.0f, -0.22f, -13.5f, 12.0f, -0.22f, pod_top, wire_col);
            /* Camera-facing sidepod flank + livery stripe */
            draw_car_quad_3d(cam, vis_s * 18.5f, 12.5f, 0.28f, vis_s * 13.5f, 12.0f, -0.22f,
                             vis_s * 13.5f, 3.2f, -0.22f, vis_s * 18.5f, 3.2f, 0.28f, pod_side, wire_col);
            {
                float sx0, sy0, sx1, sy1;
                proj_car_pt(cam, vis_s * 18.6f, 8.8f, 0.24f, &sx0, &sy0);
                proj_car_pt(cam, vis_s * 13.6f, 8.5f, -0.20f, &sx1, &sy1);
                draw_glow_line(sx0, sy0, sx1, sy1, accent_col, wire_col, fmaxf(0.8f, 1.3f * scale));
            }

            /* Open cockpit + driver helmet + Titanium Halo hoop */
            draw_car_quad_3d(cam, -7.5f, 12.6f, 0.30f, 7.5f, 12.6f, 0.30f,
                             7.5f, 12.6f, 0.04f, -7.5f, 12.6f, 0.04f, abgr(10, 10, 16, 255), wire_col);
            draw_car_quad_3d(cam, -4.5f, 17.5f, 0.19f, 4.5f, 17.5f, 0.19f,
                             4.8f, 13.5f, 0.09f, -4.8f, 13.5f, 0.09f, accent_col, wire_col);
            {
                float hx0, hy0, hx1, hy1, hx2, hy2;
                proj_car_pt(cam, 0.0f, 13.2f, 0.32f, &hx0, &hy0);
                proj_car_pt(cam, -8.2f, 15.2f, 0.05f, &hx1, &hy1);
                proj_car_pt(cam,  8.2f, 15.2f, 0.05f, &hx2, &hy2);
                draw_glow_line(hx0, hy0, hx1, hy1, wire_col, wire_col, fmaxf(0.8f, 1.1f * scale));
                draw_glow_line(hx0, hy0, hx2, hy2, wire_col, wire_col, fmaxf(0.8f, 1.1f * scale));
                draw_glow_line(hx1, hy1, hx2, hy2, wire_col, wire_col, fmaxf(0.8f, 1.1f * scale));
            }

            /* Tall Honda/RB Airbox Intake + Shark-fin Engine Cover */
            draw_car_quad_3d(cam, -5.2f, 23.0f, 0.04f, 5.2f, 23.0f, 0.04f,
                             6.8f, 13.0f, -0.24f, -6.8f, 13.0f, -0.24f, upper_col, wire_col);
            draw_car_quad_3d(cam, -3.5f, 24.0f, 0.04f, 3.5f, 24.0f, 0.04f,
                             3.5f, 21.0f, 0.04f, -3.5f, 21.0f, 0.04f, wire_col, accent_col);
            /* Vertical dorsal shark fin */
            draw_car_quad_3d(cam, 0.0f, 22.8f, 0.02f, 0.0f, 17.8f, -0.28f,
                             0.0f, 12.2f, -0.28f, 0.0f, 12.5f, 0.02f, accent_col, wire_col);

            /* Rear carbon diffuser & crash structure */
            draw_car_quad_3d(cam, -16.5f, 6.5f, -0.28f, 16.5f, 6.5f, -0.28f,
                             16.5f, 2.2f, -0.28f, -16.5f, 2.2f, -0.28f, carbon, wire_col);
            draw_car_quad_3d(cam, -4.8f, 11.8f, -0.30f, 4.8f, 11.8f, -0.30f,
                             5.5f, 5.0f, -0.30f, -5.5f, 5.0f, -0.30f, lower_col, wire_col);

            /* Center twin exhaust & pulsing FIA red rain / ERS light */
            uint8_t ex_a = (uint8_t)fminf(245.0f, (130.0f + st->bass * 115.0f) * boost_mul);
            uint32_t ex_glow = (sun_top_col & 0x00FFFFFFu) | ((uint32_t)ex_a << 24);
            draw_car_quad_3d(cam, -2.5f, 11.4f, -0.31f, 2.5f, 11.4f, -0.31f,
                             2.5f, 8.6f, -0.31f, -2.5f, 8.6f, -0.31f, ex_glow, 0);
            int rain_flash = braking || (st->boost_timer > 0.0f) || (fmodf(st->time_sec * 6.0f, 1.0f) < 0.55f);
            draw_car_quad_3d(cam, -2.2f, 7.6f, -0.31f, 2.2f, 7.6f, -0.31f,
                             2.2f, 4.2f, -0.31f, -2.2f, 4.2f, -0.31f,
                             rain_flash ? abgr(255, 32, 48, 255) : abgr(90, 16, 22, 255), 0);

            /* Iconic Wide High Twin-Tier F1 Rear Wing + Endplates */
            draw_car_quad_3d(cam, -25.5f, 24.5f, -0.33f, -24.0f, 24.5f, -0.33f,
                             -24.0f, 13.5f, -0.28f, -25.5f, 13.5f, -0.28f, wire_col, accent_col);
            draw_car_quad_3d(cam,  24.0f, 24.5f, -0.33f,  25.5f, 24.5f, -0.33f,
                              25.5f, 13.5f, -0.28f,  24.0f, 13.5f, -0.28f, wire_col, accent_col);
            draw_car_quad_3d(cam, -25.0f, 24.5f, -0.30f,  25.0f, 24.5f, -0.30f,
                              25.0f, 21.8f, -0.35f, -25.0f, 21.8f, -0.35f, pod_top, accent_col);
            draw_car_quad_3d(cam, -25.0f, 20.4f, -0.29f,  25.0f, 20.4f, -0.29f,
                              25.0f, 18.6f, -0.33f, -25.0f, 18.6f, -0.33f, accent_col, wire_col);
            /* Swan-neck center pylon */
            draw_car_quad_3d(cam, -1.8f, 22.0f, -0.28f, 1.8f, 22.0f, -0.28f,
                             1.8f, 12.2f, -0.24f, -1.8f, 12.2f, -0.24f, carbon, wire_col);
        }

        /* Outboard F1 suspension arms + wide slick tires */
        {
            float sx0, sy0, sx1, sy1;
            proj_car_pt(cam, side * 10.0f, 6.2f, 0.46f, &sx0, &sy0);
            proj_car_pt(cam, side * 28.0f, 6.0f, 0.46f, &sx1, &sy1);
            draw_line(sx0, sy0, sx1, sy1, abgr(170, 175, 195, 255));
            proj_car_pt(cam, side * 13.5f, 6.0f, -0.18f, &sx0, &sy0);
            proj_car_pt(cam, side * 28.0f, 6.0f, -0.18f, &sx1, &sy1);
            draw_line(sx0, sy0, sx1, sy1, abgr(170, 175, 195, 255));

            /* Wide tire block extruded from inner edge to outer sidewall */
            float wx_in = side * 26.5f;
            float wx_out = side * 36.2f;
            float lx_lo = fminf(wx_in, wx_out);
            float lx_hi = fmaxf(wx_in, wx_out);
            uint32_t tread = abgr(18, 16, 24, 255);
            draw_car_quad_3d(cam, lx_lo, 12.0f,  0.37f, lx_hi, 12.0f,  0.37f,
                             lx_hi, 0.0f,  0.37f, lx_lo, 0.0f,  0.37f, tread, wire_col);
            draw_car_quad_3d(cam, lx_lo, 12.0f, -0.28f, lx_hi, 12.0f, -0.28f,
                             lx_hi, 0.0f, -0.28f, lx_lo, 0.0f, -0.28f, tread, wire_col);
            draw_car_quad_3d(cam, lx_lo, 12.0f,  0.56f, lx_hi, 12.0f,  0.56f,
                             lx_hi, 12.0f, 0.36f, lx_lo, 12.0f,  0.36f, tread, accent_col);
            draw_car_quad_3d(cam, lx_lo, 12.0f, -0.08f, lx_hi, 12.0f, -0.08f,
                             lx_hi, 12.0f,-0.28f, lx_lo, 12.0f, -0.28f, tread, accent_col);
            draw_car_wheel_3d(cam, side,  0.46f, wire_col, accent_col, st->time_sec);
            draw_car_wheel_3d(cam, side, -0.18f, wire_col, accent_col, st->time_sec);
        }
    }

    if (braking) {
        float bx, by;
        proj_car_pt(cam, 0.0f, 6.2f, -0.32f, &bx, &by);
        draw_circle_glow(bx, by, 17.0f * scale, abgr(255, 25, 55, 210), abgr(0, 0, 0, 0));
    }
    if (blinker_dir != 0 && fmodf(st->time_sec * 8.0f, 1.0f) < 0.55f) {
        float bs = (blinker_dir < 0) ? -1.0f : 1.0f;
        float gx, gy;
        proj_car_pt(cam, bs * 25.0f, 22.0f, -0.34f, &gx, &gy);
        draw_circle_glow(gx, gy, fmaxf(4.5f, 13.0f * scale), abgr(255, 175, 20, 225), abgr(0, 0, 0, 0));
    }
}

/* Shared 3D car body/detail renderer used for both player car & 3D traffic obstacles */
static void draw_car_model_at(CarModel model, float cx, float base_y, float vanish_x,
                              float scale, float yaw, float roll,
                              uint32_t upper_col, uint32_t lower_col,
                              uint32_t wire_col, uint32_t accent_col,
                              const RenderState *st, float boost_mul,
                              int braking, int blinker_dir, uint32_t sun_top_col) {
    float half_w = (model == CAR_RB_HONDA_F1) ? 35.5f
                 : ((model == CAR_VICE_REDHEAD) ? 35.0f
                 : ((model == CAR_OUTATIME_DMC) ? 33.0f
                 : ((model == CAR_SUPRA_MK4) ? 32.0f : 31.0f)));

    CarCam cam;
    cam.cx = cx;
    cam.base_y = base_y;
    cam.vanish_x = vanish_x;
    cam.half_w = half_w;
    cam.scale = scale;
    cam.cos_y = cosf(yaw);
    cam.sin_y = sinf(yaw);
    cam.roll = roll;
    cam.steer = 0.0f;

    float roof_hw = (model == CAR_FUJIWARA_86) ? (half_w * 0.68f) : (half_w * 0.60f);
    float roof_h  = (model == CAR_FUJIWARA_86) ? 26.5f : 24.5f;
    float deck_h  = 15.5f;
    float nose_h  = (model == CAR_OUTRUN_COUNTX) ? 10.5f : 12.2f;
    float z_rear  = -0.32f;
    float z_win_b = (model == CAR_FUJIWARA_86) ? -0.22f : -0.14f;
    float z_rf_b  = -0.02f;
    float z_rf_f  = 0.24f;
    float z_ws_b  = 0.36f;
    float z_nose  = 0.64f;

    /* Projected horizontal flank exposure selects the camera-facing side cleanly */
    float rr_x, rr_y, fr_x, fr_y, rl_x, rl_y, fl_x, fl_y;
    proj_car_pt(&cam,  half_w, 8.0f, z_rear, &rr_x, &rr_y);
    proj_car_pt(&cam,  half_w, 8.0f, z_nose, &fr_x, &fr_y);
    proj_car_pt(&cam, -half_w, 8.0f, z_rear, &rl_x, &rl_y);
    proj_car_pt(&cam, -half_w, 8.0f, z_nose, &fl_x, &fl_y);
    float right_exp = fr_x - rr_x;
    float left_exp  = rl_x - fl_x;
    float max_exp   = (right_exp >= left_exp) ? right_exp : left_exp;
    float vis_s     = (right_exp >= left_exp) ? 1.0f : -1.0f;
    int draw_side   = (max_exp > 1.2f);

    if (model == CAR_RB_HONDA_F1) {
        draw_f1_car_model(&cam, upper_col, lower_col, wire_col, accent_col,
                          st, boost_mul, braking, blinker_dir, sun_top_col, vis_s, scale);
        return;
    }

    /* 1. Far-side wheels first so chassis occludes them */
    draw_car_wheel_3d(&cam, -vis_s,  0.44f, wire_col, accent_col, st->time_sec);
    draw_car_wheel_3d(&cam, -vis_s, -0.18f, wire_col, accent_col, st->time_sec);

    /* 2. Top Car Body Surfaces */
    uint32_t hood_col  = scale_abgr(upper_col, 0.92f);
    uint32_t roof_col  = upper_col;
    uint32_t trunk_col = scale_abgr(lower_col, 0.90f);

    draw_car_quad_3d(&cam, -half_w + 2.0f, nose_h, z_nose,   half_w - 2.0f, nose_h, z_nose,
                      half_w - 1.0f, deck_h, z_ws_b,        -half_w + 1.0f, deck_h, z_ws_b,
                     hood_col, wire_col);
    draw_car_quad_3d(&cam, -half_w * 0.36f, nose_h + 0.5f, z_nose,  half_w * 0.36f, nose_h + 0.5f, z_nose,
                      half_w * 0.42f, deck_h + 0.5f, z_ws_b,       -half_w * 0.42f, deck_h + 0.5f, z_ws_b,
                     scale_abgr(upper_col, 1.08f), wire_col);
    draw_car_quad_3d(&cam, -roof_hw + 1.0f, roof_h, z_rf_f,   roof_hw - 1.0f, roof_h, z_rf_f,
                      half_w - 2.0f, deck_h, z_ws_b,        -half_w + 2.0f, deck_h, z_ws_b,
                     abgr(18, 28, 62, 238), wire_col);
    draw_car_quad_3d(&cam, -roof_hw, roof_h, z_rf_f,  roof_hw, roof_h, z_rf_f,
                      roof_hw, roof_h, z_rf_b,       -roof_hw, roof_h, z_rf_b,
                     roof_col, wire_col);
    draw_car_quad_3d(&cam, -half_w + 1.0f, deck_h, z_win_b,  half_w - 1.0f, deck_h, z_win_b,
                      half_w, deck_h, z_rear,               -half_w, deck_h, z_rear,
                     trunk_col, wire_col);
    draw_car_quad_3d(&cam, -roof_hw, roof_h, z_rf_b,          roof_hw, roof_h, z_rf_b,
                      half_w - 4.0f, deck_h, z_win_b,        -half_w + 4.0f, deck_h, z_win_b,
                     scale_abgr(lower_col, 0.85f), wire_col);
    draw_car_quad_3d(&cam, -(roof_hw - 3.5f), roof_h - 0.6f, z_rf_b - 0.01f,
                      (roof_hw - 3.5f), roof_h - 0.6f, z_rf_b - 0.01f,
                      half_w - 9.0f, deck_h + 0.3f, z_win_b,
                     -(half_w - 9.0f), deck_h + 0.3f, z_win_b,
                     abgr(16, 22, 52, 240), 0);

    /* 3. Camera-facing 3D Side Flank + Side Window & Pillars */
    uint32_t side_top = (model == CAR_FUJIWARA_86) ? scale_abgr(upper_col, 0.80f) : scale_abgr(lower_col, 0.74f);
    uint32_t side_bot = scale_abgr(lower_col, 0.64f);
    if (draw_side) {
        float sx = vis_s * half_w;
        float rfx = vis_s * roof_hw;
        draw_car_quad_3d(&cam, sx, deck_h, z_rear,  sx, nose_h, z_nose,
                         sx, 3.0f, z_nose,          sx, 3.0f, z_rear,
                         side_bot, wire_col);
        if (model == CAR_FUJIWARA_86) {
            draw_car_quad_3d(&cam, sx, deck_h, z_rear, sx, nose_h, z_nose,
                             sx, (deck_h + 3.0f) * 0.5f, z_nose, sx, (deck_h + 3.0f) * 0.5f, z_rear,
                             side_top, 0);
        }
        draw_car_quad_3d(&cam, rfx, roof_h, z_rf_b, rfx, roof_h, z_rf_f,
                         sx, deck_h, z_ws_b,        sx, deck_h, z_win_b,
                         abgr(16, 24, 52, 238), wire_col);
        float mb_x = (rfx + sx) * 0.5f;
        float lx0, ly0, lx1, ly1;
        proj_car_pt(&cam, rfx, roof_h, (z_rf_b + z_rf_f) * 0.5f, &lx0, &ly0);
        proj_car_pt(&cam, mb_x, deck_h, (z_win_b + z_ws_b) * 0.5f, &lx1, &ly1);
        draw_line(lx0, ly0, lx1, ly1, wire_col);

        if (model == CAR_VICE_REDHEAD) {
            for (int r = 0; r < 3; r++) {
                float ry_h = 6.5f + (float)r * 2.5f;
                proj_car_pt(&cam, sx, ry_h, z_rear + 0.12f, &lx0, &ly0);
                proj_car_pt(&cam, sx, ry_h, z_ws_b,         &lx1, &ly1);
                draw_line(lx0, ly0, lx1, ly1, wire_col);
            }
        } else if (model == CAR_OUTATIME_DMC) {
            proj_car_pt(&cam, sx, 11.0f, z_rear, &lx0, &ly0);
            proj_car_pt(&cam, sx, 10.0f, z_nose, &lx1, &ly1);
            draw_glow_line(lx0, ly0, lx1, ly1, accent_col, accent_col, 0.9f * scale);
        } else {
            draw_car_quad_3d(&cam, sx, 11.5f, 0.04f, sx, 11.5f, 0.22f,
                             sx, 6.5f, 0.22f,        sx, 6.5f, 0.04f,
                             abgr(12, 10, 20, 240), accent_col);
        }
    }

    /* Near-side wheels */
    draw_car_wheel_3d(&cam, vis_s,  0.44f, wire_col, accent_col, st->time_sec);
    draw_car_wheel_3d(&cam, vis_s, -0.18f, wire_col, accent_col, st->time_sec);

    /* 4. Perspective-Warped 3D Rear Fascia */
    if (model == CAR_FUJIWARA_86) {
        draw_car_quad_3d(&cam, -half_w, deck_h, z_rear, half_w, deck_h, z_rear,
                         half_w, 9.0f, z_rear, -half_w, 9.0f, z_rear, upper_col, 0);
        draw_car_quad_3d(&cam, -half_w, 9.0f, z_rear, half_w, 9.0f, z_rear,
                         half_w, 3.0f, z_rear, -half_w, 3.0f, z_rear, lower_col, 0);
        draw_car_quad_3d(&cam, -half_w, deck_h, z_rear, half_w, deck_h, z_rear,
                         half_w, 3.0f, z_rear, -half_w, 3.0f, z_rear, 0, wire_col);
    } else {
        draw_car_quad_3d(&cam, -half_w, deck_h, z_rear, half_w, deck_h, z_rear,
                         half_w, 3.0f, z_rear, -half_w, 3.0f, z_rear, lower_col, wire_col);
    }

    draw_car_quad_3d(&cam, -half_w + 6.0f, 5.5f, z_rear,  half_w - 6.0f, 5.5f, z_rear,
                      half_w - 6.0f, 3.0f, z_rear,       -half_w + 6.0f, 3.0f, z_rear,
                     abgr(10, 8, 16, 255), 0);

    uint8_t ex_a = (uint8_t)fminf(240.0f, (120.0f + st->bass * 120.0f) * boost_mul);
    uint32_t ex_glow = (sun_top_col & 0x00FFFFFFu) | ((uint32_t)ex_a << 24);
    draw_car_quad_3d(&cam, -half_w + 7.0f, 5.0f, z_rear, -half_w + 11.5f, 5.0f, z_rear,
                     -half_w + 11.5f, 2.5f, z_rear, -half_w + 7.0f, 2.5f, z_rear, ex_glow, 0);
    draw_car_quad_3d(&cam, half_w - 11.5f, 5.0f, z_rear, half_w - 7.0f, 5.0f, z_rear,
                      half_w - 7.0f, 2.5f, z_rear, half_w - 11.5f, 2.5f, z_rear, ex_glow, 0);

    if (boost_mul > 1.2f && scale > 0.55f) {
        /* Roaring racing nitro afterburner flames behind twin exhaust pipes */
        float flk = 0.78f + 0.36f * sinf(st->time_sec * 42.0f) + 0.14f * cosf(st->time_sec * 67.0f);
        float flame_len = 0.14f * flk;
        float ex_off[2] = { -half_w + 9.2f, half_w - 9.2f };
        for (int e = 0; e < 2; e++) {
            float fx, fy, tx, ty;
            proj_car_pt(&cam, ex_off[e], 3.8f, z_rear, &fx, &fy);
            proj_car_pt(&cam, ex_off[e] * 0.92f, 3.2f, z_rear - flame_len, &tx, &ty);
            draw_circle_glow(fx, fy, 11.5f * scale, abgr(110, 235, 255, 220), abgr(0, 0, 0, 0));
            draw_glow_line(fx, fy, tx, ty, abgr(230, 252, 255, 245), abgr(255, 130, 40, 210), 4.0f * scale);
        }
    }

    /* 5. Model-specific 3D Wings, Louvers & Taillight Clusters */
    if (model == CAR_APEX_NS_ZERO) {
        draw_car_quad_3d(&cam, -half_w + 2.0f, deck_h + 4.5f, z_rear + 0.04f,  half_w - 2.0f, deck_h + 4.5f, z_rear + 0.04f,
                          half_w - 2.0f, deck_h + 2.8f, z_rear - 0.02f, -half_w + 2.0f, deck_h + 2.8f, z_rear - 0.02f,
                         lower_col, wire_col);
        draw_car_quad_3d(&cam, -half_w + 5.0f, deck_h + 3.0f, z_rear, -half_w + 7.0f, deck_h + 3.0f, z_rear,
                         -half_w + 7.0f, deck_h, z_rear, -half_w + 5.0f, deck_h, z_rear, wire_col, 0);
        draw_car_quad_3d(&cam,  half_w - 7.0f, deck_h + 3.0f, z_rear,  half_w - 5.0f, deck_h + 3.0f, z_rear,
                          half_w - 5.0f, deck_h, z_rear,  half_w - 7.0f, deck_h, z_rear, wire_col, 0);
        draw_car_quad_3d(&cam, -half_w + 3.0f, 13.8f, z_rear, half_w - 3.0f, 13.8f, z_rear,
                          half_w - 3.0f, 10.0f, z_rear, -half_w + 3.0f, 10.0f, z_rear, abgr(240, 24, 52, 255), 0);
        float lx0, ly0, lx1, ly1;
        proj_car_pt(&cam, -half_w + 4.0f, 11.9f, z_rear, &lx0, &ly0);
        proj_car_pt(&cam,  half_w - 4.0f, 11.9f, z_rear, &lx1, &ly1);
        draw_glow_line(lx0, ly0, lx1, ly1, abgr(255, 75, 95, 255), accent_col, fmaxf(0.8f, 2.2f * scale));
        draw_car_quad_3d(&cam, -7.0f, 8.8f, z_rear, 7.0f, 8.8f, z_rear, 7.0f, 5.6f, z_rear, -7.0f, 5.6f, z_rear,
                         abgr(230, 232, 240, 255), 0);
    } else if (model == CAR_VICE_REDHEAD) {
        draw_car_quad_3d(&cam, -half_w + 3.0f, 13.8f, z_rear, half_w - 3.0f, 13.8f, z_rear,
                          half_w - 3.0f,  9.2f, z_rear, -half_w + 3.0f,  9.2f, z_rear, abgr(28, 28, 40, 255), 0);
        draw_car_quad_3d(&cam, -half_w + 4.0f, 13.2f, z_rear, -half_w + 17.0f, 13.2f, z_rear,
                         -half_w + 17.0f, 9.8f, z_rear, -half_w + 4.0f, 9.8f, z_rear, abgr(255, 28, 52, 255), 0);
        draw_car_quad_3d(&cam,  half_w - 17.0f, 13.2f, z_rear, half_w - 4.0f, 13.2f, z_rear,
                          half_w - 4.0f, 9.8f, z_rear,  half_w - 17.0f, 9.8f, z_rear, abgr(255, 28, 52, 255), 0);
        for (int g = 0; g < 3; g++) {
            float gy_h = 10.2f + (float)g * 1.3f;
            float gx0, gy0, gx1, gy1;
            proj_car_pt(&cam, -half_w + 3.0f, gy_h, z_rear, &gx0, &gy0);
            proj_car_pt(&cam,  half_w - 3.0f, gy_h, z_rear, &gx1, &gy1);
            draw_line(gx0, gy0, gx1, gy1, abgr(18, 18, 26, 225));
        }
        draw_car_quad_3d(&cam, -7.0f, 8.6f, z_rear, 7.0f, 8.6f, z_rear, 7.0f, 5.4f, z_rear, -7.0f, 5.4f, z_rear,
                         abgr(230, 232, 240, 255), 0);
    } else if (model == CAR_OUTRUN_COUNTX) {
        draw_car_quad_3d(&cam, -half_w + 1.0f, deck_h + 6.5f, z_rear + 0.04f, half_w - 1.0f, deck_h + 6.5f, z_rear + 0.04f,
                          half_w - 1.0f, deck_h + 4.2f, z_rear - 0.02f, -half_w + 1.0f, deck_h + 4.2f, z_rear - 0.02f,
                         lower_col, wire_col);
        draw_car_quad_3d(&cam, -13.0f, 13.5f, z_rear, -27.0f, 13.5f, z_rear,
                         -27.0f, 10.0f, z_rear, -13.0f, 10.0f, z_rear, abgr(255, 45, 65, 255), 0);
        draw_car_quad_3d(&cam,  13.0f, 13.5f, z_rear,  27.0f, 13.5f, z_rear,
                          27.0f, 10.0f, z_rear,  13.0f, 10.0f, z_rear, abgr(255, 45, 65, 255), 0);
    } else if (model == CAR_OUTATIME_DMC) {
        for (int l = 0; l < 5; l++) {
            float lz_l = z_rf_b - (float)l * 0.036f;
            float lh = roof_h - 1.0f - (float)l * 1.8f;
            float lw = roof_hw - 2.0f + (float)l * 1.4f;
            float lx0, ly0, lx1, ly1;
            proj_car_pt(&cam, -lw, lh, lz_l, &lx0, &ly0);
            proj_car_pt(&cam,  lw, lh, lz_l, &lx1, &ly1);
            draw_line(lx0, ly0, lx1, ly1, abgr(18, 18, 24, 245));
        }
        draw_car_quad_3d(&cam, -half_w + 3.0f, 14.0f, z_rear, half_w - 3.0f, 14.0f, z_rear,
                          half_w - 3.0f,  9.0f, z_rear, -half_w + 3.0f,  9.0f, z_rear, abgr(20, 22, 28, 255), 0);
        draw_car_quad_3d(&cam, -half_w + 4.0f, 13.5f, z_rear, -half_w + 13.0f, 13.5f, z_rear,
                         -half_w + 13.0f, 11.4f, z_rear, -half_w + 4.0f, 11.4f, z_rear, abgr(255, 165, 25, 255), 0);
        draw_car_quad_3d(&cam, -half_w + 4.0f, 11.2f, z_rear, -half_w + 17.0f, 11.2f, z_rear,
                         -half_w + 17.0f,  9.2f, z_rear, -half_w + 4.0f,  9.2f, z_rear, abgr(240, 28, 45, 255), 0);
        draw_car_quad_3d(&cam,  half_w - 13.0f, 13.5f, z_rear, half_w - 4.0f, 13.5f, z_rear,
                          half_w - 4.0f, 11.4f, z_rear,  half_w - 13.0f, 11.4f, z_rear, abgr(255, 165, 25, 255), 0);
        draw_car_quad_3d(&cam,  half_w - 17.0f, 11.2f, z_rear, half_w - 4.0f, 11.2f, z_rear,
                          half_w - 4.0f,  9.2f, z_rear,  half_w - 17.0f,  9.2f, z_rear, abgr(240, 28, 45, 255), 0);
        float fx0, fy0, fx1, fy1;
        proj_car_pt(&cam, -half_w + 2.0f, deck_h, z_rear, &fx0, &fy0);
        proj_car_pt(&cam,  half_w - 2.0f, deck_h, z_rear, &fx1, &fy1);
        draw_glow_line(fx0, fy0, fx1, fy1, accent_col, accent_col, fmaxf(0.8f, 1.5f * scale));
        draw_car_quad_3d(&cam, -7.5f, 8.6f, z_rear, 7.5f, 8.6f, z_rear, 7.5f, 5.2f, z_rear, -7.5f, 5.2f, z_rear,
                         abgr(235, 240, 248, 255), 0);
    } else if (model == CAR_SUPRA_MK4) {
        /* Signature A80 Mk4 Supra tall arched hoop wing & quad circular taillight clusters */
        draw_car_quad_3d(&cam, -half_w + 3.0f, deck_h + 6.8f, z_rear + 0.03f,  half_w - 3.0f, deck_h + 6.8f, z_rear + 0.03f,
                          half_w - 3.0f, deck_h + 4.8f, z_rear - 0.02f, -half_w + 3.0f, deck_h + 4.8f, z_rear - 0.02f,
                         upper_col, wire_col);
        draw_car_quad_3d(&cam, -half_w + 2.2f, deck_h + 6.4f, z_rear, -half_w + 5.2f, deck_h + 6.4f, z_rear,
                         -half_w + 4.4f, deck_h, z_rear, -half_w + 1.4f, deck_h, z_rear, upper_col, wire_col);
        draw_car_quad_3d(&cam,  half_w - 5.2f, deck_h + 6.4f, z_rear,  half_w - 2.2f, deck_h + 6.4f, z_rear,
                          half_w - 1.4f, deck_h, z_rear,  half_w - 4.4f, deck_h, z_rear, upper_col, wire_col);

        /* Dark taillight bezel + 4 vivid quad oval tail lamps */
        draw_car_quad_3d(&cam, -half_w + 2.5f, 14.2f, z_rear, half_w - 2.5f, 14.2f, z_rear,
                          half_w - 2.5f,  9.6f, z_rear, -half_w + 2.5f, 9.6f, z_rear, abgr(18, 16, 26, 255), 0);
        static const float k_tl[4][2] = { {-27.0f, -21.5f}, {-19.5f, -14.0f}, {14.0f, 19.5f}, {21.5f, 27.0f} };
        for (int q = 0; q < 4; q++) {
            uint32_t lamp_c = (q == 1 || q == 2) ? abgr(255, 95, 40, 255) : abgr(255, 24, 48, 255);
            draw_car_quad_3d(&cam, k_tl[q][0], 13.5f, z_rear - 0.005f, k_tl[q][1], 13.5f, z_rear - 0.005f,
                             k_tl[q][1], 10.2f, z_rear - 0.005f, k_tl[q][0], 10.2f, z_rear - 0.005f,
                             lamp_c, abgr(255, 195, 160, 210));
        }
        /* Big turbo cannon exhaust tip on right + rear plate */
        draw_car_quad_3d(&cam, half_w - 13.5f, 5.4f, z_rear - 0.01f, half_w - 6.5f, 5.4f, z_rear - 0.01f,
                         half_w - 6.5f, 2.0f, z_rear - 0.01f, half_w - 13.5f, 2.0f, z_rear - 0.01f,
                         ex_glow, abgr(220, 225, 235, 255));
        draw_car_quad_3d(&cam, -7.2f, 8.6f, z_rear, 7.2f, 8.6f, z_rear, 7.2f, 5.2f, z_rear, -7.2f, 5.2f, z_rear,
                         abgr(240, 244, 250, 255), 0);
    } else {
        draw_car_quad_3d(&cam, -half_w + 3.0f, 13.8f, z_rear, -16.0f, 13.8f, z_rear,
                         -16.0f, 10.2f, z_rear, -half_w + 3.0f, 10.2f, z_rear, abgr(255, 45, 45, 255), 0);
        draw_car_quad_3d(&cam, -16.0f, 13.8f, z_rear, -11.0f, 13.8f, z_rear,
                         -11.0f, 10.2f, z_rear, -16.0f, 10.2f, z_rear, abgr(255, 165, 35, 255), 0);
        draw_car_quad_3d(&cam,  11.0f, 13.8f, z_rear,  16.0f, 13.8f, z_rear,
                          16.0f, 10.2f, z_rear,  11.0f, 10.2f, z_rear, abgr(255, 165, 35, 255), 0);
        draw_car_quad_3d(&cam,  16.0f, 13.8f, z_rear,  half_w - 3.0f, 13.8f, z_rear,
                          half_w - 3.0f, 10.2f, z_rear, 16.0f, 10.2f, z_rear, abgr(255, 45, 45, 255), 0);
        draw_car_quad_3d(&cam, -7.5f, 8.6f, z_rear, 7.5f, 8.6f, z_rear, 7.5f, 5.2f, z_rear, -7.5f, 5.2f, z_rear,
                         abgr(240, 242, 245, 255), 0);
    }

    if (braking) {
        float blx, bly, brx, bry;
        proj_car_pt(&cam, -half_w + 9.0f, 12.0f, z_rear, &blx, &bly);
        proj_car_pt(&cam,  half_w - 9.0f, 12.0f, z_rear, &brx, &bry);
        draw_circle_glow(blx, bly, 15.0f * scale, abgr(255, 35, 65, 195), abgr(0, 0, 0, 0));
        draw_circle_glow(brx, bry, 15.0f * scale, abgr(255, 35, 65, 195), abgr(0, 0, 0, 0));
    }

    /* Animated flashing amber turn-signal blinker for lane-changing traffic cars */
    if (blinker_dir != 0 && fmodf(st->time_sec * 8.0f, 1.0f) < 0.55f) {
        float bs = (blinker_dir < 0) ? -1.0f : 1.0f;
        float bx_in = bs * (half_w - 9.5f);
        float bx_out = bs * (half_w - 2.0f);
        draw_car_quad_3d(&cam,
                         fminf(bx_in, bx_out), 14.2f, z_rear - 0.01f,
                         fmaxf(bx_in, bx_out), 14.2f, z_rear - 0.01f,
                         fmaxf(bx_in, bx_out),  9.8f, z_rear - 0.01f,
                         fminf(bx_in, bx_out),  9.8f, z_rear - 0.01f,
                         abgr(255, 195, 25, 255), abgr(255, 245, 140, 255));
        float gx, gy;
        proj_car_pt(&cam, bs * (half_w - 4.0f), 12.0f, z_rear, &gx, &gy);
        draw_circle_glow(gx, gy, fmaxf(4.5f, 13.0f * scale), abgr(255, 175, 20, 225), abgr(0, 0, 0, 0));
    }
}

static void draw_synthwave_car(const AppConfig *cfg, const RenderState *st, const ZonePalette *pal) {
    float stun_shake = (st->stun_timer > 0.0f) ? sinf(st->time_sec * 52.0f) * 3.5f : 0.0f;
    float cx = 240.0f + st->car_x * 144.0f + stun_shake;
    float base_y = 234.0f + sinf(st->time_sec * 8.0f) * 0.9f;
    float grid_vanish_x = 240.0f + st->stick_x * 68.0f;

    int curves_on = world_curves_active(cfg);
    /* Sample actual projected lane position down the curved/straight road ahead of the car */
    float lane_far_x = grid_vanish_x, lane_far_y = HORIZON_Y;
    project_grid_pt(st->car_x * 1.48f - st->stick_x * 0.8f, 2.2f, 0.0f,
                    grid_vanish_x, HORIZON_Y, st, curves_on,
                    &lane_far_x, &lane_far_y);

    float half_w = (cfg->car_model == CAR_RB_HONDA_F1) ? 35.5f
                 : ((cfg->car_model == CAR_VICE_REDHEAD) ? 35.0f
                 : ((cfg->car_model == CAR_OUTATIME_DMC) ? 33.0f
                 : ((cfg->car_model == CAR_SUPRA_MK4) ? 32.0f : 31.0f)));
    float lane_yaw = atan2f(lane_far_x - cx, 210.0f) * 0.42f;
    float curve_yaw = curves_on ? st->curve_amp * 0.16f : 0.0f;
    float yaw = st->car_tilt * 0.28f + lane_yaw + curve_yaw;
    if (yaw > 0.50f) yaw = 0.50f;
    if (yaw < -0.50f) yaw = -0.50f;
    float roll = st->car_tilt * 3.4f + (curves_on ? st->curve_amp * 2.2f : 0.0f);

    uint32_t upper_col, lower_col, wire_col, accent_col;
    get_car_palette(cfg, pal, &upper_col, &lower_col, &wire_col, &accent_col);

    if (st->stun_timer > 0.0f) {
        if (fmodf(st->stun_timer * 18.0f, 2.0f) < 1.0f) {
            wire_col = abgr(255, 60, 80, 255);
        }
        float pulse_r = (0.425f - st->stun_timer) * 190.0f + 18.0f;
        uint8_t pa = (uint8_t)(fminf(1.0f, st->stun_timer / 0.425f) * 240.0f);
        draw_circle_glow(cx, base_y - 14.0f, pulse_r, abgr(255, 45, 75, pa), abgr(0, 0, 0, 0));
    }

    float boost_mul = (st->boost_timer > 0.0f) ? 1.65f : 1.0f;
    uint8_t ug_a = (uint8_t)fminf(245.0f, (55.0f + st->bass * 115.0f) * cfg->glow_intensity * boost_mul);

    CarCam cam = { cx, base_y, lane_far_x, half_w, 1.0f, cosf(yaw), sinf(yaw), roll, st->car_tilt };
    draw_car_quad_3d(&cam, -half_w - 4.0f, 0.0f, -0.36f, half_w + 4.0f, 0.0f, -0.36f,
                     half_w + 4.0f, 0.0f, 0.66f, -half_w - 4.0f, 0.0f, 0.66f,
                     abgr(4, 2, 10, 185), 0);
    float ug_x, ug_y;
    proj_car_pt(&cam, 0.0f, 0.0f, 0.12f, &ug_x, &ug_y);
    draw_circle_glow(ug_x, ug_y, (st->boost_timer > 0.0f ? 62.0f : 46.0f) + st->bass * 10.0f,
                     rgb_col(st->boost_timer > 0.0f ? pal->sun_top : pal->ui_accent, ug_a), abgr(0, 0, 0, 0));

    uint32_t trail_col = rgb_col(st->boost_timer > 0.0f ? pal->sun_top : pal->grid_color, st->boost_timer > 0.0f ? 240 : 200);
    uint32_t trail_glow = rgb_col(st->boost_timer > 0.0f ? pal->ui_accent : pal->grid_color, (uint8_t)fminf(240.0f, ug_a * (st->boost_timer > 0.0f ? 1.05f : 0.78f)));
    float tw_hw = (st->boost_timer > 0.0f) ? 4.6f : 2.1f;
    float tlx, tly, trx, try_;
    proj_car_pt(&cam, -half_w + 3.0f, 0.0f, -0.30f, &tlx, &tly);
    proj_car_pt(&cam,  half_w - 3.0f, 0.0f, -0.30f, &trx, &try_);
    draw_straight_tracer(tlx, tly, grid_vanish_x, HORIZON_Y, trail_col, trail_glow, tw_hw);
    draw_straight_tracer(trx, try_, grid_vanish_x, HORIZON_Y, trail_col, trail_glow, tw_hw);
    if (st->boost_timer > 0.0f) {
        /* Second inner electric nitro shockwave ribbon behind the wheels */
        float ilx, ily, irx, iry;
        proj_car_pt(&cam, -half_w * 0.45f, 1.5f, -0.32f, &ilx, &ily);
        proj_car_pt(&cam,  half_w * 0.45f, 1.5f, -0.32f, &irx, &iry);
        draw_straight_tracer(ilx, ily, grid_vanish_x, HORIZON_Y, abgr(170, 245, 255, 230), rgb_col(pal->sun_top, 165), 2.8f);
        draw_straight_tracer(irx, iry, grid_vanish_x, HORIZON_Y, abgr(170, 245, 255, 230), rgb_col(pal->sun_top, 165), 2.8f);
    }

    draw_car_model_at(cfg->car_model, cx, base_y, lane_far_x, 1.0f, yaw, roll,
                      upper_col, lower_col, wire_col, accent_col,
                      st, boost_mul, st->braking, 0, rgb_col(pal->sun_top, 255));

    /* Active Cyan Energy Shield Bubble + Shatter Effect */
    if (st->has_shield || st->shield_hit_fx > 0.0f) {
        float scx, scy;
        proj_car_pt(&cam, 0.0f, 13.0f, 0.12f, &scx, &scy);
        float sr = half_w + 13.0f + ((st->shield_hit_fx > 0.0f) ? (0.55f - st->shield_hit_fx) * 28.0f : sinf(st->time_sec * 6.0f) * 1.5f);
        uint8_t sa = (st->shield_hit_fx > 0.0f)
            ? (uint8_t)(st->shield_hit_fx * 420.0f)
            : (uint8_t)(165.0f + sinf(st->time_sec * 8.0f) * 45.0f);
        draw_circle_glow(scx, scy, sr * 1.05f, abgr(35, 230, 255, (uint8_t)(sa / 3)), abgr(0, 0, 0, 0));
        const int segs = 12;
        for (int s = 0; s < segs; s++) {
            float a0 = (float)s * (6.2831853f / (float)segs) + st->time_sec * 0.8f;
            float a1 = (float)(s + 1) * (6.2831853f / (float)segs) + st->time_sec * 0.8f;
            draw_line(scx + cosf(a0) * sr, scy + sinf(a0) * sr * 0.56f,
                      scx + cosf(a1) * sr, scy + sinf(a1) * sr * 0.56f,
                      abgr(85, 245, 255, sa));
        }
    }

    if (st->hit_timer > 0.0f) {
        uint32_t spark = rgb_col(pal->sun_top, (uint8_t)fminf(255.0f, st->hit_timer * 800.0f));
        for (int sp = 0; sp < 6; sp++) {
            float ang = (float)sp * 1.047f + st->time_sec * 18.0f;
            float r = (0.30f - st->hit_timer) * 140.0f;
            draw_line(cx, base_y - 14.0f, cx + cosf(ang) * r, base_y - 14.0f + sinf(ang) * r, spark);
        }
    }
}

static void draw_boost_speed_lines(const RenderState *st, const ZonePalette *pal, float vanish_x) {
    if (st->boost_timer <= 0.0f) return;
    float strength = fminf(1.0f, st->boost_timer / 0.55f);
    uint8_t base_a = (uint8_t)(165.0f * strength);
    uint32_t c_cyan = abgr(140, 248, 255, base_a);
    uint32_t c_gold = rgb_col(pal->sun_top, (uint8_t)(150.0f * strength));
    uint32_t g_col  = rgb_col(pal->ui_accent, (uint8_t)(75.0f * strength));

    /* Peripheral nitro radial speed-lines streaking past camera borders */
    const int n_lines = 22;
    for (int i = 0; i < n_lines; i++) {
        uint32_t h = (uint32_t)i * 2654435761u;
        float ang = ((float)i / (float)n_lines) * 6.2831853f + (float)((h >> 8) & 15) * 0.025f;
        float cy_dir = sinf(ang);
        float cx_dir = cosf(ang);
        float phase = fmodf(st->time_sec * (5.2f + (float)(h % 5) * 0.9f) + (float)i * 0.37f, 1.0f);
        float r0 = 135.0f + phase * 185.0f;
        float r1 = r0 + 52.0f + phase * 65.0f;
        float sx0 = vanish_x + cx_dir * r0 * 1.48f;
        float sy0 = HORIZON_Y + cy_dir * r0 * 0.92f;
        float sx1 = vanish_x + cx_dir * r1 * 1.48f;
        float sy1 = HORIZON_Y + cy_dir * r1 * 0.92f;
        if (sx1 < -20.0f || sx0 > SCREEN_W + 20.0f) continue;
        draw_glow_line(sx0, sy0, sx1, sy1, (i & 1) ? c_cyan : c_gold, g_col, 1.8f);
    }

    /* Racing wind-tunnel side glow strips */
    uint8_t side_a = (uint8_t)(56.0f * strength);
    uint32_t edge_col = abgr(90, 235, 255, side_a);
    draw_rect_grad_h(0.0f, 0.0f, 36.0f, SCREEN_H, edge_col, abgr(90, 235, 255, 0));
    draw_rect_grad_h(SCREEN_W - 36.0f, 0.0f, 36.0f, SCREEN_H, abgr(90, 235, 255, 0), edge_col);
}

void world_render_scene(const AppConfig *cfg, RenderState *st, const ZonePalette *pal) {
    ZoneId zone = st->zone_transitioning
        ? st->active_zone
        : ((cfg->game_mode == GAME_MODE_FREEPLAY) ? cfg->freeplay_zone : st->active_zone);
    RgbColor sky_bot = boost_rgb(pal->sky_horizon, 1.0f + st->bass * 0.25f * cfg->glow_intensity);

    float horizon_pan = st->stick_x + (world_curves_active(cfg) ? st->curve_amp * 0.42f : 0.0f);
    draw_rect_grad_v(0.0f, 0.0f, SCREEN_W, HORIZON_Y, rgb_col(pal->sky_top, 255), rgb_col(sky_bot, 255));
    draw_sky_constellations_and_meteors(pal, st);
    draw_synthwave_sun(cfg, pal, 240.0f + horizon_pan * 26.0f, HORIZON_Y, st->time_sec, st->bass);
    draw_zone_landmarks(cfg, pal, zone, horizon_pan, HORIZON_Y, st->bass, st->time_sec);
    draw_synthwave_grid(cfg, st, pal, zone, HORIZON_Y);

    float vanish_x = 240.0f + st->stick_x * 68.0f;
    draw_environment_pass(cfg, st, pal, zone, vanish_x, HORIZON_Y, 0);

    if (cfg->scene_mode == SCENE_SYNTHWAVE_CRUISER || cfg->game_mode == GAME_MODE_NORMAL) {
        draw_synthwave_car(cfg, st, pal);
    }

    draw_environment_pass(cfg, st, pal, zone, vanish_x, HORIZON_Y, 1);
    draw_boost_speed_lines(st, pal, vanish_x);
}

/* Computes Display Mode autopilot lane target: seeks pickups, dodges ~85% of obstacles, hits occasionally */
float world_get_autopilot_target_x(const AppConfig *cfg, const RenderState *st) {
    if (!cfg || !st || cfg->wave_enabled || (!cfg->obstacles_enabled && config_effective_buff_percent(cfg) <= 0)) {
        return st ? (0.24f * sinf(st->time_sec * 0.38f)) : 0.0f;
    }

    ZoneId zone = st->zone_transitioning ? st->active_zone : st->active_zone;
    int base_slot = (int)floorf(st->grid_phase);
    const int span = 11;
    static const float k_cands[5] = { -0.78f, -0.44f, 0.0f, 0.44f, 0.78f };

    float best_x = 0.0f;
    float best_score = -1e9f;
    float idle_weave = 0.24f * sinf(st->time_sec * 0.38f);

    for (int c = 0; c < 5; c++) {
        float cand = k_cands[c];
        float c_wx = cand * 1.48f;
        /* Gentle scenic weave preference + smooth steering continuity */
        float score = -fabsf(cand - idle_weave) * 2.0f - fabsf(cand - st->car_x) * 1.5f;

        for (int k = 0; k < span; k++) {
            int obj_id = base_slot - k;
            if (obj_is_collected(st, obj_id)) continue;
            uint32_t h = (uint32_t)obj_id * 2654435761u;
            int is_pickup = 0;
            if (!world_slot_item_type(cfg, obj_id, h, &is_pickup)) continue;

            float age = st->grid_phase - (float)obj_id;
            float wz = 0.175f * expf(((float)span - age) * 0.37f);
            if (wz < 0.26f || wz > 3.8f) continue;

            int lane_slot = (int)((h >> 22) % 3) - 1;
            int obs_kind = (int)((h >> 25) % 4);
            int is_car_obs = (!is_pickup) &&
                             (((zone == ZONE_NYC || zone == ZONE_TOKYO) && obs_kind <= 1) ||
                              (zone != ZONE_FOREST && zone != ZONE_DESERT && zone != ZONE_CANYON &&
                               zone != ZONE_INDUSTRIAL && obs_kind == 3));

            float item_wx = (float)lane_slot * 0.74f;
            if (is_car_obs) {
                int start_lane = ((h >> 22) & 1) ? 1 : -1;
                int will_change = (((h >> 27) % 8) < 3);
                int end_lane = will_change ? -start_lane : start_lane;
                float u = (4.4f - wz) / 2.9f;
                if (u < 0.0f) u = 0.0f;
                if (u > 1.0f) u = 1.0f;
                float smooth = u * u * (3.0f - 2.0f * u);
                item_wx = ((float)start_lane + (float)(end_lane - start_lane) * smooth) * 0.82f;
            } else if (!is_pickup) {
                if (zone == ZONE_FOREST && obs_kind <= 1) {
                    item_wx += sinf(st->time_sec * 2.0f + (float)obj_id) * 0.62f;
                } else if ((zone == ZONE_DESERT || zone == ZONE_CANYON) && obs_kind == 0) {
                    item_wx += sinf(st->time_sec * 2.0f + (float)obj_id) * 0.52f;
                }
            }

            float dx = fabsf(item_wx - c_wx);
            if (is_pickup) {
                if (dx < 0.44f && wz < 3.4f) {
                    score += (18.0f - dx * 22.0f) / (0.35f + wz);
                }
            } else {
                /* ~1 in 7 obstacles gets a late/imperfect reaction so Display mode still hits occasionally */
                int miss_this = ((obj_id % 7) == 0);
                if (miss_this) {
                    if (wz < 0.52f && dx < 0.45f) score -= 4.0f;
                } else if (dx < 0.68f && wz < 3.1f) {
                    score -= (140.0f * (0.72f - dx)) / (0.20f + wz * wz);
                }
            }
        }

        if (score > best_score) {
            best_score = score;
            best_x = cand;
        }
    }
    return best_x;
}

/* Sleek synthwave wireframe sports-car side silhouette for loading screen */
static void draw_loading_car_silhouette(float x, float y, float anim_t, const ZonePalette *pal) {
    uint32_t dark = abgr(8, 5, 18, 245);
    uint32_t wire = rgb_col(pal->grid_color, 250);
    uint32_t acc  = rgb_col(pal->ui_accent, 255);
    uint32_t glow = rgb_col(pal->ui_accent, 110);
    uint32_t sun  = rgb_col(pal->sun_top, 245);

    /* Subtle hover/suspension bounce */
    float cy = y + sinf(anim_t * 14.0f) * 0.7f;

    /* Underglow & ground shadow */
    draw_rect(x + 4.0f, y + 17.0f, 62.0f, 3.0f, abgr(4, 2, 10, 175));
    draw_circle_glow(x + 35.0f, y + 17.0f, 22.0f, rgb_col(pal->ui_accent, 70), abgr(0, 0, 0, 0));

    /* Speed streaks trailing to the left */
    for (int s = 0; s < 3; s++) {
        float sy = cy + 6.0f + (float)s * 4.0f;
        float len = 18.0f + (float)(2 - s) * 12.0f;
        draw_glow_line(x - len, sy, x + 2.0f, sy, acc, glow, 0.8f);
    }

    /* Fastback wedge body points (facing RIGHT) */
    float bx0 = x + 3.0f,  by0 = cy + 8.0f;   /* rear deck */
    float bx1 = x + 15.0f, by1 = cy + 1.0f;   /* roof rear */
    float bx2 = x + 37.0f, by2 = cy + 1.0f;   /* roof front */
    float bx3 = x + 50.0f, by3 = cy + 7.5f;   /* hood base */
    float bx4 = x + 68.0f, by4 = cy + 10.5f;  /* wedge nose */
    float bx5 = x + 66.0f, by5 = cy + 15.5f;  /* front lip */
    float bx6 = x + 2.0f,  by6 = cy + 15.5f;  /* rear diffuser */

    /* Solid dark fill */
    draw_quad_fill(bx1, by1, bx2, by2, bx3, by3, bx0, by0, dark);
    draw_quad_fill(bx0, by0, bx4, by4, bx5, by5, bx6, by6, dark);

    /* Tinted windshield + side glass */
    draw_quad_fill(bx1 + 2.0f, by1 + 1.5f, bx2 - 1.0f, by2 + 1.5f,
                   bx3 - 4.0f, by3 - 0.5f, bx0 + 5.0f, by0 - 0.5f, abgr(18, 32, 68, 220));

    /* Rear spoiler wing */
    draw_line(bx0, by0, x, cy + 4.5f, acc);
    draw_glow_line(x - 2.0f, cy + 4.5f, x + 6.0f, cy + 4.5f, acc, glow, 0.9f);

    /* Neon silhouette outline */
    draw_glow_line(bx0, by0, bx1, by1, wire, glow, 0.9f);
    draw_glow_line(bx1, by1, bx2, by2, wire, glow, 0.9f);
    draw_glow_line(bx2, by2, bx3, by3, wire, glow, 0.9f);
    draw_glow_line(bx3, by3, bx4, by4, wire, glow, 0.9f);
    draw_glow_line(bx4, by4, bx5, by5, acc,  glow, 0.9f);
    draw_glow_line(bx5, by5, bx6, by6, acc,  glow, 0.9f);
    draw_glow_line(bx6, by6, bx0, by0, acc,  glow, 0.9f);

    /* Headlight beam + taillight glow */
    draw_circle_glow(bx4 - 1.0f, cy + 11.5f, 6.0f, sun, abgr(0, 0, 0, 0));
    draw_glow_line(bx4, cy + 11.0f, bx4 + 26.0f, cy + 14.0f, abgr(255, 245, 200, 95), abgr(0, 0, 0, 0), 1.4f);
    draw_rect(x + 1.0f, cy + 10.0f, 3.0f, 3.0f, abgr(255, 45, 85, 255));

    /* Twin spinning neon wireframe wheels */
    float wx[2] = { x + 15.0f, x + 53.0f };
    for (int w = 0; w < 2; w++) {
        draw_circle_glow(wx[w], cy + 15.5f, 5.5f, abgr(12, 10, 22, 255), rgb_col(pal->grid_color, 180));
        draw_rect_outline(wx[w] - 4.0f, cy + 11.5f, 8.0f, 8.0f, wire);
        float sp = anim_t * 14.0f;
        draw_line(wx[w] + cosf(sp) * 3.0f, cy + 15.5f + sinf(sp) * 3.0f,
                  wx[w] - cosf(sp) * 3.0f, cy + 15.5f - sinf(sp) * 3.0f, acc);
    }
}

void world_render_loading_bg(const AppConfig *cfg, float progress, float anim_t, const ZonePalette *pal) {
    /* Same dark starry synthwave aesthetic as gameplay / main menu, scrolling smoothly left->right */
    RgbColor sky_bot = pal->sky_horizon;
    draw_rect_grad_v(0.0f, 0.0f, SCREEN_W, HORIZON_Y, rgb_col(pal->sky_top, 255), rgb_col(sky_bot, 255));

    RenderState calm;
    memset(&calm, 0, sizeof(calm));
    calm.sky_time = anim_t;
    calm.stick_x = fmodf(anim_t * 0.14f, 48.0f);
    calm.active_zone = ZONE_DESERT;
    draw_sky_constellations_and_meteors(pal, &calm);

    float scroll_pan = anim_t * 0.55f;
    draw_synthwave_sun(cfg, pal, 240.0f, HORIZON_Y, anim_t, 0.20f);
    draw_wireframe_mountains(cfg, pal, scroll_pan, HORIZON_Y, 0.16f, 1.05f);

    uint32_t ground_top = lerp_col(pal->sky_top, pal->grid_color, 0.08f, 255);
    uint32_t ground_bot = abgr(4, 2, 12, 255);
    draw_rect_grad_v(0.0f, HORIZON_Y, SCREEN_W, SCREEN_H - HORIZON_Y, ground_top, ground_bot);

    /* Lateral + perspective synthwave grid moving steadily left-to-right */
    uint32_t core = rgb_col(pal->grid_color, 165);
    uint32_t glow = rgb_col(pal->grid_color, 52);
    calm.stick_x = 0.0f;
    float lat_shift = -fmodf(anim_t * 1.4f, 1.9f);
    for (int i = -18; i <= 18; i++) {
        float wx = (float)i * 1.9f + lat_shift;
        float x0, y0, x1, y1;
        project_grid_pt(wx, 0.22f, 0.0f, 240.0f, HORIZON_Y, &calm, 0, &x0, &y0);
        project_grid_pt(wx, 14.0f, 0.0f, 240.0f, HORIZON_Y, &calm, 0, &x1, &y1);
        draw_glow_line(x0, y0, x1, HORIZON_Y, core, glow, 0.9f);
    }
    for (int k = 0; k < 12; k++) {
        float u = (float)k / 12.0f;
        float wz = 0.22f + powf(1.0f - u, 2.5f) * 13.78f;
        float lx, ly, rx, ry;
        project_grid_pt(-26.0f, wz, 0.0f, 240.0f, HORIZON_Y, &calm, 0, &lx, &ly);
        project_grid_pt( 26.0f, wz, 0.0f, 240.0f, HORIZON_Y, &calm, 0, &rx, &ry);
        draw_glow_line(lx, ly, rx, ry, rgb_col(pal->grid_color, (uint8_t)(75.0f + 125.0f * u)), glow, 0.8f);
    }

    draw_glow_line(0.0f, HORIZON_Y, SCREEN_W, HORIZON_Y,
                   rgb_col(pal->ui_accent, 235), rgb_col(pal->ui_accent, 110), 2.2f);

    /* Neon wireframe car silhouette progressing left-to-right across the grid */
    float car_x = 28.0f + progress * (SCREEN_W - 124.0f);
    draw_loading_car_silhouette(car_x, 196.0f, anim_t, pal);
}

void world_render_main_menu_bg(const AppConfig *cfg, const RenderState *st, ZoneId zone, const ZonePalette *pal) {
    /* Dedicated calm title-screen backdrop matching active/selected zone skyline & mountains */
    RgbColor sky_bot = boost_rgb(pal->sky_horizon, 1.0f + st->bass * 0.15f * cfg->glow_intensity);
    draw_rect_grad_v(0.0f, 0.0f, SCREEN_W, HORIZON_Y, rgb_col(pal->sky_top, 255), rgb_col(sky_bot, 255));
    draw_sky_constellations_and_meteors(pal, st);

    float pan = sinf(st->sky_time * 0.25f) * 0.12f;
    draw_synthwave_sun(cfg, pal, 240.0f, HORIZON_Y, st->sky_time, 0.18f);
    draw_zone_landmarks(cfg, pal, zone, pan, HORIZON_Y, 0.15f, st->sky_time);

    /* Open endless calm wireframe plane (no road / sidewalks / trees) */
    uint32_t ground_top = lerp_col(pal->sky_top, pal->grid_color, 0.08f, 255);
    uint32_t ground_bot = abgr(4, 2, 12, 255);
    draw_rect_grad_v(0.0f, HORIZON_Y, SCREEN_W, SCREEN_H - HORIZON_Y, ground_top, ground_bot);

    uint32_t core = rgb_col(pal->grid_color, 150);
    uint32_t glow = rgb_col(pal->grid_color, 45);
    float vanish_x = 240.0f + pan * 40.0f;

    RenderState calm = *st;
    calm.curve_amp = 0.0f;
    calm.stick_x = pan;

    for (int i = -18; i <= 18; i++) {
        float wx = (float)i * 1.9f;
        float x0, y0, x1, y1;
        project_grid_pt(wx, 0.22f, 0.0f, vanish_x, HORIZON_Y, &calm, 0, &x0, &y0);
        project_grid_pt(wx, 14.0f, 0.0f, vanish_x, HORIZON_Y, &calm, 0, &x1, &y1);
        draw_glow_line(x0, y0, x1, HORIZON_Y, core, glow, 0.9f);
    }
    float frac = fmodf(st->sky_time * 0.55f, 1.0f);
    for (int k = 0; k < 14; k++) {
        float u = ((float)k + frac) / 14.0f;
        float wz = 0.20f + powf(1.0f - u, 2.5f) * 13.8f;
        float lx, ly, rx, ry;
        project_grid_pt(-24.0f, wz, 0.0f, vanish_x, HORIZON_Y, &calm, 0, &lx, &ly);
        project_grid_pt( 24.0f, wz, 0.0f, vanish_x, HORIZON_Y, &calm, 0, &rx, &ry);
        draw_glow_line(lx, ly, rx, ry, rgb_col(pal->grid_color, (uint8_t)(70.0f + 130.0f * u)), glow, 0.8f);
    }

    draw_glow_line(0.0f, HORIZON_Y, SCREEN_W, HORIZON_Y,
                   rgb_col(pal->ui_accent, 235), rgb_col(pal->ui_accent, 75), 1.4f);
}
