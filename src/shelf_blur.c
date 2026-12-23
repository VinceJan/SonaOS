#include "shelf_blur.h"

#include <stdlib.h>
#include <string.h>

#define BLUR_WORK_W 60
#define BLUR_WORK_H 100

static uint16_t pack565(int r, int g, int b, int dither)
{
    r += (dither >> 3) - 4;
    g += (dither >> 4) - 2;
    b += (dither >> 3) - 4;
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

/* Stable coordinate hash dithering avoids visible RGB565 contour bands in a
 * large smooth gradient without shimmering between redraws. */
static int spatial_dither(int x, int y)
{
    uint32_t h = (uint32_t) x * 0x1f123bb5u ^ (uint32_t) y * 0x5f356495u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return (int) (h >> 26);
}

static void box_blur_1d(const uint8_t * src, uint8_t * dst, int len, int stride, int radius)
{
    if (len <= 0) return;
    if (radius < 1) {
        for (int i = 0; i < len; i++) dst[i * stride] = src[i * stride];
        return;
    }
    const int window = radius * 2 + 1;
    const uint32_t inv_win = (65536u + (uint32_t) window / 2u) / (uint32_t) window;
    int sum = 0;
    for (int i = -radius; i <= radius; i++) {
        int idx = i < 0 ? 0 : (i >= len ? len - 1 : i);
        sum += src[idx * stride];
    }
    for (int i = 0; i < len; i++) {
        dst[i * stride] = (uint8_t) (((uint32_t) sum * inv_win + 32768u) >> 16);
        int add = i + radius + 1;
        if (add >= len) add = len - 1;
        int rem = i - radius;
        if (rem < 0) rem = 0;
        sum += src[add * stride] - src[rem * stride];
    }
}

static bool blur_plane(uint8_t * plane, uint8_t * tmp, int w, int h, int radius, int passes)
{
    for (int p = 0; p < passes; p++) {
        for (int y = 0; y < h; y++)
            box_blur_1d(plane + (size_t) y * w, tmp + (size_t) y * w, w, 1, radius);
        for (int x = 0; x < w; x++)
            box_blur_1d(tmp + x, plane + x, h, w, radius);
    }
    return true;
}

static void apply_tone_plane(uint8_t * plane, size_t n, int darken_pct, int tint_val, int tint_pct)
{
    if (darken_pct <= 0 && tint_pct <= 0) return;
    uint8_t lut[256];
    for (int i = 0; i < 256; i++) {
        int v = i;
        if (darken_pct > 0)
            v = (v * (100 - darken_pct) + 50) / 100;
        if (tint_pct > 0)
            v = (v * (100 - tint_pct) + tint_val * tint_pct + 50) / 100;
        if (v < 0) v = 0;
        else if (v > 255) v = 255;
        lut[i] = (uint8_t) v;
    }
    for (size_t i = 0; i < n; i++)
        plane[i] = lut[plane[i]];
}

uint16_t * shelf_blur_screen_rgb565(lv_obj_t * source, int out_w, int out_h,
                                    int radius, int passes, int darken_pct,
                                    uint32_t tint_rgb, int tint_pct)
{
    if (!source) source = lv_screen_active();
    if (!source || out_w <= 0 || out_h <= 0) return NULL;
    if (radius < 1) radius = 1;
    if (radius > 32) radius = 32;
    if (passes < 1) passes = 1;
    if (passes > 6) passes = 6;
    if (darken_pct < 0) darken_pct = 0;
    if (darken_pct > 100) darken_pct = 100;
    if (tint_pct < 0) tint_pct = 0;
    if (tint_pct > 100) tint_pct = 100;

    lv_draw_buf_t * snap = lv_snapshot_take(source, LV_COLOR_FORMAT_RGB565);
    if (!snap) return NULL;
    int src_w = (int) snap->header.w;
    int src_h = (int) snap->header.h;
    uint32_t src_stride = snap->header.stride;
    if (src_w <= 0 || src_h <= 0 || src_stride < (uint32_t) src_w * 2 || !snap->data) {
        lv_draw_buf_destroy(snap);
        return NULL;
    }

    const int w = BLUR_WORK_W;
    const int h = BLUR_WORK_H;
    size_t plane_bytes = (size_t) w * (size_t) h;
    uint8_t * planes = (uint8_t *) malloc(plane_bytes * 4);
    if (!planes) {
        lv_draw_buf_destroy(snap);
        return NULL;
    }
    uint8_t * r = planes;
    uint8_t * g = planes + plane_bytes;
    uint8_t * b = planes + plane_bytes * 2;
    uint8_t * tmp = planes + plane_bytes * 3;

    int32_t x0[BLUR_WORK_W], x1[BLUR_WORK_W];
    for (int x = 0; x < w; x++) {
        x0[x] = x * src_w / w;
        x1[x] = (x + 1) * src_w / w;
        if (x1[x] <= x0[x]) x1[x] = x0[x] + 1;
        if (x1[x] > src_w) x1[x] = src_w;
    }
    for (int y = 0; y < h; y++) {
        int sy0 = y * src_h / h;
        int sy1 = (y + 1) * src_h / h;
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > src_h) sy1 = src_h;
        uint32_t acc_r[BLUR_WORK_W], acc_g[BLUR_WORK_W], acc_b[BLUR_WORK_W];
        memset(acc_r, 0, sizeof(acc_r));
        memset(acc_g, 0, sizeof(acc_g));
        memset(acc_b, 0, sizeof(acc_b));
        for (int sy = sy0; sy < sy1; sy++) {
            const uint16_t * row = (const uint16_t *) (snap->data + (size_t) sy * src_stride);
            for (int x = 0; x < w; x++) {
                uint32_t rs = 0, gs = 0, bs = 0;
                for (int sx = x0[x]; sx < x1[x]; sx++) {
                    uint16_t px = row[sx];
                    rs += (px >> 11) & 0x1f;
                    gs += (px >> 5) & 0x3f;
                    bs += px & 0x1f;
                }
                acc_r[x] += rs;
                acc_g[x] += gs;
                acc_b[x] += bs;
            }
        }
        size_t off = (size_t) y * w;
        uint32_t rows = (uint32_t) (sy1 - sy0);
        for (int x = 0; x < w; x++) {
            uint32_t count = (uint32_t) (x1[x] - x0[x]) * rows;
            if (count == 0) count = 1;
            uint32_t rb_den = count * 31u;
            uint32_t g_den = count * 63u;
            r[off + x] = (uint8_t) ((acc_r[x] * 255u + rb_den / 2u) / rb_den);
            g[off + x] = (uint8_t) ((acc_g[x] * 255u + g_den / 2u) / g_den);
            b[off + x] = (uint8_t) ((acc_b[x] * 255u + rb_den / 2u) / rb_den);
        }
    }
    lv_draw_buf_destroy(snap);

    blur_plane(r, tmp, w, h, radius, passes);
    blur_plane(g, tmp, w, h, radius, passes);
    blur_plane(b, tmp, w, h, radius, passes);

    /* Apply affine darken + tint on the 60x100 blurred planes BEFORE bilinear
     * upsampling (mathematically equivalent, 64x fewer operations on MIPS32). */
    apply_tone_plane(r, plane_bytes, darken_pct, (int) ((tint_rgb >> 16) & 0xff), tint_pct);
    apply_tone_plane(g, plane_bytes, darken_pct, (int) ((tint_rgb >> 8) & 0xff), tint_pct);
    apply_tone_plane(b, plane_bytes, darken_pct, (int) (tint_rgb & 0xff), tint_pct);

    uint16_t * out = (uint16_t *) malloc((size_t) out_w * (size_t) out_h * sizeof(uint16_t));
    uint16_t * x0_lut = (uint16_t *) malloc((size_t) out_w * sizeof(uint16_t));
    uint16_t * x1_lut = (uint16_t *) malloc((size_t) out_w * sizeof(uint16_t));
    uint16_t * fx_lut = (uint16_t *) malloc((size_t) out_w * sizeof(uint16_t));
    if (!out || !x0_lut || !x1_lut || !fx_lut) {
        free(out);
        free(x0_lut);
        free(x1_lut);
        free(fx_lut);
        free(planes);
        return NULL;
    }

    /* Precompute horizontal bilinear LUT once (eliminates out_w*out_h 64-bit divides). */
    for (int x = 0; x < out_w; x++) {
        uint32_t x_fp = out_w > 1 ? (uint32_t) (((uint64_t) x * (uint32_t) (w - 1) << 8) / (uint32_t) (out_w - 1)) : 0;
        uint16_t xv0 = (uint16_t) (x_fp >> 8);
        x0_lut[x] = xv0;
        x1_lut[x] = (uint16_t) (xv0 + 1 < w ? xv0 + 1 : xv0);
        fx_lut[x] = (uint16_t) (x_fp & 0xffu);
    }

    for (int y = 0; y < out_h; y++) {
        uint32_t y_fp = out_h > 1 ? (uint32_t) (((uint64_t) y * (uint32_t) (h - 1) << 8) / (uint32_t) (out_h - 1)) : 0;
        int y0 = (int) (y_fp >> 8);
        int y1 = y0 + 1 < h ? y0 + 1 : y0;
        uint32_t fy = y_fp & 0xffu;
        uint32_t iy = 256u - fy;

        const uint8_t * r0 = r + (size_t) y0 * w;
        const uint8_t * r1 = r + (size_t) y1 * w;
        const uint8_t * g0 = g + (size_t) y0 * w;
        const uint8_t * g1 = g + (size_t) y1 * w;
        const uint8_t * b0 = b + (size_t) y0 * w;
        const uint8_t * b1 = b + (size_t) y1 * w;
        uint16_t * orow = out + (size_t) y * out_w;

        for (int x = 0; x < out_w; x++) {
            uint16_t xv0 = x0_lut[x];
            uint16_t xv1 = x1_lut[x];
            uint32_t fx = fx_lut[x];
            uint32_t ix = 256u - fx;
            uint32_t w00 = ix * iy;
            uint32_t w10 = fx * iy;
            uint32_t w01 = ix * fy;
            uint32_t w11 = fx * fy;

            int rv = (int) ((r0[xv0] * w00 + r0[xv1] * w10 + r1[xv0] * w01 + r1[xv1] * w11 + 32768u) >> 16);
            int gv = (int) ((g0[xv0] * w00 + g0[xv1] * w10 + g1[xv0] * w01 + g1[xv1] * w11 + 32768u) >> 16);
            int bv = (int) ((b0[xv0] * w00 + b0[xv1] * w10 + b1[xv0] * w01 + b1[xv1] * w11 + 32768u) >> 16);
            orow[x] = pack565(rv, gv, bv, spatial_dither(x, y));
        }
    }
    free(x0_lut);
    free(x1_lut);
    free(fx_lut);
    free(planes);
    return out;
}
