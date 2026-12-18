/* --- START OF FILE main.c --- */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>

/* --- Local helpers for symbols not exported by VMUPro OS --- */
typedef union { uint64_t u; int64_t s; struct { uint32_t lo; uint32_t hi; }; } u64_parts_t;

uint64_t __lshrdi3(uint64_t a, int b) {
    if (b <= 0) return a;
    if (b >= 64) return 0;
    u64_parts_t in = { .u = a }, out;
    if (b >= 32) { out.lo = in.hi >> (b - 32); out.hi = 0; }
    else { out.lo = (in.lo >> b) | (in.hi << (32 - b)); out.hi = in.hi >> b; }
    return out.u;
}
int64_t __ashrdi3(int64_t a, int b) {
    if (b <= 0) return a;
    if (b >= 64) return (a < 0) ? -1LL : 0LL;
    u64_parts_t in = { .s = a }, out;
    if (b >= 32) { out.lo = (uint32_t)((int32_t)in.hi >> (b - 32)); out.hi = (a < 0) ? 0xFFFFFFFFU : 0U; }
    else { out.lo = (in.lo >> b) | (in.hi << (32 - b)); out.hi = (uint32_t)((int32_t)in.hi >> b); }
    return out.s;
}
uint64_t __udivdi3(uint64_t n, uint64_t d) {
    if (d == 0) return 0;
    uint64_t q = 0, r = 0;
    for (int i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1ULL);
        if (r >= d) { r -= d; q |= (1ULL << i); }
    }
    return q;
}
uint64_t __umoddi3(uint64_t n, uint64_t d) {
    if (d == 0) return 0;
    uint64_t r = 0;
    for (int i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1ULL);
        if (r >= d) r -= d;
    }
    return r;
}
int64_t __divdi3(int64_t n, int64_t d) {
    if (d == 0) return 0;
    bool neg = ((n < 0) != (d < 0));
    uint64_t un = (n < 0) ? (uint64_t)(-(n + 1)) + 1ULL : (uint64_t)n;
    uint64_t ud = (d < 0) ? (uint64_t)(-(d + 1)) + 1ULL : (uint64_t)d;
    uint64_t uq = __udivdi3(un, ud);
    return neg ? -(int64_t)uq : (int64_t)uq;
}
int64_t __moddi3(int64_t n, int64_t d) {
    if (d == 0) return 0;
    bool neg = (n < 0);
    uint64_t un = (n < 0) ? (uint64_t)(-(n + 1)) + 1ULL : (uint64_t)n;
    uint64_t ud = (d < 0) ? (uint64_t)(-(d + 1)) + 1ULL : (uint64_t)d;
    uint64_t ur = __umoddi3(un, ud);
    return neg ? -(int64_t)ur : (int64_t)ur;
}
float __divsf3(float a, float b) {
    union { float f; uint32_t u; } ua = { .f = a }, ub = { .f = b };
    uint32_t sign = (ua.u ^ ub.u) & 0x80000000U;
    int32_t ea = (int32_t)((ua.u >> 23) & 0xFF), eb = (int32_t)((ub.u >> 23) & 0xFF);
    if (ea == 0) return 0.0f;
    if (eb == 0) return (sign ? -1.0e30f : 1.0e30f);
    uint64_t ma = ((uint64_t)(ua.u & 0x7FFFFF) | 0x800000ULL) << 24;
    uint64_t mb = ((uint64_t)(ub.u & 0x7FFFFF) | 0x800000ULL);
    uint32_t q = (uint32_t)__udivdi3(ma, mb);
    int32_t er = ea - eb + 127;
    while (q >= 0x01000000U) { q >>= 1; er++; }
    while (q < 0x00800000U && er > 0) { q <<= 1; er--; }
    if (er <= 0) return 0.0f;
    if (er >= 255) er = 254;
    union { uint32_t u; float f; } r; r.u = sign | ((uint32_t)er << 23) | (q & 0x7FFFFFU);
    return r.f;
}
void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    if (d < s) { for (size_t i = 0; i < n; i++) d[i] = s[i]; }
    else if (d > s) { for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1]; }
    return dst;
}
int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_CRC
#define DR_FLAC_NO_SIMD
#define DR_FLAC_NO_WCHAR
#define DR_FLAC_BUFFER_SIZE 1024
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"

#include "vmupro_sdk.h"

#define MP3_ROOT "/sdcard/mp3"
#define INDEX_DIR "/sdcard/apps/WiFi Transfer"
#define RESUME_DIR "/sdcard/apps/AudioPlayer"
#define RESUME_FILE "/sdcard/apps/AudioPlayer/resume.dat"
#define RESUME_MAGIC 0x52534D31U
#define RESUME_MAX 16
#define MAX_TRACKS 500
#define PATH_MAX_LEN 200
#define HIST_MAX 32
#define IN_BUF_SIZE 8192
#define PCM_CHUNK 1024
#define OUT_HZ 44100
#define TZ_OFFSET_HOURS -5

enum { FMT_NONE = 0, FMT_MP3, FMT_FLAC, FMT_WAV };
enum {
    P0_REW = 0, P0_PLAY, P0_FWD, P0_SUB,
    P0_PREV,    P0_FLIP, P0_NEXT, P0_EXIT,
    P1_VOLDN = 0, P1_VOLUP, P1_LOOP,   P1_MAIN,
    P1_SHUFFLE,   P1_RESUME, P1_FOLDER, P1_EXIT
};

typedef struct {
    char     path[PATH_MAX_LEN];
    uint64_t pos;
    uint16_t bitrate;
    uint8_t  fmt;
    uint8_t  pad;
    uint32_t pad2;
} resume_entry_t;

typedef struct {
    uint32_t magic;
    uint8_t  version;
    uint8_t  enabled;
    uint8_t  count;
    uint8_t  pad;
    resume_entry_t entries[RESUME_MAX];
} resume_db_t;

/* --- Global Variables --- */
static mp3dec_t *g_dec = NULL;
static drflac *g_flac = NULL;
static uint8_t *g_in_buf = NULL;
static int16_t *g_pcm_frame = NULL, *g_mono_buf = NULL, *g_resamp_buf = NULL;
static char (*g_tracks)[PATH_MAX_LEN] = NULL;
static uint8_t g_shuf_played[MAX_TRACKS];
static int g_hist[HIST_MAX];
static int g_hist_len = 0, g_track_cnt = 0, g_track_idx = -1;

static FILE *g_fp = NULL;
static int g_fmt = FMT_NONE, g_channels = 2, g_wav_bits = 16;
static long g_wav_data_off = 0;
static uint32_t g_wav_data_sz = 0;
static char g_cur_path[PATH_MAX_LEN] = "";
static char g_cur_name[128] = "No track loaded";
static size_t g_file_size = 0;
static long g_audio_start = 0, g_file_pos = 0;
static int g_in_len = 0, g_in_pos = 0;
static uint64_t g_total_pcm_frames = 0, g_cur_pcm_frame = 0;

static bool g_playing = false, g_paused = false, g_loop = false, g_folder_loop = false, g_shuffle = false;
static bool g_resume = false, g_eof_reached = false, g_flipped = false;
static bool g_running = true, g_sleeping = false, g_ui_dirty = true, g_mode_combo_used = false;
static int g_page = 0, g_sel = P0_PLAY, g_vol_pct = 100;
static uint8_t g_saved_bright = 80;
static int g_sample_hz = 44100, g_bitrate = 128;
static uint64_t g_bitrate_sum = 0;
static uint32_t g_frame_cnt = 0, g_samples_fed = 0, g_phase = 0, g_rng = 0x12345678U;
static int16_t g_prev_sample = 0;
static uint64_t g_last_ui_us = 0, g_last_mode_us = 0, g_audio_clock_start_us = 0, g_vol_show_until_us = 0, g_last_sleep_chk_us = 0;
static uint64_t g_last_resume_save_us = 0, g_scroll_start_us = 0;
static uint64_t g_bot_pending_us = 0, g_bot_hold_start_us = 0, g_mode_bot_wait_us = 0, g_mode_bot_hold_us = 0;
static int g_bot_clicks = 0, g_mode_bot_dir = 0;
static bool g_has_net_clock = false;
static int32_t g_net_day_sec = 0;
static uint64_t g_net_sync_us = 0;
static resume_db_t g_resume_db;

/* --- 5x7 ASCII Font Table (ASCII 32 to 126, 475 bytes) --- */
static const uint8_t FONT5X7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14}, /* 32-35 */
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00}, /* 36-39 */
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08}, /* 40-43 */
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02}, /* 44-47 */
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31}, /* 48-51 */
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03}, /* 52-55 */
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00}, /* 56-59 */
    {0x00,0x08,0x14,0x22,0x41}, {0x14,0x14,0x14,0x14,0x14}, {0x41,0x22,0x14,0x08,0x00}, {0x02,0x01,0x51,0x09,0x06}, /* 60-63 */
    {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22}, /* 64-67 */
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x01,0x01}, {0x3E,0x41,0x41,0x51,0x32}, /* 68-71 */
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, /* 72-75 */
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x04,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E}, /* 76-79 */
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31}, /* 80-83 */
    {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x7F,0x20,0x18,0x20,0x7F}, /* 84-87 */
    {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00}, /* 88-91 */
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40}, /* 92-95 */
    {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78}, {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20}, /* 96-99 */
    {0x38,0x44,0x44,0x48,0x7F}, {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x08,0x14,0x54,0x54,0x3C}, /* 100-103 */
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00}, {0x7F,0x10,0x28,0x44,0x00}, /* 104-107 */
    {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78}, {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38}, /* 108-111 */
    {0x7C,0x14,0x14,0x14,0x08}, {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20}, /* 112-115 */
    {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C}, /* 116-119 */
    {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C}, {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00}, /* 120-123 */
    {0x00,0x00,0x7F,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00}, {0x08,0x08,0x2A,0x1C,0x08}                              /* 124-126 */
};

/* --- Core Utilities --- */
static uint16_t rd_le16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd_le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static int my_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) return (unsigned char)ca - (unsigned char)cb;
        a++; b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}
