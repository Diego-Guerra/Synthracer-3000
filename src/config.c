#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    ZonePalette pal;
} NamedPalette;

static const NamedPalette k_themes[THEME_CUSTOM] = {
    [THEME_ZONE_AUTO] = {
        .name = "Auto by Zone",
        .pal = {
            .ui_accent   = { 255,  48, 175 },
            .ui_text     = { 245, 240, 255 },
            .sky_top     = {  12,   4,  34 },
            .sky_horizon = { 135,  22, 115 },
            .sun_top     = { 255, 215,  60 },
            .sun_bottom  = { 255,  35, 125 },
            .grid_color  = {  45, 225, 255 }
        }
    },
    [THEME_OUTRUN_NEON] = {
        .name = "Outrun Neon",
        .pal = {
            .ui_accent   = { 255,  48, 175 },
            .ui_text     = { 245, 240, 255 },
            .sky_top     = {  12,   4,  34 },
            .sky_horizon = { 135,  22, 115 },
            .sun_top     = { 255, 215,  60 },
            .sun_bottom  = { 255,  35, 125 },
            .grid_color  = {  45, 225, 255 }
        }
    },
    [THEME_SUNSET_GOLD] = {
        .name = "Sunset Gold",
        .pal = {
            .ui_accent   = { 255, 165,  40 },
            .ui_text     = { 255, 246, 230 },
            .sky_top     = {  24,   8,  28 },
            .sky_horizon = { 170,  60,  35 },
            .sun_top     = { 255, 245, 140 },
            .sun_bottom  = { 255,  85,  20 },
            .grid_color  = { 255, 120,  55 }
        }
    },
    [THEME_CYBER_CYAN] = {
        .name = "Cyber Cyan",
        .pal = {
            .ui_accent   = {  30, 240, 255 },
            .ui_text     = { 225, 250, 255 },
            .sky_top     = {   4,  12,  30 },
            .sky_horizon = {  15,  85, 130 },
            .sun_top     = { 150, 255, 255 },
            .sun_bottom  = {  30, 140, 255 },
            .grid_color  = {  50, 255, 210 }
        }
    },
    [THEME_VAPOR_PURPLE] = {
        .name = "Vapor Purple",
        .pal = {
            .ui_accent   = { 185, 105, 255 },
            .ui_text     = { 245, 235, 255 },
            .sky_top     = {  18,   6,  42 },
            .sky_horizon = { 105,  45, 160 },
            .sun_top     = { 255, 165, 235 },
            .sun_bottom  = { 155,  55, 255 },
            .grid_color  = { 215, 120, 255 }
        }
    },
    [THEME_CRIMSON_NIGHT] = {
        .name = "Crimson Night",
        .pal = {
            .ui_accent   = { 255,  45,  75 },
            .ui_text     = { 255, 232, 235 },
            .sky_top     = {  14,   2,  10 },
            .sky_horizon = { 125,  12,  34 },
            .sun_top     = { 255, 130,  70 },
            .sun_bottom  = { 220,  15,  55 },
            .grid_color  = { 255,  60, 100 }
        }
    },
    [THEME_VICE] = {
        .name = "Vice",
        .pal = {
            .ui_accent   = { 255,  80, 190 },
            .ui_text     = { 245, 255, 255 },
            .sky_top     = {   8,  22,  48 },
            .sky_horizon = {  45, 145, 165 },
            .sun_top     = { 255, 230, 150 },
            .sun_bottom  = { 255,  85, 175 },
            .grid_color  = {  40, 255, 220 }
        }
    },
    [THEME_HOTLINE] = {
        .name = "Hotline",
        .pal = {
            .ui_accent   = { 255,  52, 165 },
            .ui_text     = { 248, 255, 250 },
            .sky_top     = {  18,   4,  38 },
            .sky_horizon = { 178,  22, 112 },
            .sun_top     = { 255, 222,  72 },
            .sun_bottom  = { 255,  40, 128 },
            .grid_color  = {  32, 248, 215 }
        }
    },
    [THEME_INITIAL_MIDNIGHT] = {
        .name = "Initial Midnight",
        .pal = {
            .ui_accent   = { 255, 195,  65 },
            .ui_text     = { 240, 244, 250 },
            .sky_top     = {   6,   8,  18 },
            .sky_horizon = {  34,  42,  76 },
            .sun_top     = { 255, 240, 190 },
            .sun_bottom  = { 225, 120,  45 },
            .grid_color  = { 195, 215, 255 }
        }
    },
    [THEME_MATRIX_PHOSPHOR] = {
        .name = "Matrix Phosphor",
        .pal = {
            .ui_accent   = {  55, 255,  95 },
            .ui_text     = { 215, 255, 225 },
            .sky_top     = {   2,  10,   4 },
            .sky_horizon = {  12,  65,  24 },
            .sun_top     = { 180, 255, 175 },
            .sun_bottom  = {  25, 185,  65 },
            .grid_color  = {  40, 235,  85 }
        }
    },
    [THEME_LASER_LIME] = {
        .name = "Laser Lime",
        .pal = {
            .ui_accent   = { 190, 255,  45 },
            .ui_text     = { 245, 255, 225 },
            .sky_top     = {  20,   4,  38 },
            .sky_horizon = {  80,  22, 130 },
            .sun_top     = { 225, 255, 100 },
            .sun_bottom  = { 145,  60, 255 },
            .grid_color  = { 175, 255,  50 }
        }
    },
    [THEME_MONOCHROME_CRT] = {
        .name = "Monochrome CRT",
        .pal = {
            .ui_accent   = { 230, 235, 245 },
            .ui_text     = { 245, 248, 255 },
            .sky_top     = {   8,   8,  12 },
            .sky_horizon = {  55,  58,  68 },
            .sun_top     = { 250, 250, 255 },
            .sun_bottom  = { 145, 150, 165 },
            .grid_color  = { 210, 215, 225 }
        }
    },
    [THEME_MIKU] = {
        .name = "Miku 01",
        .pal = {
            .ui_accent   = { 255,  55, 152 },
            .ui_text     = { 235, 255, 252 },
            .sky_top     = {   4,  18,  28 },
            .sky_horizon = {  14, 102, 118 },
            .sun_top     = { 165, 255, 245 },
            .sun_bottom  = { 255,  62, 150 },
            .grid_color  = {  52, 232, 212 }
        }
    },
    [THEME_TETO] = {
        .name = "Kasane Teto",
        .pal = {
            .ui_accent   = { 255,  38,  84 },
            .ui_text     = { 255, 236, 242 },
            .sky_top     = {  18,   4,  14 },
            .sky_horizon = { 128,  18,  46 },
            .sun_top     = { 255, 212, 155 },
            .sun_bottom  = { 238,  26,  72 },
            .grid_color  = { 255,  88, 122 }
        }
    },
    [THEME_NERU] = {
        .name = "Akita Neru",
        .pal = {
            .ui_accent   = { 255, 220,  25 },
            .ui_text     = { 255, 252, 225 },
            .sky_top     = {  12,  10,   4 },
            .sky_horizon = { 118,  90,  14 },
            .sun_top     = { 255, 250, 140 },
            .sun_bottom  = { 255, 142,  22 },
            .grid_color  = { 255, 210,  36 }
        }
    },
    [THEME_GUMI] = {
        .name = "GUMI Megpoid",
        .pal = {
            .ui_accent   = { 255, 134,  34 },
            .ui_text     = { 236, 255, 234 },
            .sky_top     = {   6,  18,  10 },
            .sky_horizon = {  28, 104,  48 },
            .sun_top     = { 255, 215,  78 },
            .sun_bottom  = { 255, 110,  28 },
            .grid_color  = {  78, 255, 112 }
        }
    },
    [THEME_KAGAMINE] = {
        .name = "Kagamine 02",
        .pal = {
            .ui_accent   = { 255, 205,  24 },
            .ui_text     = { 255, 252, 234 },
            .sky_top     = {  10,  14,  34 },
            .sky_horizon = { 160,  86,  18 },
            .sun_top     = { 255, 245, 128 },
            .sun_bottom  = { 255, 126,  20 },
            .grid_color  = { 255, 226,  55 }
        }
    },
    [THEME_LUKA] = {
        .name = "Megurine Luka",
        .pal = {
            .ui_accent   = { 255, 105, 180 },
            .ui_text     = { 255, 238, 248 },
            .sky_top     = {  18,   8,  30 },
            .sky_horizon = { 134,  42,  96 },
            .sun_top     = { 255, 228, 184 },
            .sun_bottom  = { 255,  90, 165 },
            .grid_color  = { 255, 152, 210 }
        }
    },
    [THEME_KAITO] = {
        .name = "KAITO Ice",
        .pal = {
            .ui_accent   = {  52, 136, 255 },
            .ui_text     = { 232, 246, 255 },
            .sky_top     = {   4,  10,  32 },
            .sky_horizon = {  18,  64, 142 },
            .sun_top     = { 188, 244, 255 },
            .sun_bottom  = {  40, 118, 255 },
            .grid_color  = { 112, 216, 255 }
        }
    }
};

