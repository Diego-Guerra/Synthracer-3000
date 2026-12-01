#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>

#define MAX_TRACKS 512
#define MAX_ALBUMS 128
#define MAX_PATH_LEN 256
#define MAX_META_LEN 128
#define COVER_ART_SIZE 128

typedef struct {
    char path[MAX_PATH_LEN];
    char filename[MAX_META_LEN];
} TrackEntry;

typedef struct {
    char path[MAX_PATH_LEN];
    char name[MAX_META_LEN];
    int is_all_parts;
} FolderEntry;

typedef enum {
    REPEAT_OFF = 0,
    REPEAT_ALL = 1,
    REPEAT_ONE = 2
} RepeatMode;

typedef enum {
    SFX_MENU_MOVE = 0,
    SFX_MENU_CONFIRM = 1,
    SFX_MENU_BACK = 2,
    SFX_CASSETTE_CLICK = 3,
    SFX_PICKUP = 4,
    SFX_STUN = 5,
    SFX_CASSETTE_SPIN = 6,
    SFX_PAUSE = 7,
    SFX_RESUME = 8,
    SFX_STARTUP_CHIME = 9,
    SFX_STARTUP_IMPACT = 10
} SfxId;

#define MAX_PREVIEW_TRACKS 48

typedef struct {
    int album_index;
    char name[MAX_META_LEN];
    int track_count;
    int part_count;
    char track_names[MAX_PREVIEW_TRACKS][MAX_META_LEN];
    int has_cover;
    uint32_t *cover_pixels;
} AlbumPreview;

typedef void (*ScanProgressCb)(float progress, const char *status, void *userdata);

typedef struct {
    char title[MAX_META_LEN];
    char artist[MAX_META_LEN];
    char album[MAX_META_LEN];
    int has_album;
    int has_cover;
    /* 128x128 RGBA8888 pixels for sceGu texture (64 KB) */
    uint32_t cover_pixels[COVER_ART_SIZE * COVER_ART_SIZE];
} TrackMetadata;

int audio_init(void);
void audio_shutdown(void);

int audio_scan_tracks(void);
int audio_load_folder_tracks(const char *folder_path, int auto_play);
int audio_get_track_count(void);
const TrackEntry *audio_get_track(int index);
int audio_get_current_index(void);

int audio_scan_albums(void);
int audio_get_album_count(void);
const FolderEntry *audio_get_album(int index);

int audio_scan_album_parts(int album_index);
int audio_get_part_count(void);
const FolderEntry *audio_get_part(int index);
void audio_build_boot_cache(ScanProgressCb cb, void *userdata);
void audio_build_boot_cache_mode(ScanProgressCb cb, void *userdata, int force_rescan);
const AlbumPreview *audio_get_cached_album(int album_index);
int audio_load_album_track_cover(int album_index, int track_index, uint32_t *dst_pixels, int *dst_has_cover);
int audio_try_get_cached_song_cover(int album_index, int track_index, uint32_t *dst_pixels, int *dst_has_cover);
void audio_request_song_cover_async(int album_index, int track_index);
int audio_poll_song_cover_async(int expect_album, int expect_track, uint32_t *dst_pixels, int *dst_has_cover);
void audio_set_sfx_volume(float vol);
void audio_set_sfx_category_volumes(float ui_vol, float buff_vol, float stun_vol, float pause_vol);
void audio_play_sfx(SfxId id);
void audio_set_menu_bgm_active(int active);

int audio_play_track(int index);
void audio_toggle_pause(void);
void audio_set_paused(int paused);
void audio_set_fade_gain(float gain);
void audio_stop(void);
void audio_next_track(void);
void audio_prev_track(void);
void audio_seek_seconds(float delta_sec);

int audio_get_current_album_index(void);
void audio_set_current_album_index(int index);
int audio_advance_next_album(void);
int audio_consume_track_changed(void);
int audio_consume_album_finished(void);

int audio_is_playing(void);
int audio_is_paused(void);
float audio_get_position_sec(void);
float audio_get_duration_sec(void);

void audio_toggle_shuffle(void);
int audio_get_shuffle(void);
void audio_cycle_repeat(void);
RepeatMode audio_get_repeat(void);

/* Returns smoothed 0.0..1.0 audio levels for reactive visuals */
void audio_get_reactive_levels(float *out_energy, float *out_bass);
float audio_get_bpm(void);

/* Current track metadata & lock-safe cover texture snapshot flag */
const TrackMetadata *audio_get_metadata(void);
int audio_consume_cover_dirty(void);

#endif