static int my_strncasecmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char ca = (a[i] >= 'A' && a[i] <= 'Z') ? (char)(a[i] + 32) : a[i];
        char cb = (b[i] >= 'A' && b[i] <= 'Z') ? (char)(b[i] + 32) : b[i];
        if (ca != cb) return (unsigned char)ca - (unsigned char)cb;
        if (!a[i]) return 0;
    }
    return 0;
}
static const char *my_strcasestr(const char *hay, const char *needle) {
    if (!*needle) return hay;
    for (; *hay; hay++) {
        const char *h = hay, *n = needle;
        while (*h && *n) {
            char c1 = (*h >= 'A' && *h <= 'Z') ? (char)(*h + 32) : *h;
            char c2 = (*n >= 'A' && *n <= 'Z') ? (char)(*n + 32) : *n;
            if (c1 != c2) break;
            h++; n++;
        }
        if (!*n) return hay;
    }
    return NULL;
}

/* Natural Path Comparator: Groups root files before subfolders, compares numbers naturally */
static int cmp_paths_natural(const char *a, const char *b) {
    while (*a && *b) {
        const char *sa = strchr(a, '/');
        const char *sb = strchr(b, '/');
        size_t la = sa ? (size_t)(sa - a) : strlen(a);
        size_t lb = sb ? (size_t)(sb - b) : strlen(b);
        bool a_is_dir = (sa != NULL);
        bool b_is_dir = (sb != NULL);

        if (a_is_dir != b_is_dir) {
            return a_is_dir ? 1 : -1;
        }

        const char *ea = a + la;
        const char *eb = b + lb;
        const char *pa = a;
        const char *pb = b;

        while (pa < ea && pb < eb) {
            if (*pa >= '0' && *pa <= '9' && *pb >= '0' && *pb <= '9') {
                uint64_t na = 0, nb = 0;
                while (pa < ea && *pa >= '0' && *pa <= '9') {
                    na = na * 10ULL + (uint64_t)(*pa - '0');
                    pa++;
                }
                while (pb < eb && *pb >= '0' && *pb <= '9') {
                    nb = nb * 10ULL + (uint64_t)(*pb - '0');
                    pb++;
                }
                if (na != nb) return (na < nb) ? -1 : 1;
            } else {
                char ca = (*pa >= 'A' && *pa <= 'Z') ? (char)(*pa + 32) : *pa;
                char cb = (*pb >= 'A' && *pb <= 'Z') ? (char)(*pb + 32) : *pb;
                if (ca != cb) return (unsigned char)ca - (unsigned char)cb;
                pa++;
                pb++;
            }
        }
        if (pa < ea) return 1;
        if (pb < eb) return -1;

        if (!sa && !sb) return 0;
        a = sa + 1;
        b = sb + 1;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static int detect_format(const char *s, size_t len) {
    if (len >= 4 && my_strncasecmp(s + len - 4, ".mp3", 4) == 0) return FMT_MP3;
    if (len >= 5 && my_strncasecmp(s + len - 5, ".flac", 5) == 0) return FMT_FLAC;
    if (len >= 4 && my_strncasecmp(s + len - 4, ".wav", 4) == 0) return FMT_WAV;
    return FMT_NONE;
}
static uint32_t next_rand(void) {
    g_rng ^= (uint32_t)(vmupro_get_time_us() & 0xFFFFU);
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return g_rng;
}
static bool in_same_folder(const char *cand, const char *cur) {
    if (!cur || !cur[0]) return true;
    const char *sl = strrchr(cur, '/');
    if (!sl) return true;
    size_t dlen = (size_t)(sl - cur + 1);
    return my_strncasecmp(cand, cur, dlen) == 0 && strrchr(cand + dlen, '/') == NULL;
}
static void normalize_path(const char *in, char *out, size_t sz) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < sz; i++) {
        if (in[i] == '/' && j > 0 && out[j - 1] == '/') continue;
        out[j++] = in[i];
    }
    out[j] = '\0';
}
static const char *base_filename(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
static void reset_audio_clock(void) { g_audio_clock_start_us = vmupro_get_time_us(); g_samples_fed = 0; }
static void reset_shuffle_bag(void) {
    memset(g_shuf_played, 0, sizeof(g_shuf_played));
    if (g_track_idx >= 0 && g_track_idx < MAX_TRACKS) g_shuf_played[g_track_idx] = 1;
}

/* --- High-Efficiency 2D Run-Merging Font Engine (8x11 with +1px gap = 10px advance) --- */
static void draw_char_upright_clip(unsigned char c, int char_x, int char_y, vmupro_color_t fg, int clip_x1, int clip_x2) {
    if (c < 32 || c > 126) c = ' ';
    if (c == ' ') return;
    const uint8_t *glyph = FONT5X7[c - 32];

    uint8_t rows[7];
    for (int r = 0; r < 7; r++) {
        uint8_t m = 0;
        for (int col = 0; col < 5; col++) {
            if (glyph[col] & (1 << r)) m |= (uint8_t)(1 << col);
        }
        rows[r] = m;
    }

    int r = 0;
    while (r < 7) {
        if (rows[r] == 0) { r++; continue; }
        int r_start = r;
        while (r + 1 < 7 && rows[r + 1] == rows[r_start]) r++;
        int r_end = r;
        uint8_t pattern = rows[r_start];

        int py_start = char_y + ((r_start * 11 + 3) / 7);
        int py_end   = char_y + (((r_end + 1) * 11 + 3) / 7);
        if (py_end <= py_start) py_end = py_start + 1;

        int c_col = 0;
        while (c_col < 5) {
            if (pattern & (1 << c_col)) {
                int c_start = c_col;
                while (c_col + 1 < 5 && (pattern & (1 << (c_col + 1)))) c_col++;
                int c_end = c_col;

                int px_start = char_x + ((c_start * 8 + 2) / 5);
                int px_end   = char_x + (((c_end + 1) * 8 + 2) / 5);
                if (px_end <= px_start) px_end = px_start + 1;

                if (px_start < clip_x2 && px_end > clip_x1 && py_start < 240 && py_end > 0) {
                    if (px_start < clip_x1) px_start = clip_x1;
                    if (px_end > clip_x2) px_end = clip_x2;
                    if (py_start < 0) py_start = 0;
                    if (py_end > 240) py_end = 240;
                    vmupro_draw_fill_rect(px_start, py_start, px_end, py_end, fg);
                }
                c_col++;
            } else {
                c_col++;
            }
        }
        r++;
    }
}

static void draw_char_flipped_clip(unsigned char c, int char_x, int char_y, vmupro_color_t fg, int clip_x1, int clip_x2) {
    if (c < 32 || c > 126) c = ' ';
    if (c == ' ') return;
    const uint8_t *glyph = FONT5X7[c - 32];

    uint8_t rows[7];
    for (int r = 0; r < 7; r++) {
        uint8_t m = 0;
        for (int col = 0; col < 5; col++) {
            if (glyph[col] & (1 << r)) m |= (uint8_t)(1 << col);
        }
        rows[r] = m;
    }

    int r = 0;
    while (r < 7) {
        if (rows[r] == 0) { r++; continue; }
        int r_start = r;
        while (r + 1 < 7 && rows[r + 1] == rows[r_start]) r++;
        int r_end = r;
        uint8_t pattern = rows[r_start];

        int gy0 = 6 - r_end;
        int gy1 = 7 - r_start;
        int py_start = char_y + ((gy0 * 11 + 3) / 7);
        int py_end   = char_y + ((gy1 * 11 + 3) / 7);
        if (py_end <= py_start) py_end = py_start + 1;

        int c_col = 0;
        while (c_col < 5) {
            if (pattern & (1 << c_col)) {
                int c_start = c_col;
                while (c_col + 1 < 5 && (pattern & (1 << (c_col + 1)))) c_col++;
                int c_end = c_col;

                int gx0 = 4 - c_end;
                int gx1 = 5 - c_start;
                int px_start = char_x + ((gx0 * 8 + 2) / 5);
                int px_end   = char_x + ((gx1 * 8 + 2) / 5);
                if (px_end <= px_start) px_end = px_start + 1;

                if (px_start < clip_x2 && px_end > clip_x1 && py_start < 240 && py_end > 0) {
                    if (px_start < clip_x1) px_start = clip_x1;
                    if (px_end > clip_x2) px_end = clip_x2;
                    if (py_start < 0) py_start = 0;
                    if (py_end > 240) py_end = 240;
                    vmupro_draw_fill_rect(px_start, py_start, px_end, py_end, fg);
                }
                c_col++;
            } else {
                c_col++;
            }
        }
        r++;
    }
}

static void draw_text_upright(const char *str, int x, int y, vmupro_color_t fg) {
    if (!str) return;
    int len = (int)strlen(str);
    if (len <= 0) return;

    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)str[i];
        int char_x = x + i * 10;
        if (char_x > -10 && char_x < 240) {
            draw_char_upright_clip(c, char_x, y, fg, 0, 240);
        }
    }
}

static void draw_text_flipped(const char *str, int x, int y, vmupro_color_t fg) {
    if (!str) return;
    int len = (int)strlen(str);
    if (len <= 0) return;

    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)str[i];
        int char_x = x + (len - 1 - i) * 10;
        if (char_x > -10 && char_x < 240) {
            draw_char_flipped_clip(c, char_x, y, fg, 0, 240);
        }
    }
}

static void draw_ui_text(const char *str, int x, int y, vmupro_color_t fg) {
    if (!g_flipped) draw_text_upright(str, x, y, fg);
    else draw_text_flipped(str, x, y, fg);
}