static const ZonePalette k_zone_palettes[ZONE_COUNT] = {
    [ZONE_DESERT] = {
        .ui_accent   = { 255,  70, 170 },
        .ui_text     = { 255, 244, 248 },
        .sky_top     = {  24,   6,  38 },
        .sky_horizon = { 165,  45,  95 },
        .sun_top     = { 255, 225,  75 },
        .sun_bottom  = { 255,  55, 110 },
        .grid_color  = {  45, 225, 255 }
    },
    [ZONE_FOREST] = {
        .ui_accent   = {  85, 255, 155 },
        .ui_text     = { 232, 255, 240 },
        .sky_top     = {   5,  18,  24 },
        .sky_horizon = {  22,  85,  70 },
        .sun_top     = { 210, 255, 135 },
        .sun_bottom  = {  45, 200, 135 },
        .grid_color  = {  55, 235, 120 }
    },
    [ZONE_CITY] = {
        .ui_accent   = { 195,  85, 255 },
        .ui_text     = { 242, 238, 255 },
        .sky_top     = {   8,   6,  32 },
        .sky_horizon = {  72,  28, 138 },
        .sun_top     = { 255, 185, 255 },
        .sun_bottom  = { 120,  60, 255 },
        .grid_color  = {  65, 215, 255 }
    },
    [ZONE_HIGHWAY] = {
        .ui_accent   = { 255,  60, 150 },
        .ui_text     = { 245, 240, 255 },
        .sky_top     = {  10,   4,  30 },
        .sky_horizon = { 115,  22, 130 },
        .sun_top     = { 255, 200,  70 },
        .sun_bottom  = { 245,  45, 135 },
        .grid_color  = {  40, 220, 255 }
    },
    [ZONE_CANYON] = {
        .ui_accent   = { 255, 135,  45 },
        .ui_text     = { 255, 242, 228 },
        .sky_top     = {  28,   8,  24 },
        .sky_horizon = { 185,  62,  32 },
        .sun_top     = { 255, 235, 115 },
        .sun_bottom  = { 235,  65,  30 },
        .grid_color  = { 255, 110,  55 }
    },
    [ZONE_COAST] = {
        .ui_accent   = {  55, 235, 255 },
        .ui_text     = { 235, 250, 255 },
        .sky_top     = {   6,  14,  44 },
        .sky_horizon = {  48,  65, 155 },
        .sun_top     = { 255, 210, 145 },
        .sun_bottom  = { 255,  80, 165 },
        .grid_color  = {  60, 245, 220 }
    },
    [ZONE_INDUSTRIAL] = {
        .ui_accent   = { 255, 195,  40 },
        .ui_text     = { 255, 248, 225 },
        .sky_top     = {  12,  10,  16 },
        .sky_horizon = {  95,  48,  24 },
        .sun_top     = { 255, 215,  90 },
        .sun_bottom  = { 225,  75,  25 },
        .grid_color  = { 185, 235,  65 }
    },
    [ZONE_MIAMI] = {
        .ui_accent   = { 255,  75, 195 },
        .ui_text     = { 245, 255, 255 },
        .sky_top     = {   8,  26,  54 },
        .sky_horizon = {  42, 148, 172 },
        .sun_top     = { 255, 235, 145 },
        .sun_bottom  = { 255,  85, 185 },
        .grid_color  = {  45, 255, 225 }
    },
    [ZONE_SEATTLE] = {
        .ui_accent   = {  65, 220, 255 },
        .ui_text     = { 235, 248, 255 },
        .sky_top     = {   6,  14,  28 },
        .sky_horizon = {  28,  68,  96 },
        .sun_top     = { 175, 235, 255 },
        .sun_bottom  = {  50, 145, 215 },
        .grid_color  = {  75, 230, 195 }
    },
    [ZONE_VEGAS] = {
        .ui_accent   = { 255, 200,  45 },
        .ui_text     = { 255, 245, 225 },
        .sky_top     = {  20,   4,  28 },
        .sky_horizon = { 145,  24,  75 },
        .sun_top     = { 255, 235,  95 },
        .sun_bottom  = { 255,  55,  55 },
        .grid_color  = { 255, 130,  45 }
    },
    [ZONE_SF] = {
        .ui_accent   = { 255,  95,  65 },
        .ui_text     = { 255, 242, 235 },
        .sky_top     = {  14,  12,  36 },
        .sky_horizon = { 165,  68,  52 },
        .sun_top     = { 255, 220, 125 },
        .sun_bottom  = { 235,  65,  55 },
        .grid_color  = { 255, 155,  75 }
    },
    [ZONE_CDMX] = {
        .ui_accent   = { 255, 165,  55 },
        .ui_text     = { 255, 248, 238 },
        .sky_top     = {  18,   8,  34 },
        .sky_horizon = { 150,  52,  70 },
        .sun_top     = { 255, 235, 120 },
        .sun_bottom  = { 235,  70, 105 },
        .grid_color  = {  75, 245, 185 }
    },
    [ZONE_TOKYO] = {
        .ui_accent   = { 255,  45, 125 },
        .ui_text     = { 242, 250, 255 },
        .sky_top     = {  10,   6,  28 },
        .sky_horizon = { 110,  18,  82 },
        .sun_top     = { 255, 195, 220 },
        .sun_bottom  = { 255,  38,  95 },
        .grid_color  = {  45, 235, 255 }
    },
    [ZONE_NYC] = {
        .ui_accent   = { 255, 205,  50 },
        .ui_text     = { 244, 246, 255 },
        .sky_top     = {   6,  10,  28 },
        .sky_horizon = {  42,  52, 112 },
        .sun_top     = { 255, 228, 120 },
        .sun_bottom  = { 235,  95,  55 },
        .grid_color  = {  85, 200, 255 }
    },
    [ZONE_NEW_VEGAS] = {
        .ui_accent   = { 255, 182,  44 },
        .ui_text     = { 255, 242, 212 },
        .sky_top     = {  18,  10,   6 },
        .sky_horizon = { 152,  84,  22 },
        .sun_top     = { 255, 226, 108 },
        .sun_bottom  = { 232,  88,  24 },
        .grid_color  = {  64, 234, 164 }
    }
};

