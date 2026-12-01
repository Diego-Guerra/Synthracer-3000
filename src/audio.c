#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#include "stb_image.h"

#include "audio.h"
#include "config.h"

#include <pspaudio.h>
#include <pspkernel.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define AUDIO_SAMPLES 1024
#define PSP_SAMPLE_RATE 44100
#define MAX_APIC_BYTES (1536 * 1024)

static TrackEntry g_tracks[MAX_TRACKS];
static int g_track_count = 0;
static int g_current_index = -1;

static FolderEntry g_albums[MAX_ALBUMS];
static int g_album_count = 0;
static int g_current_album_idx = -1;
static FolderEntry g_parts[MAX_ALBUMS];
static int g_part_count = 0;

static TrackMetadata g_meta;
static volatile int g_cover_dirty = 0;

static SceUID g_audio_thread = -1;
static SceUID g_audio_mutex = -1;
static volatile int g_running = 0;
static volatile int g_playing = 0;
static volatile int g_paused = 0;
static volatile int g_shuffle = 0;
static volatile RepeatMode g_repeat = REPEAT_OFF;
static volatile float g_fade_gain = 1.0f;

static volatile int g_open_requested = 0;
static volatile int g_requested_index = -1;
static volatile int g_stop_requested = 0;
static volatile int g_seek_requested = 0;
static volatile float g_seek_delta = 0.0f;
static volatile int g_track_finished = 0;
static volatile int g_track_changed = 0;
static volatile int g_album_finished = 0;

static volatile float g_pos_sec = 0.0f;
static volatile float g_dur_sec = 0.0f;
static volatile float g_energy = 0.0f;
static volatile float g_bass = 0.0f;
static volatile float g_bpm = 120.0f;
static int g_has_tag_bpm = 0;
static float g_beat_clock = 0.0f;
static float g_last_beat_t = -10.0f;
static float g_beat_hist[8];
static int g_beat_hist_count = 0;
static int g_beat_hist_pos = 0;
static float g_slow_bass = 0.1f;

static int16_t g_out_pcm[2][AUDIO_SAMPLES * 2] __attribute__((aligned(64)));
static int16_t g_decode_buf[AUDIO_SAMPLES * 4];

typedef struct {
    volatile int active;
    SfxId id;
    uint32_t sample_pos;
    uint32_t total_samples;
} SfxVoice;

#define MAX_SFX_VOICES 6
static SfxVoice g_sfx[MAX_SFX_VOICES];
static volatile float g_sfx_gain = 1.4f;
static volatile float g_sfx_buff_gain = 1.4f;
static volatile float g_sfx_stun_gain = 1.4f;
static volatile float g_sfx_pause_gain = 1.4f;

static float clamp_sfx_v(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 2.0f) return 2.0f;
    return v;
}

static float sfx_gain_for_id(SfxId id) {
    if (id == SFX_PICKUP) return g_sfx_buff_gain;
    if (id == SFX_STUN)   return g_sfx_stun_gain;
    if (id == SFX_PAUSE || id == SFX_RESUME) return g_sfx_pause_gain;
    return g_sfx_gain;
}

void audio_set_sfx_volume(float vol) {
    g_sfx_gain = clamp_sfx_v(vol);
}

void audio_set_sfx_category_volumes(float ui_vol, float buff_vol, float stun_vol, float pause_vol) {
    g_sfx_gain       = clamp_sfx_v(ui_vol);
    g_sfx_buff_gain  = clamp_sfx_v(buff_vol);
    g_sfx_stun_gain  = clamp_sfx_v(stun_vol);
    g_sfx_pause_gain = clamp_sfx_v(pause_vol);
}

static volatile int g_menu_bgm_active = 0;

void audio_set_menu_bgm_active(int active) {
    g_menu_bgm_active = active ? 1 : 0;
}

void audio_play_sfx(SfxId id) {
    if (sfx_gain_for_id(id) <= 0.01f) return;
    uint32_t dur = 1800;
    if (id == SFX_MENU_MOVE)           dur = 1400;  /* ~32ms crisp retro blip */
    else if (id == SFX_MENU_CONFIRM)   dur = 5200;  /* ~118ms arcade synth arp */
    else if (id == SFX_MENU_BACK)      dur = 3400;  /* ~77ms retro chirp down */
    else if (id == SFX_CASSETTE_CLICK) dur = 5000;  /* ~113ms Walkman latch */
    else if (id == SFX_CASSETTE_SPIN)  dur = 780;   /* ~18ms tactile reel ratchet tick */
    else if (id == SFX_PAUSE)          dur = 5800;  /* ~131ms tape stop sweep */
    else if (id == SFX_RESUME)         dur = 6200;  /* ~140ms tape play + synth wake */
    else if (id == SFX_PICKUP)         dur = 5600;
    else if (id == SFX_STUN)           dur = 6600;
    else if (id == SFX_STARTUP_CHIME)  dur = 27000; /* ~0.61s Game Boy Color inspired chime */
    else if (id == SFX_STARTUP_IMPACT) dur = 16500; /* ~0.37s starburst logo slam + sparkle */

    int slot = 0;
    uint32_t oldest = 0;
    for (int i = 0; i < MAX_SFX_VOICES; i++) {
        if (!g_sfx[i].active) {
            slot = i;
            break;
        }
        if (g_sfx[i].sample_pos >= oldest) {
            oldest = g_sfx[i].sample_pos;
            slot = i;
        }
    }
    g_sfx[slot].id = id;
    g_sfx[slot].sample_pos = 0;
    g_sfx[slot].total_samples = dur;
    __asm__ volatile("" ::: "memory");
    g_sfx[slot].active = 1;
}

#define SIN_LUT_N 256
static float g_sin_lut[SIN_LUT_N];
static int g_luts_ready = 0;

static void init_audio_luts(void) {
    if (g_luts_ready) return;
    for (int i = 0; i < SIN_LUT_N; i++) {
        g_sin_lut[i] = sinf(6.2831853f * ((float)i / (float)SIN_LUT_N));
    }
    g_luts_ready = 1;
}

static inline float fast_wrap01(float x) {
    if (x >= 0.0f) {
        return x - (float)(int)x;
    }
    float f = x - (float)(int)x;
    return (f < 0.0f) ? (f + 1.0f) : f;
}

static inline float fast_sin01(float phase01) {
    float f = fast_wrap01(phase01) * (float)SIN_LUT_N;
    int idx = (int)f & (SIN_LUT_N - 1);
    return g_sin_lut[idx];
}

static inline float fast_decay(float x) {
    if (x <= 0.0f) return 1.0f;
    return 1.0f / (1.0f + x + 0.48f * x * x);
}

static inline float retro_sq(float phase) {
    return (fast_wrap01(phase) < 0.5f) ? 1.0f : -1.0f;
}

static void mix_sfx_into_pcm(int16_t *pcm, int frames) {
    int any = 0;
    for (int v = 0; v < MAX_SFX_VOICES; v++) {
        if (g_sfx[v].active && sfx_gain_for_id(g_sfx[v].id) > 0.01f) { any = 1; break; }
    }
    if (!any) return;

    for (int i = 0; i < frames; i++) {
        float mix = 0.0f;
        for (int v = 0; v < MAX_SFX_VOICES; v++) {
            if (!g_sfx[v].active) continue;
            float gain = sfx_gain_for_id(g_sfx[v].id);
            if (gain <= 0.01f) { g_sfx[v].active = 0; continue; }
            uint32_t pos = g_sfx[v].sample_pos++;
            uint32_t tot = g_sfx[v].total_samples;
            if (pos >= tot) {
                g_sfx[v].active = 0;
                continue;
            }
            float t = (float)pos * (1.0f / (float)PSP_SAMPLE_RATE);
            float u = (float)pos / (float)tot;
            float s = 0.0f;
            uint32_t nh = (pos * 1103515245u + 12345u);
            float noise = ((float)((int32_t)(nh >> 16) & 0x7FFF) * (1.0f / 16384.0f)) - 1.0f;

            switch (g_sfx[v].id) {
                case SFX_MENU_MOVE: {
                    float env = fast_decay(u * 4.5f);
                    float freq = (u < 0.45f) ? 920.0f : 1240.0f;
                    float ph = freq * t;
                    s = (retro_sq(ph) * 0.24f + fast_sin01(ph) * 0.16f) * env;
                    break;
                }
                case SFX_MENU_CONFIRM: {
                    float env = fast_decay(u * 3.0f);
                    float freq = (u < 0.30f) ? 523.25f : ((u < 0.62f) ? 783.99f : 1046.50f);
                    float gate = (u < 0.08f) ? (noise * 0.22f) : 0.0f;
                    float ph = freq * t;
                    s = gate + (retro_sq(ph) * 0.22f + fast_sin01(ph * 0.5f) * 0.24f) * env;
                    break;
                }
                case SFX_MENU_BACK: {
                    float env = fast_decay(u * 4.0f);
                    float freq = (u < 0.45f) ? 640.0f : 360.0f;
                    float ph = freq * t;
                    s = (retro_sq(ph) * 0.24f + fast_sin01(ph) * 0.14f) * env;
                    break;
                }
                case SFX_CASSETTE_CLICK: {
                    float p1 = (t < 0.015f) ? ((retro_sq(180.0f * t) * 0.30f + noise * 0.45f) * (1.0f - t * (1.0f / 0.015f))) : 0.0f;
                    float dt2 = t - 0.036f;
                    float p2 = (dt2 >= 0.0f && dt2 < 0.022f) ? ((retro_sq(320.0f * dt2) * 0.28f + noise * 0.48f) * (1.0f - dt2 * (1.0f / 0.022f))) : 0.0f;
                    float ping = (u > 0.38f) ? (fast_sin01(880.0f * t) * 0.20f * fast_decay((u - 0.38f) * 6.5f)) : 0.0f;
                    s = p1 + p2 + ping;
                    break;
                }
                case SFX_CASSETTE_SPIN: {
                    float env = (1.0f - u) * (1.0f - u);
                    s = (noise * 0.34f + retro_sq(1450.0f * t) * 0.18f) * env;
                    break;
                }
                case SFX_PAUSE: {
                    float clack = (t < 0.014f) ? (noise * 0.48f * (1.0f - t * (1.0f / 0.014f))) : 0.0f;
                    float freq = 720.0f - u * 490.0f;
                    float env = fast_decay(u * 3.2f);
                    float ph = freq * t;
                    s = clack + (retro_sq(ph) * 0.20f + fast_sin01(ph) * 0.20f) * env;
                    break;
                }
                case SFX_RESUME: {
                    float clack = (t < 0.016f) ? ((noise * 0.44f + fast_sin01(210.0f * t) * 0.28f) * (1.0f - t * (1.0f / 0.016f))) : 0.0f;
                    float freq = (u < 0.35f) ? 440.0f : ((u < 0.68f) ? 659.25f : 880.0f);
                    float env = fast_decay(u * 2.8f);
                    float ph = freq * t;
                    s = clack + (retro_sq(ph) * 0.20f + fast_sin01(ph) * 0.22f) * env;
                    break;
                }
                case SFX_PICKUP: {
                    float env = fast_decay(u * 3.2f);
                    float freq = (u < 0.33f) ? 659.25f : ((u < 0.66f) ? 880.0f : 1318.5f);
                    float ph = freq * t;
                    s = (retro_sq(ph) * 0.22f + fast_sin01(ph) * 0.18f) * env;
                    break;
                }
                case SFX_STUN: {
                    float env = fast_decay(u * 3.0f);
                    float freq = 185.0f - u * 115.0f;
                    s = (retro_sq(freq * t) * 0.28f + noise * 0.30f) * env;
                    break;
                }
                case SFX_STARTUP_CHIME: {
                    float atk = (t < 0.004f) ? (t * 250.0f) : 1.0f;
                    if (t < 0.135f) {
                        float ph1 = 987.77f * t;
                        float p25 = (fast_wrap01(ph1) < 0.25f) ? 1.0f : -1.0f;
                        float env1 = fast_decay(t * 14.0f) * atk;
                        s = (p25 * 0.22f + fast_sin01(ph1) * 0.26f) * env1;
                    } else {
                        float t2 = t - 0.135f;
                        float atk2 = (t2 < 0.004f) ? (t2 * 250.0f) : 1.0f;
                        float ph2 = 1318.51f * t2;
                        float p25 = (fast_wrap01(ph2) < 0.25f) ? 1.0f : -1.0f;
                        float env2 = fast_decay(t2 * 6.8f) * atk2;
                        s = (p25 * 0.20f + fast_sin01(ph2) * 0.28f + fast_sin01(ph2 * 2.0f) * 0.09f) * env2;
                    }
                    break;
                }
                case SFX_STARTUP_IMPACT: {
                    float env_hit = fast_decay(u * 8.5f);
                    float fsub = 52.0f + 115.0f * fast_decay(t * 28.0f);
                    float burst = (t < 0.055f) ? (noise * 0.28f * (1.0f - t * (1.0f / 0.055f))) : 0.0f;
                    float shim_env = fast_decay(u * 4.2f);
                    float chime = fast_sin01(523.25f * t) * 0.16f +
                                  fast_sin01(783.99f * t) * 0.14f +
                                  fast_sin01(1046.50f * t) * 0.12f;
                    s = burst + fast_sin01(fsub * t) * 0.34f * env_hit + chime * shim_env;
                    break;
                }
            }
            mix += s * 19500.0f * gain;
        }
        int32_t l = (int32_t)pcm[i * 2] + (int32_t)mix;
        int32_t r = (int32_t)pcm[i * 2 + 1] + (int32_t)mix;
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        pcm[i * 2] = (int16_t)l;
        pcm[i * 2 + 1] = (int16_t)r;
    }
}

