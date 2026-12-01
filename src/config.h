#ifndef CONFIG_H
#define CONFIG_H

#include <stddef.h>
#include <stdint.h>

#define MAX_CUSTOM_MEDIA_NAME 128

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} RgbColor;

typedef enum {
    GAME_MODE_NORMAL = 0,
    GAME_MODE_FREEPLAY = 1,
    GAME_MODE_DISPLAY = 2
} GameMode;

typedef enum {
    DIFF_CHILL = 0,
    DIFF_CRUISE = 1,
    DIFF_TURBO = 2,
    DIFF_OUTRUN = 3,
    DIFF_HYPER = 4,
    DIFF_OVERDRIVE = 5,
    DIFF_NIGHTMARE = 6,
    DIFF_MACH = 7,
    DIFF_COUNT = 8
} DifficultyLevel;

typedef enum {
    ZONE_DESERT = 0,
    ZONE_FOREST = 1,
    ZONE_CITY = 2,
    ZONE_HIGHWAY = 3,
    ZONE_CANYON = 4,
    ZONE_COAST = 5,
    ZONE_INDUSTRIAL = 6,
    ZONE_MIAMI = 7,
    ZONE_SEATTLE = 8,
    ZONE_VEGAS = 9,
    ZONE_SF = 10,
    ZONE_CDMX = 11,
    ZONE_TOKYO = 12,
    ZONE_NYC = 13,
    ZONE_NEW_VEGAS = 14,
    ZONE_COUNT = 15
} ZoneId;

typedef enum {
    ALBUM_END_NEXT_ALBUM = 0,
    ALBUM_END_FADE_MENU = 1,
    ALBUM_END_COUNT = 2
} AlbumEndMode;

/* Built-in visual modes; SCENE_CUSTOM_MEDIA is Freeplay-only. */
typedef enum {
    SCENE_SYNTHWAVE_SUNSET = 0,
    SCENE_SYNTHWAVE_CRUISER = 1,
    SCENE_CUSTOM_MEDIA = 2,
    SCENE_COUNT = 3
} VisualSceneMode;

typedef enum {
    BUFF_RATE_AUTO = 0,
    BUFF_RATE_HIGH = 1,
    BUFF_RATE_NORMAL = 2,
    BUFF_RATE_LOW = 3,
    BUFF_RATE_RARE = 4,
    BUFF_RATE_OFF = 5,
    BUFF_RATE_COUNT = 6
} BuffRateMode;

/* Parody sports car models for Synthwave Cruiser mode. */
typedef enum {
    CAR_APEX_NS_ZERO = 0,   /* NSX-inspired */
    CAR_FUJIWARA_86 = 1,    /* AE86 Initial D-inspired */
    CAR_VICE_REDHEAD = 2,   /* Testarossa Miami Vice-inspired */
    CAR_OUTRUN_COUNTX = 3,  /* Countach-inspired */
    CAR_OUTATIME_DMC = 4,   /* DeLorean-inspired */
    CAR_SUPRA_MK4 = 5,      /* A80 Supra-inspired */
    CAR_RB_HONDA_F1 = 6,    /* Red Bull / Honda F1 open-wheel */
    CAR_COUNT = 7
} CarModel;

typedef enum {
    HUD_BOTTOM_LEFT = 0,
    HUD_BOTTOM_CENTER = 1,
    HUD_TOP_LEFT = 2,
    HUD_TOP_RIGHT = 3,
    HUD_CENTER_CARD = 4,
    HUD_CUSTOM = 5,
    HUD_BOTTOM_RIGHT = 6,
    HUD_PRESET_COUNT = 7
} HudPlacementPreset;

typedef enum {
    THEME_ZONE_AUTO = 0,
    THEME_OUTRUN_NEON = 1,
    THEME_SUNSET_GOLD = 2,
    THEME_CYBER_CYAN = 3,
    THEME_VAPOR_PURPLE = 4,
    THEME_CRIMSON_NIGHT = 5,
    THEME_VICE = 6,
    THEME_HOTLINE = 7,
    THEME_INITIAL_MIDNIGHT = 8,
    THEME_MATRIX_PHOSPHOR = 9,
    THEME_LASER_LIME = 10,
    THEME_MONOCHROME_CRT = 11,
    THEME_MIKU = 12,
    THEME_TETO = 13,
    THEME_NERU = 14,
    THEME_GUMI = 15,
    THEME_KAGAMINE = 16,
    THEME_LUKA = 17,
    THEME_KAITO = 18,
    THEME_CUSTOM = 19,
    THEME_COUNT = 20
} ThemePreset;

typedef struct {
    RgbColor ui_accent;
    RgbColor ui_text;
    RgbColor sky_top;
    RgbColor sky_horizon;
    RgbColor sun_top;
    RgbColor sun_bottom;
    RgbColor grid_color;
} ZonePalette;