/* --- Robust Index & Playlist Parser --- */
static void parse_index_file(const char *ppath) {
    size_t sz = vmupro_get_file_size(ppath);
    if (sz == (size_t)-1 || sz == 0) return;
    if (sz > 131072) sz = 131072;
    FILE *f = fopen(ppath, "rb");
    if (!f) return;
    char *buf = (char *)malloc(sz + 1);
    if (buf) {
        size_t n = fread(buf, 1, sz, f); buf[n] = '\0';
        const char *p = buf;
        static char norm[PATH_MAX_LEN], tmp[PATH_MAX_LEN], full_norm[PATH_MAX_LEN];
        while (*p && g_track_cnt < MAX_TRACKS) {
            /* Skip leading whitespace / blank lines / UTF-8 BOM */
            while (*p && ((unsigned char)*p <= 32 || (unsigned char)*p == 0xEF || (unsigned char)*p == 0xBB || (unsigned char)*p == 0xBF)) p++;
            if (!*p) break;

            const char *nl = p;
            while (*nl && *nl != '\n' && *nl != '\r') nl++;
            size_t ll = (size_t)(nl - p);
            /* Trim trailing whitespace and carriage returns */
            while (ll > 0 && ((unsigned char)p[ll - 1] <= 32)) ll--;

            if (ll > 0 && ll < PATH_MAX_LEN && detect_format(p, ll) != FMT_NONE) {
                memcpy(tmp, p, ll); tmp[ll] = '\0';
                normalize_path(tmp, norm, sizeof(norm));

                /* Always ensure standard /sdcard prefix so comparisons against emubrowser match 100% */
                if (norm[0] == '/') {
                    if (strncmp(norm, "/sdcard", 7) == 0) {
                        strncpy(full_norm, norm, sizeof(full_norm) - 1);
                    } else {
                        vmupro_snprintf(full_norm, sizeof(full_norm), "/sdcard%s", norm);
                    }
                } else {
                    vmupro_snprintf(full_norm, sizeof(full_norm), "/sdcard/%s", norm);
                }
                full_norm[sizeof(full_norm) - 1] = '\0';

                bool dup = false;
                for (int k = 0; k < g_track_cnt; k++) {
                    if (my_strcasecmp(g_tracks[k], full_norm) == 0) { dup = true; break; }
                }
                if (!dup) {
                    strncpy(g_tracks[g_track_cnt], full_norm, PATH_MAX_LEN - 1);
                    g_tracks[g_track_cnt][PATH_MAX_LEN - 1] = '\0';
                    g_track_cnt++;
                }
            }
            p = *nl ? nl + 1 : nl;
        }
        free(buf);
    }
    fclose(f);
}

static void load_playlist_from_index(void) {
    if (!g_tracks) return;
    g_track_cnt = 0;
    char ppath[160];

    /* 1. Crawl all pages from INDEX_DIR (/sdcard/apps/WiFi Transfer/) */
    for (int pg = 1; pg <= 32 && g_track_cnt < MAX_TRACKS; pg++) {
        if (pg == 1) vmupro_snprintf(ppath, sizeof(ppath), "%s/wifi_files.txt", INDEX_DIR);
        else vmupro_snprintf(ppath, sizeof(ppath), "%s/wifi_files_%d.txt", INDEX_DIR, pg);
        if (vmupro_file_exists(ppath)) parse_index_file(ppath);
    }

    /* 2. Crawl all pages from root (/sdcard/) in case index was placed there */
    for (int pg = 1; pg <= 32 && g_track_cnt < MAX_TRACKS; pg++) {
        if (pg == 1) vmupro_snprintf(ppath, sizeof(ppath), "/sdcard/wifi_files.txt");
        else vmupro_snprintf(ppath, sizeof(ppath), "/sdcard/wifi_files_%d.txt", pg);
        if (vmupro_file_exists(ppath)) parse_index_file(ppath);
    }

    /* 3. Direct playlist files */
    if (vmupro_file_exists("/sdcard/mp3/playlist.txt")) parse_index_file("/sdcard/mp3/playlist.txt");
    if (vmupro_file_exists("/sdcard/mp3/playlist.m3u")) parse_index_file("/sdcard/mp3/playlist.m3u");

    /* Natural Sort across folders & numerical titles */
    static char key[PATH_MAX_LEN];
    for (int i = 1; i < g_track_cnt; i++) {
        memcpy(key, g_tracks[i], PATH_MAX_LEN);
        int j = i - 1;
        while (j >= 0 && cmp_paths_natural(g_tracks[j], key) > 0) {
            memcpy(g_tracks[j + 1], g_tracks[j], PATH_MAX_LEN);
            j--;
        }
        memcpy(g_tracks[j + 1], key, PATH_MAX_LEN);
    }
    reset_shuffle_bag();
}

static void sync_track_idx(const char *path) {
    static char norm[PATH_MAX_LEN];
    normalize_path(path, norm, sizeof(norm));
    g_track_idx = -1;

    /* Tier 1: Exact full-path match */
    for (int i = 0; i < g_track_cnt; i++) {
        if (my_strcasecmp(g_tracks[i], norm) == 0) {
            g_track_idx = i;
            g_shuf_played[i] = 1;
            return;
        }
    }

    /* Tier 2: Same folder + base filename match */
    const char *base = base_filename(norm);
    for (int i = 0; i < g_track_cnt; i++) {
        if (in_same_folder(g_tracks[i], norm) && my_strcasecmp(base_filename(g_tracks[i]), base) == 0) {
            g_track_idx = i;
            g_shuf_played[i] = 1;
            return;
        }
    }

    /* Tier 3: Base filename match anywhere in index */
    for (int i = 0; i < g_track_cnt; i++) {
        if (my_strcasecmp(base_filename(g_tracks[i]), base) == 0) {
            g_track_idx = i;
            g_shuf_played[i] = 1;
            return;
        }
    }

    /* Tier 4: Dynamic Insertion! If a track was launched manually and wasn't indexed yet,
       insert it directly into g_tracks[] in its proper sorted position */
    if (g_track_cnt < MAX_TRACKS) {
        int insert_at = g_track_cnt;
        for (int i = 0; i < g_track_cnt; i++) {
            if (cmp_paths_natural(norm, g_tracks[i]) < 0) {
                insert_at = i;
                break;
            }
        }
        for (int j = g_track_cnt; j > insert_at; j--) {
            memcpy(g_tracks[j], g_tracks[j - 1], PATH_MAX_LEN);
            g_shuf_played[j] = g_shuf_played[j - 1];
        }
        strncpy(g_tracks[insert_at], norm, PATH_MAX_LEN - 1);
        g_tracks[insert_at][PATH_MAX_LEN - 1] = '\0';
        g_shuf_played[insert_at] = 1;
        g_track_cnt++;
        g_track_idx = insert_at;
    }
}

/* --- Resume State Persistence --- */
static void load_resume_state(void) {
    memset(&g_resume_db, 0, sizeof(g_resume_db));
    g_resume_db.magic = RESUME_MAGIC;
    g_resume_db.version = 1;
    FILE *f = fopen(RESUME_FILE, "rb");
    if (!f) { g_resume = false; return; }
    static resume_db_t tmp_db;
    size_t rd = fread(&tmp_db, 1, sizeof(tmp_db), f);
    fclose(f);
    if (rd == sizeof(tmp_db) && tmp_db.magic == RESUME_MAGIC && tmp_db.version == 1 && tmp_db.count <= RESUME_MAX) {
        memcpy(&g_resume_db, &tmp_db, sizeof(g_resume_db));
        g_resume = (g_resume_db.enabled != 0);
    } else {
        g_resume = false;
    }
}

static void save_resume_state(void) {
    if (!vmupro_folder_exists(RESUME_DIR)) vmupro_create_folder(RESUME_DIR);
    g_resume_db.magic = RESUME_MAGIC;
    g_resume_db.version = 1;
    g_resume_db.enabled = g_resume ? 1 : 0;
    FILE *f = fopen(RESUME_FILE, "wb");
    if (f) {
        fwrite(&g_resume_db, 1, sizeof(g_resume_db), f);
        fclose(f);
    }
    g_last_resume_save_us = vmupro_get_time_us();
}

static int find_resume_idx(const char *path) {
    for (int i = 0; i < (int)g_resume_db.count; i++) {
        if (my_strcasecmp(g_resume_db.entries[i].path, path) == 0) return i;
    }
    return -1;
}

static void promote_resume_idx(int idx) {
    if (idx <= 0 || idx >= (int)g_resume_db.count) return;
    static resume_entry_t tmp;
    tmp = g_resume_db.entries[idx];
    for (int i = idx; i > 0; i--) g_resume_db.entries[i] = g_resume_db.entries[i - 1];
    g_resume_db.entries[0] = tmp;
}

static void upsert_resume_entry(const char *path, uint64_t pos, uint16_t bitrate, uint8_t fmt) {
    if (!path || !path[0]) return;
    int idx = find_resume_idx(path);
    if (idx < 0) {
        int lim = ((int)g_resume_db.count < RESUME_MAX) ? (int)g_resume_db.count : (RESUME_MAX - 1);
        for (int i = lim; i > 0; i--) g_resume_db.entries[i] = g_resume_db.entries[i - 1];
        if ((int)g_resume_db.count < RESUME_MAX) g_resume_db.count++;
        memset(&g_resume_db.entries[0], 0, sizeof(g_resume_db.entries[0]));
        strncpy(g_resume_db.entries[0].path, path, PATH_MAX_LEN - 1);
        g_resume_db.entries[0].path[PATH_MAX_LEN - 1] = '\0';
        g_resume_db.entries[0].pos = pos;
        g_resume_db.entries[0].bitrate = bitrate;
        g_resume_db.entries[0].fmt = fmt;
    } else {
        g_resume_db.entries[idx].pos = pos;
        if (bitrate > 0) g_resume_db.entries[idx].bitrate = bitrate;
        g_resume_db.entries[idx].fmt = fmt;
        promote_resume_idx(idx);
    }
}

static void update_cur_resume_pos(void) {
    if (!g_fp || !g_cur_path[0]) return;
    uint64_t pos = 0;
    uint16_t br = 0;
    if (g_fmt == FMT_MP3) {
        long cur = g_file_pos - (long)(g_in_len - g_in_pos);
        if (cur < g_audio_start) cur = g_audio_start;
        pos = (uint64_t)cur;
        uint32_t avg = (g_frame_cnt > 0) ? (uint32_t)__udivdi3(g_bitrate_sum, g_frame_cnt) : (uint32_t)g_bitrate;
        br = (uint16_t)(avg > 0 ? avg : 128);
    } else {
        pos = g_cur_pcm_frame;
    }
    upsert_resume_entry(g_cur_path, pos, br, (uint8_t)g_fmt);
}