static int has_any_active_sfx(void) {
    for (int v = 0; v < MAX_SFX_VOICES; v++) {
        if (g_sfx[v].active) return 1;
    }
    return 0;
}

static uint32_t g_bgm_sample = 0;
static float g_bgm_osc_phase = 0.0f;
static float g_bgm_sub_phase = 0.0f;
static float g_bgm_arp_phase = 0.0f;
static float g_bgm_kick_phase = 0.0f;
static float g_bgm_fade = 0.0f;

static void mix_menu_bassline_into_pcm(int16_t *pcm, int frames, float target_active) {
    /* 105 BPM -> 8th-note step duration = 12600 samples (~0.2857s) */
    static const float k_roots[4] = { 110.00f, 87.31f, 130.81f, 98.00f }; /* A2, F2, C3, G2 */
    static const float k_arp[8]   = { 1.0f, 1.0f, 2.0f, 1.0f, 1.0f, 1.5f, 2.0f, 1.0f };
    static const float k_lead[4][4] = {
        { 440.00f, 523.25f, 659.25f, 523.25f }, /* Am */
        { 349.23f, 440.00f, 523.25f, 440.00f }, /* F  */
        { 523.25f, 659.25f, 783.99f, 659.25f }, /* C  */
        { 392.00f, 493.88f, 587.33f, 493.88f }  /* G  */
    };
    const uint32_t step_samples = 12600u;

    float peak_env = 0.0f;
    for (int i = 0; i < frames; i++) {
        if (target_active > g_bgm_fade) {
            g_bgm_fade += 0.0006f;
            if (g_bgm_fade > target_active) g_bgm_fade = target_active;
        } else {
            g_bgm_fade -= 0.0010f;
            if (g_bgm_fade < target_active) g_bgm_fade = target_active;
        }

        uint32_t step = (g_bgm_sample / step_samples) & 31u;
        uint32_t pos_in_step = g_bgm_sample % step_samples;
        float step_t = (float)pos_in_step * (1.0f / (float)PSP_SAMPLE_RATE);

        int bar = (int)(step >> 3);
        int sub = (int)(step & 7u);
        float freq = k_roots[bar] * k_arp[sub];
        float lfreq = k_lead[bar][sub & 3];

        float atk = (step_t < 0.004f) ? (step_t * 250.0f) : 1.0f;
        float env = atk * fast_decay(step_t * 6.5f);
        if (sub == 0 || sub == 4) env *= 1.15f;

        /* Bright crisp outrun saw/harmonic bass so PSP-3000 speakers reproduce both punch & warmth */
        g_bgm_osc_phase = fast_wrap01(g_bgm_osc_phase + (freq * 2.0f) * (1.0f / (float)PSP_SAMPLE_RATE));
        g_bgm_sub_phase = fast_wrap01(g_bgm_sub_phase + freq * (1.0f / (float)PSP_SAMPLE_RATE));
        g_bgm_arp_phase = fast_wrap01(g_bgm_arp_phase + lfreq * (1.0f / (float)PSP_SAMPLE_RATE));

        float saw_hi = (g_bgm_osc_phase * 2.0f - 1.0f) * 0.42f;
        float sine_body = (fast_sin01(g_bgm_sub_phase) * 0.44f + fast_sin01(g_bgm_osc_phase) * 0.24f);
        float bass = (saw_hi + sine_body) * env;

        /* Subtle light retro arp shimmer layered above the bassline */
        float arp_env = atk * fast_decay(step_t * 9.0f);
        float arp = fast_sin01(g_bgm_arp_phase) * 0.16f * arp_env;

        /* Warm pulse kick on quarter beats */
        float kick = 0.0f;
        if ((sub & 1) == 0 && step_t < 0.14f) {
            float kfreq = 52.0f + 92.0f * fast_decay(step_t * 26.0f);
            g_bgm_kick_phase = fast_wrap01(g_bgm_kick_phase + kfreq * (1.0f / (float)PSP_SAMPLE_RATE));
            float kat = (step_t < 0.002f) ? (step_t * 500.0f) : 1.0f;
            kick = fast_sin01(g_bgm_kick_phase) * 0.42f * fast_decay(step_t * 16.0f) * kat;
        } else if ((sub & 1) != 0) {
            g_bgm_kick_phase = 0.0f;
        }

        float samp = (bass * 0.85f + kick * 0.65f + arp) * 14400.0f * g_bgm_fade;
        int32_t l = (int32_t)pcm[i * 2] + (int32_t)samp;
        int32_t r = (int32_t)pcm[i * 2 + 1] + (int32_t)samp;
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        pcm[i * 2] = (int16_t)l;
        pcm[i * 2 + 1] = (int16_t)r;

        if (env > peak_env) peak_env = env;
        g_bgm_sample++;
    }
    if (g_bgm_fade > 0.05f) {
        float pulse = peak_env * 0.40f * g_bgm_fade;
        g_energy = g_energy * 0.82f + pulse * 0.18f;
        g_bass   = g_bass   * 0.78f + (pulse * 1.15f) * 0.22f;
    }
}

static int has_mp3_ext(const char *name) {
    size_t len = strlen(name);
    if (len < 4) return 0;
    return strcasecmp(name + len - 4, ".mp3") == 0;
}

static int compare_tracks(const void *a, const void *b) {
    const TrackEntry *ta = (const TrackEntry *)a;
    const TrackEntry *tb = (const TrackEntry *)b;
    return strcasecmp(ta->filename, tb->filename);
}

static void add_track(const char *full_path, const char *name) {
    if (g_track_count >= MAX_TRACKS) return;
    if (strlen(full_path) >= MAX_PATH_LEN) return;
    for (int i = 0; i < g_track_count; i++) {
        if (strcmp(g_tracks[i].path, full_path) == 0) return;
    }
    strcpy(g_tracks[g_track_count].path, full_path);
    snprintf(g_tracks[g_track_count].filename, MAX_META_LEN, "%s", name);
    g_track_count++;
}

static void scan_dir_recursive(const char *dir_path, int depth) {
    if (depth > 2 || g_track_count >= MAX_TRACKS) return;
    DIR *d = opendir(dir_path);
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_track_count < MAX_TRACKS) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        int n = snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        if (n <= 0 || n >= MAX_PATH_LEN) continue;

        struct stat st;
        if (stat(full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode)) {
            scan_dir_recursive(full, depth + 1);
        } else if (S_ISREG(st.st_mode) && has_mp3_ext(ent->d_name)) {
            add_track(full, ent->d_name);
        }
    }
    closedir(d);
}

int audio_scan_tracks(void) {
    char app_music[288];
    config_app_path(app_music, sizeof(app_music), "music");
    g_track_count = 0;
    scan_dir_recursive("ms0:/MUSIC", 0);
    scan_dir_recursive(app_music, 0);
    scan_dir_recursive("music", 0);

    if (g_track_count > 1) {
        qsort(g_tracks, (size_t)g_track_count, sizeof(TrackEntry), compare_tracks);
    }
    return g_track_count;
}

static int compare_folders(const void *a, const void *b) {
    const FolderEntry *fa = (const FolderEntry *)a;
    const FolderEntry *fb = (const FolderEntry *)b;
    return strcasecmp(fa->name, fb->name);
}

static int dir_has_mp3s(const char *dir_path, int depth) {
    if (depth > 2) return 0;
    DIR *d = opendir(dir_path);
    if (!d) return 0;

    struct dirent *ent;
    int found = 0;
    while ((ent = readdir(d)) != NULL && !found) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        int n = snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        if (n <= 0 || n >= MAX_PATH_LEN) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISREG(st.st_mode) && has_mp3_ext(ent->d_name)) {
            found = 1;
        } else if (S_ISDIR(st.st_mode)) {
            found = dir_has_mp3s(full, depth + 1);
        }
    }
    closedir(d);
    return found;
}

