#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include "stb_image.h"

#include "media.h"
#include "config.h"

#include <pspkernel.h>
#include <pspusb.h>
#include <pspusbstor.h>
#include <dirent.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define MAX_MEDIA_FILE_BYTES (8 * 1024 * 1024)

static MediaEntry g_media_list[MAX_MEDIA_FILES];
static int g_media_count = 0;
static int g_usb_active = 0;
static int g_usb_drivers_started = 0;

void usb_mode_ensure_folders(void) {
    char sub_music[288], sub_media[288];
    config_app_path(sub_music, sizeof(sub_music), "music");
    config_app_path(sub_media, sizeof(sub_media), "media");
    sceIoMkdir("ms0:/MUSIC", 0777);
    sceIoMkdir("ms0:/PSP", 0777);
    sceIoMkdir("ms0:/PSP/GAME", 0777);
    sceIoMkdir(config_get_app_dir(), 0777);
    sceIoMkdir(sub_music, 0777);
    sceIoMkdir(sub_media, 0777);
}

static int is_supported_media(const char *name) {
    size_t len = strlen(name);
    if (len < 4) return 0;
    const char *ext4 = name + len - 4;
    if (strcasecmp(ext4, ".gif") == 0 ||
        strcasecmp(ext4, ".png") == 0 ||
        strcasecmp(ext4, ".jpg") == 0 ||
        strcasecmp(ext4, ".bmp") == 0) {
        return 1;
    }
    if (len >= 5 && strcasecmp(name + len - 5, ".jpeg") == 0) {
        return 1;
    }
    return 0;
}

static void scan_media_dir(const char *dir_path) {
    if (g_media_count >= MAX_MEDIA_FILES) return;
    DIR *d = opendir(dir_path);
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_media_count < MAX_MEDIA_FILES) {
        if (ent->d_name[0] == '.') continue;
        if (!is_supported_media(ent->d_name)) continue;

        char full[MAX_MEDIA_PATH];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        struct stat st;
        if (stat(full, &st) == 0 && S_ISREG(st.st_mode)) {
            snprintf(g_media_list[g_media_count].path, MAX_MEDIA_PATH, "%s", full);
            snprintf(g_media_list[g_media_count].name, MAX_MEDIA_NAME, "%s", ent->d_name);
            g_media_count++;
        }
    }
    closedir(d);
}

int media_scan_files(void) {
    char app_media[288];
    config_app_path(app_media, sizeof(app_media), "media");
    g_media_count = 0;
    scan_media_dir(app_media);
    scan_media_dir("ms0:/PICTURE");
    scan_media_dir("media");
    return g_media_count;
}

int media_get_count(void) { return g_media_count; }

const MediaEntry *media_get_entry(int index) {
    if (index < 0 || index >= g_media_count) return NULL;
    return &g_media_list[index];
}

int media_find_by_name(const char *name) {
    if (!name || !name[0]) return -1;
    for (int i = 0; i < g_media_count; i++) {
        if (strcmp(g_media_list[i].name, name) == 0) return i;
    }
    return -1;
}

static void scale_rgba_to_tex(const uint8_t *src, int sw, int sh, uint32_t *dst) {
    for (int y = 0; y < MEDIA_TEX_H; y++) {
        int sy = (y * sh) / MEDIA_TEX_H;
        if (sy >= sh) sy = sh - 1;
        for (int x = 0; x < MEDIA_TEX_W; x++) {
            int sx = (x * sw) / MEDIA_TEX_W;
            if (sx >= sw) sx = sw - 1;
            const uint8_t *px = src + (sy * sw + sx) * 4;
            dst[y * MEDIA_TEX_W + x] =
                ((uint32_t)px[3] << 24) |
                ((uint32_t)px[2] << 16) |
                ((uint32_t)px[1] << 8)  |
                ((uint32_t)px[0]);
        }
    }
}

void media_unload(LoopingMedia *m) {
    if (!m) return;
    if (m->frames_rgba) {
        for (int i = 0; i < m->frame_count; i++) {
            free(m->frames_rgba[i]);
        }
        free(m->frames_rgba);
    }
    free(m->delays_ms);
    memset(m, 0, sizeof(*m));
}

