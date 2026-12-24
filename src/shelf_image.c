#define _GNU_SOURCE
#include "shelf_image.h"
#include "shelf.h"

#include "libs/lodepng/lodepng.h"
#include "libs/tjpgd/tjpgd.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define IMG_MAX_PNG_PIXELS  2500000u
#define IMG_MAX_BMP_PIXELS  2500000u
#define IMG_MAX_JPEG_PIXELS 1500000u
#define IMG_MAX_DIM         16384

static uint16_t rd16be(const uint8_t * p) { return (uint16_t) ((p[0] << 8) | p[1]); }
static uint32_t rd32be(const uint8_t * p)
{
    return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) |
           ((uint32_t) p[2] << 8) | p[3];
}
static uint16_t rd16le(const uint8_t * p) { return (uint16_t) (p[0] | (p[1] << 8)); }
static uint32_t rd32le(const uint8_t * p)
{
    return (uint32_t) p[0] | ((uint32_t) p[1] << 8) |
           ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

bool shelf_image_ext_supported(const char * name)
{
    if (!name) return false;
    const char * dot = strrchr(name, '.');
    if (!dot) return false;
    return strcasecmp(dot, ".jpg") == 0 || strcasecmp(dot, ".jpeg") == 0 ||
           strcasecmp(dot, ".png") == 0 || strcasecmp(dot, ".bmp") == 0;
}

const char * shelf_image_format_name(shelf_image_fmt_t fmt)
{
    switch (fmt) {
    case SHELF_IMAGE_FMT_JPEG: return "JPEG";
    case SHELF_IMAGE_FMT_PNG: return "PNG";
    case SHELF_IMAGE_FMT_BMP: return "BMP";
    default: return "未知";
    }
}

static int exif_parse_orientation(const uint8_t * p, size_t len)
{
    if (len < 16 || memcmp(p, "Exif\0\0", 6) != 0) return 1;
    size_t base = 6;
    const uint8_t * t = p + base;
    size_t tl = len - base;
    bool le;
    if (t[0] == 'I' && t[1] == 'I') le = true;
    else if (t[0] == 'M' && t[1] == 'M') le = false;
    else return 1;
    if (tl < 8) return 1;
    uint32_t magic = le ? rd16le(t + 2) : rd16be(t + 2);
    if (magic != 42) return 1;
    uint32_t ifd = le ? rd32le(t + 4) : rd32be(t + 4);
    if (ifd + 2 > tl) return 1;
    uint16_t n = le ? rd16le(t + ifd) : rd16be(t + ifd);
    for (uint16_t i = 0; i < n; i++) {
        size_t e = (size_t) ifd + 2 + (size_t) i * 12;
        if (e + 12 > tl) break;
        uint16_t tag = le ? rd16le(t + e) : rd16be(t + e);
        uint16_t type = le ? rd16le(t + e + 2) : rd16be(t + e + 2);
        uint32_t count = le ? rd32le(t + e + 4) : rd32be(t + e + 4);
        if (tag != 0x0112 || type != 3 || count != 1) continue;
        int v = le ? rd16le(t + e + 8) : rd16be(t + e + 8);
        return (v >= 1 && v <= 8) ? v : 1;
    }
    return 1;
}

static bool probe_jpeg(FILE * f, shelf_image_info_t * info)
{
    info->format = SHELF_IMAGE_FMT_JPEG;
    if (fseek(f, 2, SEEK_SET) != 0) return false;
    int c;
    while ((c = fgetc(f)) != EOF) {
        if (c != 0xFF) continue;
        do { c = fgetc(f); } while (c == 0xFF);
        if (c == EOF) break;
        uint8_t marker = (uint8_t) c;
        if (marker == 0xD8 || marker == 0xD9 || marker == 0x01 ||
            (marker >= 0xD0 && marker <= 0xD7))
            continue;
        uint8_t lb[2];
        if (fread(lb, 1, 2, f) != 2) break;
        uint16_t len = rd16be(lb);
        if (len < 2) break;
        size_t payload = (size_t) len - 2;
        if (marker == 0xE1 && payload > 8 && payload < 65000) {
            uint8_t * ex = (uint8_t *) malloc(payload);
            if (ex) {
                if (fread(ex, 1, payload, f) == payload) {
                    int o = exif_parse_orientation(ex, payload);
                    if (o >= 1 && o <= 8) info->orientation = o;
                }
                free(ex);
            } else {
                fseek(f, (long) payload, SEEK_CUR);
            }
        } else if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 &&
                   marker != 0xC8 && marker != 0xCC) {
            info->progressive = marker == 0xC2;
            if (payload >= 6) {
                uint8_t sb[6];
                if (fread(sb, 1, 6, f) != 6) return false;
                info->height = rd16be(sb + 1);
                info->width = rd16be(sb + 3);
            }
            if (marker == 0xC0) {
                info->supported = info->width > 0 && info->height > 0 &&
                                  info->width <= IMG_MAX_DIM && info->height <= IMG_MAX_DIM;
                if (!info->supported) snprintf(info->note, sizeof(info->note), "JPEG 尺寸无效");
            } else {
                info->supported = false;
                snprintf(info->note, sizeof(info->note),
                         info->progressive ? "不支持渐进式 JPEG" : "仅支持 Baseline JPEG");
            }
            return info->width > 0 && info->height > 0;
        } else {
            if (fseek(f, (long) payload, SEEK_CUR) != 0) break;
        }
        if (marker == 0xDA) break;
    }
    return info->width > 0 && info->height > 0;
}