static void add_album_entry(const char *full_path, const char *name) {
    if (g_album_count >= MAX_ALBUMS) return;
    if (strlen(full_path) >= MAX_PATH_LEN) return;
    for (int i = 0; i < g_album_count; i++) {
        if (strcmp(g_albums[i].path, full_path) == 0) return;
    }
    strcpy(g_albums[g_album_count].path, full_path);
    snprintf(g_albums[g_album_count].name, MAX_META_LEN, "%.*s", MAX_META_LEN - 1, name);
    g_albums[g_album_count].is_all_parts = 0;
    g_album_count++;
}

static void scan_albums_root(const char *root_path) {
    DIR *d = opendir(root_path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_album_count < MAX_ALBUMS) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        int n = snprintf(full, sizeof(full), "%s/%s", root_path, ent->d_name);
        if (n <= 0 || n >= MAX_PATH_LEN) continue;
        struct stat st;
        if (stat(full, &st) == 0 && S_ISDIR(st.st_mode) && dir_has_mp3s(full, 0)) {
            add_album_entry(full, ent->d_name);
        }
    }
    closedir(d);
}

int audio_scan_albums(void) {
    char app_music[288];
    config_app_path(app_music, sizeof(app_music), "music");
    g_album_count = 0;
    scan_albums_root("ms0:/MUSIC");
    scan_albums_root(app_music);
    scan_albums_root("music");
    if (g_album_count > 1) {
        qsort(g_albums, (size_t)g_album_count, sizeof(FolderEntry), compare_folders);
    }
    return g_album_count;
}

int audio_get_album_count(void) { return g_album_count; }

const FolderEntry *audio_get_album(int index) {
    if (index < 0 || index >= g_album_count) return NULL;
    return &g_albums[index];
}

int audio_scan_album_parts(int album_index) {
    g_part_count = 0;
    if (album_index < 0 || album_index >= g_album_count) return 0;

    const char *album_path = g_albums[album_index].path;
    DIR *d = opendir(album_path);
    if (!d) return 0;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_part_count < MAX_ALBUMS - 1) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        int n = snprintf(full, sizeof(full), "%s/%s", album_path, ent->d_name);
        if (n <= 0 || n >= MAX_PATH_LEN) continue;
        struct stat st;
        if (stat(full, &st) == 0 && S_ISDIR(st.st_mode) && dir_has_mp3s(full, 0)) {
            strcpy(g_parts[g_part_count].path, full);
            snprintf(g_parts[g_part_count].name, MAX_META_LEN, "%.*s", MAX_META_LEN - 1, ent->d_name);
            g_parts[g_part_count].is_all_parts = 0;
            g_part_count++;
        }
    }
    closedir(d);

    if (g_part_count > 1) {
        qsort(g_parts, (size_t)g_part_count, sizeof(FolderEntry), compare_folders);
        /* Add "All Parts" option at the end when multiple subfolders exist */
        strcpy(g_parts[g_part_count].path, album_path);
        snprintf(g_parts[g_part_count].name, MAX_META_LEN, "All Parts");
        g_parts[g_part_count].is_all_parts = 1;
        g_part_count++;
    }
    return g_part_count;
}

int audio_get_part_count(void) { return g_part_count; }

const FolderEntry *audio_get_part(int index) {
    if (index < 0 || index >= g_part_count) return NULL;
    return &g_parts[index];
}

int audio_load_folder_tracks(const char *folder_path, int auto_play) {
    if (!folder_path) return 0;
    g_track_count = 0;
    g_current_index = -1;
    scan_dir_recursive(folder_path, 0);
    if (g_track_count > 1) {
        qsort(g_tracks, (size_t)g_track_count, sizeof(TrackEntry), compare_tracks);
    }
    if (auto_play && g_track_count > 0) {
        audio_play_track(0);
    }
    return g_track_count;
}

/* Strip extension for fallback title */
static void clean_title_from_filename(const char *filename, char *out, size_t out_sz) {
    snprintf(out, out_sz, "%s", filename);
    size_t len = strlen(out);
    if (len > 4 && strcasecmp(out + len - 4, ".mp3") == 0) {
        out[len - 4] = '\0';
    }
}

static void trim_trailing_spaces(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\0' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
}

