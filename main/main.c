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

#ifndef ARDUINO
#define ARDUINO
#endif
#include "aacdec.h"
#include "vmupro_sdk.h"

#define MP3_ROOT "/sdcard/mp3"
#define INDEX_DIR "/sdcard/apps/WiFi Transfer"
#define MAX_TRACKS 150
#define PATH_MAX_LEN 144
#define HIST_MAX 32
#define IN_BUF_SIZE 4096
#define PCM_CHUNK 512
#define M4A_BATCH 16
#define OUT_HZ 44100
#define TZ_OFFSET_HOURS -5

enum { FMT_NONE = 0, FMT_MP3, FMT_FLAC, FMT_WAV, FMT_M4A };
enum {
    P0_REW = 0, P0_PLAY, P0_FWD, P0_SUB,
    P0_PREV,    P0_NONE, P0_NEXT, P0_EXIT,
    P1_VOLDN = 0, P1_VOLUP, P1_LOOP,   P1_MAIN,
    P1_SHUFFLE,   P1_NONE,  P1_FOLDER, P1_EXIT
};

typedef struct {
    bool found_mp4a;
    uint32_t stsz_const, stsz_count, stco_count, stsc_count;
    long stsz_off, stco_off, stsc_off;
    bool stco_is64;
    uint8_t sr_idx, channels;
    uint32_t sample_rate;
    uint32_t cur_sample, batch_start, batch_len, batch_pos;
    uint32_t batch_off[M4A_BATCH], batch_sz[M4A_BATCH];
    /* Sequential chunk cursor */
    uint32_t cur_c_idx, cur_s_base, cur_sc_i, cur_spc, cur_nxt_fc;
} m4a_state_t;

/* --- Forward Declarations --- */
static void sync_track_idx(const char *path);
static void load_playlist_from_index(void);
static void get_clock_str(char *out, size_t max_len);
static void sync_net_clock_once(void);
static void reset_audio_clock(void);
static void reset_shuffle_bag(void);
static bool open_track(const char *path);
static void close_track(void);

static mp3dec_t *g_dec = NULL;
static drflac *g_flac = NULL;
static HAACDecoder g_aac = NULL;
static m4a_state_t g_m4a;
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
static char g_cur_path[PATH_MAX_LEN] = "", g_cur_name[128] = "No track loaded";
static size_t g_file_size = 0;
static long g_audio_start = 0, g_file_pos = 0;
static int g_in_len = 0, g_in_pos = 0;
static uint64_t g_total_pcm_frames = 0, g_cur_pcm_frame = 0;

static bool g_playing = false, g_paused = false, g_loop = false, g_folder_loop = false, g_shuffle = false;
static bool g_running = true, g_sleeping = false, g_ui_dirty = true, g_mode_combo_used = false;
static int g_page = 0, g_sel = P0_PLAY, g_vol_pct = 100;
static uint8_t g_saved_bright = 80;
static int g_sample_hz = 44100, g_bitrate = 128;
static uint64_t g_bitrate_sum = 0;
static uint32_t g_frame_cnt = 0, g_samples_fed = 0, g_phase = 0, g_rng = 0x12345678U;
static int16_t g_prev_sample = 0;
static uint64_t g_last_ui_us = 0, g_last_mode_us = 0, g_audio_clock_start_us = 0, g_vol_show_until_us = 0, g_last_sleep_chk_us = 0;
static bool g_has_net_clock = false;
static int32_t g_net_day_sec = 0;
static uint64_t g_net_sync_us = 0;

