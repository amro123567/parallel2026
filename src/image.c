/* image.c - PGM/PPM reader/writer and helpers. */
#include "image.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int image_alloc(Image *img, int width, int height, int channels)
{
    if (width <= 0 || height <= 0 || (channels != 1 && channels != 3))
        return -1;
    img->width = width;
    img->height = height;
    img->channels = channels;
    img->data = (uint8_t *)malloc((size_t)width * height * channels);
    return img->data ? 0 : -1;
}

void image_free(Image *img)
{
    free(img->data);
    memset(img, 0, sizeof *img);
}

size_t image_bytes(const Image *img)
{
    return (size_t)img->width * img->height * img->channels;
}

/* Read the next ASCII integer from a PNM header, skipping whitespace and
 * '#' comments. */
static int pnm_read_int(FILE *f, int *out)
{
    int ch;
    for (;;) {
        ch = fgetc(f);
        if (ch == EOF)
            return -1;
        if (ch == '#') {
            while (ch != '\n' && ch != EOF)
                ch = fgetc(f);
        } else if (!isspace(ch)) {
            break;
        }
    }
    if (!isdigit(ch))
        return -1;
    long v = 0;
    while (isdigit(ch)) {
        v = v * 10 + (ch - '0');
        if (v > 1000000000L)
            return -1;
        ch = fgetc(f);
    }
    /* exactly one whitespace byte follows the last header field */
    *out = (int)v;
    return 0;
}

int image_read_pnm(const char *path, Image *img)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return -1;
    }
    char magic[2];
    int w, h, maxval, channels;
    if (fread(magic, 1, 2, f) != 2 || magic[0] != 'P' ||
        (magic[1] != '5' && magic[1] != '6')) {
        fprintf(stderr, "%s: not a binary PGM/PPM (P5/P6) file\n", path);
        fclose(f);
        return -1;
    }
    channels = magic[1] == '6' ? 3 : 1;
    if (pnm_read_int(f, &w) || pnm_read_int(f, &h) || pnm_read_int(f, &maxval) ||
        maxval != 255) {
        fprintf(stderr, "%s: bad header (only maxval 255 supported)\n", path);
        fclose(f);
        return -1;
    }
    if (image_alloc(img, w, h, channels)) {
        fprintf(stderr, "%s: cannot allocate %dx%dx%d\n", path, w, h, channels);
        fclose(f);
        return -1;
    }
    size_t n = image_bytes(img);
    if (fread(img->data, 1, n, f) != n) {
        fprintf(stderr, "%s: truncated pixel data\n", path);
        image_free(img);
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

int image_write_pnm(const char *path, const Image *img)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        return -1;
    }
    fprintf(f, "P%c\n%d %d\n255\n", img->channels == 3 ? '6' : '5', img->width,
            img->height);
    size_t n = image_bytes(img);
    int ok = fwrite(img->data, 1, n, f) == n;
    ok = (fclose(f) == 0) && ok;
    if (!ok)
        fprintf(stderr, "%s: write failed\n", path);
    return ok ? 0 : -1;
}

void image_fill_random(Image *img, unsigned seed)
{
    /* xorshift32: deterministic, platform independent */
    uint32_t s = seed ? seed : 0x9E3779B9u;
    size_t n = image_bytes(img);
    for (size_t i = 0; i < n; i++) {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        img->data[i] = (uint8_t)(s >> 24);
    }
    /* force the extreme values so clamping paths are exercised */
    if (n > 0) img->data[0] = 0;
    if (n > 1) img->data[n - 1] = 255;
}