static bool probe_png(FILE * f, shelf_image_info_t * info)
{
    info->format = SHELF_IMAGE_FMT_PNG;
    uint8_t h[24];
    if (fseek(f, 0, SEEK_SET) != 0 || fread(h, 1, sizeof(h), f) != sizeof(h))
        return false;
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (memcmp(h, sig, 8) != 0) return false;
    info->width = (int) rd32be(h + 16);
    info->height = (int) rd32be(h + 20);
    if (info->width <= 0 || info->height <= 0 ||
        info->width > IMG_MAX_DIM || info->height > IMG_MAX_DIM)
        return false;
    uint64_t px = (uint64_t) info->width * (uint64_t) info->height;
    info->supported = px <= IMG_MAX_PNG_PIXELS;
    if (!info->supported) snprintf(info->note, sizeof(info->note), "PNG 像素过大（>250 万）");
    return true;
}

static bool probe_bmp(FILE * f, shelf_image_info_t * info)
{
    info->format = SHELF_IMAGE_FMT_BMP;
    uint8_t h[54];
    if (fseek(f, 0, SEEK_SET) != 0 || fread(h, 1, sizeof(h), f) != sizeof(h))
        return false;
    if (h[0] != 'B' || h[1] != 'M') return false;
    uint32_t off = rd32le(h + 10);
    uint32_t dib = rd32le(h + 14);
    if (dib < 40) return false;
    int32_t w = (int32_t) rd32le(h + 18);
    int32_t ht = (int32_t) rd32le(h + 22);
    uint16_t bpp = rd16le(h + 28);
    uint32_t comp = rd32le(h + 30);
    if (w < 0) w = -w;
    if (ht < 0) ht = -ht;
    if (w <= 0 || ht <= 0 || w > IMG_MAX_DIM || ht > IMG_MAX_DIM) return false;
    info->width = w;
    info->height = ht;
    info->orientation = 1;
    uint64_t px = (uint64_t) w * (uint64_t) ht;
    if (comp != 0 || (bpp != 24 && bpp != 32)) {
        info->supported = false;
        snprintf(info->note, sizeof(info->note), "BMP 仅支持 24/32 位未压缩");
    } else if (px > IMG_MAX_BMP_PIXELS) {
        info->supported = false;
        snprintf(info->note, sizeof(info->note), "BMP 像素过大");
    } else if (off >= (uint32_t) (54 + ((dib - 40)))) {
        info->supported = true;
    } else {
        info->supported = false;
        snprintf(info->note, sizeof(info->note), "BMP 数据偏移无效");
    }
    return true;
}

