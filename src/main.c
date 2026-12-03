#include "audio.h"
#include "config.h"
#include "media.h"
#include "render.h"
#include "world.h"

#include <kubridge.h>
#include <pspctrl.h>
#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PSP_MODULE_INFO("Synthracer", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

extern int volmon_get_state(unsigned int *out_btns, int *out_vol);
static int g_volmon_ready = 0;
static int g_manual_skip_req = 0;

static char g_config_path[288] = "ms0:/PSP/GAME/Synthracer3000/settings.cfg";
static const char *k_config_fallback = "settings.cfg";
static char g_scores_path[288] = "ms0:/PSP/GAME/Synthracer3000/scores.cfg";
static const char *k_scores_fallback = "scores.cfg";

static ScoreStore g_scores;
static int g_scores_dirty = 0;

static void flush_high_scores(void) {
    if (!g_scores_dirty) return;
    if (!config_scores_save(&g_scores, g_scores_path)) {
        config_scores_save(&g_scores, k_scores_fallback);
    }
    g_scores_dirty = 0;
}

static volatile int g_app_running = 1;

static int exit_callback(int arg1, int arg2, void *common) {
    g_app_running = 0;
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void) {
    int thid = sceKernelCreateThread("CallbackThread", callback_thread, 0x11, 0xFA0, 0, NULL);
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);
}

static void set_toast(RenderState *st, const char *msg) {
    snprintf(st->toast_msg, sizeof(st->toast_msg), "%s", msg);
    st->toast_timer = 2.4f;
}

static void trigger_zone_splash(RenderState *st, ZoneId zone) {
    snprintf(st->zone_splash_name, sizeof(st->zone_splash_name), "%s", config_zone_name(zone));
    st->zone_splash_timer = 1.5f;
}

static void begin_zone_transition(RenderState *st, ZoneId next_zone) {
    if (next_zone == st->active_zone && !st->zone_transitioning) {
        trigger_zone_splash(st, next_zone);
        return;
    }
    st->prev_zone = st->active_zone;
    st->target_zone = next_zone;
    st->zone_transitioning = 1;
    st->zone_blend = 0.0f;
    trigger_zone_splash(st, next_zone);
}