static void clear_cur_resume_pos(void) {
    if (!g_cur_path[0]) return;
    int idx = find_resume_idx(g_cur_path);
    if (idx >= 0) g_resume_db.entries[idx].pos = 0;
}

static void apply_resume_pos(const char *norm) {
    if (!g_resume) return;
    int idx = find_resume_idx(norm);
    if (idx < 0) return;
    if (g_resume_db.entries[idx].fmt != (uint8_t)g_fmt || g_resume_db.entries[idx].pos == 0) return;
    if (g_fmt == FMT_MP3 && g_dec) {
        long target = (long)g_resume_db.entries[idx].pos;
        if (target < g_audio_start) target = g_audio_start;
        long max_off = (long)g_file_size - 2048L;
        if (max_off < g_audio_start) max_off = g_audio_start;
        if (target > max_off) target = max_off;
        fseek(g_fp, target, SEEK_SET);
        g_file_pos = target;
        g_in_len = 0;
        g_in_pos = 0;
        if (g_resume_db.entries[idx].bitrate > 0) g_bitrate = (int)g_resume_db.entries[idx].bitrate;
    } else if (g_fmt == FMT_FLAC && g_flac) {
        uint64_t tgt = g_resume_db.entries[idx].pos;
        if (g_total_pcm_frames > 0 && tgt >= g_total_pcm_frames) tgt = g_total_pcm_frames - 1;
        if (drflac_seek_to_pcm_frame(g_flac, (drflac_uint64)tgt)) g_cur_pcm_frame = tgt;
    } else if (g_fmt == FMT_WAV) {
        uint64_t tgt = g_resume_db.entries[idx].pos;
        if (g_total_pcm_frames > 0 && tgt >= g_total_pcm_frames) tgt = g_total_pcm_frames - 1;
        long boff = g_wav_data_off + (long)tgt * (long)(g_channels * (g_wav_bits / 8));
        if (fseek(g_fp, boff, SEEK_SET) == 0) g_cur_pcm_frame = tgt;
    }
}

/* --- 8 KB Heap Read-Ahead Cache for dr_flac --- */
static size_t io_read_cb(void *u, void *buf, size_t bytes) {
    FILE *fp = (FILE *)u;
    uint8_t *dst = (uint8_t *)buf;
    size_t total_read = 0;

    while (total_read < bytes) {
        int avail = g_in_len - g_in_pos;
        if (avail > 0) {
            size_t take = bytes - total_read;
            if (take > (size_t)avail) take = (size_t)avail;
            memcpy(dst + total_read, g_in_buf + g_in_pos, take);
            g_in_pos += (int)take;
            total_read += take;
        } else {
            if (bytes - total_read >= IN_BUF_SIZE) {
                size_t rd = fread(dst + total_read, 1, bytes - total_read, fp);
                g_file_pos += (long)rd;
                g_in_len = 0;
                g_in_pos = 0;
                total_read += rd;
                break;
            }
            size_t rd = fread(g_in_buf, 1, IN_BUF_SIZE, fp);
            g_in_len = (int)rd;
            g_in_pos = 0;
            g_file_pos += (long)rd;
            if (rd == 0) break;
        }
    }
    return total_read;
}

static drflac_bool32 flac_seek_cb(void *u, int off, drflac_seek_origin org) {
    FILE *fp = (FILE *)u;
    long logical_cur = g_file_pos - (long)(g_in_len - g_in_pos);
    long target = 0;
    if (org == DRFLAC_SEEK_SET) target = (long)off;
    else if (org == DRFLAC_SEEK_CUR) target = logical_cur + (long)off;
    else target = (long)g_file_size + (long)off;
    if (target < 0) return DRFLAC_FALSE;

    long buf_start = g_file_pos - (long)g_in_len;
    if (g_in_len > 0 && target >= buf_start && target <= g_file_pos) {
        g_in_pos = (int)(target - buf_start);
        return DRFLAC_TRUE;
    }
    if (fseek(fp, target, SEEK_SET) != 0) return DRFLAC_FALSE;
    g_file_pos = target;
    g_in_len = 0;
    g_in_pos = 0;
    return DRFLAC_TRUE;
}

static drflac_bool32 flac_tell_cb(void *u, drflac_int64 *pCur) {
    (void)u;
    long logical = g_file_pos - (long)(g_in_len - g_in_pos);
    if (logical < 0) return DRFLAC_FALSE;
    *pCur = (drflac_int64)logical;
    return DRFLAC_TRUE;
}

/* --- Pure-Integer WAV Parser --- */
static bool wav_open(FILE *fp) {
    uint8_t hdr[16]; fseek(fp, 0, SEEK_SET);
    if (fread(hdr, 1, 12, fp) != 12) return false;
    if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) return false;
    bool got_fmt = false, got_data = false;
    g_wav_bits = 16; g_channels = 2; g_sample_hz = 44100;
    while (fread(hdr, 1, 8, fp) == 8) {
        uint32_t csz = rd_le32(hdr + 4);
        if (memcmp(hdr, "fmt ", 4) == 0 && csz >= 16) {
            uint8_t fb[16];
            if (fread(fb, 1, 16, fp) != 16 || rd_le16(fb) != 1) return false;
            g_channels = (int)rd_le16(fb + 2); g_sample_hz = (int)rd_le32(fb + 4); g_wav_bits = (int)rd_le16(fb + 14);
            if (csz > 16) fseek(fp, (long)(csz - 16), SEEK_CUR);
            got_fmt = true;
        } else if (memcmp(hdr, "data", 4) == 0) {
            g_wav_data_off = ftell(fp); g_wav_data_sz = csz; got_data = true; break;
        } else fseek(fp, (long)(csz + (csz & 1U)), SEEK_CUR);
    }
    if (!got_fmt || !got_data || g_channels <= 0 || g_channels > 2 ||
        (g_wav_bits != 8 && g_wav_bits != 16 && g_wav_bits != 24 && g_wav_bits != 32)) return false;
    uint32_t fb_sz = (uint32_t)g_channels * (uint32_t)(g_wav_bits / 8);
    g_total_pcm_frames = (fb_sz > 0) ? (uint64_t)(g_wav_data_sz / fb_sz) : 0;
    g_cur_pcm_frame = 0;
    return true;
}
static int wav_read_s16(int want_frames) {
    if (g_cur_pcm_frame >= g_total_pcm_frames) return 0;
    uint64_t rem_f = g_total_pcm_frames - g_cur_pcm_frame;
    if ((uint64_t)want_frames > rem_f) want_frames = (int)rem_f;
    int bps = g_wav_bits / 8, fbytes = g_channels * bps, max_f = IN_BUF_SIZE / fbytes;
    if (want_frames > max_f) want_frames = max_f;
    size_t got_b = fread(g_in_buf, 1, (size_t)(want_frames * fbytes), g_fp);
    int frames = (int)(got_b / (size_t)fbytes), total_samp = frames * g_channels;
    const uint8_t *p = g_in_buf;
    if (g_wav_bits == 16) for (int i = 0; i < total_samp; i++, p += 2) g_pcm_frame[i] = (int16_t)rd_le16(p);
    else if (g_wav_bits == 8) for (int i = 0; i < total_samp; i++, p += 1) g_pcm_frame[i] = (int16_t)(((int)p[0] - 128) << 8);
    else if (g_wav_bits == 24) for (int i = 0; i < total_samp; i++, p += 3) g_pcm_frame[i] = (int16_t)(((int)(int8_t)p[2] << 8) | p[1]);
    else for (int i = 0; i < total_samp; i++, p += 4) g_pcm_frame[i] = (int16_t)(((int)(int8_t)p[3] << 8) | p[2]);
    return frames;
}

static void sync_net_clock_once(void) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return;
    struct timeval tv = { .tv_sec = 0, .tv_usec = 400000 };
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in remote; memset(&remote, 0, sizeof(remote));
    remote.sin_family = AF_INET; remote.sin_port = htons(80); remote.sin_addr.s_addr = htonl(0x01010101);
    if (connect(sock, (struct sockaddr *)&remote, sizeof(remote)) == 0 &&
        send(sock, "HEAD / HTTP/1.0\r\nHost: 1.1.1.1\r\n\r\n", 34, 0) > 0) {
        char hdr[384]; ssize_t n = recv(sock, hdr, sizeof(hdr) - 1, 0);
        if (n > 0) {
            hdr[n] = '\0';
            const char *d = my_strcasestr(hdr, "Date:");
            if (d) {
                for (int i = 0; d[i] && d[i+1] && d[i+2] && d[i+3] && d[i+4] && d[i+5] && d[i+6] && d[i+7] && d[i] != '\r' && d[i] != '\n'; i++) {
                    if (d[i] >= '0' && d[i] <= '2' && d[i+1] >= '0' && d[i+1] <= '9' && d[i+2] == ':' &&
                        d[i+3] >= '0' && d[i+3] <= '5' && d[i+4] >= '0' && d[i+4] <= '9' && d[i+5] == ':' &&
                        d[i+6] >= '0' && d[i+6] <= '5' && d[i+7] >= '0' && d[i+7] <= '9') {
                        g_net_day_sec = ((d[i]-'0')*10+(d[i+1]-'0'))*3600 + ((d[i+3]-'0')*10+(d[i+4]-'0'))*60 + ((d[i+6]-'0')*10+(d[i+7]-'0'));
                        g_net_sync_us = vmupro_get_time_us(); g_has_net_clock = true; break;
                    }
                }
            }
        }
    }
    close(sock);
}

static void get_clock_str(char *out, size_t max_len) {
    if (!g_has_net_clock) { vmupro_snprintf(out, max_len, "--:--"); return; }
    uint32_t ms = (uint32_t)((vmupro_get_time_us() - g_net_sync_us) >> 10);
    int32_t sec = g_net_day_sec + (int32_t)(ms / 977U) + (TZ_OFFSET_HOURS * 3600);
    while (sec < 0) sec += 86400;
    while (sec >= 86400) sec -= 86400;
    int hh24 = (int)(sec / 3600), mm = (int)((sec % 3600) / 60), hh12 = hh24 % 12;
    if (hh12 == 0) hh12 = 12;
    vmupro_snprintf(out, max_len, "%d:%02d%s", hh12, mm, (hh24 >= 12) ? "PM" : "AM");
}

