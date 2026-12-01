/* filter.c - 3x3 box blur / sharpen kernels (sequential + OpenMP). */
#include "filter.h"

#include <omp.h>
#include <string.h>

const char *filter_name(FilterType f)
{
    return f == FILTER_BLUR ? "blur" : "sharpen";
}

int filter_parse(const char *s, FilterType *f)
{
    if (strcmp(s, "blur") == 0) { *f = FILTER_BLUR; return 0; }
    if (strcmp(s, "sharpen") == 0) { *f = FILTER_SHARPEN; return 0; }
    return -1;
}

const char *schedule_name(Schedule s)
{
    return s == SCHED_ROWS ? "rows" : "tiles";
}

int schedule_parse(const char *s, Schedule *out)
{
    if (strcmp(s, "rows") == 0) { *out = SCHED_ROWS; return 0; }
    if (strcmp(s, "tiles") == 0) { *out = SCHED_TILES; return 0; }
    return -1;
}

static inline uint8_t clamp_u8(int v)
{
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

void filter_region(const Image *in, Image *out, FilterType f, int y0, int y1,
                   int x0, int x1)
{
    const int w = in->width, h = in->height, C = in->channels;
    const size_t stride = (size_t)w * C;

    for (int y = y0; y < y1; y++) {
        /* clamp-to-edge row indices */
        const int ym = y > 0 ? y - 1 : 0;
        const int yp = y < h - 1 ? y + 1 : h - 1;
        const uint8_t *r0 = in->data + (size_t)ym * stride;  /* row above */
        const uint8_t *r1 = in->data + (size_t)y * stride;   /* this row  */
        const uint8_t *r2 = in->data + (size_t)yp * stride;  /* row below */
        uint8_t *o = out->data + (size_t)y * stride;

        for (int x = x0; x < x1; x++) {
            /* clamp-to-edge column offsets (in bytes) */
            const int xm = (x > 0 ? x - 1 : 0) * C;
            const int xc = x * C;
            const int xp = (x < w - 1 ? x + 1 : w - 1) * C;

            if (f == FILTER_BLUR) {
                for (int c = 0; c < C; c++) {
                    int s = r0[xm + c] + r0[xc + c] + r0[xp + c] +
                            r1[xm + c] + r1[xc + c] + r1[xp + c] +
                            r2[xm + c] + r2[xc + c] + r2[xp + c];
                    o[xc + c] = (uint8_t)((s + 4) / 9);  /* round half up */
                }
            } else {
                for (int c = 0; c < C; c++) {
                    int s = 5 * r1[xc + c] - r0[xc + c] - r2[xc + c] -
                            r1[xm + c] - r1[xp + c];
                    o[xc + c] = clamp_u8(s);
                }
            }
        }
    }
}

void filter_sequential(const Image *in, Image *out, FilterType f)
{
    for (int y = 0; y < in->height; y++)
        filter_region(in, out, f, y, y + 1, 0, in->width);
}

void filter_parallel_rows(const Image *in, Image *out, FilterType f, int threads)
{
    const int h = in->height, w = in->width;
    /* `in`, `out`, `f`, `w`, `h` are shared (read-only / disjoint writes);
     * the loop variable y is private to each thread. Each output row is
     * written by exactly one thread; neighbouring input rows are read freely
     * from the unchanged shared input buffer, so no synchronisation is needed
     * other than the implicit barrier at the end of the loop. */
#pragma omp parallel for schedule(static) num_threads(threads) default(none) \
    shared(in, out, f, h, w)
    for (int y = 0; y < h; y++)
        filter_region(in, out, f, y, y + 1, 0, w);
}

void filter_parallel_tiles(const Image *in, Image *out, FilterType f, int threads,
                           int tile)
{
    const int h = in->height, w = in->width;
    if (tile < 1)
        tile = 1;
    const int ny = (h + tile - 1) / tile;
    const int nx = (w + tile - 1) / tile;
    /* Every (by, bx) block covers a disjoint output rectangle. Pixels on a
     * tile boundary read their neighbours from the shared input image, which
     * may lie inside another thread's tile - that is safe because the input
     * is read-only. */
#pragma omp parallel for collapse(2) schedule(static) num_threads(threads) \
    default(none) shared(in, out, f, h, w, tile, ny, nx)
    for (int by = 0; by < ny; by++) {
        for (int bx = 0; bx < nx; bx++) {
            int y0 = by * tile, x0 = bx * tile;
            int y1 = y0 + tile < h ? y0 + tile : h;
            int x1 = x0 + tile < w ? x0 + tile : w;
            filter_region(in, out, f, y0, y1, x0, x1);
        }
    }
}

/* ---- reference implementation (verification only) ---------------------- */

static inline int ref_pixel(const Image *img, int x, int y, int c)
{
    if (x < 0) x = 0;
    if (x >= img->width) x = img->width - 1;
    if (y < 0) y = 0;
    if (y >= img->height) y = img->height - 1;
    return img->data[((size_t)y * img->width + x) * img->channels + c];
}

void filter_reference(const Image *in, Image *out, FilterType f)
{
    static const int k_blur[3][3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
    static const int k_sharp[3][3] = {{0, -1, 0}, {-1, 5, -1}, {0, -1, 0}};
    const int (*k)[3] = f == FILTER_BLUR ? k_blur : k_sharp;
    const int divisor = f == FILTER_BLUR ? 9 : 1;

    for (int y = 0; y < in->height; y++)
        for (int x = 0; x < in->width; x++)
            for (int c = 0; c < in->channels; c++) {
                int s = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        s += k[dy + 1][dx + 1] * ref_pixel(in, x + dx, y + dy, c);
                int v;
                if (divisor == 1)
                    v = s;
                else  /* s >= 0 here; round half up */
                    v = (s + divisor / 2) / divisor;
                out->data[((size_t)y * in->width + x) * in->channels + c] =
                    clamp_u8(v);
            }
}