static const char *k_hud_names[HUD_PRESET_COUNT] = {
    "Bottom Left",
    "Bottom Center",
    "Top Left",
    "Top Right",
    "Center Card",
    "Custom X/Y",
    "Bottom Right"
};

static const char *k_scene_names[SCENE_COUNT] = {
    "Synthwave Sunset",
    "Synthwave Cruiser",
    "Custom Uploaded Media"
};

static const char *k_car_names[CAR_COUNT] = {
    "Apex NS-Zero",
    "Fujiwara 86",
    "Vice Redhead",
    "Outrun Count-X",
    "Outatime 88",
    "Wangan MK-IV",
    "Bull-Wing GP1"
};

static const char *k_zone_names[ZONE_COUNT] = {
    "Desert",
    "Forest",
    "Synth City",
    "Neon Highway",
    "Red Canyon",
    "Starlight Coast",
    "Cyber Works",
    "Miami",
    "Seattle",
    "Las Vegas",
    "San Francisco",
    "Mexico City",
    "Tokyo",
    "New York City",
    "New Vegas"
};

/* Normal Mode progression mixes frequent default biomes with rarer special cities & rare New Vegas */
static const ZoneId k_normal_rotation[] = {
    ZONE_DESERT, ZONE_HIGHWAY, ZONE_FOREST, ZONE_MIAMI,
    ZONE_CANYON, ZONE_CITY,    ZONE_COAST,  ZONE_TOKYO,
    ZONE_FOREST, ZONE_INDUSTRIAL, ZONE_HIGHWAY, ZONE_VEGAS,
    ZONE_DESERT, ZONE_CITY,    ZONE_CANYON, ZONE_NYC,
    ZONE_COAST,  ZONE_FOREST,  ZONE_INDUSTRIAL, ZONE_SEATTLE,
    ZONE_HIGHWAY, ZONE_DESERT, ZONE_SF,     ZONE_CITY, ZONE_CDMX,
    ZONE_NEW_VEGAS
};