static float clampf_val(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static uint8_t step_u8(uint8_t cur, int delta) {
    int v = (int)cur + delta;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return (uint8_t)v;
}

static void load_selected_custom_media(AppConfig *cfg, LoopingMedia *media, RenderState *st) {
    int count = media_get_count();
    if (count <= 0) {
        media_unload(media);
        return;
    }
    if (cfg->custom_media_index < 0 || cfg->custom_media_index >= count) {
        cfg->custom_media_index = 0;
    }
    const MediaEntry *me = media_get_entry(cfg->custom_media_index);
    if (me) {
        snprintf(cfg->custom_media_name, sizeof(cfg->custom_media_name), "%s", me->name);
        if (!media_load(media, me->path)) {
            set_toast(st, "Failed to load media file");
        }
    }
}

static void boot_progress_cb(float progress, const char *status, void *userdata) {
    render_draw_boot_screen(progress, status, (const AppConfig *)userdata);
}

static void rescan_all_media(AppConfig *cfg, LoopingMedia *media, RenderState *st, int force_rescan) {
    render_draw_boot_screen(0.02f, force_rescan ? "Searching drive for MP3s & albums..." : "Checking saved library manifest...", cfg);
    audio_build_boot_cache_mode(boot_progress_cb, cfg, force_rescan);
    render_draw_boot_screen(0.95f, "Scanning custom media files...", cfg);
    int songs = audio_get_track_count();
    int albums = audio_get_album_count();
    int visuals = media_scan_files();
    if (cfg->custom_media_name[0]) {
        int found = media_find_by_name(cfg->custom_media_name);
        if (found >= 0) cfg->custom_media_index = found;
    }
    if (cfg->game_mode != GAME_MODE_NORMAL && cfg->scene_mode == SCENE_CUSTOM_MEDIA) {
        load_selected_custom_media(cfg, media, st);
    }
    render_draw_boot_screen(1.0f, "Ready!", cfg);
    char msg[96];
    snprintf(msg, sizeof(msg), "%d MP3(s), %d album(s), %d visual(s)", songs, albums, visuals);
    set_toast(st, msg);
}

static void enter_main_menu(RenderState *st) {
    flush_high_scores();
    st->ui_mode = UI_MODE_MAIN_MENU;
    st->menu_afk_timer = 0.0f;
    st->menu_afk_blend = 0.0f;
    st->cas_prev_theme_idx = st->cas_theme_idx;
    st->cas_theme_idx = (st->cas_theme_idx + 1) % (THEME_CUSTOM - THEME_OUTRUN_NEON);
    st->cas_color_blend = 1.0f;
    st->cas_swap_anim = 0.0f;
    st->cas_label_timer = 0.0f;
}

static void start_game_session(AppConfig *cfg, LoopingMedia *media, RenderState *st, GameMode mode, int start_track) {
    cfg->game_mode = mode;
    st->zone_transitioning = 0;
    st->zone_blend = 0.0f;
    if (mode == GAME_MODE_NORMAL) {
        cfg->scene_mode = SCENE_SYNTHWAVE_CRUISER;
        st->zone_step_idx = 0;
        st->active_zone = config_next_normal_zone(0);
        st->songs_in_zone = -1;
        trigger_zone_splash(st, st->active_zone);
    } else if (mode == GAME_MODE_DISPLAY) {
        if (cfg->scene_mode == SCENE_CUSTOM_MEDIA && !media->loaded) {
            load_selected_custom_media(cfg, media, st);
        }
        st->zone_step_idx = 0;
        st->active_zone = cfg->freeplay_zone;
        st->songs_in_zone = -1;
        trigger_zone_splash(st, st->active_zone);
    } else {
        if (cfg->scene_mode == SCENE_CUSTOM_MEDIA && !media->loaded) {
            load_selected_custom_media(cfg, media, st);
        }
        st->active_zone = cfg->freeplay_zone;
        trigger_zone_splash(st, cfg->freeplay_zone);
    }

    st->score = 0;
    st->accel_mult = 1.0f;
    st->braking = 0;
    st->stun_timer = 0.0f;
    st->boost_timer = 0.0f;
    st->mult_timer = 0.0f;
    st->has_shield = 0;
    st->shield_hit_fx = 0.0f;
    st->pickup_popup[0] = '\0';
    st->pickup_popup_timer = 0.0f;
    st->collected_head = 0;
    for (int ci = 0; ci < 8; ci++) st->collected_ids[ci] = -999999;
    st->album_fading = 0;
    st->fade_alpha = 0.0f;
    audio_set_fade_gain(1.0f);

    int tc = audio_get_track_count();
    if (tc > 0) {
        if (start_track < 0 || start_track >= tc) start_track = 0;
        audio_play_track(start_track);
    }
    audio_set_paused(0);
    st->ui_mode = UI_MODE_PLAYER;
}

static void enter_usb_mode(AppConfig *cfg, RenderState *st, UiMode return_to) {
    int active = usb_mode_toggle(st->usb_status, sizeof(st->usb_status));
    if (active) {
        st->return_mode = return_to;
        st->ui_mode = UI_MODE_USB;
    } else {
        set_toast(st, st->usb_status);
        (void)cfg;
    }
}

static void sync_audio_sfx_volumes(const AppConfig *cfg) {
    audio_set_sfx_category_volumes(cfg->sfx_volume,
                                   cfg->sfx_buff_volume,
                                   cfg->sfx_stun_volume,
                                   cfg->sfx_pause_volume);
}

static void apply_setting_delta(AppConfig *cfg, LoopingMedia *media, RenderState *st, SettingId sid, int dir) {
    switch (sid) {
        case SETTING_SCENE:
            cfg->scene_mode = (VisualSceneMode)((cfg->scene_mode + dir + SCENE_COUNT) % SCENE_COUNT);
            if (cfg->scene_mode == SCENE_CUSTOM_MEDIA && !media->loaded) {
                load_selected_custom_media(cfg, media, st);
            }
            break;
        case SETTING_ZONE:
            cfg->freeplay_zone = (ZoneId)((cfg->freeplay_zone + dir + ZONE_COUNT) % ZONE_COUNT);
            if (st->return_mode == UI_MODE_MAIN_MENU || st->return_mode == UI_MODE_DIFFICULTY) {
                st->active_zone = cfg->freeplay_zone;
                st->zone_transitioning = 0;
            } else {
                begin_zone_transition(st, cfg->freeplay_zone);
            }
            break;
        case SETTING_CAR:
            cfg->car_model = (CarModel)((cfg->car_model + dir + CAR_COUNT) % CAR_COUNT);
            break;
        case SETTING_CAR_THEME:
            cfg->car_match_theme = !cfg->car_match_theme;
            break;
        case SETTING_ENV:
            cfg->env_objects_enabled = !cfg->env_objects_enabled;
            break;
        case SETTING_OBS:
            cfg->obstacles_enabled = !cfg->obstacles_enabled;
            break;
        case SETTING_BUFFS:
            cfg->buff_rate = (BuffRateMode)((cfg->buff_rate + dir + BUFF_RATE_COUNT) % BUFF_RATE_COUNT);
            cfg->buffs_enabled = (cfg->buff_rate != BUFF_RATE_OFF);
            break;
        case SETTING_CURVES:
            cfg->road_curves_enabled = !cfg->road_curves_enabled;
            break;
        case SETTING_MEDIA: {
            int mc = media_get_count();
            if (mc > 0) {
                cfg->custom_media_index = (cfg->custom_media_index + dir + mc) % mc;
                load_selected_custom_media(cfg, media, st);
            }
            break;
        }
        case SETTING_THEME: {
            int tp = (cfg->theme_preset + dir + THEME_CUSTOM) % THEME_CUSTOM;
            config_apply_theme(cfg, (ThemePreset)tp);
            st->theme_badge_timer = 0.95f;
            break;
        }
        case SETTING_UI_SIZE:
            cfg->settings_ui_large = !cfg->settings_ui_large;
            break;
        case SETTING_GLOW:
            cfg->glow_intensity = clampf_val(cfg->glow_intensity + (float)dir * 0.2f, 0.0f, 2.0f);
            break;
        case SETTING_SPEED:
            cfg->grid_speed = clampf_val(cfg->grid_speed + (float)dir * 0.2f, 0.2f, 3.0f);
            break;
        case SETTING_STEER_SPEED:
            cfg->steer_speed = clampf_val(cfg->steer_speed + (float)dir * 0.2f, 0.6f, 2.5f);
            break;
        case SETTING_MAX_ACCEL: {
            static const float k_caps[7] = { 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 0.0f };
            int cur = 5;
            for (int k = 0; k < 7; k++) {
                if (fabsf(cfg->max_accel_mult - k_caps[k]) < 0.1f) { cur = k; break; }
            }
            cur = (cur + dir + 7) % 7;
            cfg->max_accel_mult = k_caps[cur];
            break;
        }
        case SETTING_SFX_VOL:
            cfg->sfx_volume = clampf_val(cfg->sfx_volume + (float)dir * 0.2f, 0.0f, 2.0f);
            sync_audio_sfx_volumes(cfg);
            break;
        case SETTING_SFX_BUFF_VOL:
            cfg->sfx_buff_volume = clampf_val(cfg->sfx_buff_volume + (float)dir * 0.2f, 0.0f, 2.0f);
            sync_audio_sfx_volumes(cfg);
            break;
        case SETTING_SFX_STUN_VOL:
            cfg->sfx_stun_volume = clampf_val(cfg->sfx_stun_volume + (float)dir * 0.2f, 0.0f, 2.0f);
            sync_audio_sfx_volumes(cfg);
            break;
        case SETTING_SFX_PAUSE_VOL:
            cfg->sfx_pause_volume = clampf_val(cfg->sfx_pause_volume + (float)dir * 0.2f, 0.0f, 2.0f);
            sync_audio_sfx_volumes(cfg);
            break;
        case SETTING_MENU_BGM:
            cfg->menu_music_enabled = !cfg->menu_music_enabled;
            break;
        case SETTING_BPM_SYNC:
            cfg->bpm_sync_enabled = !cfg->bpm_sync_enabled;
            break;
        case SETTING_ZONE_CYCLE:
            cfg->zone_switch_songs = (cfg->zone_switch_songs + dir + 4) % 4;
            break;
        case SETTING_SKIP_ZONE:
            cfg->skip_changes_zone = !cfg->skip_changes_zone;
            break;
        case SETTING_WAVE:
            cfg->wave_enabled = !cfg->wave_enabled;
            break;
        case SETTING_WAVE_AMT:
            cfg->wave_amount = clampf_val(cfg->wave_amount + (float)dir * 0.2f, 0.0f, 2.0f);
            break;
        case SETTING_TINT:
            cfg->custom_tint_enabled = !cfg->custom_tint_enabled;
            break;
        case SETTING_ALBUM_END:
            cfg->album_end_mode = (AlbumEndMode)((cfg->album_end_mode + 1) % ALBUM_END_COUNT);
            break;
        case SETTING_SHOW_HUD:
            cfg->show_hud = !cfg->show_hud;
            break;
        case SETTING_HUD_SIZE:
            cfg->hud_minimal = !cfg->hud_minimal;
            cfg->show_hud = 1;
            break;
        case SETTING_HUD_LAYOUT:
            cfg->hud_preset = (HudPlacementPreset)((cfg->hud_preset + dir + HUD_PRESET_COUNT) % HUD_PRESET_COUNT);
            cfg->show_hud = 1;
            break;
        case SETTING_HUD_X:
            cfg->hud_preset = HUD_CUSTOM;
            cfg->hud_x += dir * 8;
            if (cfg->hud_x < 0) cfg->hud_x = 0;
            if (cfg->hud_x > 300) cfg->hud_x = 300;
            cfg->show_hud = 1;
            break;
        case SETTING_HUD_Y:
            cfg->hud_preset = HUD_CUSTOM;
            cfg->hud_y += dir * 8;
            if (cfg->hud_y < 0) cfg->hud_y = 0;
            if (cfg->hud_y > 220) cfg->hud_y = 220;
            cfg->show_hud = 1;
            break;
        case SETTING_SHOW_SPEEDO:
            cfg->show_speedo = !cfg->show_speedo;
            break;
        case SETTING_SPEEDO_LAYOUT:
            cfg->speedo_preset = (HudPlacementPreset)((cfg->speedo_preset + dir + HUD_PRESET_COUNT) % HUD_PRESET_COUNT);
            cfg->show_speedo = 1;
            break;
        case SETTING_SPEEDO_X:
            cfg->speedo_preset = HUD_CUSTOM;
            cfg->speedo_x += dir * 8;
            if (cfg->speedo_x < 0) cfg->speedo_x = 0;
            if (cfg->speedo_x > 376) cfg->speedo_x = 376;
            cfg->show_speedo = 1;
            break;
        case SETTING_SPEEDO_Y:
            cfg->speedo_preset = HUD_CUSTOM;
            cfg->speedo_y += dir * 8;
            if (cfg->speedo_y < 0) cfg->speedo_y = 0;
            if (cfg->speedo_y > 220) cfg->speedo_y = 220;
            cfg->show_speedo = 1;
            break;
        case SETTING_SHOW_ART:   cfg->show_album_art = !cfg->show_album_art; cfg->show_hud = 1; break;
        case SETTING_SHOW_ALBUM: cfg->show_album_name = !cfg->show_album_name; cfg->show_hud = 1; break;
        case SETTING_SHOW_BAR:   cfg->show_progress_bar = !cfg->show_progress_bar; cfg->show_hud = 1; break;
        case SETTING_SHOW_METER: cfg->show_audio_meter = !cfg->show_audio_meter; cfg->show_hud = 1; break;
        case SETTING_SHOW_HINT:  cfg->show_controls_hint = !cfg->show_controls_hint; break;
        case SETTING_ACCENT_R:   cfg->ui_accent.r = step_u8(cfg->ui_accent.r, dir * 16); cfg->theme_preset = THEME_CUSTOM; st->theme_badge_timer = 0.95f; break;
        case SETTING_ACCENT_G:   cfg->ui_accent.g = step_u8(cfg->ui_accent.g, dir * 16); cfg->theme_preset = THEME_CUSTOM; st->theme_badge_timer = 0.95f; break;
        case SETTING_ACCENT_B:   cfg->ui_accent.b = step_u8(cfg->ui_accent.b, dir * 16); cfg->theme_preset = THEME_CUSTOM; st->theme_badge_timer = 0.95f; break;
        case SETTING_GRID_R:     cfg->grid_color.r = step_u8(cfg->grid_color.r, dir * 16); cfg->theme_preset = THEME_CUSTOM; st->theme_badge_timer = 0.95f; break;
        case SETTING_GRID_G:     cfg->grid_color.g = step_u8(cfg->grid_color.g, dir * 16); cfg->theme_preset = THEME_CUSTOM; st->theme_badge_timer = 0.95f; break;
        case SETTING_GRID_B:     cfg->grid_color.b = step_u8(cfg->grid_color.b, dir * 16); cfg->theme_preset = THEME_CUSTOM; st->theme_badge_timer = 0.95f; break;
        default: break;
    }
}

static void update_simulation(const SceCtrlData *pad, const AppConfig *cfg, RenderState *st, float dt_sec) {
    st->sky_time += dt_sec;

    /* Volume hardware buttons (via kernel volmon.prx when available) show bottom-edge segmented bar */
    static int last_hw_vol = -1;
    static float vol_step_cd = 0.0f;
    if (vol_step_cd > 0.0f) vol_step_cd -= dt_sec;

    unsigned int hw_btns = pad->Buttons;
    int hw_vol = -1;
    if (g_volmon_ready) {
        volmon_get_state(&hw_btns, &hw_vol);
    }

    if (hw_vol >= 0 && hw_vol <= 30) {
        int seg = (hw_vol == 0) ? 0 : ((hw_vol + 1) / 2);
        if (last_hw_vol == -1) {
            last_hw_vol = hw_vol;
            st->vol_level = seg;
        } else if (hw_vol != last_hw_vol || (hw_btns & (PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN))) {
            last_hw_vol = hw_vol;
            st->vol_level = seg;
            st->vol_bar_timer = 2.0f;
        }
    } else if ((hw_btns & (PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN)) && vol_step_cd <= 0.0f) {
        if ((hw_btns & PSP_CTRL_VOLUP) && st->vol_level < 15) st->vol_level++;
        if ((hw_btns & PSP_CTRL_VOLDOWN) && st->vol_level > 0) st->vol_level--;
        st->vol_bar_timer = 2.0f;
        vol_step_cd = 0.09f;
    }

    if (st->vol_bar_timer > 0.0f)    st->vol_bar_timer -= dt_sec;
    if (st->toast_timer > 0.0f)      st->toast_timer -= dt_sec;
    if (st->theme_badge_timer > 0.0f) st->theme_badge_timer -= dt_sec;

    /* Pause simulation cleanly when paused or browsing menus */
    if (st->ui_mode != UI_MODE_PLAYER && st->ui_mode != UI_MODE_MAIN_MENU) {
        st->menu_afk_timer = 0.0f;
        st->menu_afk_blend = 0.0f;
        return;
    }

    float raw_x = ((float)pad->Lx - 128.0f) / 128.0f;
    float raw_y = ((float)pad->Ly - 128.0f) / 128.0f;
    if (fabsf(raw_x) < 0.16f) raw_x = 0.0f;
    if (fabsf(raw_y) < 0.16f) raw_y = 0.0f;

    if (st->ui_mode == UI_MODE_MAIN_MENU) {
        /* 25s button-inactivity screensaver; joystick rotates cassette (+ Circle turbo) and side arrows swap palette without waking AFK */
        unsigned int ignore_afk = (PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
        if (raw_x != 0.0f || raw_y != 0.0f) ignore_afk |= PSP_CTRL_CIRCLE;
        unsigned int wake_mask = (st->menu_afk_timer >= 25.0f || st->menu_afk_blend > 0.25f)
            ? ~ignore_afk
            : 0xFFFFFFFFu;
        if (pad->Buttons & wake_mask) {
            st->menu_afk_timer = 0.0f;
        } else {
            st->menu_afk_timer += dt_sec;
            if (st->menu_afk_timer > 30.0f) st->menu_afk_timer = 30.0f;
        }
        float afk_target = (st->menu_afk_timer >= 25.0f) ? 1.0f : 0.0f;
        if (st->menu_afk_blend < afk_target) {
            st->menu_afk_blend = fminf(1.0f, st->menu_afk_blend + dt_sec * 1.45f);
        } else if (st->menu_afk_blend > afk_target) {
            st->menu_afk_blend = fmaxf(0.0f, st->menu_afk_blend - dt_sec * 4.0f);
        }
        if (st->cas_color_blend < 1.0f) {
            st->cas_color_blend = fminf(1.0f, st->cas_color_blend + dt_sec * 2.4f);
        }
        if (st->cas_swap_anim > 0.0f) {
            st->cas_swap_anim = fmaxf(0.0f, st->cas_swap_anim - dt_sec * 2.3f);
        }
        if (st->cas_label_timer > 0.0f) {
            st->cas_label_timer = fmaxf(0.0f, st->cas_label_timer - dt_sec);
        }
    } else {
        st->menu_afk_timer = 0.0f;
        st->menu_afk_blend = 0.0f;
    }

    int is_display = (cfg->game_mode == GAME_MODE_DISPLAY);
    int dpad_drive = (!is_display && st->ui_mode == UI_MODE_PLAYER);
    float dpad_x = dpad_drive
        ? (((pad->Buttons & PSP_CTRL_RIGHT) ? 1.0f : 0.0f) - ((pad->Buttons & PSP_CTRL_LEFT) ? 1.0f : 0.0f))
        : 0.0f;
    int dpad_up   = dpad_drive && (pad->Buttons & PSP_CTRL_UP);
    int dpad_down = dpad_drive && (pad->Buttons & PSP_CTRL_DOWN);
    float drive_x = clampf_val(raw_x + dpad_x, -1.0f, 1.0f);
    float drive_y = dpad_down ? 1.0f : (dpad_up ? -1.0f : raw_y);

    st->stick_x = st->stick_x * 0.80f + drive_x * 0.20f;
    st->stick_y = st->stick_y * 0.80f + (-drive_y) * 0.20f;

    float bpm_mult = 1.0f;
    if (cfg->bpm_sync_enabled) {
        if (audio_is_playing() && !audio_is_paused()) {
            /* Stronger BPM sensitivity so tempo changes noticeably drive speed */
            float ratio = audio_get_bpm() / 115.0f;
            bpm_mult = powf(ratio, 1.45f);
            if (bpm_mult < 0.55f) bpm_mult = 0.55f;
            if (bpm_mult > 2.35f) bpm_mult = 2.35f;
        } else if (audio_is_paused()) {
            bpm_mult = 0.25f;
        }
    }
    float stun_mul = (st->stun_timer > 0.0f) ? 0.42f : 1.0f;
    float boost_mul = (st->boost_timer > 0.0f) ? 1.65f : 1.0f;
    float diff_spd = config_difficulty_speed_mult(cfg->difficulty);
    float diff_pts = config_difficulty_score_mult(cfg->difficulty);
    float base_spd = (cfg->game_mode != GAME_MODE_NORMAL) ? cfg->grid_speed : 1.0f;
    /* Pulling analog down OR holding D-Pad Down applies brakes (and Square in Normal Mode); Display never reverses */
    st->braking = (!is_display && st->ui_mode == UI_MODE_PLAYER &&
                   (dpad_down || raw_y > 0.16f ||
                    (cfg->game_mode == GAME_MODE_NORMAL && (pad->Buttons & PSP_CTRL_SQUARE)))) ? 1 : 0;

    if (st->accel_mult < 1.0f) st->accel_mult = 1.0f;
    if (st->ui_mode == UI_MODE_MAIN_MENU) {
        static float cas_sfx_accum = 0.0f;
        static float cas_spin_mult = 1.0f;
        /* Main Menu: joystick rotates the 3D cassette (holding O while spinning accelerates up to 3x); resets on release */
        if (raw_x != 0.0f || raw_y != 0.0f) {
            if (pad->Buttons & PSP_CTRL_CIRCLE) {
                cas_spin_mult += dt_sec * 1.35f;
                if (cas_spin_mult > 3.0f) cas_spin_mult = 3.0f;
            } else {
                cas_spin_mult -= dt_sec * 3.0f;
                if (cas_spin_mult < 1.0f) cas_spin_mult = 1.0f;
            }
            float dyaw = raw_x * dt_sec * 4.4f * cas_spin_mult;
            float dpitch = raw_y * dt_sec * 4.0f * cas_spin_mult;
            st->cas_yaw_off   += dyaw;
            st->cas_pitch_off += dpitch;
            cas_sfx_accum += fabsf(dyaw) + fabsf(dpitch);
            if (cas_sfx_accum >= 0.24f) {
                cas_sfx_accum = 0.0f;
                audio_play_sfx(SFX_CASSETTE_SPIN);
            }
        } else {
            cas_spin_mult = 1.0f;
            cas_sfx_accum = 0.0f;
            const float pi = 3.14159265f;
            const float two_pi = 6.28318530f;
            while (st->cas_yaw_off >  pi) st->cas_yaw_off -= two_pi;
            while (st->cas_yaw_off < -pi) st->cas_yaw_off += two_pi;
            while (st->cas_pitch_off >  pi) st->cas_pitch_off -= two_pi;
            while (st->cas_pitch_off < -pi) st->cas_pitch_off += two_pi;
            float decay = expf(-dt_sec * 8.0f);
            st->cas_yaw_off   *= decay;
            st->cas_pitch_off *= decay;
            if (fabsf(st->cas_yaw_off) < 0.005f) st->cas_yaw_off = 0.0f;
            if (fabsf(st->cas_pitch_off) < 0.005f) st->cas_pitch_off = 0.0f;
        }
        st->throttle_input = 0.0f;
    } else if (st->ui_mode == UI_MODE_PLAYER) {
        if (is_display) {
            /* Display autopilot accelerates naturally like a player on open straights, capped well below 5x max */
            int heavy_turn = (fabsf(st->car_tilt) > 0.36f || fabsf(st->curve_amp) > 0.72f);
            float disp_cap = (cfg->max_accel_mult > 0.0f) ? fminf(cfg->max_accel_mult, 2.45f) : 2.45f;
            if (disp_cap < 1.15f) disp_cap = 1.15f;
            if (st->stun_timer > 0.0f) {
                st->accel_mult = fmaxf(1.0f, st->accel_mult - dt_sec * 4.5f);
                st->throttle_input = 0.0f;
            } else if (heavy_turn) {
                st->accel_mult = fmaxf(1.15f, st->accel_mult - dt_sec * 1.15f);
                st->throttle_input = 0.18f;
            } else {
                float cruise_gas = 0.72f + 0.14f * sinf(st->time_sec * 0.52f);
                st->accel_mult = fminf(disp_cap, st->accel_mult + dt_sec * (1.35f * cruise_gas));
                st->throttle_input = cruise_gas;
            }
        } else if (st->stun_timer > 0.0f) {
            st->accel_mult = fmaxf(1.0f, st->accel_mult - dt_sec * 4.5f);
            st->throttle_input = 0.0f;
        } else if (st->braking) {
            st->accel_mult = fmaxf(1.0f, st->accel_mult - dt_sec * 3.4f);
            float b_str = (dpad_down || (cfg->game_mode == GAME_MODE_NORMAL && (pad->Buttons & PSP_CTRL_SQUARE)))
                ? 1.0f : clampf_val((raw_y - 0.16f) / 0.84f, 0.35f, 1.0f);
            st->throttle_input = -b_str;
        } else if (dpad_up || raw_y < -0.16f) {
            /* Forward analog stick or D-Pad Up builds progressive speed */
            float analog_fwd = (raw_y < -0.16f) ? clampf_val((-raw_y - 0.16f) / 0.84f, 0.05f, 1.0f) : 0.0f;
            float fwd = dpad_up ? 1.0f : analog_fwd;
            float max_cap = (cfg->game_mode == GAME_MODE_NORMAL) ? 5.0f : cfg->max_accel_mult;
            st->accel_mult += dt_sec * (2.25f * (dpad_up ? 1.0f : (-raw_y)));
            if (max_cap > 0.0f && st->accel_mult > max_cap) {
                st->accel_mult = max_cap;
            }
            st->throttle_input = fwd;
        } else {
            st->accel_mult = fmaxf(1.0f, st->accel_mult - dt_sec * 0.90f);
            st->throttle_input = 0.0f;
        }
    }

    float raw_speed = (base_spd * diff_spd * bpm_mult * st->accel_mult) * stun_mul * boost_mul;
    float speed = raw_speed;
    if (st->braking) {
        float brake_press = (dpad_down || (cfg->game_mode == GAME_MODE_NORMAL && (pad->Buttons & PSP_CTRL_SQUARE)))
            ? 1.0f
            : clampf_val((raw_y - 0.16f) / 0.84f, 0.25f, 1.0f);
        float target_brake = (0.28f + (diff_spd - 1.0f) * 0.04f) * base_spd * clampf_val(bpm_mult, 0.75f, 1.25f) * stun_mul;
        if (target_brake > raw_speed * 0.45f) target_brake = raw_speed * 0.45f;
        speed = raw_speed + (target_brake - raw_speed) * brake_press;
    }
    /* Never drive backwards; enforce positive forward crawl floor */
    {
        float min_spd = st->braking
            ? (0.26f * base_spd * stun_mul)
            : (0.45f * base_spd * diff_spd * bpm_mult * stun_mul);
        if (speed < min_spd) speed = min_spd;
    }
    if (st->current_speed <= 0.01f) st->current_speed = speed;
    else st->current_speed += (speed - st->current_speed) * fminf(1.0f, dt_sec * 10.0f);

    st->grid_phase += speed * dt_sec * 1.4f;
    st->time_sec += dt_sec;

    int curves_on = cfg->road_curves_enabled;
    if (curves_on) {
        /* Less frequent sweeping curves with clean straightaways between turns */
        float wave = sinf(st->time_sec * 0.16f);
        float av = fabsf(wave);
        if (av < 0.42f) {
            st->curve_amp = 0.0f;
        } else {
            float u = (av - 0.42f) / 0.58f;
            if (u > 1.0f) u = 1.0f;
            float sm = u * u * (3.0f - 2.0f * u);
            st->curve_amp = (wave >= 0.0f ? 1.0f : -1.0f) * sm;
        }
    } else {
        st->curve_amp = 0.0f;
    }

    if (st->hit_timer > 0.0f)          st->hit_timer -= dt_sec;
    if (st->stun_timer > 0.0f)         st->stun_timer -= dt_sec;
    if (st->boost_timer > 0.0f)        st->boost_timer -= dt_sec;
    if (st->mult_timer > 0.0f)         st->mult_timer -= dt_sec;
    if (st->shield_hit_fx > 0.0f)      st->shield_hit_fx -= dt_sec;
    if (st->pickup_popup_timer > 0.0f) st->pickup_popup_timer -= dt_sec;
    if (st->zone_splash_timer > 0.0f)  st->zone_splash_timer -= dt_sec;

    if (st->zone_transitioning) {
        st->zone_blend += dt_sec * 0.42f;
        if (st->zone_blend >= 0.5f) {
            st->active_zone = st->target_zone;
        }
        if (st->zone_blend >= 1.0f) {
            st->zone_blend = 1.0f;
            st->zone_transitioning = 0;
        }
    }

    if (st->ui_mode == UI_MODE_PLAYER) {
        if (cfg->scene_mode == SCENE_SYNTHWAVE_CRUISER || cfg->game_mode == GAME_MODE_NORMAL || is_display) {
            float diff_steer = 1.0f + (diff_spd - 1.0f) * 0.30f;
            float free_steer = (cfg->game_mode != GAME_MODE_NORMAL) ? cfg->steer_speed : 1.0f;
            float lateral_spd = 2.40f * diff_steer * free_steer * stun_mul;
            if (is_display) {
                float auto_tx = world_get_autopilot_target_x(cfg, st);
                float diff_x = auto_tx - st->car_x;
                float max_step = dt_sec * (2.15f * diff_steer * free_steer * stun_mul);
                float move_x = clampf_val(diff_x, -max_step, max_step);
                st->car_x = clampf_val(st->car_x + move_x, -1.0f, 1.0f);
                float aim_steer = clampf_val(diff_x * 1.75f, -0.78f, 0.78f);
                st->car_tilt = st->car_tilt * 0.84f + aim_steer * 0.16f;
                st->stick_x = st->stick_x * 0.85f + aim_steer * 0.15f;
            } else {
                float target_tilt = drive_x;
                st->car_x = clampf_val(st->car_x + drive_x * dt_sec * lateral_spd, -1.0f, 1.0f);
                st->car_tilt = st->car_tilt * 0.82f + target_tilt * 0.18f;
            }
        }
        /* Score ticks up while actively driving and not stunned */
        if (st->stun_timer <= 0.0f && speed > 0.2f) {
            static float score_accum = 0.0f;
            float ring_mult = (st->mult_timer > 0.0f) ? 2.0f : 1.0f;
            score_accum += dt_sec * (st->boost_timer > 0.0f ? 28.0f : 10.0f) * diff_pts * ring_mult;
            if (score_accum >= 1.0f) {
                int add = (int)score_accum;
                st->score += add;
                score_accum -= (float)add;
            }
        }
    }
}

static void clamp_scroll(int cursor, int *scroll, int visible) {
    if (cursor < *scroll) *scroll = cursor;
    if (cursor >= *scroll + visible) *scroll = cursor - visible + 1;
}

static void enter_settings_menu(RenderState *st, UiMode ret_mode) {
    st->settings_cat = 0;
    st->settings_root_cursor = 0;
    st->settings_cursor = 0;
    st->settings_scroll = 0;
    st->return_mode = ret_mode;
    st->ui_mode = UI_MODE_SETTINGS;
}

static void trigger_cassette_palette_swap(RenderState *st, int dir) {
    int n_themes = THEME_CUSTOM - THEME_OUTRUN_NEON;
    st->cas_prev_theme_idx = st->cas_theme_idx;
    st->cas_theme_idx = (st->cas_theme_idx + dir + n_themes) % n_themes;
    st->cas_color_blend = 0.0f;
    st->cas_swap_anim = 1.0f;
    st->cas_swap_dir = (dir >= 0) ? 1 : -1;
    st->cas_label_timer = 2.4f;
    audio_play_sfx(SFX_CASSETTE_CLICK);
}

static void handle_main_menu_input(AppConfig *cfg, RenderState *st, unsigned int pressed, int stick_active) {
    if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER)) {
        trigger_cassette_palette_swap(st, -1);
    } else if (pressed & (PSP_CTRL_RIGHT | PSP_CTRL_RTRIGGER)) {
        trigger_cassette_palette_swap(st, 1);
    }

    if (st->menu_afk_timer >= 25.0f || st->menu_afk_blend > 0.25f) {
        unsigned int ignore_afk = (PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
        if (stick_active) ignore_afk |= PSP_CTRL_CIRCLE;
        if (pressed & ~ignore_afk) {
            st->menu_afk_timer = 0.0f;
            audio_play_sfx(SFX_MENU_MOVE);
        }
        return;
    }
    if (pressed & PSP_CTRL_UP) {
        st->main_cursor = (st->main_cursor + 3) % 4;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_DOWN) {
        st->main_cursor = (st->main_cursor + 1) % 4;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & (PSP_CTRL_CROSS | PSP_CTRL_START)) {
        switch (st->main_cursor) {
            case 0:
            case 1:
            case 2:
                audio_play_sfx(SFX_MENU_CONFIRM);
                audio_stop();
                st->pending_mode = (st->main_cursor == 0)
                    ? GAME_MODE_NORMAL
                    : ((st->main_cursor == 1) ? GAME_MODE_FREEPLAY : GAME_MODE_DISPLAY);
                st->diff_cursor = (int)cfg->difficulty;
                st->diff_scroll = 0;
                clamp_scroll(st->diff_cursor, &st->diff_scroll, 4);
                st->album_cursor = 0;
                st->album_scroll = 0;
                st->album_track_cursor = 0;
                st->album_track_scroll = 0;
                st->part_cursor = 0;
                st->part_scroll = 0;
                st->playlist_cursor = 0;
                st->playlist_scroll = 0;
                render_reset_carousel_cache();
                st->ui_mode = UI_MODE_DIFFICULTY;
                break;
            case 3:
                audio_play_sfx(SFX_MENU_CONFIRM);
                enter_settings_menu(st, UI_MODE_MAIN_MENU);
                break;
        }
    }
}

static void handle_difficulty_input(AppConfig *cfg, RenderState *st, unsigned int pressed) {
    if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_UP)) {
        st->diff_cursor = (st->diff_cursor + DIFF_COUNT - 1) % DIFF_COUNT;
        clamp_scroll(st->diff_cursor, &st->diff_scroll, 4);
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & (PSP_CTRL_RIGHT | PSP_CTRL_DOWN)) {
        st->diff_cursor = (st->diff_cursor + 1) % DIFF_COUNT;
        clamp_scroll(st->diff_cursor, &st->diff_scroll, 4);
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & (PSP_CTRL_CROSS | PSP_CTRL_START)) {
        cfg->difficulty = (DifficultyLevel)st->diff_cursor;
        audio_play_sfx(SFX_MENU_CONFIRM);
        st->album_track_cursor = 0;
        st->album_track_scroll = 0;
        render_reset_carousel_cache();
        st->return_mode = UI_MODE_DIFFICULTY;
        st->ui_mode = UI_MODE_ALBUMS;
    }
    if (pressed & PSP_CTRL_CIRCLE) {
        audio_play_sfx(SFX_MENU_BACK);
        enter_main_menu(st);
    }
}