bool shelf_image_probe(const char * path, shelf_image_info_t * out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    out->orientation = 1;
    if (!path || !path[0]) return false;
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
    out->file_size = (uint64_t) st.st_size;
    FILE * f = fopen(path, "rb");
    if (!f) return false;
    uint8_t head[12] = {0};
    size_t n = fread(head, 1, sizeof(head), f);
    bool ok = false;
    if (n >= 3 && head[0] == 0xFF && head[1] == 0xD8 && head[2] == 0xFF) {
        ok = probe_jpeg(f, out);
    } else if (n >= 8 && head[0] == 0x89 && head[1] == 'P' &&
               head[2] == 'N' && head[3] == 'G') {
        ok = probe_png(f, out);
    } else if (n >= 2 && head[0] == 'B' && head[1] == 'M') {
        ok = probe_bmp(f, out);
    }
    fclose(f);
    if (!out->supported && !out->note[0] && out->format == SHELF_IMAGE_FMT_UNKNOWN)
        snprintf(out->note, sizeof(out->note), "不是支持的图片格式");
    return ok;
}

/* ------------------------------------------------------- JPEG decode */

typedef struct {
    FILE * f;
    uint8_t * out;
    int w;
    int h;
} jpeg_ctx_t;

static size_t jpeg_in(JDEC * jd, uint8_t * buf, size_t n)
{
    jpeg_ctx_t * ctx = (jpeg_ctx_t *) jd->device;
    if (!ctx || !ctx->f) return 0;
    if (buf) return fread(buf, 1, n, ctx->f);
    return fseeko(ctx->f, (off_t) n, SEEK_CUR) == 0 ? n : 0;
}

static int jpeg_out(JDEC * jd, void * bitmap, JRECT * rect)
{
    jpeg_ctx_t * ctx = (jpeg_ctx_t *) jd->device;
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
            /* TJpgDec emits B,G,R bytes. */
            dst[0] = row[2];
            dst[1] = row[1];
            dst[2] = row[0];
            dst += 3;
            row += 3;
        }
    }
    return 1;
}

static bool decode_jpeg_rgb(const char * path, int box_w, int box_h,
                            uint8_t ** out_rgb, int * out_w, int * out_h)
{
    *out_rgb = NULL;
    *out_w = *out_h = 0;
    FILE * f = fopen(path, "rb");
    if (!f) return false;
    jpeg_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.f = f;
    void * pool = malloc(16384);
    if (!pool) { fclose(f); return false; }
    JDEC jd;
    JRESULT rc = jd_prepare(&jd, jpeg_in, pool, 16384, &ctx);
    if (rc != JDR_OK) {
        free(pool);
        fclose(f);
        return false;
    }
    int limit = box_w > box_h ? box_w : box_h;
    if (limit < 64) limit = 64;
    limit *= 2;
    uint8_t scale = 0;
    while (JD_USE_SCALE && scale < 3 && (jd.width > (unsigned) (limit << scale) ||
                         jd.height > (unsigned) (limit << scale)))
        scale++;
    int sw = (int) ((jd.width + (1u << scale) - 1u) >> scale);
    int sh = (int) ((jd.height + (1u << scale) - 1u) >> scale);
    while (JD_USE_SCALE && scale < 3 && (uint64_t) sw * (uint64_t) sh > IMG_MAX_JPEG_PIXELS) {
        scale++;
        sw = (int) ((jd.width + (1u << scale) - 1u) >> scale);
        sh = (int) ((jd.height + (1u << scale) - 1u) >> scale);
    }
    if (sw <= 0 || sh <= 0 || sw > 2048 || sh > 2048 ||
        (uint64_t) sw * (uint64_t) sh > IMG_MAX_JPEG_PIXELS) {
        free(pool);
        fclose(f);
        return false;
    }
    uint8_t * rgb = (uint8_t *) malloc((size_t) sw * (size_t) sh * 3);
    if (!rgb) {
        free(pool);
        fclose(f);
        return false;
    }
    ctx.out = rgb;
    ctx.w = sw;
    ctx.h = sh;
    rc = jd_decomp(&jd, jpeg_out, scale);
    free(pool);
    fclose(f);
    if (rc != JDR_OK) {
        free(rgb);
        return false;
    }
    *out_rgb = rgb;
    *out_w = sw;
    *out_h = sh;
    return true;
}