static size_t append_utf8(uint32_t cp, char *out, size_t oi, size_t out_sz) {
    if (cp == 0) return oi;
    if (cp < 0x80) {
        if (cp >= 0x20 && oi + 1 < out_sz) out[oi++] = (char)cp;
    } else if (cp < 0x800) {
        if (oi + 2 < out_sz) {
            out[oi++] = (char)(0xC0 | (cp >> 6));
            out[oi++] = (char)(0x80 | (cp & 0x3F));
        }
    } else if (cp < 0x10000) {
        if (oi + 3 < out_sz) {
            out[oi++] = (char)(0xE0 | (cp >> 12));
            out[oi++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[oi++] = (char)(0x80 | (cp & 0x3F));
        }
    } else if (cp <= 0x10FFFF) {
        if (oi + 4 < out_sz) {
            out[oi++] = (char)(0xF0 | (cp >> 18));
            out[oi++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[oi++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[oi++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    return oi;
}

/* Convert ID3 text payload (ISO-8859-1, UTF-16, or UTF-8) into a UTF-8 buffer. */
static void decode_id3_text(const uint8_t *data, size_t len, char *out, size_t out_sz) {
    if (!data || len < 2 || out_sz == 0) return;
    uint8_t enc = data[0];
    const uint8_t *p = data + 1;
    size_t rem = len - 1;
    size_t oi = 0;

    if (enc == 1 || enc == 2) {
        int le = (enc == 1);
        if (rem >= 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF))) {
            le = (p[0] == 0xFF);
            p += 2;
            rem -= 2;
        }
        for (size_t i = 0; i + 1 < rem && oi + 4 < out_sz; i += 2) {
            uint16_t u = le ? (uint16_t)(p[i] | (p[i + 1] << 8))
                            : (uint16_t)((p[i] << 8) | p[i + 1]);
            if (u == 0) break;
            uint32_t cp = u;
            if (u >= 0xD800 && u <= 0xDBFF && i + 3 < rem) {
                uint16_t u2 = le ? (uint16_t)(p[i + 2] | (p[i + 3] << 8))
                                 : (uint16_t)((p[i + 2] << 8) | p[i + 3]);
                if (u2 >= 0xDC00 && u2 <= 0xDFFF) {
                    cp = 0x10000 + (((uint32_t)(u - 0xD800) << 10) | (uint32_t)(u2 - 0xDC00));
                    i += 2;
                }
            }
            oi = append_utf8(cp, out, oi, out_sz);
        }
    } else if (enc == 3) {
        /* UTF-8 */
        for (size_t i = 0; i < rem && oi + 1 < out_sz; i++) {
            if (p[i] == 0) break;
            if (p[i] >= 0x20 || (p[i] & 0x80)) {
                out[oi++] = (char)p[i];
            }
        }
    } else {
        /* ISO-8859-1 -> UTF-8 */
        for (size_t i = 0; i < rem && oi + 2 < out_sz; i++) {
            if (p[i] == 0) break;
            oi = append_utf8(p[i], out, oi, out_sz);
        }
    }
    out[oi] = '\0';
    trim_trailing_spaces(out);
}

static void resize_rgba_to_cover(const uint8_t *src, int sw, int sh, uint32_t *dst) {
    for (int y = 0; y < COVER_ART_SIZE; y++) {
        int sy = (y * sh) / COVER_ART_SIZE;
        if (sy >= sh) sy = sh - 1;
        for (int x = 0; x < COVER_ART_SIZE; x++) {
            int sx = (x * sw) / COVER_ART_SIZE;
            if (sx >= sw) sx = sw - 1;
            const uint8_t *px = src + (sy * sw + sx) * 4;
            /* PSP GU_PSM_8888 is little-endian ABGR */
            dst[y * COVER_ART_SIZE + x] =
                ((uint32_t)px[3] << 24) |
                ((uint32_t)px[2] << 16) |
                ((uint32_t)px[1] << 8)  |
                ((uint32_t)px[0]);
        }
    }
}

static int decode_cover_bytes(const uint8_t *bytes, size_t len, uint32_t *dst_pixels, int *dst_has_cover) {
    int w = 0, h = 0, ch = 0;
    uint8_t *img = stbi_load_from_memory(bytes, (int)len, &w, &h, &ch, 4);
    if (!img || w <= 0 || h <= 0) {
        if (img) stbi_image_free(img);
        return 0;
    }
    resize_rgba_to_cover(img, w, h, dst_pixels);
    stbi_image_free(img);
    *dst_has_cover = 1;
    return 1;
}

static int try_load_cover_file(const char *path, uint32_t *dst_pixels, int *dst_has_cover) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > MAX_APIC_BYTES) {
        fclose(f);
        return 0;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return 0;
    }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    int ok = decode_cover_bytes(buf, rd, dst_pixels, dst_has_cover);
    free(buf);
    return ok;
}

static int find_folder_cover_in_dir(const char *dir, uint32_t *dst_pixels, int *dst_has_cover) {
    static const char *const k_names[] = {
        "cover.jpg", "cover.png", "Cover.jpg", "Cover.png",
        "folder.jpg", "folder.png", "album.jpg", "album.png"
    };
    char candidate[512];
    for (size_t i = 0; i < sizeof(k_names) / sizeof(k_names[0]); i++) {
        int n = snprintf(candidate, sizeof(candidate), "%s/%s", dir, k_names[i]);
        if (n > 0 && n < (int)sizeof(candidate) && try_load_cover_file(candidate, dst_pixels, dst_has_cover)) {
            return 1;
        }
    }
    return 0;
}

static void find_folder_cover(const char *mp3_path, uint32_t *dst_pixels, int *dst_has_cover) {
    char dir[MAX_PATH_LEN];
    snprintf(dir, sizeof(dir), "%s", mp3_path);
    char *slash = strrchr(dir, '/');
    if (slash) {
        *slash = '\0';
        if (find_folder_cover_in_dir(dir, dst_pixels, dst_has_cover)) return;
    }

    char candidate[512];
    snprintf(candidate, sizeof(candidate), "%s", mp3_path);
    size_t len = strlen(candidate);
    if (len > 4 && strcasecmp(candidate + len - 4, ".mp3") == 0) {
        strcpy(candidate + len - 4, ".jpg");
        if (try_load_cover_file(candidate, dst_pixels, dst_has_cover)) return;
        strcpy(candidate + len - 4, ".png");
        try_load_cover_file(candidate, dst_pixels, dst_has_cover);
    }
}

static uint32_t read_be32(const uint8_t *b) {
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
           ((uint32_t)b[2] << 8)  | (uint32_t)b[3];
}

static uint32_t read_be24(const uint8_t *b) {
    return ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | (uint32_t)b[2];
}

static uint32_t read_syncsafe(const uint8_t *b) {
    return ((uint32_t)(b[0] & 0x7F) << 21) |
           ((uint32_t)(b[1] & 0x7F) << 14) |
           ((uint32_t)(b[2] & 0x7F) << 7)  |
           (uint32_t)(b[3] & 0x7F);
}

static void parse_apic_frame(const uint8_t *data, size_t len, int is_v22,
                             uint32_t *dst_pixels, int *dst_has_cover) {
    if (*dst_has_cover || len < 8) return;
    size_t pos = 0;
    uint8_t enc = data[pos++];

    if (is_v22) {
        if (pos + 3 >= len) return;
        pos += 3;
    } else {
        while (pos < len && data[pos] != 0) pos++;
        pos++;
    }
    if (pos >= len) return;
    pos++;

    if (enc == 1 || enc == 2) {
        while (pos + 1 < len && !(data[pos] == 0 && data[pos + 1] == 0)) pos += 2;
        pos += 2;
    } else {
        while (pos < len && data[pos] != 0) pos++;
        pos++;
    }
    if (pos >= len) return;
    decode_cover_bytes(data + pos, len - pos, dst_pixels, dst_has_cover);
}

static void extract_mp3_cover_only(const char *path, uint32_t *dst_pixels, int *dst_has_cover) {
    if (*dst_has_cover) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    uint8_t hdr[10];
    if (fread(hdr, 1, 10, f) == 10 && memcmp(hdr, "ID3", 3) == 0) {
        int ver = hdr[3];
        uint32_t tag_size = read_syncsafe(hdr + 6);
        uint32_t read_limit = tag_size > MAX_APIC_BYTES ? MAX_APIC_BYTES : tag_size;
        uint8_t *tag_buf = (uint8_t *)malloc(read_limit);
        if (tag_buf) {
            size_t got = fread(tag_buf, 1, read_limit, f);
            size_t pos = 0;
            if ((hdr[5] & 0x40) && got >= 4) {
                uint32_t ext = (ver == 4) ? read_syncsafe(tag_buf) : (read_be32(tag_buf) + 4);
                pos += ext;
            }
            while (pos < got && !*dst_has_cover) {
                if (ver == 2) {
                    if (pos + 6 > got || tag_buf[pos] == 0) break;
                    char fid[4] = { (char)tag_buf[pos], (char)tag_buf[pos + 1], (char)tag_buf[pos + 2], 0 };
                    uint32_t fsz = read_be24(tag_buf + pos + 3);
                    pos += 6;
                    if (fsz == 0 || pos + fsz > got) break;
                    if (strcmp(fid, "PIC") == 0) parse_apic_frame(tag_buf + pos, fsz, 1, dst_pixels, dst_has_cover);
                    pos += fsz;
                } else {
                    if (pos + 10 > got || tag_buf[pos] == 0) break;
                    char fid[5] = {
                        (char)tag_buf[pos], (char)tag_buf[pos + 1],
                        (char)tag_buf[pos + 2], (char)tag_buf[pos + 3], 0
                    };
                    uint32_t fsz = (ver == 4) ? read_syncsafe(tag_buf + pos + 4) : read_be32(tag_buf + pos + 4);
                    pos += 10;
                    if (fsz == 0 || pos + fsz > got) break;
                    if (strcmp(fid, "APIC") == 0) parse_apic_frame(tag_buf + pos, fsz, 0, dst_pixels, dst_has_cover);
                    pos += fsz;
                }
            }
            free(tag_buf);
        }
    }
    fclose(f);
    if (!*dst_has_cover) {
        find_folder_cover(path, dst_pixels, dst_has_cover);
    }
}

#define ALBUM_MANIFEST_FALLBACK "albums_cache.bin"
#define ALBUM_MANIFEST_MAGIC    0x41435953u /* "SYCA" */
#define ALBUM_MANIFEST_VER      2u

typedef struct {
    uint32_t magic;
    uint32_t ver;
    uint32_t root_sig;
    int32_t track_count;
    int32_t album_count;
} ManifestHeaderV2;

typedef struct {
    char name[MAX_META_LEN];
    uint32_t fp_hash;
    int32_t track_count;
    int32_t part_count;
    int32_t has_cover;
    char track_names[MAX_PREVIEW_TRACKS][MAX_META_LEN];
} ManifestDiskEntry;

typedef struct {
    ManifestDiskEntry meta;
    uint32_t *cover_pixels;
    int claimed;
} ManifestMemEntry;

typedef struct {
    char key[MAX_META_LEN];
    uint32_t mtime;
    uint32_t size;
    uint8_t is_dir;
} QuickRootSigEntry;

static uint32_t fnv1a_step(uint32_t h, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static int compare_quick_sig(const void *a, const void *b) {
    const QuickRootSigEntry *qa = (const QuickRootSigEntry *)a;
    const QuickRootSigEntry *qb = (const QuickRootSigEntry *)b;
    return strcmp(qa->key, qb->key);
}

static QuickRootSigEntry s_sig_items[256];

/* Fast non-recursive top-level check so reopening the game avoids full Memory Stick scans */
static uint32_t compute_quick_music_tree_sig(void) {
    char app_music[288];
    config_app_path(app_music, sizeof(app_music), "music");
    const char *k_roots[3] = {
        "ms0:/MUSIC",
        app_music,
        "music"
    };
    int count = 0;
    for (int r = 0; r < 3; r++) {
        DIR *d = opendir(k_roots[r]);
        if (!d) continue;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && count < 256) {
            if (ent->d_name[0] == '.') continue;
            char full[512];
            int n = snprintf(full, sizeof(full), "%s/%s", k_roots[r], ent->d_name);
            if (n <= 0 || n >= (int)sizeof(full)) continue;
            struct stat st;
            if (stat(full, &st) != 0) continue;
            snprintf(s_sig_items[count].key, sizeof(s_sig_items[count].key), "%d:%.120s", r, ent->d_name);
            s_sig_items[count].mtime = (uint32_t)st.st_mtime;
            s_sig_items[count].size  = S_ISDIR(st.st_mode) ? 0u : (uint32_t)st.st_size;
            s_sig_items[count].is_dir = S_ISDIR(st.st_mode) ? 1u : 0u;
            count++;
        }
        closedir(d);
    }
    if (count > 1) {
        qsort(s_sig_items, (size_t)count, sizeof(s_sig_items[0]), compare_quick_sig);
    }
    uint32_t h = 2166136261u;
    h = fnv1a_step(h, &count, sizeof(count));
    for (int i = 0; i < count; i++) {
        h = fnv1a_step(h, s_sig_items[i].key, strlen(s_sig_items[i].key));
        h = fnv1a_step(h, &s_sig_items[i].mtime, sizeof(s_sig_items[i].mtime));
        h = fnv1a_step(h, &s_sig_items[i].size, sizeof(s_sig_items[i].size));
        h = fnv1a_step(h, &s_sig_items[i].is_dir, sizeof(s_sig_items[i].is_dir));
    }
    return h;
}

static TrackEntry g_preview_scratch[MAX_TRACKS];
static uint32_t g_preview_sizes[MAX_TRACKS];
static int g_preview_scratch_count = 0;

/* Cached path table + 8-slot RAM LRU for fast async song-cover scrolling without stutters */
#define SONG_COV_CACHE_SLOTS 8
typedef struct {
    int valid;
    int album_idx;
    int track_idx;
    int has_cover;
    uint32_t stamp;
    uint32_t pixels[COVER_ART_SIZE * COVER_ART_SIZE];
} SongCoverSlot;

static SongCoverSlot g_song_cov_cache[SONG_COV_CACHE_SLOTS];
static uint32_t g_song_cov_stamp = 1;
static TrackEntry g_cov_album_paths[MAX_TRACKS];
static int g_cov_album_path_count = 0;
static int g_cov_album_cached_id = -999;

static volatile int g_cov_req_pending = 0;
static volatile int g_cov_req_album = -1;
static volatile int g_cov_req_track = -1;
static volatile uint32_t g_cov_req_seq = 0;
static volatile int g_cov_ready_flag = 0;
static volatile int g_cov_ready_album = -1;
static volatile int g_cov_ready_track = -1;
static volatile int g_cov_ready_has = 0;
static uint32_t g_cov_ready_pixels[COVER_ART_SIZE * COVER_ART_SIZE];

static void collect_preview_recursive(const char *dir_path, int depth, AlbumPreview *out) {
    if (depth > 2) return;
    DIR *d = opendir(dir_path);
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        int n = snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        if (n <= 0 || n >= MAX_PATH_LEN) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode)) {
            if (depth == 0 && dir_has_mp3s(full, 0)) {
                out->part_count++;
            }
            collect_preview_recursive(full, depth + 1, out);
        } else if (S_ISREG(st.st_mode) && has_mp3_ext(ent->d_name)) {
            out->track_count++;
            if (g_preview_scratch_count < MAX_TRACKS) {
                strcpy(g_preview_scratch[g_preview_scratch_count].path, full);
                snprintf(g_preview_scratch[g_preview_scratch_count].filename, MAX_META_LEN, "%s", ent->d_name);
                g_preview_sizes[g_preview_scratch_count] = (uint32_t)st.st_size;
                g_preview_scratch_count++;
            }
        }
    }
    closedir(d);
}

static AlbumPreview g_album_cache[MAX_ALBUMS];
static int g_album_cache_count = 0;

static void audio_clear_boot_cache(void) {
    for (int i = 0; i < MAX_ALBUMS; i++) {
        if (g_album_cache[i].cover_pixels) {
            free(g_album_cache[i].cover_pixels);
            g_album_cache[i].cover_pixels = NULL;
        }
        g_album_cache[i].has_cover = 0;
    }
    g_album_cache_count = 0;
    g_cov_album_cached_id = -999;
    g_cov_req_pending = 0;
    g_cov_ready_flag = 0;
    for (int s = 0; s < SONG_COV_CACHE_SLOTS; s++) g_song_cov_cache[s].valid = 0;
}

