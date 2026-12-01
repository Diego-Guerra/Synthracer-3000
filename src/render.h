#ifndef RENDER_H
#define RENDER_H

#include "audio.h"
#include "config.h"
#include "media.h"

#define SCREEN_W 480
#define SCREEN_H 272
#define HORIZON_Y 136.0f

typedef enum {
    UI_MODE_MAIN_MENU = 0,
    UI_MODE_DIFFICULTY = 1,
    UI_MODE_PLAYER = 2,
    UI_MODE_PAUSE = 3,
    UI_MODE_PLAYLIST = 4,
    UI_MODE_ALBUMS = 5,
    UI_MODE_ALBUM_PARTS = 6,
    UI_MODE_ZONES = 7,
    UI_MODE_SETTINGS = 8,
    UI_MODE_USB = 9
} UiMode;

typedef struct {
    float stick_x;      /* -1.0 .. +1.0 */
    float stick_y;      /* -1.0 .. +1.0 */
    float cas_yaw_off;  /* Main Menu 3D cassette manual joystick yaw offset */
    float cas_pitch_off;/* Main Menu 3D cassette manual joystick pitch offset */
    float car_x;        /* -1.0 .. +1.0 */
    float car_tilt;     /* -1.0 .. +1.0 */
    int   braking;      /* 1 when holding Square or pulling stick down */
    float throttle_input;/* -1.0 (full brake) .. 0.0 (idle) .. +1.0 (full gas) */
    float accel_mult;   /* progressive forward acceleration multiplier (1.0 .. max) */
    float current_speed;/* live speed multiplier for speedometer HUD */
    int   cas_theme_idx;/* cycles cassette color theme each time Main Menu is entered */
    int   cas_prev_theme_idx;
    float cas_color_blend;
    float cas_swap_anim;
    int   cas_swap_dir;
    float cas_label_timer;
    float hit_timer;    /* short spark burst */
    float stun_timer;   /* > 0 when stunned by obstacle */
    float boost_timer;  /* > 0 when riding a speed boost pad */
    float mult_timer;   /* > 0 when 2X Score Ring multiplier active */
    int   has_shield;   /* 1 when Energy Shield protects car from next hit */
    float shield_hit_fx;/* > 0 flash when shield absorbs an obstacle */
    char  pickup_popup[24];
    float pickup_popup_timer;
    int   collected_ids[8];
    int   collected_head;
    float curve_amp;    /* smooth road curve factor */
    float grid_phase;   /* scrolling grid & world offset */
    float time_sec;     /* active gameplay/visual clock */
    float sky_time;     /* continuous sky/meteor clock */
    float energy;       /* 0.0 .. 1.0 audio RMS */
    float bass;         /* 0.0 .. 1.0 audio bass */

    ZoneId active_zone;
    ZoneId prev_zone;
    ZoneId target_zone;
    int zone_transitioning;
    float zone_blend;   /* 0.0 -> 1.0 smooth fade & prop sink/rise */
    int zone_step_idx;
    int songs_in_zone;
    float zone_splash_timer;
    char zone_splash_name[32];

    int score;
    int constellation_seed;
    int vol_level;      /* 0 .. 15 */
    float vol_bar_timer;
    int sfx_pickup_req;
    int sfx_stun_req;

    int album_fading;
    float fade_alpha;   /* 0.0 = clear, 1.0 = black */

    UiMode ui_mode;
    UiMode return_mode;
    GameMode pending_mode;
    const ScoreStore *scores;
    int diff_cursor;
    int diff_scroll;
    int album_track_cursor;
    int album_track_scroll;
    int main_cursor;
    float menu_afk_timer;
    float menu_afk_blend;
    int pause_cursor;
    int playlist_cursor;
    int playlist_scroll;
    int album_cursor;
    int album_scroll;
    int selected_album_idx;
    int part_cursor;
    int part_scroll;
    int zone_cursor;
    int zone_scroll;
    int settings_cursor;
    int settings_scroll;
    int settings_cat;        /* 0 = Root folders, 1 = Gameplay, 2 = Colors, 3 = HUD/UI, 4 = Audio */
    int settings_root_cursor;

    char toast_msg[96];
    float toast_timer;
    float theme_badge_timer;
    char usb_status[96];
} RenderState;

void render_init(void);
void render_shutdown(void);

void render_upload_cover(const TrackMetadata *meta);
void render_reset_carousel_cache(void);
void render_refresh_album_song_cover(int album_index, int track_index);
void render_run_startup_intro(const AppConfig *cfg);
void render_draw_boot_screen(float progress, const char *status, const AppConfig *cfg);
void render_frame(const AppConfig *cfg,
                  RenderState *st,
                  const TrackMetadata *meta,
                  const LoopingMedia *custom_media);

typedef enum {
    SETTING_SCENE = 0,
    SETTING_ZONE,
    SETTING_CAR,
    SETTING_CAR_THEME,
    SETTING_ENV,
    SETTING_OBS,
    SETTING_BUFFS,
    SETTING_CURVES,
    SETTING_MEDIA,
    SETTING_THEME,
    SETTING_UI_SIZE,
    SETTING_GLOW,
    SETTING_SPEED,
    SETTING_STEER_SPEED,
    SETTING_MAX_ACCEL,
    SETTING_SFX_VOL,
    SETTING_SFX_BUFF_VOL,
    SETTING_SFX_STUN_VOL,
    SETTING_SFX_PAUSE_VOL,
    SETTING_MENU_BGM,
    SETTING_BPM_SYNC,
    SETTING_ZONE_CYCLE,
    SETTING_SKIP_ZONE,
    SETTING_WAVE,
    SETTING_WAVE_AMT,
    SETTING_TINT,
    SETTING_ALBUM_END,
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
    SETTING_SHOW_HINT,
    SETTING_ACCENT_R,
    SETTING_ACCENT_G,
    SETTING_ACCENT_B,
    SETTING_GRID_R,
    SETTING_GRID_G,
    SETTING_GRID_B,
    SETTING_USB_UPLOAD,
    SETTING_RESCAN,
    SETTING_SAVE,
    SETTING_CAT_GAMEPLAY,
    SETTING_CAT_COLORS,
    SETTING_CAT_UI,
    SETTING_CAT_AUDIO
} SettingId;

int render_settings_item_count(const AppConfig *cfg, int cat);
SettingId render_get_setting_id(const AppConfig *cfg, int cat, int idx);
int render_menu_visible_rows(const AppConfig *cfg);

#endif