/* -------------------------------------------------------- BMP decode */

static bool decode_bmp_rgb(const char * path, uint8_t ** out_rgb, int * out_w, int * out_h)
{
    *out_rgb = NULL;
    *out_w = *out_h = 0;
    FILE * f = fopen(path, "rb");
    if (!f) return false;
    uint8_t h[54];
    if (fread(h, 1, sizeof(h), f) != sizeof(h)) { fclose(f); return false; }
    uint32_t off = rd32le(h + 10);
    int32_t w = (int32_t) rd32le(h + 18);
    int32_t ht = (int32_t) rd32le(h + 22);
    uint16_t bpp = rd16le(h + 28);
    uint32_t comp = rd32le(h + 30);
    bool top_down = ht < 0;
    if (w < 0) w = -w;
    if (ht < 0) ht = -ht;
    if (w <= 0 || ht <= 0 || comp != 0 || (bpp != 24 && bpp != 32) ||
        (uint64_t) w * (uint64_t) ht > IMG_MAX_BMP_PIXELS) {
        fclose(f);
        return false;
    }
    size_t bytes_pp = bpp / 8;
    size_t row_stride = (((size_t) w * bytes_pp + 3) / 4) * 4;
    if (row_stride * (size_t) ht > 32u * 1024u * 1024u) { fclose(f); return false; }
    uint8_t * row = (uint8_t *) malloc(row_stride);
    uint8_t * rgb = (uint8_t *) malloc((size_t) w * (size_t) ht * 3);
    if (!row || !rgb) {
        free(row);
        free(rgb);
        fclose(f);
        return false;
    }
    for (int y = 0; y < ht; y++) {
        int dst_y = top_down ? y : (ht - 1 - y);
        if (fseek(f, (long) (off + (uint32_t) y * row_stride), SEEK_SET) != 0 ||
            fread(row, 1, row_stride, f) != row_stride) {
            free(row);
            free(rgb);
            fclose(f);
            return false;
        }
        uint8_t * dst = rgb + (size_t) dst_y * (size_t) w * 3;
        for (int x = 0; x < w; x++) {
            const uint8_t * p = row + (size_t) x * bytes_pp;
            dst[0] = p[2];
            dst[1] = p[1];
            dst[2] = p[0];
            dst += 3;
        }
    }
    free(row);
    fclose(f);
    *out_rgb = rgb;
    *out_w = w;
    *out_h = ht;
    return true;
}

/* ------------------------------------------------------- resampling */

static void oriented_dims(int sw, int sh, int orient, int * ow, int * oh)
{
    if (orient >= 5 && orient <= 8) {
        *ow = sh;
        *oh = sw;
    } else {
        *ow = sw;
        *oh = sh;
    }
}

static void map_to_src(int ox, int oy, int sw, int sh, int orient, int * sx, int * sy)
{
    switch (orient) {
    case 2: *sx = sw - 1 - ox; *sy = oy; break;
    case 3: *sx = sw - 1 - ox; *sy = sh - 1 - oy; break;
    case 4: *sx = ox;          *sy = sh - 1 - oy; break;
    case 5: *sx = oy;          *sy = ox; break;
    case 6: *sx = oy;          *sy = sh - 1 - ox; break;
    case 7: *sx = sw - 1 - oy; *sy = sh - 1 - ox; break;
    case 8: *sx = sw - 1 - oy; *sy = ox; break;
    default: *sx = ox;         *sy = oy; break;
    }
}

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