static void handle_player_input(AppConfig *cfg,
                                LoopingMedia *media,
                                RenderState *st,
                                unsigned int pressed,
                                unsigned int held,
                                float dt_sec) {
    static float l_hold = 0.0f;
    static float r_hold = 0.0f;
    static int l_seeked = 0;
    static int r_seeked = 0;
    static float seek_tick = 0.0f;

    if (cfg->game_mode != GAME_MODE_NORMAL) {
        if (held & PSP_CTRL_LTRIGGER) {
            l_hold += dt_sec;
            if (l_hold > 0.35f) {
                l_seeked = 1;
                seek_tick += dt_sec;
                if (seek_tick >= 0.18f) {
                    seek_tick = 0.0f;
                    audio_seek_seconds(-3.0f);
                }
            }
        } else {
            if (l_hold > 0.0f && !l_seeked) {
                g_manual_skip_req = 1;
                audio_prev_track();
            }
            l_hold = 0.0f;
            l_seeked = 0;
        }

        if (held & PSP_CTRL_RTRIGGER) {
            r_hold += dt_sec;
            if (r_hold > 0.35f) {
                r_seeked = 1;
                seek_tick += dt_sec;
                if (seek_tick >= 0.18f) {
                    seek_tick = 0.0f;
                    audio_seek_seconds(3.0f);
                }
            }
        } else {
            if (r_hold > 0.0f && !r_seeked) {
                g_manual_skip_req = 1;
                audio_next_track();
            }
            r_hold = 0.0f;
            r_seeked = 0;
        }
    } else {
        l_hold = 0.0f; r_hold = 0.0f;
        l_seeked = 0; r_seeked = 0;
    }

    if (pressed & PSP_CTRL_CROSS) {
        int next_tp = ((int)cfg->theme_preset + 1) % THEME_CUSTOM;
        config_apply_theme(cfg, (ThemePreset)next_tp);
        audio_play_sfx(SFX_MENU_MOVE);
        st->theme_badge_timer = 0.95f;
    }
    if (pressed & PSP_CTRL_CIRCLE) {
        audio_play_sfx(SFX_MENU_CONFIRM);
        audio_cycle_repeat();
        RepeatMode r = audio_get_repeat();
        set_toast(st, r == REPEAT_ONE ? "Repeat: One" : (r == REPEAT_ALL ? "Repeat: All" : "Repeat: Off"));
    }
    if (pressed & PSP_CTRL_SQUARE) {
        if (cfg->game_mode != GAME_MODE_NORMAL) {
            audio_play_sfx(SFX_MENU_CONFIRM);
            st->album_track_cursor = 0;
            st->album_track_scroll = 0;
            render_reset_carousel_cache();
            st->return_mode = UI_MODE_PLAYER;
            st->ui_mode = UI_MODE_ALBUMS;
        }
    }
    if (pressed & (PSP_CTRL_TRIANGLE | PSP_CTRL_SELECT)) {
        audio_play_sfx(SFX_MENU_MOVE);
        cfg->show_hud = !cfg->show_hud;
        set_toast(st, cfg->show_hud ? "Track HUD: ON" : "Track HUD: OFF");
    }
    if (pressed & PSP_CTRL_START) {
        flush_high_scores();
        audio_set_paused(1);
        audio_play_sfx(SFX_PAUSE);
        st->pause_cursor = 0;
        st->ui_mode = UI_MODE_PAUSE;
    }
}