static uint32_t compute_album_fingerprint(const AlbumPreview *out) {
    uint32_t h = 2166136261u;
    h = fnv1a_step(h, &out->track_count, sizeof(out->track_count));
    h = fnv1a_step(h, &out->part_count, sizeof(out->part_count));
    for (int i = 0; i < g_preview_scratch_count; i++) {
        h = fnv1a_step(h, g_preview_scratch[i].filename, strlen(g_preview_scratch[i].filename));
        h = fnv1a_step(h, &g_preview_sizes[i], sizeof(g_preview_sizes[i]));
    }
    return h;
}

static int load_album_manifest(ManifestMemEntry *entries, int max_n,
                               uint32_t *out_root_sig,
                               TrackEntry *out_tracks, int *out_track_count,
                               FolderEntry *out_albums, int *out_album_count,
                               int *out_complete) {
    if (out_root_sig) *out_root_sig = 0;
    if (out_track_count) *out_track_count = 0;
    if (out_album_count) *out_album_count = 0;
    if (out_complete) *out_complete = 0;

    char manifest_path[288];
    config_app_path(manifest_path, sizeof(manifest_path), "albums_cache.bin");
    FILE *f = fopen(manifest_path, "rb");
    if (!f) f = fopen(ALBUM_MANIFEST_FALLBACK, "rb");
    if (!f) return 0;

    ManifestHeaderV2 hdr;
    if (fread(&hdr, sizeof(hdr), 1, f) != 1 ||
        hdr.magic != ALBUM_MANIFEST_MAGIC || hdr.ver != ALBUM_MANIFEST_VER ||
        hdr.track_count < 0 || hdr.track_count > MAX_TRACKS ||
        hdr.album_count < 0 || hdr.album_count > max_n) {
        fclose(f);
        return 0;
    }

    if (out_root_sig) *out_root_sig = hdr.root_sig;

    if (hdr.track_count > 0) {
        if (out_tracks) {
            if (fread(out_tracks, sizeof(TrackEntry), (size_t)hdr.track_count, f) != (size_t)hdr.track_count) {
                fclose(f);
                return 0;
            }
            if (out_track_count) *out_track_count = hdr.track_count;
        } else {
            fseek(f, (long)((size_t)hdr.track_count * sizeof(TrackEntry)), SEEK_CUR);
        }
    }
    if (hdr.album_count > 0) {
        if (out_albums) {
            if (fread(out_albums, sizeof(FolderEntry), (size_t)hdr.album_count, f) != (size_t)hdr.album_count) {
                fclose(f);
                return 0;
            }
            if (out_album_count) *out_album_count = hdr.album_count;
        } else {
            fseek(f, (long)((size_t)hdr.album_count * sizeof(FolderEntry)), SEEK_CUR);
        }
    }

    int loaded = 0;
    for (int i = 0; i < hdr.album_count; i++) {
        memset(&entries[i], 0, sizeof(entries[i]));
        if (fread(&entries[i].meta, sizeof(ManifestDiskEntry), 1, f) != 1) break;
        if (entries[i].meta.has_cover) {
            uint32_t *pix = (uint32_t *)malloc(COVER_ART_SIZE * COVER_ART_SIZE * sizeof(uint32_t));
            if (!pix) break;
            if (fread(pix, COVER_ART_SIZE * COVER_ART_SIZE * sizeof(uint32_t), 1, f) != 1) {
                free(pix);
                break;
            }
            entries[i].cover_pixels = pix;
        }
        loaded++;
    }
    fclose(f);
    if (out_complete && loaded == hdr.album_count) *out_complete = 1;
    return loaded;
}

static void save_album_manifest(const AlbumPreview *previews, const uint32_t *fps, int count, uint32_t root_sig) {
    char manifest_path[288];
    config_app_path(manifest_path, sizeof(manifest_path), "albums_cache.bin");
    FILE *f = fopen(manifest_path, "wb");
    if (!f) f = fopen(ALBUM_MANIFEST_FALLBACK, "wb");
    if (!f) return;

    ManifestHeaderV2 hdr;
    hdr.magic = ALBUM_MANIFEST_MAGIC;
    hdr.ver = ALBUM_MANIFEST_VER;
    hdr.root_sig = root_sig;
    hdr.track_count = (int32_t)g_track_count;
    hdr.album_count = (int32_t)count;
    fwrite(&hdr, sizeof(hdr), 1, f);

    if (g_track_count > 0) {
        fwrite(g_tracks, sizeof(TrackEntry), (size_t)g_track_count, f);
    }
    if (count > 0) {
        fwrite(g_albums, sizeof(FolderEntry), (size_t)count, f);
    }

    for (int i = 0; i < count; i++) {
        ManifestDiskEntry d;
        memset(&d, 0, sizeof(d));
        snprintf(d.name, sizeof(d.name), "%s", previews[i].name);
        d.fp_hash = fps[i];
        d.track_count = previews[i].track_count;
        d.part_count = previews[i].part_count;
        d.has_cover = (previews[i].has_cover && previews[i].cover_pixels) ? 1 : 0;
        memcpy(d.track_names, previews[i].track_names, sizeof(d.track_names));
        fwrite(&d, sizeof(d), 1, f);
        if (d.has_cover) {
            fwrite(previews[i].cover_pixels, COVER_ART_SIZE * COVER_ART_SIZE * sizeof(uint32_t), 1, f);
        }
    }
    fclose(f);
}

static int build_or_reuse_album_preview(int album_index, AlbumPreview *out, uint32_t *out_fp,
                                        ManifestMemEntry *old_entries, int old_count,
                                        int allow_cover, int *dirty) {
    memset(out, 0, sizeof(*out));
    out->album_index = album_index;
    *out_fp = 0;
    if (album_index < 0 || album_index >= g_album_count) return 0;

    const FolderEntry *al = &g_albums[album_index];
    snprintf(out->name, sizeof(out->name), "%s", al->name);

    g_preview_scratch_count = 0;
    collect_preview_recursive(al->path, 0, out);
    if (g_preview_scratch_count > 1) {
        qsort(g_preview_scratch, (size_t)g_preview_scratch_count, sizeof(TrackEntry), compare_tracks);
    }

    int n_store = (g_preview_scratch_count < MAX_PREVIEW_TRACKS) ? g_preview_scratch_count : MAX_PREVIEW_TRACKS;
    for (int i = 0; i < n_store; i++) {
        clean_title_from_filename(g_preview_scratch[i].filename, out->track_names[i], MAX_META_LEN);
    }
    uint32_t fp = compute_album_fingerprint(out);
    *out_fp = fp;

    /* Check persistent manifest first: skip heavy MP3/JPG decoding when folder & songs are unchanged */
    for (int j = 0; j < old_count; j++) {
        if (!old_entries[j].claimed &&
            old_entries[j].meta.fp_hash == fp &&
            old_entries[j].meta.track_count == out->track_count &&
            old_entries[j].meta.part_count == out->part_count &&
            strcmp(old_entries[j].meta.name, out->name) == 0) {
            old_entries[j].claimed = 1;
            if (allow_cover && old_entries[j].meta.has_cover && old_entries[j].cover_pixels) {
                out->has_cover = 1;
                out->cover_pixels = old_entries[j].cover_pixels;
                old_entries[j].cover_pixels = NULL;
            }
            return 1; /* manifest cache hit! */
        }
    }

    *dirty = 1;
    if (allow_cover) {
        uint32_t *buf = (uint32_t *)malloc(COVER_ART_SIZE * COVER_ART_SIZE * sizeof(uint32_t));
        if (buf) {
            find_folder_cover_in_dir(al->path, buf, &out->has_cover);
            if (!out->has_cover && g_preview_scratch_count > 0) {
                extract_mp3_cover_only(g_preview_scratch[0].path, buf, &out->has_cover);
            }
            if (out->has_cover) {
                out->cover_pixels = buf;
            } else {
                free(buf);
            }
        }
    }
    return 0;
}

static void store_song_cover_lru(int album_idx, int track_idx, int has_cov, const uint32_t *pixels) {
    int pick = 0;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int s = 0; s < SONG_COV_CACHE_SLOTS; s++) {
        if (g_song_cov_cache[s].valid &&
            g_song_cov_cache[s].album_idx == album_idx &&
            g_song_cov_cache[s].track_idx == track_idx) {
            pick = s;
            break;
        }
        if (!g_song_cov_cache[s].valid) {
            pick = s;
            break;
        }
        if (g_song_cov_cache[s].stamp < oldest) {
            oldest = g_song_cov_cache[s].stamp;
            pick = s;
        }
    }
    g_song_cov_cache[pick].valid = 1;
    g_song_cov_cache[pick].album_idx = album_idx;
    g_song_cov_cache[pick].track_idx = track_idx;
    g_song_cov_cache[pick].has_cover = has_cov;
    g_song_cov_cache[pick].stamp = ++g_song_cov_stamp;
    if (has_cov && pixels) {
        memcpy(g_song_cov_cache[pick].pixels, pixels, sizeof(g_song_cov_cache[pick].pixels));
    }
}

int audio_try_get_cached_song_cover(int album_index, int track_index, uint32_t *dst_pixels, int *dst_has_cover) {
    if (!dst_pixels || !dst_has_cover) return 0;
    for (int s = 0; s < SONG_COV_CACHE_SLOTS; s++) {
        if (g_song_cov_cache[s].valid &&
            g_song_cov_cache[s].album_idx == album_index &&
            g_song_cov_cache[s].track_idx == track_index) {
            g_song_cov_cache[s].stamp = ++g_song_cov_stamp;
            *dst_has_cover = g_song_cov_cache[s].has_cover;
            if (g_song_cov_cache[s].has_cover) {
                memcpy(dst_pixels, g_song_cov_cache[s].pixels, COVER_ART_SIZE * COVER_ART_SIZE * sizeof(uint32_t));
            }
            return 1;
        }
    }
    return 0;
}

int audio_load_album_track_cover(int album_index, int track_index, uint32_t *dst_pixels, int *dst_has_cover) {
    if (!dst_pixels || !dst_has_cover) return 0;
    *dst_has_cover = 0;
    if (audio_try_get_cached_song_cover(album_index, track_index, dst_pixels, dst_has_cover)) {
        return *dst_has_cover;
    }

    if (album_index < 0) {
        if (track_index < 0 || track_index >= g_track_count) return 0;
        extract_mp3_cover_only(g_tracks[track_index].path, dst_pixels, dst_has_cover);
        store_song_cover_lru(album_index, track_index, *dst_has_cover, dst_pixels);
        return *dst_has_cover;
    }

    if (album_index >= g_album_count) return 0;
    if (g_cov_album_cached_id != album_index) {
        AlbumPreview dummy;
        memset(&dummy, 0, sizeof(dummy));
        g_preview_scratch_count = 0;
        collect_preview_recursive(g_albums[album_index].path, 0, &dummy);
        if (g_preview_scratch_count > 1) {
            qsort(g_preview_scratch, (size_t)g_preview_scratch_count, sizeof(TrackEntry), compare_tracks);
        }
        g_cov_album_path_count = g_preview_scratch_count;
        if (g_cov_album_path_count > 0) {
            memcpy(g_cov_album_paths, g_preview_scratch,
                   (size_t)g_cov_album_path_count * sizeof(TrackEntry));
        }
        g_cov_album_cached_id = album_index;
    }
    if (track_index < 0 || track_index >= g_cov_album_path_count) return 0;

    extract_mp3_cover_only(g_cov_album_paths[track_index].path, dst_pixels, dst_has_cover);
    if (!*dst_has_cover) {
        find_folder_cover_in_dir(g_albums[album_index].path, dst_pixels, dst_has_cover);
    }
    store_song_cover_lru(album_index, track_index, *dst_has_cover, dst_pixels);
    return *dst_has_cover;
}