static inline void fetch_oriented_rgb(const uint8_t * src, int sw, int sh, int comp,
                                      int orient, int ox, int oy,
                                      unsigned bg_r, unsigned bg_g, unsigned bg_b,
                                      unsigned * out_r, unsigned * out_g, unsigned * out_b)
{
    int sx, sy;
    if (orient == 1) {
        sx = ox;
        sy = oy;
    } else {
        map_to_src(ox, oy, sw, sh, orient, &sx, &sy);
    }
    if (sx < 0) sx = 0;
    else if (sx >= sw) sx = sw - 1;
    if (sy < 0) sy = 0;
    else if (sy >= sh) sy = sh - 1;

    const uint8_t * p = src + ((size_t) sy * (size_t) sw + (size_t) sx) * (size_t) comp;
    unsigned r = p[0], g = p[1], b = p[2];
    if (comp == 4) {
        unsigned a = p[3];
        r = (r * a + bg_r * (255u - a)) / 255u;
        g = (g * a + bg_g * (255u - a)) / 255u;
        b = (b * a + bg_b * (255u - a)) / 255u;
    }
    *out_r = r;
    *out_g = g;
    *out_b = b;
}

/* Resamples oriented crop [crop_x..crop_x+crop_w) x [crop_y..crop_y+crop_h)
 * into dst_w x dst_h RGB565 with 4x4 Bayer ordered dithering.
 * Uses smooth fixed-point bilinear interpolation for upscaling & mild downscaling
 * (< 2x), and anti-aliased box averaging for heavy downscaling (>= 2x). */
static uint16_t * resample_region(const uint8_t * src, int sw, int sh, int comp,
                                  int orient, int crop_x, int crop_y, int crop_w, int crop_h,
                                  int dst_w, int dst_h,
                                  unsigned bg_r, unsigned bg_g, unsigned bg_b)
{
    if (crop_w <= 0 || crop_h <= 0 || dst_w <= 0 || dst_h <= 0) return NULL;
    uint16_t * out = (uint16_t *) malloc((size_t) dst_w * (size_t) dst_h * sizeof(uint16_t));
    if (!out) return NULL;

    /* Fixed-point bilinear interpolation when upscaling or downscaling < 2x */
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
                fetch_oriented_rgb(src, sw, sh, comp, orient, ix0, iy0, bg_r, bg_g, bg_b, &r00, &g00, &b00);
                fetch_oriented_rgb(src, sw, sh, comp, orient, ix1, iy0, bg_r, bg_g, bg_b, &r10, &g10, &b10);
                fetch_oriented_rgb(src, sw, sh, comp, orient, ix0, iy1, bg_r, bg_g, bg_b, &r01, &g01, &b01);
                fetch_oriented_rgb(src, sw, sh, comp, orient, ix1, iy1, bg_r, bg_g, bg_b, &r11, &g11, &b11);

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
        return out;
    }

    /* Anti-aliased box filter for >= 2x downscaling */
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
            if (orient == 1) {
                for (int oy = oy0; oy < oy1; oy += step_y) {
                    const uint8_t * row = src + (size_t) oy * (size_t) sw * (size_t) comp;
                    for (int ox = ox0; ox < ox1; ox += step_x) {
                        const uint8_t * p = row + (size_t) ox * (size_t) comp;
                        unsigned r = p[0], g = p[1], b = p[2];
                        if (comp == 4) {
                            unsigned a = p[3];
                            r = (r * a + bg_r * (255u - a)) / 255u;
                            g = (g * a + bg_g * (255u - a)) / 255u;
                            b = (b * a + bg_b * (255u - a)) / 255u;
                        }
                        sum_r += r;
                        sum_g += g;
                        sum_b += b;
                        n++;
                    }
                }
            } else {
                for (int oy = oy0; oy < oy1; oy += step_y) {
                    for (int ox = ox0; ox < ox1; ox += step_x) {
                        unsigned r, g, b;
                        fetch_oriented_rgb(src, sw, sh, comp, orient, ox, oy, bg_r, bg_g, bg_b, &r, &g, &b);
                        sum_r += r;
                        sum_g += g;
                        sum_b += b;
                        n++;
                    }
                }
            }
            if (n == 0) n = 1;
            unsigned r8 = sum_r / n, g8 = sum_g / n, b8 = sum_b / n;
            dst_row[x] = rgb888_to_rgb565_dither(r8, g8, b8, x, y);
        }
    }
    return out;
}