ZoneId config_next_normal_zone(int step_index) {
    int n = (int)(sizeof(k_normal_rotation) / sizeof(k_normal_rotation[0]));
    int idx = step_index % n;
    if (idx < 0) idx += n;
    return k_normal_rotation[idx];
}

static RgbColor lerp_rgb_val(RgbColor a, RgbColor b, float t) {
    RgbColor out;
    out.r = (uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t);
    out.g = (uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t);
    out.b = (uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t);
    return out;
}

void config_blend_palettes(const ZonePalette *a, const ZonePalette *b, float t, ZonePalette *out) {
    if (!a || !b || !out) return;
    if (t <= 0.0f) { *out = *a; return; }
    if (t >= 1.0f) { *out = *b; return; }
    out->ui_accent   = lerp_rgb_val(a->ui_accent,   b->ui_accent,   t);
    out->ui_text     = lerp_rgb_val(a->ui_text,     b->ui_text,     t);
    out->sky_top     = lerp_rgb_val(a->sky_top,     b->sky_top,     t);
    out->sky_horizon = lerp_rgb_val(a->sky_horizon, b->sky_horizon, t);
    out->sun_top     = lerp_rgb_val(a->sun_top,     b->sun_top,     t);
    out->sun_bottom  = lerp_rgb_val(a->sun_bottom,  b->sun_bottom,  t);
    out->grid_color  = lerp_rgb_val(a->grid_color,  b->grid_color,  t);
}

void config_get_theme_palette(ThemePreset preset, ZonePalette *out) {
    if (!out) return;
    if (preset >= 0 && preset < THEME_CUSTOM) {
        *out = k_themes[preset].pal;
    } else {
        *out = k_themes[THEME_OUTRUN_NEON].pal;
    }
}

void config_apply_theme(AppConfig *cfg, ThemePreset preset) {
    if (!cfg) return;
    cfg->theme_preset = preset;
    if (preset >= 0 && preset < THEME_CUSTOM) {
        const ZonePalette *p = &k_themes[preset].pal;
        cfg->ui_accent   = p->ui_accent;
        cfg->ui_text     = p->ui_text;
        cfg->sky_top     = p->sky_top;
        cfg->sky_horizon = p->sky_horizon;
        cfg->sun_top     = p->sun_top;
        cfg->sun_bottom  = p->sun_bottom;
        cfg->grid_color  = p->grid_color;
    }
}

void config_get_effective_palette(const AppConfig *cfg, ZoneId zone, ZonePalette *out) {
    if (!cfg || !out) return;
    if (cfg->theme_preset == THEME_ZONE_AUTO && zone >= 0 && zone < ZONE_COUNT) {
        *out = k_zone_palettes[zone];
        return;
    }
    out->ui_accent   = cfg->ui_accent;
    out->ui_text     = cfg->ui_text;
    out->sky_top     = cfg->sky_top;
    out->sky_horizon = cfg->sky_horizon;
    out->sun_top     = cfg->sun_top;
    out->sun_bottom  = cfg->sun_bottom;
    out->grid_color  = cfg->grid_color;
}

void config_set_defaults(AppConfig *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->game_mode = GAME_MODE_NORMAL;
    cfg->difficulty = DIFF_CHILL;
    cfg->freeplay_zone = ZONE_DESERT;
    cfg->album_end_mode = ALBUM_END_NEXT_ALBUM;

    config_apply_theme(cfg, THEME_ZONE_AUTO);
    cfg->scene_mode = SCENE_SYNTHWAVE_CRUISER;
    cfg->custom_media_index = 0;
    cfg->custom_media_name[0] = '\0';

    cfg->car_model = CAR_APEX_NS_ZERO;
    cfg->car_match_theme = 1;
    cfg->env_objects_enabled = 1;
    cfg->obstacles_enabled = 1;
    cfg->buffs_enabled = 1;
    cfg->buff_rate = BUFF_RATE_AUTO;
    cfg->road_curves_enabled = 1;

    cfg->glow_intensity = 1.2f;
    cfg->grid_speed = 1.0f;
    cfg->steer_speed = 1.0f;
    cfg->max_accel_mult = 5.0f;
    cfg->sfx_volume = 1.4f;
    cfg->sfx_buff_volume = 1.4f;
    cfg->sfx_stun_volume = 1.4f;
    cfg->sfx_pause_volume = 1.4f;
    cfg->menu_music_enabled = 1;
    cfg->bpm_sync_enabled = 1;
    cfg->zone_switch_songs = 1;
    cfg->skip_changes_zone = 1;
    cfg->wave_enabled = 0;
    cfg->wave_amount = 1.0f;
    cfg->custom_tint_enabled = 0;

    cfg->hud_preset = HUD_BOTTOM_LEFT;
    cfg->hud_minimal = 0;
    cfg->hud_x = 16;
    cfg->hud_y = 178;
    cfg->show_speedo = 1;
    cfg->speedo_preset = HUD_BOTTOM_RIGHT;
    cfg->speedo_x = 366;
    cfg->speedo_y = 216;
    cfg->settings_ui_large = 0;
    cfg->show_hud = 1;
    cfg->show_album_art = 1;
    cfg->show_album_name = 1;
    cfg->show_progress_bar = 1;
    cfg->show_audio_meter = 1;
    cfg->show_controls_hint = 1;
}