static void handle_pause_input(AppConfig *cfg, RenderState *st, unsigned int pressed) {
    if (pressed & PSP_CTRL_UP) {
        st->pause_cursor = (st->pause_cursor + 5) % 6;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_DOWN) {
        st->pause_cursor = (st->pause_cursor + 1) % 6;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & (PSP_CTRL_START | PSP_CTRL_CIRCLE)) {
        audio_play_sfx(SFX_RESUME);
        audio_set_paused(0);
        st->ui_mode = UI_MODE_PLAYER;
        return;
    }
    if (pressed & PSP_CTRL_CROSS) {
        switch (st->pause_cursor) {
            case 0:
                audio_play_sfx(SFX_RESUME);
                audio_set_paused(0);
                st->ui_mode = UI_MODE_PLAYER;
                break;
            case 1:
                if (cfg->game_mode != GAME_MODE_NORMAL) {
                    audio_play_sfx(SFX_MENU_CONFIRM);
                    st->album_track_cursor = 0;
                    st->album_track_scroll = 0;
                    render_reset_carousel_cache();
                    st->return_mode = UI_MODE_PAUSE;
                    st->ui_mode = UI_MODE_ALBUMS;
                } else {
                    audio_play_sfx(SFX_MENU_BACK);
                    set_toast(st, "Albums lock in Normal Mode");
                }
                break;
            case 2:
                if (cfg->game_mode != GAME_MODE_NORMAL) {
                    audio_play_sfx(SFX_MENU_CONFIRM);
                    st->return_mode = UI_MODE_PAUSE;
                    st->ui_mode = UI_MODE_PLAYLIST;
                } else {
                    audio_play_sfx(SFX_MENU_BACK);
                    set_toast(st, "Song List locks in Normal Mode");
                }
                break;
            case 3:
                if (cfg->game_mode != GAME_MODE_NORMAL) {
                    audio_play_sfx(SFX_MENU_CONFIRM);
                    st->zone_cursor = (int)cfg->freeplay_zone;
                    int vis = cfg->settings_ui_large ? 9 : 11;
                    st->zone_scroll = 0;
                    clamp_scroll(st->zone_cursor, &st->zone_scroll, vis);
                    st->ui_mode = UI_MODE_ZONES;
                } else {
                    audio_play_sfx(SFX_MENU_BACK);
                    set_toast(st, "Zones lock in Normal Mode");
                }
                break;
            case 4:
                audio_play_sfx(SFX_MENU_CONFIRM);
                enter_settings_menu(st, UI_MODE_PAUSE);
                break;
            case 5:
                audio_play_sfx(SFX_MENU_BACK);
                audio_stop();
                st->active_zone = cfg->freeplay_zone;
                st->zone_transitioning = 0;
                enter_main_menu(st);
                break;
        }
    }
}