static uint16_t * resample_fit(const uint8_t * src, int sw, int sh, int comp,
                               int orient, int box_w, int box_h,
                               int * out_w, int * out_h)
{
    int ow, oh;
    oriented_dims(sw, sh, orient, &ow, &oh);
    if (ow <= 0 || oh <= 0 || box_w <= 0 || box_h <= 0) return NULL;
    int tw, th;
    if ((int64_t) ow * box_h >= (int64_t) oh * box_w) {
        tw = box_w;
        th = (int) ((int64_t) oh * box_w / ow);
    } else {
        th = box_h;
        tw = (int) ((int64_t) ow * box_h / oh);
    }
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;
    if (tw > box_w) tw = box_w;
    if (th > box_h) th = box_h;

    uint16_t * out = resample_region(src, sw, sh, comp, orient,
                                     0, 0, ow, oh, tw, th, 11u, 16u, 24u);
    if (!out) return NULL;
    *out_w = tw;
    *out_h = th;
    return out;
}

static bool decode_png_rgb(const char * path, const shelf_image_info_t * info,
                           uint8_t ** out_rgb, int * out_w, int * out_h, int * out_comp,
                           lv_draw_buf_t ** out_buf)
{
    *out_rgb = NULL;
    *out_buf = NULL;
    *out_w = *out_h = 0;
    *out_comp = 0;
    uint64_t px = (uint64_t) info->width * (uint64_t) info->height;
    if (px == 0 || px > IMG_MAX_PNG_PIXELS) return false;
    char fs_path[820];
    if (snprintf(fs_path, sizeof(fs_path), "S:%s", path) >= (int) sizeof(fs_path))
        return false;
    unsigned w = 0, h = 0;
    unsigned char * data = NULL;
    unsigned err;
    int comp;
    if (px <= 1000000u) {
        err = lodepng_decode32_file(&data, &w, &h, fs_path);
        comp = 4;
    } else {
        err = lodepng_decode24_file(&data, &w, &h, fs_path);
        comp = 3;
    }
    lv_draw_buf_t * buf = (lv_draw_buf_t *) data;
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

bool shelf_image_decode_fit(const char * path, int box_w, int box_h,
                            uint16_t ** pixels, int * out_w, int * out_h)
{
    if (pixels) *pixels = NULL;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!pixels || !out_w || !out_h || box_w <= 0 || box_h <= 0) return false;
    shelf_image_info_t info;
    if (!shelf_image_probe(path, &info) || !info.supported) return false;

    uint8_t * src = NULL;
    int sw = 0, sh = 0, comp = 3;
    bool ok = false;
    lv_draw_buf_t * png_buf = NULL;
    if (info.format == SHELF_IMAGE_FMT_JPEG) {
        ok = decode_jpeg_rgb(path, box_w, box_h, &src, &sw, &sh);
        comp = 3;
    } else if (info.format == SHELF_IMAGE_FMT_PNG) {
        ok = decode_png_rgb(path, &info, &src, &sw, &sh, &comp, &png_buf);
    } else if (info.format == SHELF_IMAGE_FMT_BMP) {
        ok = decode_bmp_rgb(path, &src, &sw, &sh);
        comp = 3;
    }
    if (!ok || !src) {
        if (png_buf) lv_draw_buf_destroy(png_buf);
        else free(src);
        return false;
    }
    int orient = info.orientation >= 1 && info.orientation <= 8 ? info.orientation : 1;
    uint16_t * out = resample_fit(src, sw, sh, comp, orient, box_w, box_h, out_w, out_h);
    if (png_buf) lv_draw_buf_destroy(png_buf);
    else free(src);
    if (!out) return false;
    *pixels = out;
    return true;
}