void audio_request_song_cover_async(int album_index, int track_index) {
    g_cov_req_album = album_index;
    g_cov_req_track = track_index;
    g_cov_req_seq++;
    __asm__ volatile("" ::: "memory");
    g_cov_req_pending = 1;
}

int audio_poll_song_cover_async(int expect_album, int expect_track, uint32_t *dst_pixels, int *dst_has_cover) {
    if (!g_cov_ready_flag) return 0;
    if (g_cov_ready_album != expect_album || g_cov_ready_track != expect_track) {
        g_cov_ready_flag = 0;
        return 0;
    }
    *dst_has_cover = g_cov_ready_has;
    if (g_cov_ready_has && dst_pixels) {
        memcpy(dst_pixels, g_cov_ready_pixels, sizeof(g_cov_ready_pixels));
    }
    g_cov_ready_flag = 0;
    return 1;
}

void audio_build_boot_cache_mode(ScanProgressCb cb, void *userdata, int force_rescan) {
    audio_clear_boot_cache();
    if (cb) cb(0.06f, force_rescan ? "Rescanning drive..." : "Checking library manifest...", userdata);

    ManifestMemEntry *old_entries = (ManifestMemEntry *)calloc(MAX_ALBUMS, sizeof(ManifestMemEntry));
    uint32_t manifest_sig = 0;
    int cached_tracks = 0, cached_albums = 0, complete = 0;
    int old_count = old_entries
        ? load_album_manifest(old_entries, MAX_ALBUMS, &manifest_sig,
                              g_tracks, &cached_tracks, g_albums, &cached_albums, &complete)
        : 0;
    uint32_t root_sig = compute_quick_music_tree_sig();

    /* Fast path: when drive top-level folders/mtimes match manifest v2, skip recursive scanning completely */
    if (!force_rescan && complete && old_count == cached_albums && root_sig == manifest_sig) {
        g_track_count = cached_tracks;
        g_album_count = cached_albums;
        g_current_index = -1;
        for (int i = 0; i < cached_albums; i++) {
            AlbumPreview *dst = &g_album_cache[i];
            memset(dst, 0, sizeof(*dst));
            dst->album_index = i;
            snprintf(dst->name, sizeof(dst->name), "%s", old_entries[i].meta.name);
            dst->track_count = old_entries[i].meta.track_count;
            dst->part_count  = old_entries[i].meta.part_count;
            memcpy(dst->track_names, old_entries[i].meta.track_names, sizeof(dst->track_names));
            if (old_entries[i].meta.has_cover && old_entries[i].cover_pixels) {
                dst->has_cover = 1;
                dst->cover_pixels = old_entries[i].cover_pixels;
                old_entries[i].cover_pixels = NULL;
            }
        }
        g_album_cache_count = cached_albums;
        free(old_entries);
        if (cb) cb(0.98f, "Loaded cached library!", userdata);
        return;
    }

    if (cb) cb(0.10f, "Scanning MP3 tracks...", userdata);
    audio_scan_tracks();
    if (cb) cb(0.22f, "Scanning album folders...", userdata);
    audio_scan_albums();

    int n = g_album_count;
    uint32_t fps[MAX_ALBUMS];
    memset(fps, 0, sizeof(fps));
    int dirty = force_rescan || !complete || (old_count != n) || (root_sig != manifest_sig);

    for (int i = 0; i < n; i++) {
        if (cb) {
            float prog = 0.24f + 0.68f * ((float)i / (float)(n > 0 ? n : 1));
            char msg[128];
            snprintf(msg, sizeof(msg), "Checking %.42s (%d/%d)...", g_albums[i].name, i + 1, n);
            cb(prog, msg, userdata);
        }
        int hit = build_or_reuse_album_preview(i, &g_album_cache[i], &fps[i],
                                               old_entries, old_count, i < 48, &dirty);
        if (!hit && cb) {
            float prog = 0.24f + 0.68f * ((float)(i + 1) / (float)(n > 0 ? n : 1));
            char msg[128];
            snprintf(msg, sizeof(msg), "Cached new album %.36s (%d/%d)", g_albums[i].name, i + 1, n);
            cb(prog, msg, userdata);
        }
    }
    g_album_cache_count = n;

    if (dirty && old_entries) {
        if (cb) cb(0.94f, "Saving library manifest...", userdata);
        save_album_manifest(g_album_cache, fps, n, root_sig);
    }
    if (old_entries) {
        for (int j = 0; j < old_count; j++) {
            if (old_entries[j].cover_pixels) free(old_entries[j].cover_pixels);
        }
        free(old_entries);
    }
    if (cb) cb(0.98f, "Finalizing music library...", userdata);
}

void audio_build_boot_cache(ScanProgressCb cb, void *userdata) {
    audio_build_boot_cache_mode(cb, userdata, 0);
}

const AlbumPreview *audio_get_cached_album(int album_index) {
    if (album_index < 0 || album_index >= g_album_cache_count) return NULL;
    return &g_album_cache[album_index];
}

static void parse_id3_tags(const char *path, const char *filename) {
    memset(&g_meta, 0, sizeof(g_meta));
    clean_title_from_filename(filename, g_meta.title, sizeof(g_meta.title));
    snprintf(g_meta.artist, sizeof(g_meta.artist), "Unknown Artist");
    g_meta.album[0] = '\0';
    g_meta.has_album = 0;
    g_meta.has_cover = 0;
    g_has_tag_bpm = 0;
    g_bpm = 120.0f;
    g_beat_clock = 0.0f;
    g_last_beat_t = -10.0f;
    g_beat_hist_count = 0;
    g_beat_hist_pos = 0;
    g_slow_bass = 0.1f;

    FILE *f = fopen(path, "rb");
    if (!f) return;

    uint8_t hdr[10];
    if (fread(hdr, 1, 10, f) == 10 && memcmp(hdr, "ID3", 3) == 0) {
        int ver = hdr[3];
        uint32_t tag_size = read_syncsafe(hdr + 6);
        uint32_t read_limit = tag_size > MAX_APIC_BYTES ? MAX_APIC_BYTES : tag_size;
        uint8_t *tag_buf = (uint8_t *)malloc(read_limit);
        if (tag_buf) {
            size_t got = fread(tag_buf, 1, read_limit, f);
            size_t pos = 0;
            /* Skip extended header if present (v2.3/v2.4 bit 6) */
            if ((hdr[5] & 0x40) && got >= 4) {
                uint32_t ext = (ver == 4) ? read_syncsafe(tag_buf) : (read_be32(tag_buf) + 4);
                pos += ext;
            }
            while (pos < got) {
                if (ver == 2) {
                    if (pos + 6 > got || tag_buf[pos] == 0) break;
                    char fid[4] = { (char)tag_buf[pos], (char)tag_buf[pos + 1], (char)tag_buf[pos + 2], 0 };
                    uint32_t fsz = read_be24(tag_buf + pos + 3);
                    pos += 6;
                    if (fsz == 0 || pos + fsz > got) break;
                    if (strcmp(fid, "TT2") == 0) decode_id3_text(tag_buf + pos, fsz, g_meta.title, sizeof(g_meta.title));
                    else if (strcmp(fid, "TP1") == 0) decode_id3_text(tag_buf + pos, fsz, g_meta.artist, sizeof(g_meta.artist));
                    else if (strcmp(fid, "TAL") == 0) {
                        decode_id3_text(tag_buf + pos, fsz, g_meta.album, sizeof(g_meta.album));
                        if (g_meta.album[0]) g_meta.has_album = 1;
                    } else if (strcmp(fid, "PIC") == 0) {
                        parse_apic_frame(tag_buf + pos, fsz, 1, g_meta.cover_pixels, &g_meta.has_cover);
                    }
                    pos += fsz;
                } else {
                    if (pos + 10 > got || tag_buf[pos] == 0) break;
                    char fid[5] = {
                        (char)tag_buf[pos], (char)tag_buf[pos + 1],
                        (char)tag_buf[pos + 2], (char)tag_buf[pos + 3], 0
                    };
                    uint32_t fsz = (ver == 4) ? read_syncsafe(tag_buf + pos + 4) : read_be32(tag_buf + pos + 4);
                    pos += 10;
                    if (fsz == 0 || pos + fsz > got) break;
                    if (strcmp(fid, "TIT2") == 0) decode_id3_text(tag_buf + pos, fsz, g_meta.title, sizeof(g_meta.title));
                    else if (strcmp(fid, "TPE1") == 0) decode_id3_text(tag_buf + pos, fsz, g_meta.artist, sizeof(g_meta.artist));
                    else if (strcmp(fid, "TALB") == 0) {
                        decode_id3_text(tag_buf + pos, fsz, g_meta.album, sizeof(g_meta.album));
                        if (g_meta.album[0]) g_meta.has_album = 1;
                    } else if (strcmp(fid, "TBPM") == 0) {
                        char bpm_str[16] = {0};
                        decode_id3_text(tag_buf + pos, fsz, bpm_str, sizeof(bpm_str));
                        float b = (float)atof(bpm_str);
                        if (b >= 45.0f && b <= 240.0f) {
                            g_bpm = b;
                            g_has_tag_bpm = 1;
                        }
                    } else if (strcmp(fid, "APIC") == 0) {
                        parse_apic_frame(tag_buf + pos, fsz, 0, g_meta.cover_pixels, &g_meta.has_cover);
                    }
                    pos += fsz;
                }
            }
            free(tag_buf);
        }
    }

    /* ID3v1 fallback from last 128 bytes if artist/album still missing */
    if (strcmp(g_meta.artist, "Unknown Artist") == 0 || !g_meta.has_album) {
        if (fseek(f, -128, SEEK_END) == 0) {
            uint8_t v1[128];
            if (fread(v1, 1, 128, f) == 128 && memcmp(v1, "TAG", 3) == 0) {
                char tmp[32];
                memcpy(tmp, v1 + 3, 30); tmp[30] = '\0'; trim_trailing_spaces(tmp);
                if (tmp[0] && strncmp(g_meta.title, filename, strlen(tmp)) != 0) {
                    snprintf(g_meta.title, sizeof(g_meta.title), "%s", tmp);
                }
                memcpy(tmp, v1 + 33, 30); tmp[30] = '\0'; trim_trailing_spaces(tmp);
                if (tmp[0] && strcmp(g_meta.artist, "Unknown Artist") == 0) {
                    snprintf(g_meta.artist, sizeof(g_meta.artist), "%s", tmp);
                }
                memcpy(tmp, v1 + 63, 30); tmp[30] = '\0'; trim_trailing_spaces(tmp);
                if (tmp[0] && !g_meta.has_album) {
                    snprintf(g_meta.album, sizeof(g_meta.album), "%s", tmp);
                    g_meta.has_album = 1;
                }
            }
        }
    }
    fclose(f);

    if (!g_meta.has_album && g_current_album_idx >= 0 && g_current_album_idx < g_album_count) {
        snprintf(g_meta.album, sizeof(g_meta.album), "%s", g_albums[g_current_album_idx].name);
        g_meta.has_album = 1;
    }
    if (!g_meta.has_cover) {
        find_folder_cover(path, g_meta.cover_pixels, &g_meta.has_cover);
    }
    __asm__ volatile("" ::: "memory");
    g_cover_dirty = 1;
}