static uint16_t rd_le16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd_le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd_be16(const uint8_t *p) { return ((uint16_t)p[0] << 8) | (uint16_t)p[1]; }
static uint32_t rd_be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]; }
static uint64_t rd_be64(const uint8_t *p) { return ((uint64_t)rd_be32(p) << 32) | (uint64_t)rd_be32(p + 4); }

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
static int detect_format(const char *s, size_t len) {
    if (len >= 4 && my_strncasecmp(s + len - 4, ".mp3", 4) == 0) return FMT_MP3;
    if (len >= 5 && my_strncasecmp(s + len - 5, ".flac", 5) == 0) return FMT_FLAC;
    if (len >= 4 && my_strncasecmp(s + len - 4, ".wav", 4) == 0) return FMT_WAV;
    if (len >= 4 && my_strncasecmp(s + len - 4, ".m4a", 4) == 0) return FMT_M4A;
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
static void draw_box_outline(int x1, int y1, int x2, int y2, vmupro_color_t col) {
    vmupro_draw_fill_rect(x1, y1, x2, y1 + 1, col);
    vmupro_draw_fill_rect(x1, y2 - 1, x2, y2, col);
    vmupro_draw_fill_rect(x1, y1, x1 + 1, y2, col);
    vmupro_draw_fill_rect(x2 - 1, y1, x2, y2, col);
}
static void reset_audio_clock(void) { g_audio_clock_start_us = vmupro_get_time_us(); g_samples_fed = 0; }
static void reset_shuffle_bag(void) {
    memset(g_shuf_played, 0, sizeof(g_shuf_played));
    if (g_track_idx >= 0 && g_track_idx < MAX_TRACKS) g_shuf_played[g_track_idx] = 1;
}

static size_t io_read_cb(void *u, void *buf, size_t bytes) { return fread(buf, 1, bytes, (FILE *)u); }
static drflac_bool32 flac_seek_cb(void *u, int off, drflac_seek_origin org) {
    int w = (org == DRFLAC_SEEK_SET) ? SEEK_SET : ((org == DRFLAC_SEEK_CUR) ? SEEK_CUR : SEEK_END);
    return (fseek((FILE *)u, off, w) == 0) ? DRFLAC_TRUE : DRFLAC_FALSE;
}
static drflac_bool32 flac_tell_cb(void *u, drflac_int64 *pCur) {
    long pos = ftell((FILE *)u); if (pos < 0) return DRFLAC_FALSE; *pCur = (drflac_int64)pos; return DRFLAC_TRUE;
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

/* --- Streaming MP4 (.m4a AAC-LC) Box Demuxer --- */
static uint8_t get_sr_index(uint32_t hz) {
    static const uint32_t srates[12] = {96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000};
    for (uint8_t i = 0; i < 12; i++) {
        if (hz >= srates[i] - 1000 && hz <= srates[i] + 1000) return i;
    }
    return 4; /* Default to 44.1 kHz */
}

/* Builds 7-byte standard ADTS header so Helix AAC stays in safe ADTS mode */
static void make_adts_header(uint8_t *h, int raw_len, uint8_t sr_idx, uint8_t ch) {
    int total_len = raw_len + 7;
    h[0] = 0xFF;
    h[1] = 0xF1; /* 12-bit syncword 0xFFF, MPEG-4, layer 0, no CRC (7 bytes) */
    h[2] = (uint8_t)((1 << 6) | ((sr_idx & 0x0F) << 2) | ((ch >> 2) & 1));
    h[3] = (uint8_t)(((ch & 3) << 6) | ((total_len >> 11) & 3));
    h[4] = (uint8_t)((total_len >> 3) & 0xFF);
    h[5] = (uint8_t)(((total_len & 7) << 5) | 0x1F);
    h[6] = 0xFC;
}

static void parse_esds_asc(const uint8_t *b, int len) {
    int pos = 4;
    while (pos + 2 < len) {
        uint8_t tag = b[pos++];
        uint32_t sz = 0;
        for (int i = 0; i < 4 && pos < len; i++) {
            uint8_t c = b[pos++]; sz = (sz << 7) | (c & 0x7F);
            if (!(c & 0x80)) break;
        }
        if (tag == 0x03) {
            if (pos + 3 > len) break;
            uint8_t fl = b[pos + 2]; pos += 3;
            if ((fl & 0x80) && pos + 2 <= len) pos += 2;
            if ((fl & 0x40) && pos < len) { uint8_t sl = b[pos++]; pos += sl; }
            if ((fl & 0x20) && pos + 2 <= len) pos += 2;
        } else if (tag == 0x04) {
            if (pos + 13 > len) break;
            pos += 13;
        } else if (tag == 0x05) {
            if (sz >= 2 && pos + 2 <= len) {
                uint8_t b0 = b[pos], b1 = b[pos + 1];
                uint8_t fi = ((b0 & 0x07) << 1) | ((b1 >> 7) & 0x01);
                uint8_t ch = (b1 >> 3) & 0x0F;
                if (fi < 12) g_m4a.sr_idx = fi;
                if (ch >= 1 && ch <= 2) g_m4a.channels = ch;
            }
            return;
        } else {
            pos += (int)sz;
        }
    }
}

static void parse_mp4a_entry(FILE *fp, uint64_t box_start, uint64_t end) {
    if (box_start + 36 > end) return;
    uint8_t hdr[36];
    fseek(fp, (long)box_start, SEEK_SET);
    if (fread(hdr, 1, 36, fp) != 36) return;
    /* In AudioSampleEntry, channelcount is at offset 24, samplerate (16.16) at offset 32 */
    g_m4a.channels = rd_be16(hdr + 24);
    uint32_t hz = rd_be32(hdr + 32) >> 16;
    if (hz > 0) {
        g_m4a.sample_rate = hz;
        g_m4a.sr_idx = get_sr_index(hz);
    }
    if (g_m4a.channels == 0 || g_m4a.channels > 2) g_m4a.channels = 2;
    g_m4a.found_mp4a = true;

    /* Scan child boxes inside mp4a for esds */
    uint64_t p = box_start + 36;
    while (p + 8 <= end) {
        uint8_t bh[8]; fseek(fp, (long)p, SEEK_SET);
        if (fread(bh, 1, 8, fp) != 8) break;
        uint32_t bsz = rd_be32(bh);
        if (bsz < 8 || p + bsz > end) break;
        if (memcmp(bh + 4, "esds", 4) == 0 && bsz > 8 && bsz <= 256) {
            uint8_t eb[256];
            if (fread(eb, 1, bsz - 8, fp) == bsz - 8) parse_esds_asc(eb, (int)(bsz - 8));
            break;
        }
        p += bsz;
    }
}

static void m4a_scan_boxes(FILE *fp, uint64_t start, uint64_t end, int depth) {
    if (depth > 6) return;
    uint64_t pos = start;
    while (pos + 8 <= end) {
        uint8_t bh[16]; fseek(fp, (long)pos, SEEK_SET);
        if (fread(bh, 1, 8, fp) != 8) break;
        uint64_t bsz = rd_be32(bh), hlen = 8;
        if (bsz == 1) {
            if (fread(bh + 8, 1, 8, fp) != 8) break;
            bsz = rd_be64(bh + 8); hlen = 16;
        } else if (bsz == 0) bsz = end - pos;
        if (bsz < hlen || pos + bsz > end) break;
        uint64_t pay = pos + hlen, nxt = pos + bsz;
        const char *tp = (const char *)(bh + 4);

        if (memcmp(tp, "moov", 4) == 0 || memcmp(tp, "mdia", 4) == 0 || memcmp(tp, "minf", 4) == 0 || memcmp(tp, "stbl", 4) == 0) {
            m4a_scan_boxes(fp, pay, nxt, depth + 1);
        } else if (memcmp(tp, "trak", 4) == 0) {
            if (!g_m4a.found_mp4a || !g_m4a.stsz_count) {
                memset(&g_m4a, 0, sizeof(g_m4a));
                m4a_scan_boxes(fp, pay, nxt, depth + 1);
            }
        } else if (memcmp(tp, "stsd", 4) == 0 && pay + 16 <= nxt) {
            uint8_t sd[16]; fseek(fp, (long)(pay + 8), SEEK_SET);
            if (fread(sd, 1, 8, fp) == 8 && memcmp(sd + 4, "mp4a", 4) == 0) {
                uint32_t esz = rd_be32(sd);
                if (esz >= 36 && pay + 8 + esz <= nxt) parse_mp4a_entry(fp, pay + 8, pay + 8 + esz);
            }
        } else if (memcmp(tp, "stsz", 4) == 0 && pay + 12 <= nxt) {
            uint8_t s[12]; fseek(fp, (long)pay, SEEK_SET);
            if (fread(s, 1, 12, fp) == 12) {
                g_m4a.stsz_const = rd_be32(s + 4); g_m4a.stsz_count = rd_be32(s + 8); g_m4a.stsz_off = (long)(pay + 12);
            }
        } else if (memcmp(tp, "stco", 4) == 0 && pay + 8 <= nxt) {
            uint8_t s[8]; fseek(fp, (long)pay, SEEK_SET);
            if (fread(s, 1, 8, fp) == 8) {
                g_m4a.stco_is64 = false; g_m4a.stco_count = rd_be32(s + 4); g_m4a.stco_off = (long)(pay + 8);
            }
        } else if (memcmp(tp, "co64", 4) == 0 && pay + 8 <= nxt) {
            uint8_t s[8]; fseek(fp, (long)pay, SEEK_SET);
            if (fread(s, 1, 8, fp) == 8) {
                g_m4a.stco_is64 = true; g_m4a.stco_count = rd_be32(s + 4); g_m4a.stco_off = (long)(pay + 8);
            }
        } else if (memcmp(tp, "stsc", 4) == 0 && pay + 8 <= nxt) {
            uint8_t s[8]; fseek(fp, (long)pay, SEEK_SET);
            if (fread(s, 1, 8, fp) == 8) {
                g_m4a.stsc_count = rd_be32(s + 4); g_m4a.stsc_off = (long)(pay + 8);
            }
        }
        pos = nxt;
    }
}

static uint32_t m4a_get_sample_sz(uint32_t idx) {
    if (g_m4a.stsz_const > 0) return g_m4a.stsz_const;
    if (idx >= g_m4a.stsz_count) return 0;
    uint8_t b[4]; fseek(g_fp, g_m4a.stsz_off + (long)idx * 4L, SEEK_SET);
    return (fread(b, 1, 4, g_fp) == 4) ? rd_be32(b) : 0;
}
static uint32_t m4a_get_chunk_off(uint32_t chunk_idx) {
    if (chunk_idx >= g_m4a.stco_count) return 0;
    uint8_t b[8];
    if (g_m4a.stco_is64) {
        fseek(g_fp, g_m4a.stco_off + (long)chunk_idx * 8L, SEEK_SET);
        return (fread(b, 1, 8, g_fp) == 8) ? (uint32_t)rd_be64(b) : 0;
    }
    fseek(g_fp, g_m4a.stco_off + (long)chunk_idx * 4L, SEEK_SET);
    return (fread(b, 1, 4, g_fp) == 4) ? rd_be32(b) : 0;
}

static void m4a_reset_cursor(void) {
    g_m4a.cur_c_idx = 0; g_m4a.cur_s_base = 0; g_m4a.cur_sc_i = 1;
    g_m4a.cur_spc = 1; g_m4a.cur_nxt_fc = 0xFFFFFFFFU;
    if (g_m4a.stsc_count > 0) {
        uint8_t sc[12]; fseek(g_fp, g_m4a.stsc_off, SEEK_SET);
        if (fread(sc, 1, 12, g_fp) == 12) g_m4a.cur_spc = rd_be32(sc + 4);
        if (g_m4a.stsc_count > 1 && fread(sc, 1, 12, g_fp) == 12) g_m4a.cur_nxt_fc = rd_be32(sc);
    }
}

static void m4a_fill_batch(uint32_t start_s) {
    g_m4a.batch_start = start_s; g_m4a.batch_pos = 0; g_m4a.batch_len = 0;
    if (start_s >= g_m4a.stsz_count || g_m4a.stsc_count == 0) return;

    if (start_s < g_m4a.cur_s_base) m4a_reset_cursor();

    uint8_t sc[12];
    /* Advance chunk cursor forward. In stsc, first_chunk is 1-based */
    while (g_m4a.cur_c_idx < g_m4a.stco_count) {
        while (g_m4a.cur_c_idx + 1 >= g_m4a.cur_nxt_fc) {
            fseek(g_fp, g_m4a.stsc_off + (long)g_m4a.cur_sc_i * 12L, SEEK_SET);
            if (fread(sc, 1, 12, g_fp) == 12) {
                g_m4a.cur_spc = rd_be32(sc + 4); g_m4a.cur_sc_i++;
                if (g_m4a.cur_sc_i < g_m4a.stsc_count && fread(sc, 1, 12, g_fp) == 12) g_m4a.cur_nxt_fc = rd_be32(sc);
                else g_m4a.cur_nxt_fc = 0xFFFFFFFFU;
            } else break;
        }
        if (g_m4a.cur_s_base + g_m4a.cur_spc > start_s) break;
        g_m4a.cur_s_base += g_m4a.cur_spc;
        g_m4a.cur_c_idx++;
    }
    if (g_m4a.cur_c_idx >= g_m4a.stco_count) return;

    uint32_t off = m4a_get_chunk_off(g_m4a.cur_c_idx);
    for (uint32_t k = g_m4a.cur_s_base; k < start_s; k++) off += m4a_get_sample_sz(k);

    uint32_t s = start_s, in_chunk = start_s - g_m4a.cur_s_base;
    while (g_m4a.batch_len < M4A_BATCH && s < g_m4a.stsz_count) {
        if (in_chunk >= g_m4a.cur_spc) {
            g_m4a.cur_s_base += g_m4a.cur_spc;
            g_m4a.cur_c_idx++;
            if (g_m4a.cur_c_idx >= g_m4a.stco_count) break;
            if (g_m4a.cur_c_idx + 1 >= g_m4a.cur_nxt_fc) {
                fseek(g_fp, g_m4a.stsc_off + (long)g_m4a.cur_sc_i * 12L, SEEK_SET);
                if (fread(sc, 1, 12, g_fp) == 12) {
                    g_m4a.cur_spc = rd_be32(sc + 4); g_m4a.cur_sc_i++;
                    if (g_m4a.cur_sc_i < g_m4a.stsc_count && fread(sc, 1, 12, g_fp) == 12) g_m4a.cur_nxt_fc = rd_be32(sc);
                    else g_m4a.cur_nxt_fc = 0xFFFFFFFFU;
                }
            }
            off = m4a_get_chunk_off(g_m4a.cur_c_idx);
            in_chunk = 0;
        }
        uint32_t fsz = m4a_get_sample_sz(s);
        g_m4a.batch_off[g_m4a.batch_len] = off;
        g_m4a.batch_sz[g_m4a.batch_len] = fsz;
        g_m4a.batch_len++;
        off += fsz; in_chunk++; s++;
    }
}

static bool m4a_open(FILE *fp, size_t fsz) {
    memset(&g_m4a, 0, sizeof(g_m4a));
    g_m4a.channels = 2;
    g_m4a.sample_rate = 44100;
    g_m4a.sr_idx = 4;

    m4a_scan_boxes(fp, 0, (uint64_t)fsz, 0);
    if (!g_m4a.found_mp4a || g_m4a.stsz_count == 0 || g_m4a.stco_count == 0 || g_m4a.stsc_count == 0) return false;

    g_aac = AACInitDecoder();
    if (!g_aac) return false;

    m4a_reset_cursor();
    static const uint32_t srates[12] = {96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000};
    g_sample_hz = (g_m4a.sr_idx < 12) ? (int)srates[g_m4a.sr_idx] : 44100;
    g_channels = (g_m4a.channels > 0 && g_m4a.channels <= 2) ? (int)g_m4a.channels : 2;
    g_total_pcm_frames = (uint64_t)g_m4a.stsz_count * 1024ULL;
    g_cur_pcm_frame = 0;
    return true;
}

static void show_status_now(const char *msg) {
    vmupro_display_clear(VMUPRO_COLOR_BLACK);
    vmupro_set_font(VMUPRO_FONT_SMALL);
    vmupro_draw_text(msg, 12, 110, VMUPRO_COLOR_YELLOW, VMUPRO_COLOR_BLACK);
    vmupro_push_double_buffer_frame();
}

static void close_track(void) {
    if (g_flac) { drflac_close(g_flac); g_flac = NULL; }
    if (g_dec) { free(g_dec); g_dec = NULL; }
    if (g_aac) { AACFreeDecoder(g_aac); g_aac = NULL; }
    if (g_fp) { fclose(g_fp); g_fp = NULL; }
    vmupro_audio_clear_ring_buffer();
    g_fmt = FMT_NONE; g_playing = false; g_paused = false;
    g_in_len = 0; g_in_pos = 0; g_samples_fed = 0; g_phase = 0; g_prev_sample = 0;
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
    close_track();
    if (!path || !path[0]) return false;
    char norm[PATH_MAX_LEN]; normalize_path(path, norm, sizeof(norm));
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
        g_flac = drflac_open(io_read_cb, flac_seek_cb, flac_tell_cb, g_fp, NULL);
        if (!g_flac || g_flac->channels == 0 || g_flac->channels > 2 || g_flac->sampleRate == 0) {
            show_status_now("FLAC open failed"); vmupro_sleep_ms(700); close_track(); return false;
        }
        g_sample_hz = (int)g_flac->sampleRate; g_channels = (int)g_flac->channels;
        g_total_pcm_frames = g_flac->totalPCMFrameCount; g_cur_pcm_frame = 0;
    } else if (fmt == FMT_WAV) {
        if (!wav_open(g_fp)) { close_track(); return false; }
    } else if (fmt == FMT_M4A) {
        show_status_now("Opening M4A...");
        if (!m4a_open(g_fp, fsz)) {
            show_status_now("Unsupported/bad M4A"); vmupro_sleep_ms(700); close_track(); return false;
        }
    }
    strncpy(g_cur_path, norm, sizeof(g_cur_path) - 1); g_cur_path[sizeof(g_cur_path) - 1] = '\0';
    strncpy(g_cur_name, base_filename(norm), sizeof(g_cur_name) - 1); g_cur_name[sizeof(g_cur_name) - 1] = '\0';
    sync_track_idx(g_cur_path);
    reset_audio_clock();
    g_playing = true; g_paused = false; g_ui_dirty = true;
    return true;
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
        long target = (g_file_pos - (g_in_len - g_in_pos)) + (long)delta_sec * (long)(kbps * 125);
        if (target < g_audio_start) target = g_audio_start;
        long max_off = (long)g_file_size - 2048L; if (max_off < g_audio_start) max_off = g_audio_start;
        if (target > max_off) target = max_off;
        fseek(g_fp, target, SEEK_SET); g_file_pos = target; g_in_len = 0; g_in_pos = 0;
        mp3dec_init(g_dec);
    } else if (g_fmt == FMT_M4A && g_aac) {
        int64_t tgt = (int64_t)g_cur_pcm_frame + (int64_t)delta_sec * (int64_t)g_sample_hz;
        if (tgt < 0) tgt = 0;
        uint32_t s_idx = (uint32_t)__udivdi3((uint64_t)tgt, 1024ULL);
        if (s_idx >= g_m4a.stsz_count) s_idx = g_m4a.stsz_count > 0 ? g_m4a.stsz_count - 1 : 0;
        g_m4a.cur_sample = s_idx; g_m4a.batch_len = 0; g_m4a.batch_pos = 0;
        g_cur_pcm_frame = (uint64_t)s_idx * 1024ULL;
        AACFlushCodec(g_aac);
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
    st.filterExtension = ".mp3,.MP3,.flac,.FLAC,.wav,.WAV,.m4a,.M4A";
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
    else if (g_playing) { g_paused = !g_paused; if (g_paused) vmupro_audio_clear_ring_buffer(); else reset_audio_clock(); }
    else if (g_cur_path[0]) open_track(g_cur_path);
    g_ui_dirty = true;
}

static void output_pcm_chunk(int samples, int ch) {
    if (samples > 2048) samples = 2048;
    if (ch >= 2) {
        for (int i = 0; i < samples; i++) g_mono_buf[i] = (int16_t)(((int32_t)g_pcm_frame[ch * i] + (int32_t)g_pcm_frame[ch * i + 1]) >> 1);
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
    if (g_loop) { seek_seconds(-999999); return; }
    if (g_track_cnt > 1 || g_folder_loop) { step_track(1); return; }
    g_playing = false; g_paused = false; g_ui_dirty = true;
}

static void pump_audio(void) {
    if (!g_playing || g_paused || !g_fp) return;
    uint64_t now = vmupro_get_time_us();
    uint32_t elapsed_ms = (uint32_t)__udivdi3(now - g_audio_clock_start_us, 1000ULL);
    uint32_t max_allowed = (uint32_t)__udivdi3((uint64_t)elapsed_ms * 441ULL, 10ULL) + 5292U;
    if (g_samples_fed >= max_allowed) return;
    uint32_t filled = 0, total = 0;
    int pct = vmupro_get_ringbuffer_fill_state(&filled, &total);
    if (total > 0 && (total > filled ? total - filled : 0) < 1600) return;

    int frames_sent = 0;
    while (frames_sent < 2 && g_samples_fed < max_allowed) {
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
        } else if (g_fmt == FMT_M4A && g_aac) {
            if (g_m4a.cur_sample >= g_m4a.stsz_count) { handle_track_eof(); return; }
            if (g_m4a.batch_pos >= g_m4a.batch_len) m4a_fill_batch(g_m4a.cur_sample);
            if (g_m4a.batch_len == 0) { handle_track_eof(); return; }
            uint32_t foff = g_m4a.batch_off[g_m4a.batch_pos];
            uint32_t fsz = g_m4a.batch_sz[g_m4a.batch_pos];
            g_m4a.batch_pos++; g_m4a.cur_sample++; g_cur_pcm_frame += 1024ULL;
            if (fsz == 0 || fsz > IN_BUF_SIZE - 16) continue;
            fseek(g_fp, (long)foff, SEEK_SET);

            /* Prefix raw AAC frame with 7-byte ADTS header for safe ADTS decoding */
            make_adts_header(g_in_buf, (int)fsz, g_m4a.sr_idx, g_m4a.channels);
            if (fread(g_in_buf + 7, 1, fsz, g_fp) != fsz) { handle_track_eof(); return; }
            /* Pad with zeros to prevent bitstream over-read */
            memset(g_in_buf + 7 + fsz, 0, 8);

            unsigned char *in_p = g_in_buf;
            int left = (int)fsz + 7;
            int err = AACDecode(g_aac, &in_p, &left, g_pcm_frame);
            if (err == ERR_AAC_NONE) {
                AACFrameInfo afi; AACGetLastFrameInfo(g_aac, &afi);
                if (afi.sampRateOut > 0) g_sample_hz = afi.sampRateOut;
                if (afi.nChans > 0 && afi.outputSamps > 0) {
                    int samples_per_ch = afi.outputSamps / afi.nChans;
                    output_pcm_chunk(samples_per_ch, afi.nChans);
                }
            } else {
                AACFlushCodec(g_aac);
            }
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
        if (total > 0 && (total > filled ? total - filled : 0) < 1600) break;
        (void)pct;
    }
}

static void render_player(void) {
    vmupro_display_clear(VMUPRO_COLOR_BLACK);
    vmupro_set_font(VMUPRO_FONT_SMALL);

    char hdr[32];
    if (g_track_cnt > 0 && g_track_idx >= 0) {
        if (g_folder_loop && g_cur_path[0]) {
            int fcnt = 0, fpos = 0;
            for (int i = 0; i < g_track_cnt; i++) if (in_same_folder(g_tracks[i], g_cur_path)) { fcnt++; if (i == g_track_idx) fpos = fcnt; }
            vmupro_snprintf(hdr, sizeof(hdr), "Fld %d/%d", fpos > 0 ? fpos : 1, fcnt > 0 ? fcnt : 1);
        } else vmupro_snprintf(hdr, sizeof(hdr), "Track %d/%d", g_track_idx + 1, g_track_cnt);
    } else if (g_track_cnt > 0) vmupro_snprintf(hdr, sizeof(hdr), "%d Audio", g_track_cnt);
    else vmupro_snprintf(hdr, sizeof(hdr), "No index");
    vmupro_draw_text(hdr, 8, 6, VMUPRO_COLOR_VMUGREEN, VMUPRO_COLOR_BLACK);

    uint64_t now_us = vmupro_get_time_us();
    if (g_vol_show_until_us != 0 && now_us < g_vol_show_until_us) {
        vmupro_snprintf(hdr, sizeof(hdr), "Vol:%d%%", g_vol_pct);
        vmupro_draw_text(hdr, 234 - (int)strlen(hdr) * 7, 6, VMUPRO_COLOR_YELLOW, VMUPRO_COLOR_BLACK);
    } else {
        get_clock_str(hdr, sizeof(hdr));
        vmupro_draw_text(hdr, 234 - (int)strlen(hdr) * 7, 6, VMUPRO_COLOR_WHITE, VMUPRO_COLOR_BLACK);
    }

    vmupro_draw_fill_rect(6, 26, 234, 72, VMUPRO_COLOR_NAVY);
    draw_box_outline(6, 26, 234, 72, VMUPRO_COLOR_BLUE);
    char line1[30], line2[30]; size_t nlen = strlen(g_cur_name), c1 = nlen > 28 ? 28 : nlen;
    memcpy(line1, g_cur_name, c1); line1[c1] = '\0';
    vmupro_draw_text(line1, 12, 34, VMUPRO_COLOR_WHITE, VMUPRO_COLOR_NAVY);
    if (nlen > 28) { size_t c2 = (nlen - 28 > 28) ? 28 : (nlen - 28); memcpy(line2, g_cur_name + 28, c2); line2[c2] = '\0'; vmupro_draw_text(line2, 12, 52, VMUPRO_COLOR_WHITE, VMUPRO_COLOR_NAVY); }

    const char *st_str = !g_fp ? "NO TRACK" : (g_paused ? "PAUSED" : (g_playing ? "PLAYING" : "STOPPED"));
    vmupro_color_t st_col = g_playing && !g_paused ? VMUPRO_COLOR_VMUGREEN : (g_paused ? VMUPRO_COLOR_YELLOW : VMUPRO_COLOR_GREY);
    uint32_t rem_sec = 0; int fill_w = 0;
    if (g_fp) {
        if (g_fmt == FMT_MP3) {
            uint32_t avg = (g_frame_cnt > 0) ? (uint32_t)__udivdi3(g_bitrate_sum, g_frame_cnt) : (uint32_t)g_bitrate;
            if (avg == 0) avg = 128;
            long cur = g_file_pos - (g_in_len - g_in_pos); if (cur < g_audio_start) cur = g_audio_start;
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
    char info_str[40];
    vmupro_snprintf(info_str, sizeof(info_str), "%s -%02u:%02u", st_str, (unsigned)(rem_sec / 60U), (unsigned)(rem_sec % 60U));
    vmupro_draw_text(info_str, 10, 84, st_col, VMUPRO_COLOR_BLACK);
    if (g_fp) {
        const char *fn = (g_fmt == FMT_FLAC) ? "FLAC" : (g_fmt == FMT_WAV) ? "WAV" : (g_fmt == FMT_M4A) ? "M4A" : "MP3";
        vmupro_snprintf(info_str, sizeof(info_str), "%dHz %s", g_sample_hz, fn);
        vmupro_draw_text(info_str, 134, 84, VMUPRO_COLOR_GREY, VMUPRO_COLOR_BLACK);
    }

    draw_box_outline(10, 104, 230, 114, VMUPRO_COLOR_GREY);
    if (fill_w > 218) fill_w = 218;
    if (fill_w > 0) vmupro_draw_fill_rect(11, 105, 11 + fill_w, 113, VMUPRO_COLOR_VMUGREEN);

    const char *p0[8] = { "<<10s", (g_playing && !g_paused) ? "Pause" : "Play", "10s>>", "Sub >", "|<Prv", "", "Nxt>|", "Exit" };
    const char *p1[8] = { "Vol-", "Vol+", "Loop", "<Main", "Shuf", "", "Foldr", "Exit" };
    for (int i = 0; i < 8; i++) {
        int col = i % 4, row = i / 4, x1 = 6 + col * 58, y1 = 128 + row * 40, x2 = x1 + 54, y2 = y1 + 34;
        const char *lbl = (g_page == 0) ? p0[i] : p1[i];
        if (!lbl[0]) continue;
        bool sel = (i == g_sel);
        vmupro_color_t bg = VMUPRO_COLOR_NAVY, fg = VMUPRO_COLOR_WHITE;
        if (g_page == 1 && i == P1_LOOP) { bg = g_loop ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_loop) fg = VMUPRO_COLOR_BLACK; }
        else if (g_page == 1 && i == P1_SHUFFLE) { bg = g_shuffle ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_shuffle) fg = VMUPRO_COLOR_BLACK; }
        else if (g_page == 1 && i == P1_FOLDER) { bg = g_folder_loop ? VMUPRO_COLOR_ORANGE : VMUPRO_COLOR_BLUE; if (g_folder_loop) fg = VMUPRO_COLOR_BLACK; }
        else if (sel) bg = VMUPRO_COLOR_BLUE;
        vmupro_draw_fill_rect(x1, y1, x2, y2, bg);
        draw_box_outline(x1, y1, x2, y2, sel ? VMUPRO_COLOR_YELLOW : VMUPRO_COLOR_GREY);
        int lx = x1 + (54 - (int)strlen(lbl) * 7) / 2;
        vmupro_draw_text(lbl, lx < x1 + 2 ? x1 + 2 : lx, y1 + 11, fg, bg);
    }

    vmupro_draw_text("A:OK B:Files Mode+B:Play", 10, 220, VMUPRO_COLOR_GREY, VMUPRO_COLOR_BLACK);
    vmupro_push_double_buffer_frame();
    g_ui_dirty = false;
    g_last_ui_us = now_us;
}

static void move_sel(int dcol, int drow) {
    int col = g_sel % 4, row = g_sel / 4;
    if (dcol != 0) {
        col = (col + dcol + 4) % 4;
        if (row == 1 && col == 1) col = (col + dcol + 4) % 4;
    }
    if (drow != 0) {
        row = (row + 1) % 2;
        if (row == 1 && col == 1) col = 0;
    }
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
        else if (g_sel == P0_NEXT) step_track(1);
        else if (g_sel == P0_EXIT) g_running = false;
    } else {
        if (g_sel == P1_VOLDN) { change_volume(-10); return; }
        else if (g_sel == P1_VOLUP) { change_volume(10); return; }
        else if (g_sel == P1_LOOP) { g_loop = !g_loop; }
        else if (g_sel == P1_MAIN) { g_page = 0; g_sel = P0_SUB; }
        else if (g_sel == P1_SHUFFLE) { g_shuffle = !g_shuffle; reset_shuffle_bag(); }
        else if (g_sel == P1_FOLDER) { g_folder_loop = !g_folder_loop; reset_shuffle_bag(); }
        else if (g_sel == P1_EXIT) { g_running = false; }
    }
    g_ui_dirty = true;
}

static void parse_index_file(const char *ppath) {
    size_t sz = vmupro_get_file_size(ppath);
    if (sz == (size_t)-1 || sz == 0) return;
    if (sz > 32768) sz = 32768;
    FILE *f = fopen(ppath, "rb");
    if (!f) return;
    char *buf = (char *)malloc(sz + 1);
    if (buf) {
        size_t n = fread(buf, 1, sz, f); buf[n] = '\0';
        const char *p = buf; char norm[PATH_MAX_LEN];
        while (*p && g_track_cnt < MAX_TRACKS) {
            const char *nl = p;
            while (*nl && *nl != '\n' && *nl != '\r') nl++;
            size_t ll = (size_t)(nl - p);
            if (ll > 0 && ll < PATH_MAX_LEN && detect_format(p, ll) != FMT_NONE) {
                char tmp[PATH_MAX_LEN]; memcpy(tmp, p, ll); tmp[ll] = '\0';
                normalize_path(tmp, norm, sizeof(norm));
                bool dup = false;
                for (int k = 0; k < g_track_cnt; k++) if (my_strcasecmp(g_tracks[k], norm) == 0) { dup = true; break; }
                if (!dup) { memcpy(g_tracks[g_track_cnt], norm, strlen(norm) + 1); g_track_cnt++; }
            }
            p = *nl ? nl + 1 : nl;
            while (*p == '\n' || *p == '\r') p++;
        }
        free(buf);
    }
    fclose(f);
}

static void load_playlist_from_index(void) {
    if (!g_tracks) return;
    g_track_cnt = 0; char ppath[128];
    for (int pg = 1; pg <= 32 && g_track_cnt < MAX_TRACKS; pg++) {
        if (pg == 1) vmupro_snprintf(ppath, sizeof(ppath), "%s/wifi_files.txt", INDEX_DIR);
        else vmupro_snprintf(ppath, sizeof(ppath), "%s/wifi_files_%d.txt", INDEX_DIR, pg);
        if (vmupro_get_file_size(ppath) == (size_t)-1) { if (pg == 1) continue; else break; }
        parse_index_file(ppath);
    }
    if (g_track_cnt == 0) parse_index_file("/sdcard/wifi_files.txt");
    if (g_track_cnt == 0) parse_index_file("/sdcard/mp3/playlist.txt");
    reset_shuffle_bag();
}

static void sync_track_idx(const char *path) {
    char norm[PATH_MAX_LEN]; normalize_path(path, norm, sizeof(norm));
    g_track_idx = -1;
    for (int i = 0; i < g_track_cnt; i++) {
        if (my_strcasecmp(g_tracks[i], norm) == 0) { g_track_idx = i; g_shuf_played[i] = 1; return; }
    }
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

void app_main(void) {
    g_in_buf = (uint8_t *)malloc(IN_BUF_SIZE);
    g_pcm_frame = (int16_t *)malloc(4096 * sizeof(int16_t));
    g_mono_buf = (int16_t *)malloc(2048 * sizeof(int16_t));
    g_resamp_buf = (int16_t *)malloc(4096 * sizeof(int16_t));
    g_tracks = (char (*)[PATH_MAX_LEN])malloc((size_t)MAX_TRACKS * PATH_MAX_LEN);
    if (!g_in_buf || !g_pcm_frame || !g_mono_buf || !g_resamp_buf || !g_tracks) return;

    sync_net_clock_once();
    load_playlist_from_index();
    vmupro_audio_start_listen_mode();
    vmupro_start_double_buffer_renderer();

    char initial_pick[PATH_MAX_LEN];
    if (browse_for_audio(initial_pick)) open_track(initial_pick);

    while (g_running) {
        vmupro_btn_read();
        if (vmupro_btn_pressed(Btn_Power)) {
            toggle_sleep();
        } else {
            bool mode_held = vmupro_btn_held(Btn_Mode);
            if (vmupro_btn_pressed(Btn_Mode)) {
                uint64_t now = vmupro_get_time_us();
                if (g_last_mode_us != 0 && ((now - g_last_mode_us) >> 10) <= 600 && !g_mode_combo_used) {
                    g_last_mode_us = 0; step_track(1);
                } else { g_last_mode_us = now; g_mode_combo_used = false; }
            }
            if (mode_held) {
                if (vmupro_btn_pressed(DPad_Up))   { change_volume(10); g_mode_combo_used = true; g_last_mode_us = 0; }
                if (vmupro_btn_pressed(DPad_Down)) { change_volume(-10); g_mode_combo_used = true; g_last_mode_us = 0; }
                if (vmupro_btn_pressed(Btn_B))     { toggle_play_pause(); g_mode_combo_used = true; g_last_mode_us = 0; }
            } else if (!g_sleeping) {
                if (vmupro_btn_pressed(DPad_Left))  move_sel(-1, 0);
                if (vmupro_btn_pressed(DPad_Right)) move_sel(1, 0);
                if (vmupro_btn_pressed(DPad_Up))    move_sel(0, -1);
                if (vmupro_btn_pressed(DPad_Down))  move_sel(0, 1);
                if (vmupro_btn_pressed(Btn_A))      activate_selection();
                if (vmupro_btn_pressed(Btn_B)) { char pk[PATH_MAX_LEN]; if (browse_for_audio(pk)) open_track(pk); }
            }
        }

        pump_audio();

        if (g_sleeping) {
            uint64_t now = vmupro_get_time_us();
            if (((now - g_last_sleep_chk_us) >> 10) >= 250) {
                if (vmupro_get_global_brightness() != 0) vmupro_set_global_brightness(0);
                g_last_sleep_chk_us = now;
            }
        } else {
            uint64_t now = vmupro_get_time_us();
            if (g_ui_dirty || ((now - g_last_ui_us) >> 10) >= 83) render_player();
        }
        vmupro_sleep_ms(8);
    }

    close_track();
    if (g_sleeping) vmupro_set_global_brightness(g_saved_bright);
    vmupro_stop_double_buffer_renderer();
    vmupro_audio_exit_listen_mode();
    free(g_in_buf); free(g_pcm_frame); free(g_mono_buf); free(g_resamp_buf); free(g_tracks);
}
/* END OF MAIN.C */