static uint16_t * resample_cover(const uint8_t * src, int sw, int sh, int comp,
                                 int orient, int dst_w, int dst_h)
{
    int ow, oh;
    oriented_dims(sw, sh, orient, &ow, &oh);
    if (ow <= 0 || oh <= 0 || dst_w <= 0 || dst_h <= 0) return NULL;

    /* Compute largest centered crop rectangle in oriented space matching dst_w:dst_h */
    int crop_w, crop_h, crop_x, crop_y;
    if ((int64_t) ow * dst_h >= (int64_t) oh * dst_w) {
        crop_h = oh;
        crop_w = (int) ((int64_t) oh * dst_w / dst_h);
        if (crop_w < 1) crop_w = 1;
        if (crop_w > ow) crop_w = ow;
        crop_x = (ow - crop_w) / 2;
        crop_y = 0;
    } else {
        crop_w = ow;
        crop_h = (int) ((int64_t) ow * dst_h / dst_w);
        if (crop_h < 1) crop_h = 1;
        if (crop_h > oh) crop_h = oh;
        crop_x = 0;
        crop_y = (oh - crop_h) / 2;
    }

    /* Composite transparent PNG pixels onto Warm Stone #EAE7E1 */
    return resample_region(src, sw, sh, comp, orient,
                           crop_x, crop_y, crop_w, crop_h,
                           dst_w, dst_h, 234u, 231u, 225u);
}

bool shelf_image_decode_cover(const char * path, int dst_w, int dst_h,
                              uint16_t ** pixels, int * out_w, int * out_h)
{
    if (pixels) *pixels = NULL;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!pixels || dst_w <= 0 || dst_h <= 0) return false;

    shelf_image_info_t info;
    if (!shelf_image_probe(path, &info) || !info.supported) return false;

    /* For wide/tall JPEGs, compute decode box so the shorter oriented axis
     * still has enough resolution after TJpgDec power-of-two downscaling. */
    int dec_w = dst_w;
    int dec_h = dst_h;
    if (info.width > 0 && info.height > 0) {
        int ow, oh;
        int orient = info.orientation >= 1 && info.orientation <= 8 ? info.orientation : 1;
        oriented_dims(info.width, info.height, orient, &ow, &oh);
        if ((int64_t) ow * dst_h > (int64_t) oh * dst_w && oh > 0) {
            int need_w = (int) ((int64_t) ow * dst_h / oh);
            if (need_w > dec_w) dec_w = need_w;
        } else if (ow > 0) {
            int need_h = (int) ((int64_t) oh * dst_w / ow);
            if (need_h > dec_h) dec_h = need_h;
        }
        if (dec_w > 1024) dec_w = 1024;
        if (dec_h > 1024) dec_h = 1024;
    }

    uint8_t * src = NULL;
    int sw = 0, sh = 0, comp = 3;
    bool ok = false;
    lv_draw_buf_t * png_buf = NULL;
    if (info.format == SHELF_IMAGE_FMT_JPEG) {
        ok = decode_jpeg_rgb(path, dec_w, dec_h, &src, &sw, &sh);
        comp = 3;
    } else if (info.format == SHELF_IMAGE_FMT_PNG) {
        ok = decode_png_rgb(path, &info, &src, &sw, &sh, &comp, &png_buf);
    } else if (info.format == SHELF_IMAGE_FMT_BMP) {
        ok = decode_bmp_rgb(path, &src, &sw, &sh);
        comp = 3;
    }
    if (!ok || !src) {
        if (png_buf) lv_draw_buf_destroy(png_buf);
        else free(src);
        return false;
    }

    int orient = info.orientation >= 1 && info.orientation <= 8 ? info.orientation : 1;
    uint16_t * out = resample_cover(src, sw, sh, comp, orient, dst_w, dst_h);
    if (png_buf) lv_draw_buf_destroy(png_buf);
    else free(src);
    if (!out) return false;

    *pixels = out;
    if (out_w) *out_w = dst_w;
    if (out_h) *out_h = dst_h;
    return true;
}