static void handle_zones_input(AppConfig *cfg, RenderState *st, unsigned int pressed) {
    int vis = cfg->settings_ui_large ? 9 : 11;
    if (pressed & PSP_CTRL_UP) {
        st->zone_cursor = (st->zone_cursor + ZONE_COUNT - 1) % ZONE_COUNT;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_DOWN) {
        st->zone_cursor = (st->zone_cursor + 1) % ZONE_COUNT;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    clamp_scroll(st->zone_cursor, &st->zone_scroll, vis);
    if (pressed & PSP_CTRL_CROSS) {
        audio_play_sfx(SFX_CASSETTE_CLICK);
        cfg->freeplay_zone = (ZoneId)st->zone_cursor;
        begin_zone_transition(st, cfg->freeplay_zone);
        audio_set_paused(0);
        st->ui_mode = UI_MODE_PLAYER;
    }
    if (pressed & PSP_CTRL_CIRCLE) {
        audio_play_sfx(SFX_MENU_BACK);
        st->ui_mode = UI_MODE_PAUSE;
    }
}

static void handle_playlist_input(const AppConfig *cfg, RenderState *st, unsigned int pressed) {
    int count = audio_get_track_count();
    int visible = render_menu_visible_rows(cfg);

    if (pressed & PSP_CTRL_UP && count > 0) {
        st->playlist_cursor = (st->playlist_cursor - 1 + count) % count;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_DOWN && count > 0) {
        st->playlist_cursor = (st->playlist_cursor + 1) % count;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_LTRIGGER && count > 0) {
        st->playlist_cursor -= 5;
        if (st->playlist_cursor < 0) st->playlist_cursor = 0;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_RTRIGGER && count > 0) {
        st->playlist_cursor += 5;
        if (st->playlist_cursor >= count) st->playlist_cursor = count - 1;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    clamp_scroll(st->playlist_cursor, &st->playlist_scroll, visible);

    if ((pressed & PSP_CTRL_CROSS) && count > 0) {
        audio_play_sfx(SFX_CASSETTE_CLICK);
        g_manual_skip_req = 1;
        audio_play_track(st->playlist_cursor);
        audio_set_paused(0);
        st->ui_mode = UI_MODE_PLAYER;
    }
    if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_START)) {
        audio_play_sfx(SFX_MENU_BACK);
        st->ui_mode = st->return_mode;
    }
}

