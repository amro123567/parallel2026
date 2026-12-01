/* image.h - minimal 8-bit image container and binary PGM/PPM (P5/P6) I/O.
 *
 * Pixels are stored row-major, channels interleaved (RGBRGB... for colour,
 * one byte per pixel for greyscale). Row stride is always width * channels.
 * PNG/JPEG files are converted to PPM with scripts/imgtool.py (Pillow), so the
 * C program has no third-party dependencies.
 */
#ifndef IMAGE_H
#define IMAGE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int width;
    int height;
    int channels;   /* 1 = greyscale (P5), 3 = RGB (P6) */
    uint8_t *data;  /* width * height * channels bytes */
} Image;

/* Allocate an image; contents are uninitialised. Returns 0 on success. */
int image_alloc(Image *img, int width, int height, int channels);

/* Free the pixel buffer and zero the struct. */
void image_free(Image *img);

/* Total number of bytes in the pixel buffer. */
size_t image_bytes(const Image *img);

/* Read a binary PGM (P5) or PPM (P6) with maxval 255. Returns 0 on success. */
int image_read_pnm(const char *path, Image *img);

/* Write img as P5 (1 channel) or P6 (3 channels). Returns 0 on success. */
int image_write_pnm(const char *path, const Image *img);

/* Fill with deterministic pseudo-random content (used by verify). */
void image_fill_random(Image *img, unsigned seed);

#endif
