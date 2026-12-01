/* filter.h - 3x3 box blur and 3x3 sharpen, sequential and OpenMP versions.
 *
 * Filter definitions (identical in every implementation):
 *
 *   Box blur        1/9 * | 1 1 1 |      out = (S + 4) / 9      (integer division,
 *                         | 1 1 1 |                              i.e. round half up)
 *                         | 1 1 1 |      S in [0, 2295] -> out in [0, 255]
 *
 *   Sharpen               |  0 -1  0 |   out = clamp(S, 0, 255)  (exact integer,
 *                         | -1  5 -1 |                            no rounding needed)
 *                         |  0 -1  0 |   S in [-1020, 1275]
 *
 *   Edge rule: clamp-to-edge (replicate). A neighbour coordinate outside the
 *   image is replaced by the nearest valid row/column, so border pixels use
 *   the same 3x3 kernel as interior pixels.
 *
 *   Each channel (R, G, B or grey) is filtered independently. All arithmetic
 *   is integer, so the sequential and parallel results must be bit-identical.
 *
 * The input image is never modified; results go to a separate output buffer.
 */
#ifndef FILTER_H
#define FILTER_H

#include "image.h"

typedef enum { FILTER_BLUR = 0, FILTER_SHARPEN = 1 } FilterType;
typedef enum { SCHED_ROWS = 0, SCHED_TILES = 1 } Schedule;

const char *filter_name(FilterType f);
int filter_parse(const char *s, FilterType *f);   /* "blur" | "sharpen" */
const char *schedule_name(Schedule s);
int schedule_parse(const char *s, Schedule *out);  /* "rows" | "tiles" */

/* Filter the rectangle [y0,y1) x [x0,x1) of `in` into `out`.
 * Reads neighbours outside the rectangle from `in` (clamped at image edges).
 * This is the shared inner kernel used by the sequential and parallel loops. */
void filter_region(const Image *in, Image *out, FilterType f, int y0, int y1,
                   int x0, int x1);

/* Sequential baseline: one loop over all output rows. */
void filter_sequential(const Image *in, Image *out, FilterType f);

/* OpenMP version, output rows divided among `threads` threads
 * (#pragma omp parallel for schedule(static)). */
void filter_parallel_rows(const Image *in, Image *out, FilterType f, int threads);

/* OpenMP version, output split into tile x tile blocks; blocks divided among
 * threads with #pragma omp parallel for collapse(2) schedule(static). */
void filter_parallel_tiles(const Image *in, Image *out, FilterType f, int threads,
                           int tile);

/* Independent, deliberately naive reference used only for verification:
 * generic 3x3 convolution with an explicit clamped pixel accessor. */
void filter_reference(const Image *in, Image *out, FilterType f);

#endif