static void handle_albums_input(AppConfig *cfg, LoopingMedia *media, RenderState *st, unsigned int pressed) {
    int count = audio_get_album_count();

    if (count > 0) {
        /* Left / Right navigates horizontal PS4-style album carousel */
        if (pressed & PSP_CTRL_LEFT) {
            st->album_cursor = (st->album_cursor - 1 + count) % count;
            st->album_track_cursor = 0;
            st->album_track_scroll = 0;
            audio_play_sfx(SFX_MENU_MOVE);
        }
        if (pressed & PSP_CTRL_RIGHT) {
            st->album_cursor = (st->album_cursor + 1) % count;
            st->album_track_cursor = 0;
            st->album_track_scroll = 0;
            audio_play_sfx(SFX_MENU_MOVE);
        }
    }

    int track_preview_max = 0;
    if (count > 0) {
        const AlbumPreview *apv = audio_get_cached_album(st->album_cursor);
        if (apv) {
            track_preview_max = (apv->track_count < MAX_PREVIEW_TRACKS) ? apv->track_count : MAX_PREVIEW_TRACKS;
        }
    } else {
        track_preview_max = audio_get_track_count();
    }

    if (track_preview_max > 0) {
        int track_moved = 0;
        if (pressed & PSP_CTRL_UP) {
            st->album_track_cursor = (st->album_track_cursor - 1 + track_preview_max) % track_preview_max;
            track_moved = 1;
        }
        if (pressed & PSP_CTRL_DOWN) {
            st->album_track_cursor = (st->album_track_cursor + 1) % track_preview_max;
            track_moved = 1;
        }
        clamp_scroll(st->album_track_cursor, &st->album_track_scroll, 4);
        if (track_moved) {
            audio_play_sfx(SFX_MENU_MOVE);
            render_refresh_album_song_cover((count > 0) ? st->album_cursor : -1, st->album_track_cursor);
        }
    }

    if (pressed & PSP_CTRL_SQUARE) {
        audio_toggle_shuffle();
        audio_play_sfx(SFX_CASSETTE_CLICK);
        set_toast(st, audio_get_shuffle() ? "Shuffle: ON" : "Shuffle: OFF");
    }

    if (pressed & (PSP_CTRL_CROSS | PSP_CTRL_START)) {
        if (count == 0) {
            audio_play_sfx(SFX_CASSETTE_CLICK);
            if (st->return_mode == UI_MODE_DIFFICULTY) {
                start_game_session(cfg, media, st, st->pending_mode, st->album_track_cursor);
            } else {
                if (audio_get_track_count() > 0) audio_play_track(st->album_track_cursor);
                audio_set_paused(0);
                st->ui_mode = UI_MODE_PLAYER;
            }
            return;
        }

        int parts = audio_scan_album_parts(st->album_cursor);
        if (parts > 0 && st->album_track_cursor == 0) {
            audio_play_sfx(SFX_MENU_CONFIRM);
            st->selected_album_idx = st->album_cursor;
            st->part_cursor = 0;
            st->part_scroll = 0;
            st->ui_mode = UI_MODE_ALBUM_PARTS;
        } else {
            const FolderEntry *al = audio_get_album(st->album_cursor);
            if (al) {
                audio_play_sfx(SFX_CASSETTE_CLICK);
                audio_set_current_album_index(st->album_cursor);
                int loaded = audio_load_folder_tracks(al->path, 0);
                int start_idx = (st->album_track_cursor < loaded) ? st->album_track_cursor : 0;
                st->playlist_cursor = start_idx;
                st->playlist_scroll = 0;
                char msg[96];
                snprintf(msg, sizeof(msg), "Album: %.40s (%d)%s", al->name, loaded,
                         audio_get_shuffle() ? " [SHF]" : "");
                set_toast(st, msg);
                if (st->return_mode == UI_MODE_DIFFICULTY) {
                    start_game_session(cfg, media, st, st->pending_mode, start_idx);
                } else {
                    if (loaded > 0) audio_play_track(start_idx);
                    audio_set_paused(0);
                    st->ui_mode = UI_MODE_PLAYER;
                }
            }
        }
    }
    if (pressed & PSP_CTRL_CIRCLE) {
        audio_play_sfx(SFX_MENU_BACK);
        st->ui_mode = st->return_mode;
    }
}