static void show_status_now(const char *msg) {
    if (g_sleeping) return;
    vmupro_display_clear(VMUPRO_COLOR_BLACK);
    draw_ui_text(msg, 12, 110, VMUPRO_COLOR_YELLOW);
    vmupro_push_double_buffer_frame();
}

static void close_track(void) {
    if (g_flac) { drflac_close(g_flac); g_flac = NULL; }
    if (g_dec) { free(g_dec); g_dec = NULL; }
    if (g_fp) { fclose(g_fp); g_fp = NULL; }
    vmupro_audio_clear_ring_buffer();
    g_fmt = FMT_NONE; g_playing = false; g_paused = false; g_eof_reached = false;
    g_in_len = 0; g_in_pos = 0; g_file_pos = 0; g_samples_fed = 0; g_phase = 0; g_prev_sample = 0;
    g_bitrate_sum = 0; g_frame_cnt = 0; g_total_pcm_frames = 0; g_cur_pcm_frame = 0;
}
static long skip_id3v2(FILE *fp) {
    uint8_t h[10]; fseek(fp, 0, SEEK_SET);
    if (fread(h, 1, 10, fp) != 10) { fseek(fp, 0, SEEK_SET); return 0; }
    if (h[0] == 'I' && h[1] == 'D' && h[2] == '3') {
        long sz = ((long)(h[6] & 0x7F) << 21) | ((long)(h[7] & 0x7F) << 14) | ((long)(h[8] & 0x7F) << 7) | (long)(h[9] & 0x7F);
        fseek(fp, 10 + sz, SEEK_SET);
        return 10 + sz;
    }
    fseek(fp, 0, SEEK_SET); return 0;
}

static bool open_track(const char *path) {
    if (g_resume && g_fp && g_cur_path[0] && !g_eof_reached) update_cur_resume_pos();
    close_track();
    if (!path || !path[0]) return false;
    static char norm[PATH_MAX_LEN];
    normalize_path(path, norm, sizeof(norm));
    int fmt = detect_format(norm, strlen(norm));
    if (fmt == FMT_NONE) return false;
    size_t fsz = vmupro_get_file_size(norm);
    FILE *fp = fopen(norm, "rb");
    if (!fp || fsz == (size_t)-1) { if (fp) fclose(fp); return false; }

    g_fp = fp; g_file_size = fsz; g_fmt = fmt;
    if (fmt == FMT_MP3) {
        g_dec = (mp3dec_t *)malloc(sizeof(mp3dec_t));
        if (!g_dec) { close_track(); return false; }
        g_audio_start = skip_id3v2(g_fp); g_file_pos = g_audio_start;
        mp3dec_init(g_dec); g_sample_hz = 44100; g_bitrate = 128;
    } else if (fmt == FMT_FLAC) {
        show_status_now("Opening FLAC...");
        g_file_pos = 0; g_in_len = 0; g_in_pos = 0;
        g_flac = drflac_open(io_read_cb, flac_seek_cb, flac_tell_cb, g_fp, NULL);
        if (!g_flac || g_flac->channels == 0 || g_flac->channels > 2 || g_flac->sampleRate == 0) {
            show_status_now("FLAC open failed"); vmupro_sleep_ms(700); close_track(); return false;
        }
        g_sample_hz = (int)g_flac->sampleRate; g_channels = (int)g_flac->channels;
        g_total_pcm_frames = g_flac->totalPCMFrameCount; g_cur_pcm_frame = 0;
    } else if (fmt == FMT_WAV) {
        if (!wav_open(g_fp)) { close_track(); return false; }
    }
    strncpy(g_cur_path, norm, sizeof(g_cur_path) - 1);
    g_cur_path[sizeof(g_cur_path) - 1] = '\0';
    strncpy(g_cur_name, base_filename(norm), sizeof(g_cur_name) - 1);
    g_cur_name[sizeof(g_cur_name) - 1] = '\0';

    /* Strip audio file extension from title display (.mp3, .flac, .wav) */
    char *dot = strrchr(g_cur_name, '.');
    if (dot && (my_strcasecmp(dot, ".mp3") == 0 ||
                my_strcasecmp(dot, ".flac") == 0 ||
                my_strcasecmp(dot, ".wav") == 0)) {
        *dot = '\0';
    }

    sync_track_idx(g_cur_path);
    if (g_resume) {
        apply_resume_pos(g_cur_path);
        update_cur_resume_pos();
        save_resume_state();
    }
    g_scroll_start_us = vmupro_get_time_us();
    reset_audio_clock();
    g_playing = true; g_paused = false; g_ui_dirty = true;
    return true;
}

static void restart_current_track(void) {
    if (!g_fp) return;
    if (g_fmt == FMT_MP3 && g_dec) {
        fseek(g_fp, g_audio_start, SEEK_SET);
        g_file_pos = g_audio_start;
        g_in_len = 0;
        g_in_pos = 0;
        mp3dec_init(g_dec);
    } else if (g_fmt == FMT_FLAC) {
        if (g_flac) { drflac_close(g_flac); g_flac = NULL; }
        fclose(g_fp);
        g_fp = fopen(g_cur_path, "rb");
        if (!g_fp) { close_track(); return; }
        g_file_pos = 0; g_in_len = 0; g_in_pos = 0;
        g_flac = drflac_open(io_read_cb, flac_seek_cb, flac_tell_cb, g_fp, NULL);
        if (!g_flac) { close_track(); return; }
        g_cur_pcm_frame = 0;
    } else if (g_fmt == FMT_WAV) {
        fseek(g_fp, g_wav_data_off, SEEK_SET);
        g_cur_pcm_frame = 0;
    }
    g_phase = 0;
    g_prev_sample = 0;
    reset_audio_clock();
    g_ui_dirty = true;
}

static void push_history(int idx) {
    if (idx < 0 || (g_hist_len > 0 && g_hist[g_hist_len - 1] == idx)) return;
    if (g_hist_len >= HIST_MAX) { for (int i = 1; i < HIST_MAX; i++) g_hist[i - 1] = g_hist[i]; g_hist_len = HIST_MAX - 1; }
    g_hist[g_hist_len++] = idx;
}

static void step_track(int dir) {
    if (g_track_cnt <= 0) load_playlist_from_index();
    if (g_track_cnt <= 0) { if (g_cur_path[0]) open_track(g_cur_path); return; }
    if (g_shuffle) {
        if (dir < 0 && g_hist_len > 0) {
            int p_idx = g_hist[--g_hist_len];
            if (p_idx >= 0 && p_idx < g_track_cnt && (!g_folder_loop || !g_cur_path[0] || in_same_folder(g_tracks[p_idx], g_cur_path))) {
                if (open_track(g_tracks[p_idx])) return;
            }
        }
        int elig[MAX_TRACKS], ecnt = 0, total_elig = 0;
        for (int i = 0; i < g_track_cnt; i++) {
            if (g_folder_loop && g_cur_path[0] && !in_same_folder(g_tracks[i], g_cur_path)) continue;
            total_elig++; if (!g_shuf_played[i] && i != g_track_idx) elig[ecnt++] = i;
        }
        if (ecnt == 0 && total_elig > 0) {
            for (int i = 0; i < g_track_cnt; i++) if (!g_folder_loop || !g_cur_path[0] || in_same_folder(g_tracks[i], g_cur_path)) g_shuf_played[i] = 0;
            if (g_track_idx >= 0 && g_track_idx < MAX_TRACKS) g_shuf_played[g_track_idx] = 1;
            for (int i = 0; i < g_track_cnt; i++) if ((!g_folder_loop || !g_cur_path[0] || in_same_folder(g_tracks[i], g_cur_path)) && !g_shuf_played[i]) elig[ecnt++] = i;
        }
        if (ecnt > 0) {
            push_history(g_track_idx);
            while (ecnt > 0) {
                int r = (int)(next_rand() % (uint32_t)ecnt), idx = elig[r];
                g_shuf_played[idx] = 1;
                if (open_track(g_tracks[idx])) return;
                elig[r] = elig[--ecnt];
            }
        }
    }

    /* Fallback: if track wasn't found by exact path, advance naturally relative to g_cur_path */
    if (g_track_idx < 0 && g_cur_path[0]) {
        if (dir > 0) {
            for (int i = 0; i < g_track_cnt; i++) {
                if (g_folder_loop && !in_same_folder(g_tracks[i], g_cur_path)) continue;
                if (cmp_paths_natural(g_tracks[i], g_cur_path) > 0) {
                    if (open_track(g_tracks[i])) return;
                }
            }
        } else {
            for (int i = g_track_cnt - 1; i >= 0; i--) {
                if (g_folder_loop && !in_same_folder(g_tracks[i], g_cur_path)) continue;
                if (cmp_paths_natural(g_tracks[i], g_cur_path) < 0) {
                    if (open_track(g_tracks[i])) return;
                }
            }
        }
    }

    int start = (g_track_idx >= 0) ? g_track_idx : 0;
    for (int t = 0; t < g_track_cnt; t++) {
        int next = (start + dir * (t + 1)) % g_track_cnt; if (next < 0) next += g_track_cnt;
        if (g_folder_loop && g_cur_path[0] && !in_same_folder(g_tracks[next], g_cur_path)) continue;
        if (open_track(g_tracks[next])) return;
    }
    if (g_cur_path[0]) open_track(g_cur_path);
}

