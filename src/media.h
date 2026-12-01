#ifndef MEDIA_H
#define MEDIA_H

#include <stdint.h>

#define MAX_MEDIA_FILES 64
#define MAX_MEDIA_PATH 256
#define MAX_MEDIA_NAME 128

/* Texture size for custom looping media on PSP GPU (power-of-two, fits 16:9 cleanly) */
#define MEDIA_TEX_W 256
#define MEDIA_TEX_H 256
#define MAX_GIF_FRAMES 64

typedef struct {
    char path[MAX_MEDIA_PATH];
    char name[MAX_MEDIA_NAME];
} MediaEntry;

typedef struct {
    int loaded;
    int frame_count;
    int current_frame;
    float frame_timer_ms;
    int *delays_ms;          /* frame_count entries */
    uint32_t **frames_rgba;  /* frame_count pointers to MEDIA_TEX_W*MEDIA_TEX_H ABGR8888 buffers */
} LoopingMedia;

int media_scan_files(void);
int media_get_count(void);
const MediaEntry *media_get_entry(int index);
int media_find_by_name(const char *name);

int media_load(LoopingMedia *m, const char *path);
void media_unload(LoopingMedia *m);
void media_update(LoopingMedia *m, float dt_ms, float speed_mult);
const uint32_t *media_get_current_pixels(const LoopingMedia *m);

/* In-app PSP USB Drive mode */
int usb_mode_toggle(char *status_out, int status_sz);
int usb_mode_is_active(void);
void usb_mode_ensure_folders(void);

#endif