static void handle_album_parts_input(AppConfig *cfg, LoopingMedia *media, RenderState *st, unsigned int pressed) {
    int count = audio_get_part_count();
    int visible = render_menu_visible_rows(cfg);

    if (pressed & PSP_CTRL_UP && count > 0) {
        st->part_cursor = (st->part_cursor - 1 + count) % count;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_DOWN && count > 0) {
        st->part_cursor = (st->part_cursor + 1) % count;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    clamp_scroll(st->part_cursor, &st->part_scroll, visible);

    if ((pressed & (PSP_CTRL_CROSS | PSP_CTRL_RIGHT)) && count > 0) {
        const FolderEntry *pt = audio_get_part(st->part_cursor);
        if (pt) {
            audio_play_sfx(SFX_CASSETTE_CLICK);
            audio_set_current_album_index(st->selected_album_idx);
            int loaded = audio_load_folder_tracks(pt->path, 0);
            st->playlist_cursor = 0;
            st->playlist_scroll = 0;
            char msg[96];
            snprintf(msg, sizeof(msg), "Loaded: %.40s (%d)", pt->name, loaded);
            set_toast(st, msg);
            if (st->return_mode == UI_MODE_DIFFICULTY) {
                start_game_session(cfg, media, st, st->pending_mode, 0);
            } else {
                if (loaded > 0) audio_play_track(0);
                audio_set_paused(0);
                st->ui_mode = UI_MODE_PLAYER;
            }
        }
    }
    if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_CIRCLE)) {
        audio_play_sfx(SFX_MENU_BACK);
        st->ui_mode = UI_MODE_ALBUMS;
    }
    if (pressed & PSP_CTRL_SQUARE) {
        audio_play_sfx(SFX_MENU_BACK);
        st->ui_mode = st->return_mode;
    }
}