typedef struct {
    GameMode game_mode;
    DifficultyLevel difficulty;
    ZoneId freeplay_zone;
    AlbumEndMode album_end_mode;

    ThemePreset theme_preset;
    RgbColor ui_accent;
    RgbColor ui_text;
    RgbColor sky_top;
    RgbColor sky_horizon;
    RgbColor sun_top;
    RgbColor sun_bottom;
    RgbColor grid_color;

    VisualSceneMode scene_mode;
    int custom_media_index;
    char custom_media_name[MAX_CUSTOM_MEDIA_NAME];

    /* Cruiser & environment options */
    CarModel car_model;
    int car_match_theme;     /* 1 = match active theme, 0 = IRL-inspired colors */
    int env_objects_enabled; /* Freeplay toggle (always ON in Normal Mode) */
    int obstacles_enabled;   /* Freeplay toggle (always ON in Normal Mode) */
    int buffs_enabled;       /* Freeplay toggle (always ON in Normal Mode) */
    BuffRateMode buff_rate;  /* Freeplay buff spawn frequency (Normal Mode uses BUFF_RATE_AUTO) */
    int road_curves_enabled; /* 1 = winding synthwave curves */

    /* Visual dynamics */
    float glow_intensity;    /* Pulse/glow power (always changeable) */
    float grid_speed;
    float steer_speed;       /* Freeplay lateral steering speed multiplier (0.6f..2.5f) */
    float max_accel_mult;    /* Freeplay cap for progressive forward stick boost (5.0f default, 0.0f = Unlimited) */
    float sfx_volume;        /* 0.0f .. 2.0f retro UI/menu SFX gain */
    float sfx_buff_volume;   /* 0.0f .. 2.0f pickup/buff SFX gain (0 = OFF) */
    float sfx_stun_volume;   /* 0.0f .. 2.0f obstacle stun SFX gain (0 = OFF) */
    float sfx_pause_volume;  /* 0.0f .. 2.0f pause/resume SFX gain (0 = OFF) */
    int menu_music_enabled;  /* 1 = play synthwave bassline in Main Menu */
    int bpm_sync_enabled;
    int zone_switch_songs;   /* 0 = OFF, 1/2/3 = switch zone every N songs */
    int skip_changes_zone;   /* 1 = skipping a song also advances zone */
    int wave_enabled;        /* Freeplay only */
    float wave_amount;
    int custom_tint_enabled;

    /* HUD & Menu layout */
    HudPlacementPreset hud_preset;
    int hud_minimal;         /* 0 = Normal HUD, 1 = Minimal size at chosen position */
    int hud_x;
    int hud_y;
    int show_speedo;
    HudPlacementPreset speedo_preset;
    int speedo_x;
    int speedo_y;
    int settings_ui_large;
    int show_hud;
    int show_album_art;
    int show_album_name;
    int show_progress_bar;
    int show_audio_meter;
    int show_controls_hint;
} AppConfig;

void config_set_defaults(AppConfig *cfg);
void config_apply_theme(AppConfig *cfg, ThemePreset preset);
void config_get_theme_palette(ThemePreset preset, ZonePalette *out);
void config_get_effective_palette(const AppConfig *cfg, ZoneId zone, ZonePalette *out);
void config_blend_palettes(const ZonePalette *a, const ZonePalette *b, float t, ZonePalette *out);
ZoneId config_next_normal_zone(int step_index);
const char *config_theme_name(ThemePreset preset);
const char *config_hud_preset_name(HudPlacementPreset preset);
const char *config_scene_name(VisualSceneMode mode);
const char *config_car_name(CarModel car);
const char *config_zone_name(ZoneId zone);
int config_zone_has_sidewalk(ZoneId zone);
const char *config_difficulty_name(DifficultyLevel diff);
const char *config_difficulty_desc(DifficultyLevel diff);
float config_difficulty_speed_mult(DifficultyLevel diff);
float config_difficulty_score_mult(DifficultyLevel diff);
const char *config_buff_rate_name(BuffRateMode rate);
int config_difficulty_buff_percent(DifficultyLevel diff);
int config_effective_buff_percent(const AppConfig *cfg);

#define MAX_SCORE_ALBUMS 128

typedef struct {
    char name[128];
    int high_score;
} AlbumScoreEntry;

typedef struct {
    int global_top_score;
    int album_count;
    AlbumScoreEntry albums[MAX_SCORE_ALBUMS];
} ScoreStore;

void config_init_app_dir(const char *argv0);
const char *config_get_app_dir(void);
void config_app_path(char *dst, size_t dst_sz, const char *rel);

int config_load(AppConfig *cfg, const char *path);
int config_save(const AppConfig *cfg, const char *path);

void config_scores_init(ScoreStore *ss);
int config_scores_load(ScoreStore *ss, const char *path);
int config_scores_save(const ScoreStore *ss, const char *path);
int config_get_album_top_score(const ScoreStore *ss, const char *album_name);
int config_record_score(ScoreStore *ss, const char *album_name, int score);

#endif
