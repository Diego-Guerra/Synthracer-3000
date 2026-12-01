#ifndef WORLD_H
#define WORLD_H

#include "config.h"
#include "render.h"
#include <stdint.h>

typedef struct {
    uint32_t color;
    float x, y, z;
} ColorVertex;

typedef struct {
    float u, v;
    uint32_t color;
    float x, y, z;
} TexVertex;

static inline uint32_t abgr(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}

static inline uint32_t rgb_col(RgbColor c, uint8_t a) {
    return abgr(c.r, c.g, c.b, a);
}

uint32_t lerp_col(RgbColor a, RgbColor b, float t, uint8_t alpha);
RgbColor boost_rgb(RgbColor c, float factor);

void draw_rect(float x, float y, float w, float h, uint32_t col);
void draw_rect_grad_v(float x, float y, float w, float h, uint32_t top_col, uint32_t bot_col);
void draw_rect_outline(float x, float y, float w, float h, uint32_t col);
void draw_line(float x0, float y0, float x1, float y1, uint32_t col);
void draw_glow_line(float x0, float y0, float x1, float y1, uint32_t core_col, uint32_t glow_col, float half_w);
void draw_circle_glow(float cx, float cy, float radius, uint32_t center_col, uint32_t edge_col);

void world_render_scene(const AppConfig *cfg, RenderState *st, const ZonePalette *pal);
void world_render_main_menu_bg(const AppConfig *cfg, const RenderState *st, ZoneId zone, const ZonePalette *pal);
void world_render_loading_bg(const AppConfig *cfg, float progress, float anim_t, const ZonePalette *pal);
float world_get_autopilot_target_x(const AppConfig *cfg, const RenderState *st);

#endif