static void handle_settings_input(AppConfig *cfg, LoopingMedia *media, RenderState *st, unsigned int pressed) {
    int total = render_settings_item_count(cfg, st->settings_cat);
    int visible = render_menu_visible_rows(cfg);

    if (pressed & PSP_CTRL_UP && total > 0) {
        st->settings_cursor = (st->settings_cursor - 1 + total) % total;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    if (pressed & PSP_CTRL_DOWN && total > 0) {
        st->settings_cursor = (st->settings_cursor + 1) % total;
        audio_play_sfx(SFX_MENU_MOVE);
    }
    clamp_scroll(st->settings_cursor, &st->settings_scroll, visible);

    SettingId sid = render_get_setting_id(cfg, st->settings_cat, st->settings_cursor);
    if (st->settings_cat == 0) {
        int open_cat = 0;
        if (sid == SETTING_CAT_GAMEPLAY) open_cat = 1;
        else if (sid == SETTING_CAT_COLORS) open_cat = 2;
        else if (sid == SETTING_CAT_UI) open_cat = 3;
        else if (sid == SETTING_CAT_AUDIO) open_cat = 4;

        if ((pressed & (PSP_CTRL_RIGHT | PSP_CTRL_CROSS)) && open_cat > 0) {
            audio_play_sfx(SFX_MENU_CONFIRM);
            st->settings_root_cursor = st->settings_cursor;
            st->settings_cat = open_cat;
            st->settings_cursor = 0;
            st->settings_scroll = 0;
            return;
        }
        if (pressed & PSP_CTRL_CROSS) {
            audio_play_sfx(SFX_MENU_CONFIRM);
            if (sid == SETTING_USB_UPLOAD) {
                enter_usb_mode(cfg, st, UI_MODE_SETTINGS);
            } else if (sid == SETTING_RESCAN) {
                rescan_all_media(cfg, media, st, 1);
            } else {
                if (!config_save(cfg, g_config_path)) {
                    config_save(cfg, k_config_fallback);
                }
                set_toast(st, "Settings saved!");
            }
        }
        if (pressed & (PSP_CTRL_TRIANGLE | PSP_CTRL_CIRCLE)) {
            audio_play_sfx(SFX_MENU_BACK);
            if (!config_save(cfg, g_config_path)) {
                config_save(cfg, k_config_fallback);
            }
            if (st->return_mode == UI_MODE_MAIN_MENU) enter_main_menu(st);
            else st->ui_mode = st->return_mode;
        }
        return;
    }

    if (pressed & PSP_CTRL_LEFT) {
        audio_play_sfx(SFX_MENU_MOVE);
        apply_setting_delta(cfg, media, st, sid, -1);
    }
    if (pressed & PSP_CTRL_RIGHT) {
        audio_play_sfx(SFX_MENU_MOVE);
        apply_setting_delta(cfg, media, st, sid, +1);
    }
    if (pressed & PSP_CTRL_CROSS) {
        audio_play_sfx(SFX_MENU_CONFIRM);
        if (!config_save(cfg, g_config_path)) {
            config_save(cfg, k_config_fallback);
        }
        set_toast(st, "Settings saved!");
    }
    if (pressed & (PSP_CTRL_TRIANGLE | PSP_CTRL_CIRCLE)) {
        audio_play_sfx(SFX_MENU_BACK);
        st->settings_cat = 0;
        st->settings_cursor = st->settings_root_cursor;
        st->settings_scroll = 0;
        clamp_scroll(st->settings_cursor, &st->settings_scroll, visible);
    }
}

int main(int argc, char *argv[]) {
    setup_callbacks();
    scePowerSetClockFrequency(333, 333, 166);

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    config_init_app_dir((argc > 0 && argv) ? argv[0] : NULL);
    config_app_path(g_config_path, sizeof(g_config_path), "settings.cfg");
    config_app_path(g_scores_path, sizeof(g_scores_path), "scores.cfg");

    usb_mode_ensure_folders();

    /* Load kernel hardware volume monitor PRX on real PSP hardware (skip in PPSSPP emulator) */
    if (sceIoDevctl("emulator:", 3, NULL, 0, NULL, 0) != 0) {
        char prx_path[288];
        config_app_path(prx_path, sizeof(prx_path), "volmon.prx");
        SceUID vmod = kuKernelLoadModule(prx_path, 0, NULL);
        if (vmod < 0) {
            vmod = kuKernelLoadModule("volmon.prx", 0, NULL);
        }
        if (vmod >= 0) {
            int mstat = 0;
            if (sceKernelStartModule(vmod, 0, NULL, &mstat, NULL) >= 0) {
                g_volmon_ready = 1;
            }
        }
    }

    AppConfig cfg;
    config_set_defaults(&cfg);
    if (!config_load(&cfg, g_config_path)) {
        config_load(&cfg, k_config_fallback);
    }
    config_scores_init(&g_scores);
    if (!config_scores_load(&g_scores, g_scores_path)) {
        config_scores_load(&g_scores, k_scores_fallback);
    }

    render_init();
    audio_init();
    sync_audio_sfx_volumes(&cfg);

    LoopingMedia custom_media;
    memset(&custom_media, 0, sizeof(custom_media));

    RenderState st;
    memset(&st, 0, sizeof(st));
    st.scores = &g_scores;
    st.ui_mode = UI_MODE_MAIN_MENU;
    st.return_mode = UI_MODE_MAIN_MENU;
    st.active_zone = cfg.freeplay_zone;
    st.vol_level = 10;
    st.accel_mult = 1.0f;
    st.current_speed = 1.0f;
    st.cas_color_blend = 1.0f;
    st.constellation_seed = 1;
    for (int ci = 0; ci < 8; ci++) st.collected_ids[ci] = -999999;

    render_run_startup_intro(&cfg);
    rescan_all_media(&cfg, &custom_media, &st, 0);
    if (audio_get_album_count() > 0) {
        audio_set_current_album_index(0);
    }

    unsigned int prev_buttons = 0;
    const float dt_sec = 1.0f / 60.0f;

    while (g_app_running) {
        /* Prevent PSP-3000 LCD dimming & auto-sleep during playback/visuals */
        scePowerTick(PSP_POWER_TICK_ALL);

        SceCtrlData pad;
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~prev_buttons;
        prev_buttons = pad.Buttons;

        update_simulation(&pad, &cfg, &st, dt_sec);

        audio_get_reactive_levels(&st.energy, &st.bass);
        if (audio_consume_cover_dirty()) {
            render_upload_cover(audio_get_metadata());
        }

        if (audio_consume_track_changed()) {
            int was_skip = g_manual_skip_req;
            g_manual_skip_req = 0;
            st.constellation_seed++;
            st.songs_in_zone++;
            if (was_skip) {
                if (cfg.skip_changes_zone) {
                    st.songs_in_zone = 0;
                    st.zone_step_idx++;
                    if (cfg.game_mode == GAME_MODE_FREEPLAY) {
                        cfg.freeplay_zone = config_next_normal_zone(st.zone_step_idx);
                        begin_zone_transition(&st, cfg.freeplay_zone);
                    } else if (cfg.game_mode == GAME_MODE_NORMAL || cfg.game_mode == GAME_MODE_DISPLAY) {
                        begin_zone_transition(&st, config_next_normal_zone(st.zone_step_idx));
                    }
                }
            } else if ((cfg.game_mode == GAME_MODE_NORMAL || cfg.game_mode == GAME_MODE_DISPLAY) &&
                       cfg.zone_switch_songs > 0 && st.songs_in_zone >= cfg.zone_switch_songs) {
                st.songs_in_zone = 0;
                st.zone_step_idx++;
                begin_zone_transition(&st, config_next_normal_zone(st.zone_step_idx));
            }
        }

        if (audio_consume_album_finished()) {
            if (cfg.album_end_mode == ALBUM_END_FADE_MENU) {
                st.album_fading = 1;
            } else if (audio_advance_next_album()) {
                const FolderEntry *al = audio_get_album(audio_get_current_album_index());
                if (al) {
                    char msg[96];
                    snprintf(msg, sizeof(msg), "Next Album: %.48s", al->name);
                    set_toast(&st, msg);
                }
            } else {
                st.album_fading = 1;
            }
        }

        if (st.album_fading) {
            st.fade_alpha += dt_sec * 0.40f;
            audio_set_fade_gain(1.0f - st.fade_alpha);
            if (st.fade_alpha >= 1.0f) {
                st.album_fading = 0;
                st.fade_alpha = 0.0f;
                audio_stop();
                audio_set_fade_gain(1.0f);
                enter_main_menu(&st);
            }
        }

        if (cfg.game_mode != GAME_MODE_NORMAL &&
            cfg.scene_mode == SCENE_CUSTOM_MEDIA && custom_media.loaded) {
            float spd = cfg.grid_speed + st.stick_y * 1.5f;
            media_update(&custom_media, dt_sec * 1000.0f, spd);
        }

        if (st.ui_mode == UI_MODE_USB) {
            if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS)) {
                audio_play_sfx(SFX_MENU_BACK);
                usb_mode_toggle(st.usb_status, sizeof(st.usb_status));
                rescan_all_media(&cfg, &custom_media, &st, 1);
                if (st.return_mode == UI_MODE_MAIN_MENU) enter_main_menu(&st);
                else st.ui_mode = st.return_mode;
            }
        } else if (st.ui_mode == UI_MODE_MAIN_MENU) {
            int stick_active = (fabsf(((float)pad.Lx - 128.0f) / 128.0f) >= 0.16f ||
                                fabsf(((float)pad.Ly - 128.0f) / 128.0f) >= 0.16f);
            handle_main_menu_input(&cfg, &st, pressed, stick_active);
        } else if (st.ui_mode == UI_MODE_DIFFICULTY) {
            handle_difficulty_input(&cfg, &st, pressed);
        } else if (st.ui_mode == UI_MODE_PLAYER) {
            handle_player_input(&cfg, &custom_media, &st, pressed, pad.Buttons, dt_sec);
        } else if (st.ui_mode == UI_MODE_PAUSE) {
            handle_pause_input(&cfg, &st, pressed);
        } else if (st.ui_mode == UI_MODE_PLAYLIST) {
            handle_playlist_input(&cfg, &st, pressed);
        } else if (st.ui_mode == UI_MODE_ALBUMS) {
            handle_albums_input(&cfg, &custom_media, &st, pressed);
        } else if (st.ui_mode == UI_MODE_ALBUM_PARTS) {
            handle_album_parts_input(&cfg, &custom_media, &st, pressed);
        } else if (st.ui_mode == UI_MODE_ZONES) {
            handle_zones_input(&cfg, &st, pressed);
        } else if (st.ui_mode == UI_MODE_SETTINGS) {
            handle_settings_input(&cfg, &custom_media, &st, pressed);
        }

        int in_menu_bgm = (st.ui_mode == UI_MODE_MAIN_MENU) ||
                          (st.ui_mode == UI_MODE_DIFFICULTY) ||
                          ((st.ui_mode == UI_MODE_SETTINGS || st.ui_mode == UI_MODE_ALBUMS ||
                            st.ui_mode == UI_MODE_ALBUM_PARTS || st.ui_mode == UI_MODE_ZONES ||
                            st.ui_mode == UI_MODE_USB) &&
                           (st.return_mode == UI_MODE_MAIN_MENU || st.return_mode == UI_MODE_DIFFICULTY));
        audio_set_menu_bgm_active(cfg.menu_music_enabled ? in_menu_bgm : 0);

        render_frame(&cfg, &st, audio_get_metadata(), &custom_media);
        /* Only Normal Mode records high scores; Freeplay & Display modes are strictly excluded */
        if (cfg.game_mode == GAME_MODE_NORMAL && st.ui_mode == UI_MODE_PLAYER && st.score > 0) {
            int al_idx = audio_get_current_album_index();
            const FolderEntry *cur_al = (al_idx >= 0) ? audio_get_album(al_idx) : NULL;
            const char *al_name = cur_al ? cur_al->name : "All Tracks";
            if (config_record_score(&g_scores, al_name, st.score)) {
                g_scores_dirty = 1;
            }
        }
        if (st.sfx_pickup_req) {
            st.sfx_pickup_req = 0;
            audio_play_sfx(SFX_PICKUP);
        }
        if (st.sfx_stun_req) {
            st.sfx_stun_req = 0;
            audio_play_sfx(SFX_STUN);
        }
    }

    flush_high_scores();
    media_unload(&custom_media);
    audio_shutdown();
    render_shutdown();
    sceKernelExitGame();
    return 0;
}
