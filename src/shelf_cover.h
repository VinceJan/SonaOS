#ifndef SHELF_COVER_H
#define SHELF_COVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Finds a sidecar cover image for a track: checks same-name image next to the
 * track first, then folder cover/folder/album/front.{jpg,jpeg,png,bmp}. */
bool shelf_cover_find_sidecar(const char * track_path, char * out_path, size_t out_sz);

/* Finds the best cover image for a track (embedded picture first, then sidecar
 * cover files next to it). Returns malloc'ed encoded bytes. */
bool shelf_cover_load_source(const char * track_path, uint8_t ** data, size_t * size,
                             bool * is_jpeg);

bool shelf_cover_is_jpeg_file(const char * path);

/* Decodes a baseline JPEG (memory or file) into an RGB565 image of side x side
 * (aspect-fill center-cropped, bilinear/box resampled with 4x4 Bayer dithering). */
bool shelf_cover_decode_jpeg_mem(const uint8_t * data, size_t size, int side,
                                 uint16_t * out);
bool shelf_cover_decode_jpeg_file(const char * path, int side, uint16_t * out);

/* Unified single-decode cover pipeline: checks embedded tag art first (decoded
 * directly in memory with zero /tmp disk writes), then sidecar via
 * shelf_cover_find_sidecar() + shelf_image_decode_cover(). Returns a malloc'ed
 * dst_w x dst_h RGB565 buffer in *out_px (caller frees). out_w/out_h may be NULL. */
bool shelf_cover_decode_track_rgb565(const char * track_path, int dst_w, int dst_h,
                                     uint16_t ** out_px, int * out_w, int * out_h);

/* Fast pure-RAM RGB565 downsampler (anti-aliased box/bilinear + 4x4 Bayer
 * dithering) for deriving smaller cover sizes from a single decoded buffer.
 * Returns a malloc'ed dst_w x dst_h RGB565 buffer (caller frees). */
uint16_t * shelf_cover_downsample_rgb565(const uint16_t * src, int src_w, int src_h,
                                         int dst_w, int dst_h);

#endif