const char *config_theme_name(ThemePreset preset) {
    if (preset >= 0 && preset < THEME_CUSTOM) {
        return k_themes[preset].name;
    }
    return "Custom RGB";
}

const char *config_hud_preset_name(HudPlacementPreset preset) {
    if (preset >= 0 && preset < HUD_PRESET_COUNT) {
        return k_hud_names[preset];
    }
    return "Bottom Left";
}

const char *config_scene_name(VisualSceneMode mode) {
    if (mode >= 0 && mode < SCENE_COUNT) {
        return k_scene_names[mode];
    }
    return "Synthwave Sunset";
}

const char *config_car_name(CarModel car) {
    if (car >= 0 && car < CAR_COUNT) {
        return k_car_names[car];
    }
    return "Apex NS-Zero";
}

const char *config_zone_name(ZoneId zone) {
    if (zone >= 0 && zone < ZONE_COUNT) {
        return k_zone_names[zone];
    }
    return "Desert";
}

int config_zone_has_sidewalk(ZoneId zone) {
    /* Open nature & desert/coast/highway landscapes have no urban sidewalks */
    return (zone != ZONE_DESERT && zone != ZONE_FOREST &&
            zone != ZONE_HIGHWAY && zone != ZONE_CANYON && zone != ZONE_COAST);
}

const char *config_difficulty_name(DifficultyLevel diff) {
    switch (diff) {
        case DIFF_CRUISE:    return "Cruise";
        case DIFF_TURBO:     return "Turbo";
        case DIFF_OUTRUN:    return "Outrun";
        case DIFF_HYPER:     return "Hyper";
        case DIFF_OVERDRIVE: return "Overdrive";
        case DIFF_NIGHTMARE: return "Nightmare";
        case DIFF_MACH:      return "Mach 3000";
        case DIFF_CHILL:
        default:             return "Chill";
    }
}

const char *config_difficulty_desc(DifficultyLevel diff) {
    switch (diff) {
        case DIFF_CRUISE:    return "Steady midnight highway cruise with smooth curves";
        case DIFF_TURBO:     return "High-octane synth rush — dodge & weave at speed";
        case DIFF_OUTRUN:    return "Classic 80s arcade heat at double baseline speed";
        case DIFF_HYPER:     return "Electric reflexes required under neon laser skies";
        case DIFF_OVERDRIVE: return "Supercharged turbo lanes with rapid lane changers";
        case DIFF_NIGHTMARE: return "Relentless synthwave blur built for true masters";
        case DIFF_MACH:      return "Maximum chrome velocity — blink and you lose it";
        case DIFF_CHILL:
        default:             return "Laid-back sunset drive through glowing horizons";
    }
}

float config_difficulty_speed_mult(DifficultyLevel diff) {
    switch (diff) {
        case DIFF_CRUISE:    return 1.25f;
        case DIFF_TURBO:     return 1.50f;
        case DIFF_OUTRUN:    return 2.00f;
        case DIFF_HYPER:     return 2.50f;
        case DIFF_OVERDRIVE: return 3.00f;
        case DIFF_NIGHTMARE: return 3.75f;
        case DIFF_MACH:      return 4.50f;
        case DIFF_CHILL:
        default:             return 1.00f;
    }
}

float config_difficulty_score_mult(DifficultyLevel diff) {
    switch (diff) {
        case DIFF_CRUISE:    return 1.25f;
        case DIFF_TURBO:     return 1.60f;
        case DIFF_OUTRUN:    return 2.25f;
        case DIFF_HYPER:     return 2.75f;
        case DIFF_OVERDRIVE: return 3.25f;
        case DIFF_NIGHTMARE: return 4.00f;
        case DIFF_MACH:      return 5.00f;
        case DIFF_CHILL:
        default:             return 1.00f;
    }
}

const char *config_buff_rate_name(BuffRateMode rate) {
    switch (rate) {
        case BUFF_RATE_HIGH:   return "High";
        case BUFF_RATE_NORMAL: return "Normal";
        case BUFF_RATE_LOW:    return "Low";
        case BUFF_RATE_RARE:   return "Rare";
        case BUFF_RATE_OFF:    return "OFF";
        case BUFF_RATE_AUTO:
        default:               return "Auto (Diff)";
    }
}

int config_difficulty_buff_percent(DifficultyLevel diff) {
    switch (diff) {
        case DIFF_CHILL:     return 40;
        case DIFF_CRUISE:    return 35;
        case DIFF_TURBO:     return 28;
        case DIFF_OUTRUN:    return 22;
        case DIFF_HYPER:     return 17;
        case DIFF_OVERDRIVE: return 13;
        case DIFF_NIGHTMARE: return 9;
        case DIFF_MACH:      return 6;
        default:             return 35;
    }
}

int config_effective_buff_percent(const AppConfig *cfg) {
    if (!cfg) return 35;
    if (cfg->game_mode == GAME_MODE_NORMAL) {
        return config_difficulty_buff_percent(cfg->difficulty);
    }
    if (!cfg->buffs_enabled || cfg->buff_rate == BUFF_RATE_OFF) return 0;
    switch (cfg->buff_rate) {
        case BUFF_RATE_HIGH:   return 50;
        case BUFF_RATE_NORMAL: return 33;
        case BUFF_RATE_LOW:    return 18;
        case BUFF_RATE_RARE:   return 8;
        case BUFF_RATE_AUTO:
        default:               return config_difficulty_buff_percent(cfg->difficulty);
    }
}

static float parse_sfx_vol(const char *val) {
    float v = (float)atof(val);
    if (v < 0.0f) v = 0.0f;
    if (v > 2.0f) v = 2.0f;
    return v;
}

