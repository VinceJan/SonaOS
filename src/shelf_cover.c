#include "shelf_cover.h"
#include "shelf_embedded.h"
#include "shelf_image.h"

#include "libs/lodepng/lodepng.h"
#include "libs/tjpgd/tjpgd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define COVER_MAX_SOURCE_BYTES (8u * 1024u * 1024u)
#define COVER_MAX_JPEG_PIXELS  1500000u
#define COVER_MAX_PNG_PIXELS   2500000u
#define COVER_MAX_BMP_PIXELS   2500000u
#define COVER_MAX_DIM          16384

static uint16_t rd16le(const uint8_t * p) { return (uint16_t) (p[0] | (p[1] << 8)); }
static uint32_t rd32le(const uint8_t * p)
{
    return (uint32_t) p[0] | ((uint32_t) p[1] << 8) |
           ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}
static uint32_t rd32be(const uint8_t * p)
{
    return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) |
           ((uint32_t) p[2] << 8) | p[3];
}

static bool read_file_bytes(const char * path, uint8_t ** data, size_t * size)
{
    *data = NULL;
    *size = 0;
    FILE * f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    long len = ftell(f);
    if (len <= 0 || (unsigned long) len > COVER_MAX_SOURCE_BYTES) {
        fclose(f);
        return false;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return false;
    }
    uint8_t * buf = (uint8_t *) malloc((size_t) len);
    if (!buf) {
        fclose(f);
        return false;
    }
    if (fread(buf, 1, (size_t) len, f) != (size_t) len) {
        free(buf);
        fclose(f);
        return false;
    }
    fclose(f);
    *data = buf;
    *size = (size_t) len;
    return true;
}

static bool bytes_are_jpeg(const uint8_t * data, size_t size)
{
    return data && size >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF;
}

static bool bytes_are_png(const uint8_t * data, size_t size)
{
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    return data && size >= 24 && memcmp(data, sig, 8) == 0;
}

static bool bytes_are_bmp(const uint8_t * data, size_t size)
{
    return data && size >= 54 && data[0] == 'B' && data[1] == 'M';
}

bool shelf_cover_find_sidecar(const char * track_path, char * out_path, size_t out_sz)
{
    if (!out_path || out_sz == 0) return false;
    out_path[0] = '\0';
    if (!track_path || !track_path[0]) return false;

    const char * slash = strrchr(track_path, '/');
    const char * dot = strrchr(track_path, '.');

    /* 1. Same-name sidecar next to the audio file (e.g. Song.jpg for Song.flac). */
    if (dot && (!slash || dot > slash + 1)) {
        size_t stem_len = (size_t) (dot - track_path);
        if (stem_len > 0 && stem_len < 960) {
            static const char * const side_exts[] = {
                ".jpg", ".jpeg", ".png", ".bmp",
                ".JPG", ".JPEG", ".PNG", ".BMP",
            };
            for (size_t i = 0; i < sizeof(side_exts) / sizeof(side_exts[0]); i++) {
                char full[1024];
                int n = snprintf(full, sizeof(full), "%.*s%s",
                                 (int) stem_len, track_path, side_exts[i]);
                if (n <= 0 || (size_t) n >= sizeof(full)) continue;
                if (access(full, R_OK) == 0) {
                    if ((size_t) n >= out_sz) return false;
                    memcpy(out_path, full, (size_t) n + 1);
                    return true;
                }
            }
        }
    }

    /* 2. Folder-level cover images in the track's directory. */
    char dir[960];
    if (slash) {
        if (slash == track_path) {
            dir[0] = '/';
            dir[1] = '\0';
        } else {
            size_t n = (size_t) (slash - track_path);
            if (n >= sizeof(dir)) return false;
            memcpy(dir, track_path, n);
            dir[n] = '\0';
        }
    } else {
        dir[0] = '.';
        dir[1] = '\0';
    }

    static const char * const names[] = {
        "cover.jpg", "cover.jpeg", "cover.png", "cover.bmp",
        "folder.jpg", "folder.jpeg", "folder.png", "folder.bmp",
        "album.jpg", "album.jpeg", "album.png", "album.bmp",
        "front.jpg", "front.jpeg", "front.png", "front.bmp",
        "Cover.jpg", "Cover.png", "Folder.jpg", "Folder.png",
    };
    const char * sep = (dir[0] == '/' && dir[1] == '\0') ? "" : "/";
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        char full[1024];
        int n = snprintf(full, sizeof(full), "%s%s%s", dir, sep, names[i]);
        if (n <= 0 || (size_t) n >= sizeof(full)) continue;
        if (access(full, R_OK) == 0) {
            if ((size_t) n >= out_sz) return false;
            memcpy(out_path, full, (size_t) n + 1);
            return true;
        }
    }
    return false;
}