int media_load(LoopingMedia *m, const char *path) {
    if (!m || !path) return 0;
    media_unload(m);

    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > MAX_MEDIA_FILE_BYTES) {
        fclose(f);
        return 0;
    }

    uint8_t *file_buf = (uint8_t *)malloc((size_t)sz);
    if (!file_buf) {
        fclose(f);
        return 0;
    }
    size_t rd = fread(file_buf, 1, (size_t)sz, f);
    fclose(f);

    size_t plen = strlen(path);
    int is_gif = (plen >= 4 && strcasecmp(path + plen - 4, ".gif") == 0);

    if (is_gif) {
        int *delays = NULL;
        int w = 0, h = 0, frames = 0, ch = 0;
        uint8_t *gif_pixels = stbi_load_gif_from_memory(
            file_buf, (int)rd, &delays, &w, &h, &frames, &ch, 4);
        free(file_buf);
        if (!gif_pixels || frames <= 0 || w <= 0 || h <= 0) {
            if (gif_pixels) stbi_image_free(gif_pixels);
            if (delays) stbi_image_free(delays);
            return 0;
        }

        int use_frames = frames > MAX_GIF_FRAMES ? MAX_GIF_FRAMES : frames;
        int stride = (frames > MAX_GIF_FRAMES) ? (frames / MAX_GIF_FRAMES) : 1;
        if (stride < 1) stride = 1;

        m->frames_rgba = (uint32_t **)calloc((size_t)use_frames, sizeof(uint32_t *));
        m->delays_ms = (int *)calloc((size_t)use_frames, sizeof(int));
        if (!m->frames_rgba || !m->delays_ms) {
            stbi_image_free(gif_pixels);
            stbi_image_free(delays);
            media_unload(m);
            return 0;
        }

        size_t frame_bytes = (size_t)w * (size_t)h * 4;
        int loaded_count = 0;
        for (int i = 0; i < use_frames; i++) {
            int src_idx = i * stride;
            if (src_idx >= frames) break;
            uint32_t *tex = (uint32_t *)memalign(16, MEDIA_TEX_W * MEDIA_TEX_H * sizeof(uint32_t));
            if (!tex) break;
            scale_rgba_to_tex(gif_pixels + (size_t)src_idx * frame_bytes, w, h, tex);
            m->frames_rgba[loaded_count] = tex;
            int d = delays ? delays[src_idx] : 60;
            m->delays_ms[loaded_count] = (d < 20) ? 60 : d;
            loaded_count++;
        }
        stbi_image_free(gif_pixels);
        stbi_image_free(delays);

        if (loaded_count == 0) {
            media_unload(m);
            return 0;
        }
        m->frame_count = loaded_count;
        m->loaded = 1;
        return 1;
    }

    /* Static PNG/JPG/BMP background */
    int w = 0, h = 0, ch = 0;
    uint8_t *img = stbi_load_from_memory(file_buf, (int)rd, &w, &h, &ch, 4);
    free(file_buf);
    if (!img || w <= 0 || h <= 0) {
        if (img) stbi_image_free(img);
        return 0;
    }

    m->frames_rgba = (uint32_t **)calloc(1, sizeof(uint32_t *));
    m->delays_ms = (int *)calloc(1, sizeof(int));
    uint32_t *tex = (uint32_t *)memalign(16, MEDIA_TEX_W * MEDIA_TEX_H * sizeof(uint32_t));
    if (!m->frames_rgba || !m->delays_ms || !tex) {
        free(tex);
        stbi_image_free(img);
        media_unload(m);
        return 0;
    }
    scale_rgba_to_tex(img, w, h, tex);
    stbi_image_free(img);

    m->frames_rgba[0] = tex;
    m->delays_ms[0] = 100;
    m->frame_count = 1;
    m->loaded = 1;
    return 1;
}

void media_update(LoopingMedia *m, float dt_ms, float speed_mult) {
    if (!m || !m->loaded || m->frame_count <= 1) return;
    if (speed_mult == 0.0f) return;

    int reverse = speed_mult < 0.0f;
    float abs_spd = reverse ? -speed_mult : speed_mult;
    if (abs_spd < 0.1f) abs_spd = 0.1f;

    m->frame_timer_ms += dt_ms * abs_spd;
    int delay = m->delays_ms[m->current_frame];
    if (delay < 16) delay = 50;

    while (m->frame_timer_ms >= (float)delay) {
        m->frame_timer_ms -= (float)delay;
        if (reverse) {
            m->current_frame = (m->current_frame - 1 + m->frame_count) % m->frame_count;
        } else {
            m->current_frame = (m->current_frame + 1) % m->frame_count;
        }
        delay = m->delays_ms[m->current_frame];
        if (delay < 16) delay = 50;
    }
}

const uint32_t *media_get_current_pixels(const LoopingMedia *m) {
    if (!m || !m->loaded || m->frame_count <= 0) return NULL;
    return m->frames_rgba[m->current_frame];
}

int usb_mode_toggle(char *status_out, int status_sz) {
    if (!g_usb_active) {
        if (!g_usb_drivers_started) {
            int r1 = sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0);
            int r2 = sceUsbStart(PSP_USBSTOR_DRIVERNAME, 0, 0);
            if (r1 < 0 || r2 < 0) {
                snprintf(status_out, (size_t)status_sz,
                         "USB unavailable here (use Memory Stick / SD)");
                return 0;
            }
            sceUsbstorBootSetCapacity(0x800000);
            g_usb_drivers_started = 1;
        }
        int act = sceUsbActivate(0x1c8);
        if (act < 0) {
            snprintf(status_out, (size_t)status_sz, "USB activate failed (0x%08X)", act);
            return 0;
        }
        g_usb_active = 1;
        snprintf(status_out, (size_t)status_sz,
                 "USB Active! Drop files into folders below:");
        return 1;
    } else {
        sceUsbDeactivate(0x1c8);
        g_usb_active = 0;
        snprintf(status_out, (size_t)status_sz, "USB Disconnected. Library refreshed.");
        return 0;
    }
}

int usb_mode_is_active(void) {
    return g_usb_active;
}