static int parse_rgb(const char *val, RgbColor *out) {
    int r, g, b;
    if (sscanf(val, "%d,%d,%d", &r, &g, &b) == 3) {
        out->r = (uint8_t)(r < 0 ? 0 : (r > 255 ? 255 : r));
        out->g = (uint8_t)(g < 0 ? 0 : (g > 255 ? 255 : g));
        out->b = (uint8_t)(b < 0 ? 0 : (b > 255 ? 255 : b));
        return 1;
    }
    return 0;
}

int config_load(AppConfig *cfg, const char *path) {
    if (!cfg || !path) return 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = line;
        char *val = eq + 1;

        size_t len = strlen(val);
        while (len > 0 && (val[len - 1] == '\n' || val[len - 1] == '\r')) {
            val[--len] = '\0';
        }

        if (strcmp(key, "game_mode") == 0) {
            int gm = atoi(val);
            if (gm >= 0 && gm <= 2) cfg->game_mode = (GameMode)gm;
        } else if (strcmp(key, "difficulty") == 0) {
            int df = atoi(val);
            if (df >= 0 && df < DIFF_COUNT) cfg->difficulty = (DifficultyLevel)df;
        } else if (strcmp(key, "freeplay_zone") == 0) {
            int z = atoi(val);
            if (z >= 0 && z < ZONE_COUNT) cfg->freeplay_zone = (ZoneId)z;
        } else if (strcmp(key, "album_end_mode") == 0) {
            int ae = atoi(val);
            if (ae >= 0 && ae < ALBUM_END_COUNT) cfg->album_end_mode = (AlbumEndMode)ae;
        } else if (strcmp(key, "theme_preset") == 0) {
            int p = atoi(val);
            if (p >= 0 && p < THEME_COUNT) cfg->theme_preset = (ThemePreset)p;
        } else if (strcmp(key, "ui_accent") == 0)   parse_rgb(val, &cfg->ui_accent);
        else if (strcmp(key, "ui_text") == 0)     parse_rgb(val, &cfg->ui_text);
        else if (strcmp(key, "sky_top") == 0)     parse_rgb(val, &cfg->sky_top);
        else if (strcmp(key, "sky_horizon") == 0) parse_rgb(val, &cfg->sky_horizon);
        else if (strcmp(key, "sun_top") == 0)     parse_rgb(val, &cfg->sun_top);
        else if (strcmp(key, "sun_bottom") == 0)  parse_rgb(val, &cfg->sun_bottom);
        else if (strcmp(key, "grid_color") == 0)  parse_rgb(val, &cfg->grid_color);
        else if (strcmp(key, "scene_mode") == 0) {
            int m = atoi(val);
            if (m >= 0 && m < SCENE_COUNT) cfg->scene_mode = (VisualSceneMode)m;
        } else if (strcmp(key, "custom_media_name") == 0) {
            snprintf(cfg->custom_media_name, sizeof(cfg->custom_media_name), "%s", val);
        } else if (strcmp(key, "car_model") == 0) {
            int c = atoi(val);
            if (c >= 0 && c < CAR_COUNT) cfg->car_model = (CarModel)c;
        } else if (strcmp(key, "car_match_theme") == 0) {
            cfg->car_match_theme = atoi(val) != 0;
        } else if (strcmp(key, "env_objects_enabled") == 0) {
            cfg->env_objects_enabled = atoi(val) != 0;
        } else if (strcmp(key, "obstacles_enabled") == 0) {
            cfg->obstacles_enabled = atoi(val) != 0;
        } else if (strcmp(key, "buffs_enabled") == 0) {
            cfg->buffs_enabled = atoi(val) != 0;
            if (!cfg->buffs_enabled) cfg->buff_rate = BUFF_RATE_OFF;
        } else if (strcmp(key, "buff_rate") == 0) {
            int br = atoi(val);
            if (br >= 0 && br < BUFF_RATE_COUNT) {
                cfg->buff_rate = (BuffRateMode)br;
                cfg->buffs_enabled = (cfg->buff_rate != BUFF_RATE_OFF);
            }
        } else if (strcmp(key, "road_curves_enabled") == 0) {
            cfg->road_curves_enabled = atoi(val) != 0;
        } else if (strcmp(key, "glow_intensity") == 0) {
            cfg->glow_intensity = (float)atof(val);
        } else if (strcmp(key, "grid_speed") == 0) {
            cfg->grid_speed = (float)atof(val);
        } else if (strcmp(key, "steer_speed") == 0) {
            float ss = (float)atof(val);
            if (ss < 0.6f) ss = 0.6f;
            if (ss > 2.5f) ss = 2.5f;
            cfg->steer_speed = ss;
        } else if (strcmp(key, "max_accel_mult") == 0) {
            cfg->max_accel_mult = (float)atof(val);
        } else if (strcmp(key, "sfx_volume") == 0) {
            cfg->sfx_volume = parse_sfx_vol(val);
        } else if (strcmp(key, "sfx_buff_volume") == 0) {
            cfg->sfx_buff_volume = parse_sfx_vol(val);
        } else if (strcmp(key, "sfx_stun_volume") == 0) {
            cfg->sfx_stun_volume = parse_sfx_vol(val);
        } else if (strcmp(key, "sfx_pause_volume") == 0) {
            cfg->sfx_pause_volume = parse_sfx_vol(val);
        } else if (strcmp(key, "menu_music_enabled") == 0) {
            cfg->menu_music_enabled = atoi(val) != 0;
        } else if (strcmp(key, "bpm_sync_enabled") == 0) {
            cfg->bpm_sync_enabled = atoi(val) != 0;
        } else if (strcmp(key, "zone_switch_songs") == 0) {
            int zs = atoi(val);
            if (zs < 0) zs = 0;
            if (zs > 3) zs = 3;
            cfg->zone_switch_songs = zs;
        } else if (strcmp(key, "skip_changes_zone") == 0) {
            cfg->skip_changes_zone = atoi(val) != 0;
        } else if (strcmp(key, "wave_enabled") == 0) {
            cfg->wave_enabled = atoi(val) != 0;
        } else if (strcmp(key, "wave_amount") == 0) {
            cfg->wave_amount = (float)atof(val);
        } else if (strcmp(key, "custom_tint_enabled") == 0) {
            cfg->custom_tint_enabled = atoi(val) != 0;
        } else if (strcmp(key, "hud_preset") == 0) {
            int hp = atoi(val);
            if (hp >= 0 && hp < HUD_PRESET_COUNT) {
                cfg->hud_preset = (HudPlacementPreset)hp;
            }
        } else if (strcmp(key, "hud_minimal") == 0) {
            cfg->hud_minimal = atoi(val) != 0;
        } else if (strcmp(key, "hud_x") == 0) {
            cfg->hud_x = atoi(val);
        } else if (strcmp(key, "hud_y") == 0) {
            cfg->hud_y = atoi(val);
        } else if (strcmp(key, "show_speedo") == 0) {
            cfg->show_speedo = atoi(val) != 0;
        } else if (strcmp(key, "speedo_preset") == 0) {
            int sp = atoi(val);
            if (sp >= 0 && sp < HUD_PRESET_COUNT) cfg->speedo_preset = (HudPlacementPreset)sp;
        } else if (strcmp(key, "speedo_x") == 0) {
            cfg->speedo_x = atoi(val);
        } else if (strcmp(key, "speedo_y") == 0) {
            cfg->speedo_y = atoi(val);
        } else if (strcmp(key, "settings_ui_large") == 0) {
            cfg->settings_ui_large = atoi(val) != 0;
        } else if (strcmp(key, "show_hud") == 0) {
            cfg->show_hud = atoi(val) != 0;
        } else if (strcmp(key, "show_album_art") == 0) {
            cfg->show_album_art = atoi(val) != 0;
        } else if (strcmp(key, "show_album_name") == 0) {
            cfg->show_album_name = atoi(val) != 0;
        } else if (strcmp(key, "show_progress_bar") == 0) {
            cfg->show_progress_bar = atoi(val) != 0;
        } else if (strcmp(key, "show_audio_meter") == 0) {
            cfg->show_audio_meter = atoi(val) != 0;
        } else if (strcmp(key, "show_controls_hint") == 0) {
            cfg->show_controls_hint = atoi(val) != 0;
        }
    }

    fclose(f);
    return 1;
}