static void seek_seconds(int delta_sec) {
    if (!g_fp) return;
    vmupro_audio_clear_ring_buffer();
    if (g_fmt == FMT_MP3 && g_dec) {
        int kbps = (g_bitrate > 0) ? g_bitrate : 128;
        int64_t cur = (int64_t)(g_file_pos - (g_in_len - g_in_pos));
        int64_t target = cur + (int64_t)delta_sec * (int64_t)(kbps * 125);
        if (target < (int64_t)g_audio_start) target = (int64_t)g_audio_start;
        int64_t max_off = (int64_t)g_file_size - 2048LL;
        if (max_off < (int64_t)g_audio_start) max_off = (int64_t)g_audio_start;
        if (target > max_off) target = max_off;
        fseek(g_fp, (long)target, SEEK_SET);
        g_file_pos = (long)target; g_in_len = 0; g_in_pos = 0;
        mp3dec_init(g_dec);
    } else {
        int64_t tgt = (int64_t)g_cur_pcm_frame + (int64_t)delta_sec * (int64_t)g_sample_hz;
        if (tgt < 0) tgt = 0;
        if (g_total_pcm_frames > 0 && (uint64_t)tgt >= g_total_pcm_frames) tgt = (int64_t)g_total_pcm_frames - 1;
        if (g_fmt == FMT_FLAC && g_flac) drflac_seek_to_pcm_frame(g_flac, (drflac_uint64)tgt);
        else if (g_fmt == FMT_WAV) fseek(g_fp, g_wav_data_off + (long)tgt * (long)(g_channels * (g_wav_bits / 8)), SEEK_SET);
        g_cur_pcm_frame = (uint64_t)tgt;
    }
    g_phase = 0; g_prev_sample = 0; reset_audio_clock(); g_ui_dirty = true;
}

static bool browse_for_audio(char *out_path) {
    if (!vmupro_folder_exists(MP3_ROOT)) vmupro_create_folder(MP3_ROOT);
    vmupro_stop_double_buffer_renderer();
    vmupro_emubrowser_settings_t st = vmupro_emubrowser_defaults();
    st.title = "Select Audio"; st.rootPath = MP3_ROOT;
    st.filterExtension = ".mp3,.MP3,.flac,.FLAC,.wav,.WAV";
    st.showFiles = true; st.showFolders = true; st.showIcons = true;
    out_path[0] = '\0';
    if (vmupro_emubrowser_init(st) == VMUPRO_EMUBROWSER_OK) vmupro_emubrowser_render_contents(out_path);
    vmupro_start_double_buffer_renderer();
    reset_audio_clock(); g_ui_dirty = true;
    return (out_path[0] != '\0');
}

static void toggle_sleep(void) {
    if (!g_sleeping) {
        uint8_t cb = vmupro_get_global_brightness(); g_saved_bright = (cb > 0) ? cb : 80;
        vmupro_display_clear(VMUPRO_COLOR_BLACK); vmupro_push_double_buffer_frame(); vmupro_sleep_ms(20);
        vmupro_display_clear(VMUPRO_COLOR_BLACK); vmupro_push_double_buffer_frame();
        vmupro_set_global_brightness(0); g_last_sleep_chk_us = vmupro_get_time_us(); g_sleeping = true;
    } else {
        vmupro_set_global_brightness(g_saved_bright); g_sleeping = false; g_ui_dirty = true;
    }
}
static void change_volume(int delta) {
    g_vol_pct += delta; if (g_vol_pct < 0) g_vol_pct = 0; if (g_vol_pct > 100) g_vol_pct = 100;
    g_vol_show_until_us = vmupro_get_time_us() + 2000000ULL; g_ui_dirty = true;
}
static void toggle_play_pause(void) {
    if (!g_fp && g_cur_path[0]) open_track(g_cur_path);
    else if (g_playing) {
        g_paused = !g_paused;
        if (g_paused) {
            vmupro_audio_clear_ring_buffer();
            if (g_resume && g_fp && g_cur_path[0] && !g_eof_reached) {
                update_cur_resume_pos();
                save_resume_state();
            }
        } else {
            reset_audio_clock();
        }
    }
    else if (g_cur_path[0]) open_track(g_cur_path);
    g_ui_dirty = true;
}

static void output_pcm_chunk(int samples, int ch) {
    if (ch >= 2) {
        for (int i = 0; i < samples; i++) {
            g_mono_buf[i] = (int16_t)(((int32_t)g_pcm_frame[ch * i] + (int32_t)g_pcm_frame[ch * i + 1]) >> 1);
        }
    } else {
        memcpy(g_mono_buf, g_pcm_frame, (size_t)samples * sizeof(int16_t));
    }
    int16_t *out_ptr = g_mono_buf; int out_cnt = samples;
    if (g_sample_hz != OUT_HZ) {
        uint32_t step = (((uint32_t)g_sample_hz << 12) / (OUT_HZ >> 4));
        out_cnt = 0; uint32_t limit = (uint32_t)samples << 16;
        while (g_phase < limit && out_cnt < 4096) {
            int idx = (int)(g_phase >> 16);
            int16_t s0 = (idx == 0) ? g_prev_sample : g_mono_buf[idx - 1], s1 = g_mono_buf[idx];
            g_resamp_buf[out_cnt++] = (int16_t)(s0 + (((int32_t)(s1 - s0) * (int32_t)(g_phase & 0xFFFF)) >> 16));
            g_phase += step;
        }
        g_phase -= limit; g_prev_sample = g_mono_buf[samples - 1]; out_ptr = g_resamp_buf;
    }
    if (out_cnt > 0) {
        if (g_vol_pct < 100) for (int i = 0; i < out_cnt; i++) out_ptr[i] = (int16_t)(((int32_t)out_ptr[i] * g_vol_pct) / 100);
        vmupro_audio_add_stream_samples(out_ptr, out_cnt, VMUPRO_AUDIO_MONO, true);
        g_samples_fed += (uint32_t)out_cnt;
    }
}

static void handle_track_eof(void) {
    if (g_loop) { restart_current_track(); return; }
    if (g_resume) clear_cur_resume_pos();
    g_eof_reached = true;
    if (g_track_cnt > 1 || g_folder_loop) { step_track(1); return; }
    if (g_resume) save_resume_state();
    g_playing = false; g_paused = false; g_ui_dirty = true;
}

static void pump_audio(void) {
    if (!g_playing || g_paused || !g_fp) return;
    uint64_t now = vmupro_get_time_us();
    uint32_t elapsed_ms = (uint32_t)__udivdi3(now - g_audio_clock_start_us, 1000ULL);
    uint32_t max_allowed = (uint32_t)__udivdi3((uint64_t)elapsed_ms * 441ULL, 10ULL) + 6144U;
    if (g_samples_fed >= max_allowed) return;
    uint32_t filled = 0, total = 0;
    int pct = vmupro_get_ringbuffer_fill_state(&filled, &total);
    if (total > 0 && (total > filled ? total - filled : 0) < 1200) return;

    int frames_sent = 0;
    while (frames_sent < 4 && g_samples_fed < max_allowed) {
        if (g_fmt == FMT_MP3 && g_dec) {
            if (g_in_len - g_in_pos < 2048) {
                int rem = g_in_len - g_in_pos;
                if (rem > 0 && g_in_pos > 0) memmove(g_in_buf, g_in_buf + g_in_pos, (size_t)rem);
                g_in_len = rem; g_in_pos = 0;
                size_t rd = fread(g_in_buf + g_in_len, 1, (size_t)(IN_BUF_SIZE - g_in_len), g_fp);
                g_in_len += (int)rd; g_file_pos += (long)rd;
            }
            if (g_in_len - g_in_pos <= 0) { handle_track_eof(); return; }
            mp3dec_frame_info_t info; memset(&info, 0, sizeof(info));
            int samples = mp3dec_decode_frame(g_dec, g_in_buf + g_in_pos, g_in_len - g_in_pos, g_pcm_frame, &info);
            if (info.frame_bytes <= 0) { g_in_pos++; continue; }
            g_in_pos += info.frame_bytes;
            if (samples <= 0) continue;
            if (info.hz > 0) g_sample_hz = info.hz;
            if (info.bitrate_kbps > 0) { g_bitrate = info.bitrate_kbps; g_bitrate_sum += (uint64_t)info.bitrate_kbps; g_frame_cnt++; }
            output_pcm_chunk(samples, info.channels);
        } else {
            int got = 0;
            if (g_fmt == FMT_FLAC && g_flac) got = (int)drflac_read_pcm_frames_s16(g_flac, PCM_CHUNK, g_pcm_frame);
            else if (g_fmt == FMT_WAV) got = wav_read_s16(PCM_CHUNK);
            if (got <= 0) { handle_track_eof(); return; }
            g_cur_pcm_frame += (uint64_t)got;
            output_pcm_chunk(got, g_channels);
        }
        frames_sent++;
        pct = vmupro_get_ringbuffer_fill_state(&filled, &total);
        if (total > 0 && (total > filled ? total - filled : 0) < 1200) break;
        (void)pct;
    }
}