bool shelf_cover_load_source(const char * track_path, uint8_t ** data, size_t * size,
                             bool * is_jpeg)
{
    if (data) *data = NULL;
    if (size) *size = 0;
    if (is_jpeg) *is_jpeg = false;
    if (!track_path || !track_path[0] || !data || !size) return false;

    shelf_embedded_t emb;
    if (shelf_embedded_read(track_path, SHELF_EMBED_COVER, &emb)) {
        if (emb.cover && emb.cover_size >= 4 && emb.cover_size <= COVER_MAX_SOURCE_BYTES) {
            uint8_t * copy = (uint8_t *) malloc(emb.cover_size);
            if (copy) {
                memcpy(copy, emb.cover, emb.cover_size);
                *data = copy;
                *size = emb.cover_size;
                if (is_jpeg) *is_jpeg = bytes_are_jpeg(copy, emb.cover_size);
                shelf_embedded_free(&emb);
                return true;
            }
        }
        shelf_embedded_free(&emb);
    }

    char found[1024];
    if (!shelf_cover_find_sidecar(track_path, found, sizeof(found))) return false;
    if (!read_file_bytes(found, data, size)) return false;
    if (is_jpeg) *is_jpeg = bytes_are_jpeg(*data, *size);
    return true;
}

bool shelf_cover_is_jpeg_file(const char * path)
{
    if (!path || !path[0]) return false;
    FILE * f = fopen(path, "rb");
    if (!f) return false;
    uint8_t head[3] = {0};
    size_t n = fread(head, 1, sizeof(head), f);
    fclose(f);
    return n == 3 && bytes_are_jpeg(head, 3);
}

/* ------------------------------------------- resampling & 4x4 Bayer dither */