int config_save(const AppConfig *cfg, const char *path) {
    if (!cfg || !path) return 0;
    FILE *f = fopen(path, "w");
    if (!f) return 0;

    fprintf(f, "game_mode=%d\n", (int)cfg->game_mode);
    fprintf(f, "difficulty=%d\n", (int)cfg->difficulty);
    fprintf(f, "freeplay_zone=%d\n", (int)cfg->freeplay_zone);
    fprintf(f, "album_end_mode=%d\n", (int)cfg->album_end_mode);
    fprintf(f, "theme_preset=%d\n", (int)cfg->theme_preset);
    fprintf(f, "ui_accent=%d,%d,%d\n", cfg->ui_accent.r, cfg->ui_accent.g, cfg->ui_accent.b);
    fprintf(f, "ui_text=%d,%d,%d\n", cfg->ui_text.r, cfg->ui_text.g, cfg->ui_text.b);
    fprintf(f, "sky_top=%d,%d,%d\n", cfg->sky_top.r, cfg->sky_top.g, cfg->sky_top.b);
    fprintf(f, "sky_horizon=%d,%d,%d\n", cfg->sky_horizon.r, cfg->sky_horizon.g, cfg->sky_horizon.b);
    fprintf(f, "sun_top=%d,%d,%d\n", cfg->sun_top.r, cfg->sun_top.g, cfg->sun_top.b);
    fprintf(f, "sun_bottom=%d,%d,%d\n", cfg->sun_bottom.r, cfg->sun_bottom.g, cfg->sun_bottom.b);
    fprintf(f, "grid_color=%d,%d,%d\n", cfg->grid_color.r, cfg->grid_color.g, cfg->grid_color.b);
    fprintf(f, "scene_mode=%d\n", (int)cfg->scene_mode);
    fprintf(f, "custom_media_name=%s\n", cfg->custom_media_name);
    fprintf(f, "car_model=%d\n", (int)cfg->car_model);
    fprintf(f, "car_match_theme=%d\n", cfg->car_match_theme);
    fprintf(f, "env_objects_enabled=%d\n", cfg->env_objects_enabled);
    fprintf(f, "obstacles_enabled=%d\n", cfg->obstacles_enabled);
    fprintf(f, "buffs_enabled=%d\n", cfg->buffs_enabled);
    fprintf(f, "buff_rate=%d\n", (int)cfg->buff_rate);
    fprintf(f, "road_curves_enabled=%d\n", cfg->road_curves_enabled);
    fprintf(f, "glow_intensity=%.2f\n", cfg->glow_intensity);
    fprintf(f, "grid_speed=%.2f\n", cfg->grid_speed);
    fprintf(f, "steer_speed=%.2f\n", cfg->steer_speed);
    fprintf(f, "max_accel_mult=%.2f\n", cfg->max_accel_mult);
    fprintf(f, "sfx_volume=%.2f\n", cfg->sfx_volume);
    fprintf(f, "sfx_buff_volume=%.2f\n", cfg->sfx_buff_volume);
    fprintf(f, "sfx_stun_volume=%.2f\n", cfg->sfx_stun_volume);
    fprintf(f, "sfx_pause_volume=%.2f\n", cfg->sfx_pause_volume);
    fprintf(f, "menu_music_enabled=%d\n", cfg->menu_music_enabled);
    fprintf(f, "bpm_sync_enabled=%d\n", cfg->bpm_sync_enabled);
    fprintf(f, "zone_switch_songs=%d\n", cfg->zone_switch_songs);
    fprintf(f, "skip_changes_zone=%d\n", cfg->skip_changes_zone);
    fprintf(f, "wave_enabled=%d\n", cfg->wave_enabled);
    fprintf(f, "wave_amount=%.2f\n", cfg->wave_amount);
    fprintf(f, "custom_tint_enabled=%d\n", cfg->custom_tint_enabled);
    fprintf(f, "hud_preset=%d\n", (int)cfg->hud_preset);
    fprintf(f, "hud_minimal=%d\n", cfg->hud_minimal);
    fprintf(f, "hud_x=%d\n", cfg->hud_x);
    fprintf(f, "hud_y=%d\n", cfg->hud_y);
    fprintf(f, "show_speedo=%d\n", cfg->show_speedo);
    fprintf(f, "speedo_preset=%d\n", (int)cfg->speedo_preset);
    fprintf(f, "speedo_x=%d\n", cfg->speedo_x);
    fprintf(f, "speedo_y=%d\n", cfg->speedo_y);
    fprintf(f, "settings_ui_large=%d\n", cfg->settings_ui_large);
    fprintf(f, "show_hud=%d\n", cfg->show_hud);
    fprintf(f, "show_album_art=%d\n", cfg->show_album_art);
    fprintf(f, "show_album_name=%d\n", cfg->show_album_name);
    fprintf(f, "show_progress_bar=%d\n", cfg->show_progress_bar);
    fprintf(f, "show_audio_meter=%d\n", cfg->show_audio_meter);
    fprintf(f, "show_controls_hint=%d\n", cfg->show_controls_hint);

    fclose(f);
    return 1;
}