static void update_reactive_levels(const int16_t *pcm_stereo, int frames) {
    static float lp_bass = 0.0f;
    double sum_sq = 0.0;
    double bass_sq = 0.0;
    for (int i = 0; i < frames; i++) {
        float mono = ((float)pcm_stereo[i * 2] + (float)pcm_stereo[i * 2 + 1]) * (0.5f / 32768.0f);
        sum_sq += (double)(mono * mono);
        /* Simple 1-pole low-pass isolates kick/bass energy for the glow pulse */
        lp_bass = lp_bass * 0.90f + mono * 0.10f;
        bass_sq += (double)(lp_bass * lp_bass);
    }
    float rms = sqrtf((float)(sum_sq / (double)frames)) * 2.4f;
    float bass = sqrtf((float)(bass_sq / (double)frames)) * 4.2f;
    if (rms > 1.0f) rms = 1.0f;
    if (bass > 1.0f) bass = 1.0f;

    float cur_e = g_energy;
    float cur_b = g_bass;
    g_energy = (rms > cur_e) ? (cur_e * 0.45f + rms * 0.55f) : (cur_e * 0.86f + rms * 0.14f);
    g_bass   = (bass > cur_b) ? (cur_b * 0.35f + bass * 0.65f) : (cur_b * 0.84f + bass * 0.16f);

    /* Real-time bass-onset BPM estimator (used if MP3 lacks a TBPM tag) */
    g_beat_clock += (float)AUDIO_SAMPLES / (float)PSP_SAMPLE_RATE;
    g_slow_bass = g_slow_bass * 0.94f + bass * 0.06f;
    if (!g_has_tag_bpm && bass > g_slow_bass * 1.24f && bass > 0.10f &&
        (g_beat_clock - g_last_beat_t) >= 0.22f) {
        float dt = g_beat_clock - g_last_beat_t;
        g_last_beat_t = g_beat_clock;
        if (dt >= 0.22f && dt <= 1.50f) {
            float inst_bpm = 60.0f / dt;
            while (inst_bpm < 78.0f) inst_bpm *= 2.0f;
            while (inst_bpm > 195.0f) inst_bpm *= 0.5f;

            g_beat_hist[g_beat_hist_pos] = inst_bpm;
            g_beat_hist_pos = (g_beat_hist_pos + 1) % 8;
            if (g_beat_hist_count < 8) g_beat_hist_count++;

            if (g_beat_hist_count >= 3) {
                float sorted[8];
                memcpy(sorted, g_beat_hist, (size_t)g_beat_hist_count * sizeof(float));
                for (int i = 1; i < g_beat_hist_count; i++) {
                    float key = sorted[i];
                    int j = i - 1;
                    while (j >= 0 && sorted[j] > key) {
                        sorted[j + 1] = sorted[j];
                        j--;
                    }
                    sorted[j + 1] = key;
                }
                float med = sorted[g_beat_hist_count / 2];
                g_bpm = g_bpm * 0.80f + med * 0.20f;
            }
        }
    }
}

#define SEEK_TABLE_CAP 64
static char g_mp3_io_buf[32768];
static drmp3_seek_point g_seek_pts[SEEK_TABLE_CAP];
static volatile int g_mp3_indexing = 0;

static size_t mp3_io_read(void *pUserData, void *pBufferOut, size_t bytesToRead) {
    if (g_mp3_indexing && g_open_requested) return 0;
    return fread(pBufferOut, 1, bytesToRead, (FILE *)pUserData);
}

static drmp3_bool32 mp3_io_seek(void *pUserData, int offset, drmp3_seek_origin origin) {
    int whence = (origin == DRMP3_SEEK_SET) ? SEEK_SET : SEEK_CUR;
    return fseek((FILE *)pUserData, offset, whence) == 0 ? DRMP3_TRUE : DRMP3_FALSE;
}

static drmp3_bool32 mp3_io_tell(void *pUserData, drmp3_int64 *pCursor) {
    long pos = ftell((FILE *)pUserData);
    if (pos < 0) return DRMP3_FALSE;
    *pCursor = (drmp3_int64)pos;
    return DRMP3_TRUE;
}

static drmp3_uint64 estimate_fast_pcm_frames(const drmp3 *mp3, FILE *fp, long file_sz) {
    if (mp3->totalPCMFrameCount != DRMP3_UINT64_MAX) {
        return (mp3->totalPCMFrameCount > mp3->delayInPCMFrames)
            ? (mp3->totalPCMFrameCount - mp3->delayInPCMFrames)
            : mp3->totalPCMFrameCount;
    }
    if (!fp || file_sz <= (long)mp3->streamStartOffset || mp3->sampleRate == 0) return 0;

    long saved = ftell(fp);
    unsigned kbps = 192;
    if (fseek(fp, (long)mp3->streamStartOffset, SEEK_SET) == 0) {
        uint8_t scan[1024];
        size_t got = fread(scan, 1, sizeof(scan), fp);
        for (size_t i = 0; i + 4 <= got; i++) {
            if (drmp3_hdr_valid(scan + i)) {
                unsigned k = drmp3_hdr_bitrate_kbps(scan + i);
                if (k >= 32 && k <= 320) { kbps = k; break; }
            }
        }
    }
    if (saved >= 0) fseek(fp, saved, SEEK_SET);
    double audio_bytes = (double)(file_sz - (long)mp3->streamStartOffset);
    double sec = (audio_bytes * 8.0) / ((double)kbps * 1000.0);
    return (drmp3_uint64)(sec * (double)mp3->sampleRate);
}

static void service_async_cover_request(void) {
    if (!g_cov_req_pending) return;
    g_cov_req_pending = 0;
    uint32_t seq = g_cov_req_seq;
    int req_al = g_cov_req_album;
    int req_tr = g_cov_req_track;
    int has_cov = 0;
    static uint32_t tmp_pix[COVER_ART_SIZE * COVER_ART_SIZE];
    sceKernelChangeThreadPriority(0, 0x24);
    audio_load_album_track_cover(req_al, req_tr, tmp_pix, &has_cov);
    sceKernelChangeThreadPriority(0, 0x16);
    if (seq == g_cov_req_seq) {
        if (has_cov) memcpy(g_cov_ready_pixels, tmp_pix, sizeof(g_cov_ready_pixels));
        g_cov_ready_has = has_cov;
        g_cov_ready_album = req_al;
        g_cov_ready_track = req_tr;
        __asm__ volatile("" ::: "memory");
        g_cov_ready_flag = 1;
    }
}