static inline uint16_t rgb888_to_rgb565_dither(unsigned r8, unsigned g8, unsigned b8,
                                               int x, int y)
{
    static const uint8_t bayer4x4[4][4] = {
        {  0,  8,  2, 10 },
        { 12,  4, 14,  6 },
        {  3, 11,  1,  9 },
        { 15,  7, 13,  5 }
    };
    unsigned d = bayer4x4[y & 3][x & 3];
    unsigned r = r8 + (d >> 1);
    unsigned g = g8 + (d >> 2);
    unsigned b = b8 + (d >> 1);
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return (uint16_t) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static inline void fetch_rgb_comp(const uint8_t * src, int sw, int comp,
                                  int x, int y,
                                  unsigned * out_r, unsigned * out_g, unsigned * out_b)
{
    const uint8_t * p = src + ((size_t) y * (size_t) sw + (size_t) x) * (size_t) comp;
    unsigned r = p[0], g = p[1], b = p[2];
    if (comp == 4) {
        /* Composite transparent PNG pixels onto Warm Stone #EAE7E1. */
        unsigned a = p[3];
        r = (r * a + 234u * (255u - a)) / 255u;
        g = (g * a + 231u * (255u - a)) / 255u;
        b = (b * a + 225u * (255u - a)) / 255u;
    }
    *out_r = r;
    *out_g = g;
    *out_b = b;
}

/* Aspect-fill center-crop and resample RGB888/RGBA8888 into caller-provided
 * dst_w x dst_h RGB565 buffer using fixed-point bilinear (< 2x downscale) or
 * anti-aliased box averaging (>= 2x downscale) with 4x4 Bayer dithering. */
static void resample_cover_into(const uint8_t * src, int sw, int sh, int comp,
                                int dst_w, int dst_h, uint16_t * out)
{
    int crop_w, crop_h, crop_x, crop_y;
    if ((int64_t) sw * dst_h >= (int64_t) sh * dst_w) {
        crop_h = sh;
        crop_w = (int) ((int64_t) sh * dst_w / dst_h);
        if (crop_w < 1) crop_w = 1;
        if (crop_w > sw) crop_w = sw;
        crop_x = (sw - crop_w) / 2;
        crop_y = 0;
    } else {
        crop_w = sw;
        crop_h = (int) ((int64_t) sw * dst_h / dst_w);
        if (crop_h < 1) crop_h = 1;
        if (crop_h > sh) crop_h = sh;
        crop_x = 0;
        crop_y = (sh - crop_h) / 2;
    }

    if (crop_w < dst_w * 2 || crop_h < dst_h * 2) {
        int64_t max_px = (int64_t) (crop_w - 1) * 256;
        int64_t max_py = (int64_t) (crop_h - 1) * 256;
        for (int y = 0; y < dst_h; y++) {
            int64_t py = (((int64_t) (2 * y + 1) * crop_h * 256) / (2 * dst_h)) - 128;
            if (py < 0) py = 0;
            else if (py > max_py) py = max_py;
            int iy0 = crop_y + (int) (py >> 8);
            unsigned fy = (unsigned) (py & 255);
            int iy1 = (iy0 + 1 < crop_y + crop_h) ? (iy0 + 1) : iy0;
            unsigned iy_inv = 256u - fy;

            uint16_t * dst_row = out + (size_t) y * (size_t) dst_w;
            for (int x = 0; x < dst_w; x++) {
                int64_t px = (((int64_t) (2 * x + 1) * crop_w * 256) / (2 * dst_w)) - 128;
                if (px < 0) px = 0;
                else if (px > max_px) px = max_px;
                int ix0 = crop_x + (int) (px >> 8);
                unsigned fx = (unsigned) (px & 255);
                int ix1 = (ix0 + 1 < crop_x + crop_w) ? (ix0 + 1) : ix0;
                unsigned ix_inv = 256u - fx;

                unsigned r00, g00, b00, r10, g10, b10;
                unsigned r01, g01, b01, r11, g11, b11;
                fetch_rgb_comp(src, sw, comp, ix0, iy0, &r00, &g00, &b00);
                fetch_rgb_comp(src, sw, comp, ix1, iy0, &r10, &g10, &b10);
                fetch_rgb_comp(src, sw, comp, ix0, iy1, &r01, &g01, &b01);
                fetch_rgb_comp(src, sw, comp, ix1, iy1, &r11, &g11, &b11);

                unsigned w00 = ix_inv * iy_inv;
                unsigned w10 = fx * iy_inv;
                unsigned w01 = ix_inv * fy;
                unsigned w11 = fx * fy;

                unsigned r8 = (r00 * w00 + r10 * w10 + r01 * w01 + r11 * w11 + 32768u) >> 16;
                unsigned g8 = (g00 * w00 + g10 * w10 + g01 * w01 + g11 * w11 + 32768u) >> 16;
                unsigned b8 = (b00 * w00 + b10 * w10 + b01 * w01 + b11 * w11 + 32768u) >> 16;
                dst_row[x] = rgb888_to_rgb565_dither(r8, g8, b8, x, y);
            }
        }
        return;
    }

    int step_x = (crop_w / dst_w) / 6;
    int step_y = (crop_h / dst_h) / 6;
    if (step_x < 1) step_x = 1;
    if (step_y < 1) step_y = 1;

    for (int y = 0; y < dst_h; y++) {
        int oy0 = crop_y + (int) ((int64_t) y * crop_h / dst_h);
        int oy1 = crop_y + (int) ((int64_t) (y + 1) * crop_h / dst_h);
        if (oy1 <= oy0) oy1 = oy0 + 1;
        if (oy1 > crop_y + crop_h) oy1 = crop_y + crop_h;
        uint16_t * dst_row = out + (size_t) y * (size_t) dst_w;
        for (int x = 0; x < dst_w; x++) {
            int ox0 = crop_x + (int) ((int64_t) x * crop_w / dst_w);
            int ox1 = crop_x + (int) ((int64_t) (x + 1) * crop_w / dst_w);
            if (ox1 <= ox0) ox1 = ox0 + 1;
            if (ox1 > crop_x + crop_w) ox1 = crop_x + crop_w;
            unsigned sum_r = 0, sum_g = 0, sum_b = 0, n = 0;
            for (int oy = oy0; oy < oy1; oy += step_y) {
                for (int ox = ox0; ox < ox1; ox += step_x) {
                    unsigned r, g, b;
                    fetch_rgb_comp(src, sw, comp, ox, oy, &r, &g, &b);
                    sum_r += r;
                    sum_g += g;
                    sum_b += b;
                    n++;
                }
            }
            if (n == 0) n = 1;
            dst_row[x] = rgb888_to_rgb565_dither(sum_r / n, sum_g / n, sum_b / n, x, y);
        }
    }
}

/* ------------------------------------------- memory JPEG / PNG / BMP decode */

typedef struct {
    const uint8_t * data;
    size_t size;
    size_t pos;
    uint8_t * out;
    int w;
    int h;
} jpg_mem_ctx_t;

static size_t jpg_mem_in(JDEC * jd, uint8_t * buf, size_t n)
{
    jpg_mem_ctx_t * ctx = (jpg_mem_ctx_t *) jd->device;
    if (!ctx) return 0;
    if (ctx->pos >= ctx->size) return 0;
    if (n > ctx->size - ctx->pos) n = ctx->size - ctx->pos;
    if (buf) memcpy(buf, ctx->data + ctx->pos, n);
    ctx->pos += n;
    return n;
}

static int jpg_mem_out(JDEC * jd, void * bitmap, JRECT * rect)
{
    jpg_mem_ctx_t * ctx = (jpg_mem_ctx_t *) jd->device;
    if (!ctx || !ctx->out || !bitmap) return 0;
    int x0 = rect->left;
    int y0 = rect->top;
    int rw = (int) rect->right - x0 + 1;
    int rh = (int) rect->bottom - y0 + 1;
    if (rw <= 0 || rh <= 0 || x0 < 0 || y0 < 0 ||
        x0 + rw > ctx->w || y0 + rh > ctx->h)
        return 1;
    const uint8_t * src = (const uint8_t *) bitmap;
    for (int y = 0; y < rh; y++) {
        uint8_t * dst = ctx->out + ((size_t) (y0 + y) * (size_t) ctx->w + (size_t) x0) * 3;
        const uint8_t * row = src + (size_t) y * (size_t) rw * 3;
        for (int x = 0; x < rw; x++) {
            /* TJpgDec emits B,G,R bytes; normalize to R,G,B. */
            dst[0] = row[2];
            dst[1] = row[1];
            dst[2] = row[0];
            dst += 3;
            row += 3;
        }
    }
    return 1;
}

static bool decode_jpeg_mem_rgb(const uint8_t * data, size_t size, int dst_w, int dst_h,
                                uint8_t ** out_rgb, int * out_w, int * out_h)
{
    *out_rgb = NULL;
    *out_w = *out_h = 0;

    jpg_mem_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.data = data;
    ctx.size = size;
    const size_t pool_size = 16384;
    void * pool = malloc(pool_size);
    if (!pool) return false;

    JDEC jd;
    JRESULT rc = jd_prepare(&jd, jpg_mem_in, pool, pool_size, &ctx);
    if (rc != JDR_OK || jd.width == 0 || jd.height == 0) {
        free(pool);
        return false;
    }

    int dec_w = dst_w;
    int dec_h = dst_h;
    if ((int64_t) jd.width * dst_h > (int64_t) jd.height * dst_w) {
        int need_w = (int) ((int64_t) jd.width * dst_h / jd.height);
        if (need_w > dec_w) dec_w = need_w;
    } else {
        int need_h = (int) ((int64_t) jd.height * dst_w / jd.width);
        if (need_h > dec_h) dec_h = need_h;
    }
    if (dec_w > 1024) dec_w = 1024;
    if (dec_h > 1024) dec_h = 1024;

    unsigned limit = (unsigned) (dec_w > dec_h ? dec_w : dec_h);
    if (limit < 64u) limit = 64u;
    limit *= 2u;

    uint8_t scale = 0;
    while (JD_USE_SCALE && scale < 3 &&
           (jd.width > (limit << scale) || jd.height > (limit << scale)))
        scale++;
    unsigned factor = 1u << scale;
    int sw = (int) ((jd.width + factor - 1u) >> scale);
    int sh = (int) ((jd.height + factor - 1u) >> scale);
    while (JD_USE_SCALE && scale < 3 &&
           (uint64_t) sw * (uint64_t) sh > COVER_MAX_JPEG_PIXELS) {
        scale++;
        factor = 1u << scale;
        sw = (int) ((jd.width + factor - 1u) >> scale);
        sh = (int) ((jd.height + factor - 1u) >> scale);
    }
    if (sw <= 0 || sh <= 0 || sw > 2048 || sh > 2048 ||
        (uint64_t) sw * (uint64_t) sh > COVER_MAX_JPEG_PIXELS) {
        free(pool);
        return false;
    }

    uint8_t * rgb = (uint8_t *) malloc((size_t) sw * (size_t) sh * 3);
    if (!rgb) {
        free(pool);
        return false;
    }
    ctx.out = rgb;
    ctx.w = sw;
    ctx.h = sh;
    rc = jd_decomp(&jd, jpg_mem_out, scale);
    free(pool);
    if (rc != JDR_OK) {
        free(rgb);
        return false;
    }
    *out_rgb = rgb;
    *out_w = sw;
    *out_h = sh;
    return true;
}

static bool decode_png_mem_rgb(const uint8_t * data, size_t size,
                               uint8_t ** out_rgb, int * out_w, int * out_h, int * out_comp,
                               lv_draw_buf_t ** out_buf)
{
    *out_rgb = NULL;
    *out_buf = NULL;
    *out_w = *out_h = *out_comp = 0;
    if (!bytes_are_png(data, size)) return false;

    uint32_t iw = rd32be(data + 16);
    uint32_t ih = rd32be(data + 20);
    if (iw == 0 || ih == 0 || iw > COVER_MAX_DIM || ih > COVER_MAX_DIM) return false;
    uint64_t px = (uint64_t) iw * (uint64_t) ih;
    if (px > COVER_MAX_PNG_PIXELS) return false;

    unsigned w = 0, h = 0;
    unsigned char * raw = NULL;
    unsigned err;
    int comp;
    if (px <= 1000000u) {
        err = lodepng_decode32(&raw, &w, &h, data, size);
        comp = 4;
    } else {
        err = lodepng_decode24(&raw, &w, &h, data, size);
        comp = 3;
    }
    lv_draw_buf_t * buf = (lv_draw_buf_t *) raw;
    if (err != 0 || !buf || !buf->data || w == 0 || h == 0) {
        if (buf) lv_draw_buf_destroy(buf);
        return false;
    }
    *out_buf = buf;
    *out_rgb = buf->data;
    *out_w = (int) w;
    *out_h = (int) h;
    *out_comp = comp;
    return true;
}

static bool decode_bmp_mem_rgb(const uint8_t * data, size_t size,
                               uint8_t ** out_rgb, int * out_w, int * out_h)
{
    *out_rgb = NULL;
    *out_w = *out_h = 0;
    if (!bytes_are_bmp(data, size)) return false;

    uint32_t off = rd32le(data + 10);
    uint32_t dib = rd32le(data + 14);
    if (dib < 40) return false;
    int32_t w = (int32_t) rd32le(data + 18);
    int32_t ht = (int32_t) rd32le(data + 22);
    uint16_t bpp = rd16le(data + 28);
    uint32_t comp = rd32le(data + 30);
    bool top_down = ht < 0;
    if (w < 0) w = -w;
    if (ht < 0) ht = -ht;
    if (w <= 0 || ht <= 0 || w > COVER_MAX_DIM || ht > COVER_MAX_DIM ||
        comp != 0 || (bpp != 24 && bpp != 32) ||
        (uint64_t) w * (uint64_t) ht > COVER_MAX_BMP_PIXELS)
        return false;

    size_t bytes_pp = bpp / 8u;
    size_t row_stride = (((size_t) w * bytes_pp + 3u) / 4u) * 4u;
    if (off > size || (size_t) ht > (size - off) / row_stride) return false;

    uint8_t * rgb = (uint8_t *) malloc((size_t) w * (size_t) ht * 3);
    if (!rgb) return false;

    for (int y = 0; y < ht; y++) {
        int dst_y = top_down ? y : (ht - 1 - y);
        const uint8_t * src_row = data + off + (size_t) y * row_stride;
        uint8_t * dst = rgb + (size_t) dst_y * (size_t) w * 3;
        for (int x = 0; x < w; x++) {
            const uint8_t * p = src_row + (size_t) x * bytes_pp;
            dst[0] = p[2];
            dst[1] = p[1];
            dst[2] = p[0];
            dst += 3;
        }
    }
    *out_rgb = rgb;
    *out_w = w;
    *out_h = ht;
    return true;
}

static uint16_t * decode_mem_cover_rgb565(const uint8_t * data, size_t size,
                                          int dst_w, int dst_h)
{
    if (!data || size < 4) return NULL;
    uint8_t * rgb = NULL;
    lv_draw_buf_t * png_buf = NULL;
    int sw = 0, sh = 0, comp = 3;
    bool ok = false;

    if (bytes_are_jpeg(data, size)) {
        ok = decode_jpeg_mem_rgb(data, size, dst_w, dst_h, &rgb, &sw, &sh);
        comp = 3;
    } else if (bytes_are_png(data, size)) {
        ok = decode_png_mem_rgb(data, size, &rgb, &sw, &sh, &comp, &png_buf);
    } else if (bytes_are_bmp(data, size)) {
        ok = decode_bmp_mem_rgb(data, size, &rgb, &sw, &sh);
        comp = 3;
    }
    if (!ok || !rgb || sw <= 0 || sh <= 0) {
        if (png_buf) lv_draw_buf_destroy(png_buf);
        else free(rgb);
        return NULL;
    }

    uint16_t * out = (uint16_t *) malloc((size_t) dst_w * (size_t) dst_h * sizeof(uint16_t));
    if (out) resample_cover_into(rgb, sw, sh, comp, dst_w, dst_h, out);

    if (png_buf) lv_draw_buf_destroy(png_buf);
    else free(rgb);
    return out;
}

bool shelf_cover_decode_jpeg_mem(const uint8_t * data, size_t size, int side,
                                 uint16_t * out)
{
    if (!data || size < 4 || !out || side <= 0 || side > 512) return false;
    uint8_t * rgb = NULL;
    int sw = 0, sh = 0;
    if (!decode_jpeg_mem_rgb(data, size, side, side, &rgb, &sw, &sh))
        return false;
    resample_cover_into(rgb, sw, sh, 3, side, side, out);
    free(rgb);
    return true;
}

bool shelf_cover_decode_jpeg_file(const char * path, int side, uint16_t * out)
{
    uint8_t * data = NULL;
    size_t size = 0;
    if (!read_file_bytes(path, &data, &size)) return false;
    bool ok = shelf_cover_decode_jpeg_mem(data, size, side, out);
    free(data);
    return ok;
}

bool shelf_cover_decode_track_rgb565(const char * track_path, int dst_w, int dst_h,
                                     uint16_t ** out_px, int * out_w, int * out_h)
{
    if (out_px) *out_px = NULL;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!track_path || !track_path[0] || !out_px ||
        dst_w <= 0 || dst_h <= 0 || dst_w > 1024 || dst_h > 1024)
        return false;

    /* 1. Try embedded tag cover art directly in memory (zero /tmp disk write). */
    shelf_embedded_t emb;
    if (shelf_embedded_read(track_path, SHELF_EMBED_COVER, &emb)) {
        uint16_t * px = NULL;
        if (emb.cover && emb.cover_size >= 4 && emb.cover_size <= COVER_MAX_SOURCE_BYTES)
            px = decode_mem_cover_rgb565(emb.cover, emb.cover_size, dst_w, dst_h);
        shelf_embedded_free(&emb);
        if (px) {
            *out_px = px;
            if (out_w) *out_w = dst_w;
            if (out_h) *out_h = dst_h;
            return true;
        }
    }

    /* 2. Fall back to sidecar image via shelf_image_decode_cover() (EXIF +
     *    streaming JPEG/PNG/BMP + bilinear/box + 4x4 Bayer dithering). */
    char sidecar[1024];
    if (!shelf_cover_find_sidecar(track_path, sidecar, sizeof(sidecar)))
        return false;
    return shelf_image_decode_cover(sidecar, dst_w, dst_h, out_px, out_w, out_h);
}