void config_scores_init(ScoreStore *ss) {
    if (!ss) return;
    memset(ss, 0, sizeof(*ss));
}

int config_scores_load(ScoreStore *ss, const char *path) {
    if (!ss || !path) return 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (strncmp(line, "global_top=", 11) == 0) {
            int v = atoi(line + 11);
            if (v > ss->global_top_score) ss->global_top_score = v;
        } else if (strncmp(line, "album=", 6) == 0) {
            char *sep = strrchr(line + 6, '|');
            if (!sep) continue;
            *sep = '\0';
            const char *aname = line + 6;
            int sc = atoi(sep + 1);
            if (aname[0] && sc > 0) {
                config_record_score(ss, aname, sc);
            }
        }
    }
    fclose(f);
    return 1;
}

int config_scores_save(const ScoreStore *ss, const char *path) {
    if (!ss || !path) return 0;
    FILE *f = fopen(path, "w");
    if (!f) return 0;

    fprintf(f, "global_top=%d\n", ss->global_top_score);
    for (int i = 0; i < ss->album_count; i++) {
        fprintf(f, "album=%s|%d\n", ss->albums[i].name, ss->albums[i].high_score);
    }
    fclose(f);
    return 1;
}

int config_get_album_top_score(const ScoreStore *ss, const char *album_name) {
    if (!ss || !album_name || !album_name[0]) return 0;
    for (int i = 0; i < ss->album_count; i++) {
        if (strcasecmp(ss->albums[i].name, album_name) == 0) {
            return ss->albums[i].high_score;
        }
    }
    return 0;
}

int config_record_score(ScoreStore *ss, const char *album_name, int score) {
    if (!ss || score <= 0) return 0;
    int changed = 0;
    if (score > ss->global_top_score) {
        ss->global_top_score = score;
        changed = 1;
    }
    if (album_name && album_name[0]) {
        int found = -1;
        for (int i = 0; i < ss->album_count; i++) {
            if (strcasecmp(ss->albums[i].name, album_name) == 0) {
                found = i;
                break;
            }
        }
        if (found >= 0) {
            if (score > ss->albums[found].high_score) {
                ss->albums[found].high_score = score;
                changed = 1;
            }
        } else if (ss->album_count < MAX_SCORE_ALBUMS) {
            snprintf(ss->albums[ss->album_count].name, sizeof(ss->albums[0].name), "%s", album_name);
            ss->albums[ss->album_count].high_score = score;
            ss->album_count++;
            changed = 1;
        }
    }
    return changed;
}

static char g_app_dir[256] = "ms0:/PSP/GAME/Synthracer3000";

void config_init_app_dir(const char *argv0) {
    if (!argv0 || !argv0[0]) return;
    const char *last_fwd = strrchr(argv0, '/');
    const char *last_back = strrchr(argv0, '\\');
    const char *sep = (last_fwd && (!last_back || last_fwd > last_back)) ? last_fwd : last_back;
    if (!sep) return;
    size_t len = (size_t)(sep - argv0);
    if (len == 0 || len >= sizeof(g_app_dir)) return;
    memcpy(g_app_dir, argv0, len);
    g_app_dir[len] = '\0';
}

const char *config_get_app_dir(void) {
    return g_app_dir;
}

void config_app_path(char *dst, size_t dst_sz, const char *rel) {
    if (!dst || dst_sz == 0) return;
    if (!rel || !rel[0]) {
        snprintf(dst, dst_sz, "%s", g_app_dir);
    } else {
        snprintf(dst, dst_sz, "%s/%s", g_app_dir, rel);
    }
}