static void render_player(void) {
    vmupro_display_clear(VMUPRO_COLOR_BLACK);

    char hdr[32];
    if (g_track_cnt > 0 && g_track_idx >= 0) {
        if (g_folder_loop && g_cur_path[0]) {
            int fcnt = 0, fpos = 0;
            for (int i = 0; i < g_track_cnt; i++) if (in_same_folder(g_tracks[i], g_cur_path)) { fcnt++; if (i == g_track_idx) fpos = fcnt; }
            vmupro_snprintf(hdr, sizeof(hdr), "Fld %d/%d", fpos > 0 ? fpos : 1, fcnt > 0 ? fcnt : 1);
        } else vmupro_snprintf(hdr, sizeof(hdr), "Track %d/%d", g_track_idx + 1, g_track_cnt);
    } else if (g_track_cnt > 0) vmupro_snprintf(hdr, sizeof(hdr), "%d Audio", g_track_cnt);
    else vmupro_snprintf(hdr, sizeof(hdr), "No index");

    char r_hdr[32];
    uint64_t now_us = vmupro_get_time_us();
    if (g_vol_show_until_us != 0 && now_us < g_vol_show_until_us) {
        vmupro_snprintf(r_hdr, sizeof(r_hdr), "Vol:%d%%", g_vol_pct);
    } else {
        get_clock_str(r_hdr, sizeof(r_hdr));
    }
    vmupro_color_t r_col = (g_vol_show_until_us != 0 && now_us < g_vol_show_until_us) ? VMUPRO_COLOR_YELLOW : VMUPRO_COLOR_WHITE;

    const char *st_str = !g_fp ? "NO TRACK" : (g_paused ? "PAUSED" : (g_playing ? "PLAYING" : "STOPPED"));
    vmupro_color_t st_col = g_playing && !g_paused ? VMUPRO_COLOR_VMUGREEN : (g_paused ? VMUPRO_COLOR_YELLOW : VMUPRO_COLOR_GREY);
    uint32_t rem_sec = 0; int fill_w = 0;
    if (g_fp) {
        if (g_fmt == FMT_MP3) {
            uint32_t avg = (g_frame_cnt > 0) ? (uint32_t)__udivdi3(g_bitrate_sum, g_frame_cnt) : (uint32_t)g_bitrate;
            if (avg == 0) avg = 128;
            long cur = g_file_pos - (long)(g_in_len - g_in_pos); if (cur < g_audio_start) cur = g_audio_start;
            long rem_b = ((long)g_file_size > cur) ? ((long)g_file_size - cur) : 0;
            rem_sec = (uint32_t)(rem_b / (long)(avg * 125U));
            uint32_t span = (uint32_t)(g_file_size - (size_t)g_audio_start), pos = (uint32_t)(cur - g_audio_start);
            fill_w = (span > 0) ? (int)(pos / (span / 218U + 1U)) : 0;
        } else if (g_total_pcm_frames > 0 && g_sample_hz > 0) {
            uint64_t rem_f = (g_total_pcm_frames > g_cur_pcm_frame) ? (g_total_pcm_frames - g_cur_pcm_frame) : 0;
            rem_sec = (uint32_t)__udivdi3(rem_f, (uint64_t)g_sample_hz);
            fill_w = (int)__udivdi3(g_cur_pcm_frame * 218ULL, g_total_pcm_frames);
        }
    }
    if (fill_w > 218) fill_w = 218;

    char info_str[36];
    vmupro_snprintf(info_str, sizeof(info_str), "%s -%02u:%02u", st_str, (unsigned)(rem_sec / 60U), (unsigned)(rem_sec % 60U));
    const char *fn_short = (g_fmt == FMT_FLAC) ? "FLAC" : (g_fmt == FMT_WAV) ? "WAV" : "MP3";

    const char *p0_labels[8] = { "<<", (g_playing && !g_paused) ? "Pause" : "Play", ">>", "Sub", "|<", "Flip", ">|", "Exit" };
    const char *p1_labels[8] = { "V-", "V+", "Loop", "Main", "Shuf", "Resum", "Fold", "Exit" };

    int tlen = (int)strlen(g_cur_name);
    uint32_t scroll_el_ms = (uint32_t)((now_us - g_scroll_start_us) >> 10);
    uint32_t scroll_px = (scroll_el_ms > 500U) ? ((scroll_el_ms - 500U) / 38U) : 0U;

    if (!g_flipped) {
        /* 1. TRACK BOX */
        vmupro_draw_fill_rect(6, 14, 234, 60, VMUPRO_COLOR_BLUE);
        vmupro_draw_fill_rect(7, 15, 233, 59, VMUPRO_COLOR_NAVY);

        if (!g_fp || tlen <= 0) {
            int tx = (240 - tlen * 10) / 2;
            draw_ui_text(g_cur_name, tx < 10 ? 10 : tx, 32, VMUPRO_COLOR_WHITE);
        } else {
            int tape_chars = tlen + 4;
            if (tape_chars < 22) tape_chars = 22;
            int off_px = (int)(scroll_px % (uint32_t)(tape_chars * 10));
            int first_idx = off_px / 10, sub_px = off_px % 10;
            int vis_left = 12, vis_right = 228;
            int draw_x = vis_left - sub_px;
            for (int k = 0; k < 24; k++) {
                int char_x = draw_x + k * 10;
                if (char_x >= vis_right) break;
                if (char_x + 9 <= vis_left) continue;
                int idx = (first_idx + k) % tape_chars;
                unsigned char ch = (idx < tlen) ? (unsigned char)g_cur_name[idx] : ' ';
                draw_char_upright_clip(ch, char_x, 32, VMUPRO_COLOR_WHITE, vis_left, vis_right);
            }
        }

        /* 2. INFO LINE */
        draw_ui_text(info_str, 10, 72, st_col);
        draw_ui_text(fn_short, 230 - (int)strlen(fn_short) * 10, 72, VMUPRO_COLOR_GREY);

        /* 3. PROGRESS BAR */
        vmupro_draw_fill_rect(10, 92, 230, 102, VMUPRO_COLOR_GREY);
        vmupro_draw_fill_rect(11, 93, 229, 101, VMUPRO_COLOR_BLACK);
        if (fill_w > 0) vmupro_draw_fill_rect(11, 93, 11 + fill_w, 101, VMUPRO_COLOR_VMUGREEN);

        /* 4. BUTTON GRID */
        for (int i = 0; i < 8; i++) {
            int col = i % 4, row = i / 4, x1 = 6 + col * 58, y1 = 116 + row * 40, x2 = x1 + 54, y2 = y1 + 34;
            const char *lbl = (g_page == 0) ? p0_labels[i] : p1_labels[i];
            if (!lbl[0]) continue;
            bool sel = (i == g_sel);
            vmupro_color_t bg = VMUPRO_COLOR_NAVY, fg = VMUPRO_COLOR_WHITE;
            if (g_page == 0 && i == P0_FLIP) { bg = g_flipped ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_flipped) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_LOOP) { bg = g_loop ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_loop) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_SHUFFLE) { bg = g_shuffle ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_shuffle) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_RESUME) { bg = g_resume ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_resume) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_FOLDER) { bg = g_folder_loop ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_folder_loop) fg = VMUPRO_COLOR_BLACK; }
            else if (sel) bg = VMUPRO_COLOR_BLUE;

            vmupro_draw_fill_rect(x1, y1, x2, y2, sel ? VMUPRO_COLOR_YELLOW : VMUPRO_COLOR_GREY);
            vmupro_draw_fill_rect(x1 + 1, y1 + 1, x2 - 1, y2 - 1, bg);
            int lx = x1 + (54 - (int)strlen(lbl) * 10) / 2;
            draw_ui_text(lbl, lx < x1 + 2 ? x1 + 2 : lx, y1 + 11, fg);
        }

        /* 5. BOTTOM BAR: Time/Vol bottom-left, Playlist numbers bottom-right */
        draw_ui_text(r_hdr, 8, 214, r_col);
        draw_ui_text(hdr, 232 - (int)strlen(hdr) * 10, 214, VMUPRO_COLOR_VMUGREEN);

    } else {
        /* 1. TRACK BOX (exact 180-deg mirror of Upright) */
        vmupro_draw_fill_rect(6, 180, 234, 226, VMUPRO_COLOR_BLUE);
        vmupro_draw_fill_rect(7, 181, 233, 225, VMUPRO_COLOR_NAVY);

        if (!g_fp || tlen <= 0) {
            int tx = (240 - tlen * 10) / 2;
            draw_ui_text(g_cur_name, tx < 10 ? 10 : tx, 197, VMUPRO_COLOR_WHITE);
        } else {
            int tape_chars = tlen + 4;
            if (tape_chars < 24) tape_chars = 24;
            int off_px = (int)(scroll_px % (uint32_t)(tape_chars * 10));
            int first_idx = off_px / 10, sub_px = off_px % 10;
            int vis_left = 10, vis_right = 230;
            for (int k = 0; k < 25; k++) {
                int char_x = (vis_right - 10 + sub_px) - k * 10;
                if (char_x + 9 <= vis_left) break;
                if (char_x >= vis_right) continue;
                int idx = (first_idx + k) % tape_chars;
                unsigned char ch = (idx < tlen) ? (unsigned char)g_cur_name[idx] : ' ';
                draw_char_flipped_clip(ch, char_x, 197, VMUPRO_COLOR_WHITE, vis_left, vis_right);
            }
        }

        /* 2. INFO LINE */
        draw_ui_text(info_str, 230 - (int)strlen(info_str) * 10, 157, st_col);
        draw_ui_text(fn_short, 10, 157, VMUPRO_COLOR_GREY);

        /* 3. PROGRESS BAR */
        vmupro_draw_fill_rect(10, 138, 230, 148, VMUPRO_COLOR_GREY);
        vmupro_draw_fill_rect(11, 139, 229, 147, VMUPRO_COLOR_BLACK);
        if (fill_w > 0) vmupro_draw_fill_rect(229 - fill_w, 139, 229, 147, VMUPRO_COLOR_VMUGREEN);

        /* 4. BUTTON GRID */
        for (int i = 0; i < 8; i++) {
            int col = i % 4, row = i / 4;
            int fc = 3 - col;
            int fr = 1 - row;
            int x1 = 6 + fc * 58, y1 = 50 + fr * 40, x2 = x1 + 54, y2 = y1 + 34;
            const char *lbl = (g_page == 0) ? p0_labels[i] : p1_labels[i];
            if (!lbl[0]) continue;
            bool sel = (i == g_sel);
            vmupro_color_t bg = VMUPRO_COLOR_NAVY, fg = VMUPRO_COLOR_WHITE;
            if (g_page == 0 && i == P0_FLIP) { bg = g_flipped ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_flipped) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_LOOP) { bg = g_loop ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_loop) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_SHUFFLE) { bg = g_shuffle ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_shuffle) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_RESUME) { bg = g_resume ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_resume) fg = VMUPRO_COLOR_BLACK; }
            else if (g_page == 1 && i == P1_FOLDER) { bg = g_folder_loop ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_folder_loop) fg = VMUPRO_COLOR_BLACK; }
            else if (sel) bg = VMUPRO_COLOR_BLUE;

            vmupro_draw_fill_rect(x1, y1, x2, y2, sel ? VMUPRO_COLOR_YELLOW : VMUPRO_COLOR_GREY);
            vmupro_draw_fill_rect(x1 + 1, y1 + 1, x2 - 1, y2 - 1, bg);
            int lx = x1 + (54 - (int)strlen(lbl) * 10) / 2;
            draw_ui_text(lbl, lx < x1 + 2 ? x1 + 2 : lx, y1 + 11, fg);
        }

        /* 5. BOTTOM BAR (in user's view): Time/Vol bottom-left, Playlist numbers bottom-right */
        draw_ui_text(r_hdr, 232 - (int)strlen(r_hdr) * 10, 15, r_col);
        draw_ui_text(hdr, 8, 15, VMUPRO_COLOR_VMUGREEN);
    }

    vmupro_push_double_buffer_frame();
    g_ui_dirty = false;
    g_last_ui_us = now_us;
}