static inline void rgb565_unpack8(uint16_t px, unsigned * r, unsigned * g, unsigned * b)
{
    unsigned r5 = (px >> 11) & 31u;
    unsigned g6 = (px >> 5) & 63u;
    unsigned b5 = px & 31u;
    *r = (r5 << 3) | (r5 >> 2);
    *g = (g6 << 2) | (g6 >> 4);
    *b = (b5 << 3) | (b5 >> 2);
}

uint16_t * shelf_cover_downsample_rgb565(const uint16_t * src, int src_w, int src_h,
                                         int dst_w, int dst_h)
{
    if (!src || src_w <= 0 || src_h <= 0 ||
        dst_w <= 0 || dst_h <= 0 || dst_w > 1024 || dst_h > 1024)
        return NULL;

    uint16_t * out = (uint16_t *) malloc((size_t) dst_w * (size_t) dst_h * sizeof(uint16_t));
    if (!out) return NULL;

    if (src_w == dst_w && src_h == dst_h) {
        memcpy(out, src, (size_t) dst_w * (size_t) dst_h * sizeof(uint16_t));
        return out;
    }

    if (src_w < dst_w * 2 || src_h < dst_h * 2) {
        int64_t max_px = (int64_t) (src_w - 1) * 256;
        int64_t max_py = (int64_t) (src_h - 1) * 256;
        for (int y = 0; y < dst_h; y++) {
            int64_t py = (((int64_t) (2 * y + 1) * src_h * 256) / (2 * dst_h)) - 128;
            if (py < 0) py = 0;
            else if (py > max_py) py = max_py;
            int iy0 = (int) (py >> 8);
            unsigned fy = (unsigned) (py & 255);
            int iy1 = (iy0 + 1 < src_h) ? (iy0 + 1) : iy0;
            unsigned iy_inv = 256u - fy;

            const uint16_t * srow0 = src + (size_t) iy0 * (size_t) src_w;
            const uint16_t * srow1 = src + (size_t) iy1 * (size_t) src_w;
            uint16_t * drow = out + (size_t) y * (size_t) dst_w;
            for (int x = 0; x < dst_w; x++) {
                int64_t px = (((int64_t) (2 * x + 1) * src_w * 256) / (2 * dst_w)) - 128;
                if (px < 0) px = 0;
                else if (px > max_px) px = max_px;
                int ix0 = (int) (px >> 8);
                unsigned fx = (unsigned) (px & 255);
                int ix1 = (ix0 + 1 < src_w) ? (ix0 + 1) : ix0;
                unsigned ix_inv = 256u - fx;

                unsigned r00, g00, b00, r10, g10, b10;
                unsigned r01, g01, b01, r11, g11, b11;
                rgb565_unpack8(srow0[ix0], &r00, &g00, &b00);
                rgb565_unpack8(srow0[ix1], &r10, &g10, &b10);
                rgb565_unpack8(srow1[ix0], &r01, &g01, &b01);
                rgb565_unpack8(srow1[ix1], &r11, &g11, &b11);

                unsigned w00 = ix_inv * iy_inv;
                unsigned w10 = fx * iy_inv;
                unsigned w01 = ix_inv * fy;
                unsigned w11 = fx * fy;

                unsigned r8 = (r00 * w00 + r10 * w10 + r01 * w01 + r11 * w11 + 32768u) >> 16;
                unsigned g8 = (g00 * w00 + g10 * w10 + g01 * w01 + g11 * w11 + 32768u) >> 16;
                unsigned b8 = (b00 * w00 + b10 * w10 + b01 * w01 + b11 * w11 + 32768u) >> 16;
                drow[x] = rgb888_to_rgb565_dither(r8, g8, b8, x, y);
            }
        }
        return out;
    }

    for (int y = 0; y < dst_h; y++) {
        int sy0 = (int) ((int64_t) y * src_h / dst_h);
        int sy1 = (int) ((int64_t) (y + 1) * src_h / dst_h);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > src_h) sy1 = src_h;
        uint16_t * drow = out + (size_t) y * (size_t) dst_w;
        for (int x = 0; x < dst_w; x++) {
            int sx0 = (int) ((int64_t) x * src_w / dst_w);
            int sx1 = (int) ((int64_t) (x + 1) * src_w / dst_w);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sx1 > src_w) sx1 = src_w;
            unsigned sum_r = 0, sum_g = 0, sum_b = 0, n = 0;
            for (int sy = sy0; sy < sy1; sy++) {
                const uint16_t * srow = src + (size_t) sy * (size_t) src_w;
                for (int sx = sx0; sx < sx1; sx++) {
                    unsigned r, g, b;
                    rgb565_unpack8(srow[sx], &r, &g, &b);
                    sum_r += r;
                    sum_g += g;
                    sum_b += b;
                    n++;
                }
            }
            if (n == 0) n = 1;
            drow[x] = rgb888_to_rgb565_dither(sum_r / n, sum_g / n, sum_b / n, x, y);
        }
    }
    return out;
}