static int audio_thread_func(SceSize args, void *argp) {
    int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, AUDIO_SAMPLES, PSP_AUDIO_FORMAT_STEREO);
    if (ch < 0) return -1;

    drmp3 mp3;
    FILE *mp3_fp = NULL;
    long mp3_file_sz = 0;
    int mp3_open = 0;
    int seek_table_built = 0;
    drmp3_uint64 total_frames = 0;
    drmp3_uint64 played_frames = 0;
    int buf_idx = 0;

    while (g_running) {
        service_async_cover_request();
        if (g_stop_requested) {
            g_stop_requested = 0;
            if (mp3_open) {
                drmp3_uninit(&mp3);
                mp3_open = 0;
            }
            if (mp3_fp) {
                fclose(mp3_fp);
                mp3_fp = NULL;
            }
            seek_table_built = 0;
            g_playing = 0;
            g_paused = 0;
            g_pos_sec = 0.0f;
            g_dur_sec = 0.0f;
            g_energy = 0.0f;
            g_bass = 0.0f;
        }

        if (g_open_requested) {
            int idx = g_requested_index;
            g_open_requested = 0;
            g_track_finished = 0;
            g_seek_requested = 0;
            seek_table_built = 0;
            if (mp3_open) {
                drmp3_uninit(&mp3);
                mp3_open = 0;
            }
            if (mp3_fp) {
                fclose(mp3_fp);
                mp3_fp = NULL;
            }
            if (idx >= 0 && idx < g_track_count) {
                /* Drop priority below main render thread (0x20) during I/O & cover decode so 60 FPS video never freezes */
                sceKernelChangeThreadPriority(0, 0x24);
                parse_id3_tags(g_tracks[idx].path, g_tracks[idx].filename);
                if (g_open_requested) {
                    sceKernelChangeThreadPriority(0, 0x16);
                    continue;
                }
                mp3_fp = fopen(g_tracks[idx].path, "rb");
                if (mp3_fp) {
                    setvbuf(mp3_fp, g_mp3_io_buf, _IOFBF, sizeof(g_mp3_io_buf));
                    fseek(mp3_fp, 0, SEEK_END);
                    mp3_file_sz = ftell(mp3_fp);
                    fseek(mp3_fp, 0, SEEK_SET);
                    if (drmp3_init(&mp3, mp3_io_read, mp3_io_seek, mp3_io_tell, NULL, mp3_fp, NULL)) {
                        mp3_open = 1;
                        g_current_index = idx;
                        total_frames = estimate_fast_pcm_frames(&mp3, mp3_fp, mp3_file_sz);
                        played_frames = 0;
                        g_dur_sec = mp3.sampleRate > 0 ? (float)total_frames / (float)mp3.sampleRate : 0.0f;
                        g_pos_sec = 0.0f;
                        g_playing = 1;
                        g_track_changed = 1;
                    } else {
                        fclose(mp3_fp);
                        mp3_fp = NULL;
                        g_playing = 0;
                    }
                } else {
                    g_playing = 0;
                }
                sceKernelChangeThreadPriority(0, 0x16);
            }
        }

        if (mp3_open && g_seek_requested) {
            float delta = g_seek_delta;
            g_seek_requested = 0;
            sceKernelChangeThreadPriority(0, 0x24);
            if (!seek_table_built) {
                drmp3_uint32 n_pts = SEEK_TABLE_CAP;
                g_mp3_indexing = 1;
                if (drmp3_calculate_seek_points(&mp3, &n_pts, g_seek_pts) && n_pts > 0) {
                    drmp3_bind_seek_table(&mp3, n_pts, g_seek_pts);
                    seek_table_built = 1;
                    drmp3_uint64 exact_tot = drmp3_get_pcm_frame_count(&mp3);
                    if (exact_tot > 0) {
                        total_frames = exact_tot;
                        g_dur_sec = mp3.sampleRate > 0 ? (float)total_frames / (float)mp3.sampleRate : 0.0f;
                    }
                }
                g_mp3_indexing = 0;
            }
            if (!g_open_requested) {
                int64_t target = (int64_t)played_frames + (int64_t)(delta * (float)mp3.sampleRate);
                if (target < 0) target = 0;
                if (total_frames > 0 && (drmp3_uint64)target >= total_frames) {
                    target = (int64_t)(total_frames > 1 ? total_frames - 1 : 0);
                }
                if (drmp3_seek_to_pcm_frame(&mp3, (drmp3_uint64)target)) {
                    played_frames = (drmp3_uint64)target;
                    g_pos_sec = mp3.sampleRate > 0 ? (float)played_frames / (float)mp3.sampleRate : 0.0f;
                }
            }
            sceKernelChangeThreadPriority(0, 0x16);
        }

        if (!mp3_open || !g_playing || g_paused) {
            int want_bgm = (g_menu_bgm_active && !g_paused) ? 1 : 0;
            if (!want_bgm && g_bgm_fade <= 0.002f) {
                g_energy *= 0.88f;
                g_bass   *= 0.88f;
            }
            if (want_bgm || g_bgm_fade > 0.002f || has_any_active_sfx()) {
                int16_t *out = g_out_pcm[buf_idx];
                buf_idx ^= 1;
                memset(out, 0, AUDIO_SAMPLES * 2 * sizeof(int16_t));
                if (want_bgm || g_bgm_fade > 0.002f) {
                    mix_menu_bassline_into_pcm(out, AUDIO_SAMPLES, want_bgm ? 1.0f : 0.0f);
                }
                mix_sfx_into_pcm(out, AUDIO_SAMPLES);
                sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, out);
            } else {
                sceKernelDelayThread(12000);
            }
            continue;
        }
        g_bgm_fade = 0.0f;

        int16_t *out = g_out_pcm[buf_idx];
        buf_idx ^= 1;

        /* Resample or read directly at 44100 Hz stereo */
        uint32_t src_rate = mp3.sampleRate > 0 ? mp3.sampleRate : PSP_SAMPLE_RATE;
        uint32_t need_src = (uint32_t)(((uint64_t)AUDIO_SAMPLES * src_rate) / PSP_SAMPLE_RATE);
        if (need_src < 1) need_src = 1;
        if (need_src > AUDIO_SAMPLES * 2) need_src = AUDIO_SAMPLES * 2;

        drmp3_uint64 got = drmp3_read_pcm_frames_s16(&mp3, need_src, g_decode_buf);
        if (got == 0) {
            drmp3_uninit(&mp3);
            mp3_open = 0;
            if (mp3_fp) {
                fclose(mp3_fp);
                mp3_fp = NULL;
            }
            seek_table_built = 0;
            g_playing = 0;
            g_track_finished = 1;
            continue;
        }

        played_frames += got;
        g_pos_sec = (float)played_frames / (float)src_rate;

        int src_ch = mp3.channels == 1 ? 1 : 2;
        if (src_rate == PSP_SAMPLE_RATE && got == AUDIO_SAMPLES && src_ch == 2) {
            memcpy(out, g_decode_buf, AUDIO_SAMPLES * 2 * sizeof(int16_t));
        } else {
            for (int i = 0; i < AUDIO_SAMPLES; i++) {
                float pos = ((float)i * (float)got) / (float)AUDIO_SAMPLES;
                int i0 = (int)pos;
                if (i0 >= (int)got) i0 = (int)got - 1;
                if (src_ch == 1) {
                    int16_t s = g_decode_buf[i0];
                    out[i * 2] = s;
                    out[i * 2 + 1] = s;
                } else {
                    out[i * 2]     = g_decode_buf[i0 * 2];
                    out[i * 2 + 1] = g_decode_buf[i0 * 2 + 1];
                }
            }
        }

        update_reactive_levels(out, AUDIO_SAMPLES);
        for (int i = 0; i < AUDIO_SAMPLES * 2; i++) {
            out[i] = (int16_t)((float)out[i] * g_fade_gain);
        }
        mix_sfx_into_pcm(out, AUDIO_SAMPLES);
        sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, out);
    }

    if (mp3_open) drmp3_uninit(&mp3);
    if (mp3_fp) fclose(mp3_fp);
    sceAudioChRelease(ch);
    return 0;
}

int audio_init(void) {
    init_audio_luts();
    memset(&g_meta, 0, sizeof(g_meta));
    snprintf(g_meta.title, sizeof(g_meta.title), "No Track Loaded");
    snprintf(g_meta.artist, sizeof(g_meta.artist), "Drop MP3s in ms0:/MUSIC");

    g_running = 1;
    g_audio_mutex = sceKernelCreateSema("audio_lock", 0, 1, 1, NULL);
    g_audio_thread = sceKernelCreateThread("SynthAudio", audio_thread_func, 0x19, 0x18000, PSP_THREAD_ATTR_USER, NULL);
    if (g_audio_thread >= 0) {
        sceKernelStartThread(g_audio_thread, 0, NULL);
    }
    return g_audio_thread >= 0;
}

void audio_shutdown(void) {
    g_running = 0;
    if (g_audio_thread >= 0) {
        sceKernelWaitThreadEnd(g_audio_thread, NULL);
        sceKernelDeleteThread(g_audio_thread);
        g_audio_thread = -1;
    }
    if (g_audio_mutex >= 0) {
        sceKernelDeleteSema(g_audio_mutex);
        g_audio_mutex = -1;
    }
    audio_clear_boot_cache();
}

int audio_get_track_count(void) { return g_track_count; }

const TrackEntry *audio_get_track(int index) {
    if (index < 0 || index >= g_track_count) return NULL;
    return &g_tracks[index];
}

int audio_get_current_index(void) { return g_current_index; }

int audio_play_track(int index) {
    if (index < 0 || index >= g_track_count) return 0;
    g_stop_requested = 0;
    g_seek_requested = 0;
    g_track_finished = 0;
    g_pos_sec = 0.0f;
    g_paused = 0;
    g_requested_index = index;
    g_open_requested = 1;
    return 1;
}

void audio_toggle_pause(void) {
    if (g_playing) {
        g_paused = !g_paused;
    } else if (g_track_count > 0) {
        int idx = g_current_index >= 0 ? g_current_index : 0;
        audio_play_track(idx);
    }
}

void audio_set_paused(int paused) {
    g_paused = paused ? 1 : 0;
}

void audio_set_fade_gain(float gain) {
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    g_fade_gain = gain;
}

void audio_stop(void) {
    g_stop_requested = 1;
}

void audio_next_track(void) {
    if (g_track_count <= 0) return;
    int next = g_current_index;
    if (g_shuffle && g_track_count > 1) {
        next = rand() % g_track_count;
        if (next == g_current_index) next = (next + 1) % g_track_count;
    } else {
        next = (g_current_index + 1) % g_track_count;
    }
    audio_play_track(next);
}

void audio_prev_track(void) {
    if (g_track_count <= 0) return;
    if (g_pos_sec > 3.0f) {
        audio_seek_seconds(-g_pos_sec);
        return;
    }
    int prev = (g_current_index - 1 + g_track_count) % g_track_count;
    audio_play_track(prev);
}

void audio_seek_seconds(float delta_sec) {
    g_seek_delta = delta_sec;
    g_seek_requested = 1;
}

int audio_is_playing(void) { return g_playing; }
int audio_is_paused(void)  { return g_paused; }
float audio_get_position_sec(void) { return g_pos_sec; }
float audio_get_duration_sec(void) { return g_dur_sec; }

void audio_toggle_shuffle(void) { g_shuffle = !g_shuffle; }
int audio_get_shuffle(void) { return g_shuffle; }

void audio_cycle_repeat(void) {
    g_repeat = (RepeatMode)((g_repeat + 1) % 3);
}
RepeatMode audio_get_repeat(void) { return g_repeat; }

void audio_get_reactive_levels(float *out_energy, float *out_bass) {
    /* Auto-advance when a track finishes */
    if (g_track_finished) {
        g_track_finished = 0;
        if (g_repeat == REPEAT_ONE && g_current_index >= 0) {
            audio_play_track(g_current_index);
        } else if (g_repeat == REPEAT_ALL || g_current_index + 1 < g_track_count) {
            audio_next_track();
        } else {
            g_album_finished = 1;
        }
    }
    if (out_energy) *out_energy = g_energy;
    if (out_bass)   *out_bass   = g_bass;
}

float audio_get_bpm(void) { return g_bpm; }

int audio_get_current_album_index(void) { return g_current_album_idx; }
void audio_set_current_album_index(int index) { g_current_album_idx = index; }

int audio_advance_next_album(void) {
    if (g_album_count <= 0) return 0;
    int next_al = (g_current_album_idx + 1) % g_album_count;
    g_current_album_idx = next_al;
    const FolderEntry *al = audio_get_album(next_al);
    if (!al) return 0;
    return audio_load_folder_tracks(al->path, 1) > 0;
}

int audio_consume_track_changed(void) {
    if (!g_track_changed) return 0;
    g_track_changed = 0;
    return 1;
}

int audio_consume_album_finished(void) {
    if (!g_album_finished) return 0;
    g_album_finished = 0;
    return 1;
}

const TrackMetadata *audio_get_metadata(void) { return &g_meta; }

int audio_consume_cover_dirty(void) {
    if (!g_cover_dirty) return 0;
    g_cover_dirty = 0;
    return 1;
}