static void move_sel(int dcol, int drow) {
    int col = g_sel % 4, row = g_sel / 4;
    if (dcol != 0) col = (col + dcol + 4) % 4;
    if (drow != 0) row = (row + 1) % 2;
    g_sel = row * 4 + col;
    g_ui_dirty = true;
}

static void activate_selection(void) {
    if (g_page == 0) {
        if (g_sel == P0_PLAY) { toggle_play_pause(); return; }
        else if (g_sel == P0_REW) seek_seconds(-10);
        else if (g_sel == P0_FWD) seek_seconds(10);
        else if (g_sel == P0_SUB) { g_page = 1; g_sel = P1_MAIN; }
        else if (g_sel == P0_PREV) step_track(-1);
        else if (g_sel == P0_FLIP) { g_flipped = !g_flipped; }
        else if (g_sel == P0_NEXT) step_track(1);
        else if (g_sel == P0_EXIT) g_running = false;
    } else {
        if (g_sel == P1_VOLDN) { change_volume(-10); return; }
        else if (g_sel == P1_VOLUP) { change_volume(10); return; }
        else if (g_sel == P1_LOOP) { g_loop = !g_loop; }
        else if (g_sel == P1_MAIN) { g_page = 0; g_sel = P0_SUB; }
        else if (g_sel == P1_SHUFFLE) { g_shuffle = !g_shuffle; reset_shuffle_bag(); }
        else if (g_sel == P1_RESUME) {
            g_resume = !g_resume;
            if (g_resume && g_fp && g_cur_path[0] && !g_eof_reached) update_cur_resume_pos();
            save_resume_state();
        }
        else if (g_sel == P1_FOLDER) { g_folder_loop = !g_folder_loop; reset_shuffle_bag(); }
        else if (g_sel == P1_EXIT) { g_running = false; }
    }
    g_ui_dirty = true;
}

void app_main(void) {
    g_in_buf = (uint8_t *)malloc(IN_BUF_SIZE);
    g_pcm_frame = (int16_t *)malloc(2304 * sizeof(int16_t));
    g_mono_buf = (int16_t *)malloc(1152 * sizeof(int16_t));
    g_resamp_buf = (int16_t *)malloc(4096 * sizeof(int16_t));
    g_tracks = (char (*)[PATH_MAX_LEN])malloc((size_t)MAX_TRACKS * PATH_MAX_LEN);
    if (!g_in_buf || !g_pcm_frame || !g_mono_buf || !g_resamp_buf || !g_tracks) return;

    sync_net_clock_once();
    load_playlist_from_index();
    load_resume_state();
    vmupro_audio_start_listen_mode();
    vmupro_start_double_buffer_renderer();

    static char pick_buf[PATH_MAX_LEN];
    bool resumed_on_boot = false;
    if (g_resume && g_resume_db.count > 0 && g_resume_db.entries[0].path[0]) {
        if (vmupro_file_exists(g_resume_db.entries[0].path)) {
            if (open_track(g_resume_db.entries[0].path)) {
                g_paused = true;
                resumed_on_boot = true;
            }
        }
    }
    if (!resumed_on_boot) {
        if (browse_for_audio(pick_buf)) open_track(pick_buf);
    }

    while (g_running) {
        uint64_t now = vmupro_get_time_us();
        vmupro_btn_read();
        if (vmupro_btn_pressed(Btn_Power)) {
            g_bot_clicks = 0;
            g_bot_pending_us = 0;
            toggle_sleep();
        } else {
            bool mode_held = vmupro_btn_held(Btn_Mode);
            if (vmupro_btn_pressed(Btn_Mode)) {
                if (g_last_mode_us != 0 && ((now - g_last_mode_us) >> 10) <= 600 && !g_mode_combo_used) {
                    g_last_mode_us = 0; step_track(1);
                } else { g_last_mode_us = now; g_mode_combo_used = false; }
                g_bot_clicks = 0;
                g_bot_pending_us = 0;
            }
            if (mode_held) {
                int up_btn   = g_flipped ? DPad_Down : DPad_Up;
                int down_btn = g_flipped ? DPad_Up   : DPad_Down;
                if (vmupro_btn_pressed(up_btn))   { change_volume(10); g_mode_combo_used = true; g_last_mode_us = 0; }
                if (vmupro_btn_pressed(down_btn)) { change_volume(-10); g_mode_combo_used = true; g_last_mode_us = 0; }
                if (vmupro_btn_pressed(Btn_B))     { toggle_play_pause(); g_mode_combo_used = true; g_last_mode_us = 0; }

                if (vmupro_btn_pressed(Btn_Bottom)) {
                    g_mode_combo_used = true;
                    g_last_mode_us = 0;
                    if (g_mode_bot_wait_us != 0 && ((now - g_mode_bot_wait_us) >> 10) <= 350) {
                        g_mode_bot_wait_us = 0;
                        change_volume(-10);
                        g_mode_bot_dir = -1;
                        g_mode_bot_hold_us = now + 300000ULL;
                    } else {
                        g_mode_bot_wait_us = now;
                        g_mode_bot_hold_us = now;
                        g_mode_bot_dir = 0;
                    }
                }
                if (vmupro_btn_held(Btn_Bottom)) {
                    if (g_mode_bot_dir == 0 && g_mode_bot_wait_us != 0 && ((now - g_mode_bot_wait_us) >> 10) >= 280) {
                        g_mode_bot_wait_us = 0;
                        g_mode_bot_dir = 1;
                        change_volume(2);
                        g_mode_bot_hold_us = now;
                    } else if (g_mode_bot_dir != 0 && now >= g_mode_bot_hold_us && ((now - g_mode_bot_hold_us) >> 10) >= 120) {
                        change_volume(g_mode_bot_dir * 2);
                        g_mode_bot_hold_us = now;
                    }
                } else {
                    g_mode_bot_dir = 0;
                    if (g_mode_bot_wait_us != 0 && ((now - g_mode_bot_wait_us) >> 10) > 350) {
                        g_mode_bot_wait_us = 0;
                        change_volume(5);
                    }
                }
            } else {
                g_mode_bot_dir = 0;
                g_mode_bot_wait_us = 0;

                /* Btn_Bottom (Awake & Sleep):
                   1x press = Play/Pause
                   2x press & release = Next Track
                   2x press & hold 2s on 2nd press = Previous Track */
                if (vmupro_btn_pressed(Btn_Bottom)) {
                    if (g_bot_clicks == 1 && ((now - g_bot_pending_us) >> 10) <= 350) {
                        g_bot_clicks = 2;
                        g_bot_hold_start_us = now;
                    } else {
                        g_bot_clicks = 1;
                        g_bot_pending_us = now;
                    }
                }
                if (g_bot_clicks == 2) {
                    if (vmupro_btn_held(Btn_Bottom)) {
                        if ((now - g_bot_hold_start_us) >= 2000000ULL) {
                            g_bot_clicks = 0;
                            g_bot_pending_us = 0;
                            step_track(-1);
                        }
                    } else {
                        g_bot_clicks = 0;
                        g_bot_pending_us = 0;
                        step_track(1);
                    }
                } else if (g_bot_clicks == 1 && ((now - g_bot_pending_us) >> 10) > 350) {
                    g_bot_clicks = 0;
                    g_bot_pending_us = 0;
                    toggle_play_pause();
                }

                if (!g_sleeping) {
                    int left_btn  = g_flipped ? DPad_Right : DPad_Left;
                    int right_btn = g_flipped ? DPad_Left  : DPad_Right;
                    int up_btn    = g_flipped ? DPad_Down  : DPad_Up;
                    int down_btn  = g_flipped ? DPad_Up    : DPad_Down;

                    if (vmupro_btn_pressed(left_btn))  move_sel(-1, 0);
                    if (vmupro_btn_pressed(right_btn)) move_sel(1, 0);
                    if (vmupro_btn_pressed(up_btn))    move_sel(0, -1);
                    if (vmupro_btn_pressed(down_btn))  move_sel(0, 1);
                    if (vmupro_btn_pressed(Btn_A))      activate_selection();
                    if (vmupro_btn_pressed(Btn_B)) { if (browse_for_audio(pick_buf)) open_track(pick_buf); }
                }
            }
        }

        pump_audio();

        if (g_resume && g_playing && !g_paused && g_fp && !g_eof_reached) {
            uint64_t now_r = vmupro_get_time_us();
            if (((now_r - g_last_resume_save_us) >> 10) >= 30000) {
                uint32_t filled = 0, total = 0;
                vmupro_get_ringbuffer_fill_state(&filled, &total);
                if (total == 0 || filled >= (total >> 1)) {
                    update_cur_resume_pos();
                    save_resume_state();
                }
            }
        }

        if (g_sleeping) {
            if (((now - g_last_sleep_chk_us) >> 10) >= 250) {
                if (vmupro_get_global_brightness() != 0) vmupro_set_global_brightness(0);
                g_last_sleep_chk_us = now;
            }
        } else {
            bool audio_low = false;
            if (g_playing && !g_paused && g_fp) {
                uint32_t af = 0, at = 0;
                vmupro_get_ringbuffer_fill_state(&af, &at);
                if (at > 0 && af < 1536) audio_low = true;
            }
            if (g_ui_dirty || (!audio_low && ((now - g_last_ui_us) >> 10) >= 83)) {
                render_player();
                pump_audio();
            }
        }
        vmupro_sleep_ms((g_playing && !g_paused) ? 4 : 8);
    }

    if (g_resume && g_fp && g_cur_path[0] && !g_eof_reached) update_cur_resume_pos();
    save_resume_state();
    close_track();
    if (g_sleeping) vmupro_set_global_brightness(g_saved_bright);
    vmupro_stop_double_buffer_renderer();
    vmupro_audio_exit_listen_mode();
    free(g_in_buf); free(g_pcm_frame); free(g_mono_buf); free(g_resamp_buf); free(g_tracks);
}
/* END OF MAIN.C */
