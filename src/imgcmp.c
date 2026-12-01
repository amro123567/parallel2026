/* imgcmp.c - compare two PGM/PPM files pixel by pixel.
 *
 *   imgcmp a.ppm b.ppm
 *
 * Exit status 0 if every sample is identical, 1 if any differ, 2 on error.
 * Used in the live demo to show that sequential and parallel outputs agree.
 */
#include <stdio.h>
#include <stdlib.h>

#include "image.h"

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: %s a.ppm b.ppm\n", argv[0]);
        return 2;
    }
    Image a = {0}, b = {0};
    if (image_read_pnm(argv[1], &a) || image_read_pnm(argv[2], &b))
        return 2;
    if (a.width != b.width || a.height != b.height || a.channels != b.channels) {
        printf("DIFFERENT: sizes %dx%dx%d vs %dx%dx%d\n", a.width, a.height,
               a.channels, b.width, b.height, b.channels);
        return 1;
    }
    size_t n = image_bytes(&a), diff = 0, first = 0;
    int maxd = 0;
    for (size_t i = 0; i < n; i++) {
        int d = abs((int)a.data[i] - (int)b.data[i]);
        if (d) {
            if (!diff) first = i;
            diff++;
            if (d > maxd) maxd = d;
        }
    }
    size_t pixels = (size_t)a.width * a.height;
    if (diff == 0) {
        printf("IDENTICAL: all %zu pixels (%zu samples) match\n", pixels, n);
    } else {
        size_t p = first / a.channels;
        printf("DIFFERENT: %zu of %zu samples differ (max |diff| %d), first at "
               "x=%zu y=%zu\n",
               diff, n, maxd, p % a.width, p / a.width);
    }
    image_free(&a);
    image_free(&b);
    return diff ? 1 : 0;
}
