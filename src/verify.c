/* verify.c - exhaustive correctness test.
 *
 *   verify [image.ppm ...]
 *
 * For each test image (built-in random images of many sizes, including
 * degenerate 1-pixel-wide/high images and odd sizes, plus any files given on
 * the command line) and for both filters:
 *   1. sequential output  == naive reference output   (every sample)
 *   2. parallel output    == sequential output        (every sample)
 *      for thread counts 1,2,3,4,7,8,16 and for both row and tile division
 *      (tile sizes 1, 16, 64, 128).
 * Border pixels are included in every comparison. Before each parallel run
 * the output buffer is filled with a sentinel pattern, so a pixel that no
 * thread writes is detected.
 * Exit status 0 = all tests passed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filter.h"
#include "image.h"

static long g_tests = 0, g_failures = 0;
static unsigned long long g_samples = 0;

static size_t count_diff(const Image *a, const Image *b, size_t *first)
{
    size_t n = image_bytes(a), d = 0;
    for (size_t i = 0; i < n; i++)
        if (a->data[i] != b->data[i]) {
            if (!d) *first = i;
            d++;
        }
    return d;
}

static void check(const char *what, const Image *expect, const Image *got,
                  const char *label)
{
    size_t first = 0, d = count_diff(expect, got, &first);
    g_tests++;
    g_samples += image_bytes(expect);
    if (d) {
        size_t p = first / expect->channels;
        g_failures++;
        printf("  FAIL %-36s %s: %zu samples differ (first x=%zu y=%zu)\n", label,
               what, d, p % expect->width, p / expect->width);
    }
}

static void test_image(const Image *in, const char *label)
{
    static const int threads[] = {1, 2, 3, 4, 7, 8, 16};
    static const int tiles[] = {1, 16, 64, 128};
    const int nt = sizeof threads / sizeof *threads;
    const int ntl = sizeof tiles / sizeof *tiles;
    long before = g_failures;

    Image ref, seq, par;
    image_alloc(&ref, in->width, in->height, in->channels);
    image_alloc(&seq, in->width, in->height, in->channels);
    image_alloc(&par, in->width, in->height, in->channels);
    size_t n = image_bytes(in);

    /* copy of input to prove the filters never modify it */
    uint8_t *orig = malloc(n);
    memcpy(orig, in->data, n);

    for (int f = 0; f < 2; f++) {
        FilterType ft = (FilterType)f;
        char what[96];

        filter_reference(in, &ref, ft);
        memset(seq.data, 0xA5, n);
        filter_sequential(in, &seq, ft);
        snprintf(what, sizeof what, "%s seq vs reference", filter_name(ft));
        check(what, &ref, &seq, label);

        for (int t = 0; t < nt; t++) {
            memset(par.data, 0xA5, n);
            filter_parallel_rows(in, &par, ft, threads[t]);
            snprintf(what, sizeof what, "%s rows t=%d", filter_name(ft), threads[t]);
            check(what, &seq, &par, label);

            for (int k = 0; k < ntl; k++) {
                /* tile size 1 is very slow on big images; limit it */
                if (tiles[k] == 1 && n > 2000000)
                    continue;
                memset(par.data, 0x5A, n);
                filter_parallel_tiles(in, &par, ft, threads[t], tiles[k]);
                snprintf(what, sizeof what, "%s tiles%d t=%d", filter_name(ft),
                         tiles[k], threads[t]);
                check(what, &seq, &par, label);
            }
        }
    }
    g_tests++;
    if (memcmp(orig, in->data, n) != 0) {
        g_failures++;
        printf("  FAIL %-36s input buffer was modified\n", label);
    }
    printf("%-4s %-36s\n", g_failures == before ? "ok" : "FAIL", label);

    free(orig);
    image_free(&ref);
    image_free(&seq);
    image_free(&par);
}

/* Small hand-checked case: 3x3 greyscale image, results computed by hand. */
static void test_hand_computed(void)
{
    /*   input        blur (clamp edges)     sharpen
     *  10 20 30
     *  40 50 60
     *  70 80 90
     * centre blur   = (10+20+30+40+50+60+70+80+90 + 4)/9 = 454/9 = 50
     * top-left blur: neighbours with replication
     *   rows {10,10,20},{10,10,20},{40,40,50} -> 210 -> (214)/9 = 23
     * centre sharpen = 5*50 - 20 - 80 - 40 - 60 = 50
     * top-left sharpen = 5*10 - 10(up,clamped) - 40 - 10(left,clamped) - 20 = -30 -> 0
     * bottom-right sharpen = 5*90 - 60 - 90 - 80 - 90 = 130
     */
    Image in, out;
    image_alloc(&in, 3, 3, 1);
    image_alloc(&out, 3, 3, 1);
    for (int i = 0; i < 9; i++) in.data[i] = (uint8_t)(10 * (i + 1));

    struct { FilterType f; int idx; int expect; } cases[] = {
        {FILTER_BLUR, 4, 50}, {FILTER_BLUR, 0, 23},
        {FILTER_SHARPEN, 4, 50}, {FILTER_SHARPEN, 0, 0}, {FILTER_SHARPEN, 8, 130},
    };
    long before = g_failures;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        filter_parallel_rows(&in, &out, cases[i].f, 2);
        g_tests++;
        if (out.data[cases[i].idx] != cases[i].expect) {
            g_failures++;
            printf("  FAIL hand-computed %s pixel %d: got %d expected %d\n",
                   filter_name(cases[i].f), cases[i].idx, out.data[cases[i].idx],
                   cases[i].expect);
        }
    }
    printf("%-4s %-36s\n", g_failures == before ? "ok" : "FAIL",
           "hand-computed 3x3 values");
    image_free(&in);
    image_free(&out);
}

int main(int argc, char **argv)
{
    static const int sizes[][3] = {
        {1, 1, 1},     {1, 1, 3},     {7, 1, 3},      {1, 7, 3},
        {2, 2, 1},     {3, 3, 3},     {5, 4, 3},      {17, 13, 1},
        {64, 64, 3},   {129, 67, 3},  {640, 480, 3},  {1280, 720, 3},
        {1920, 1080, 3}, {1001, 777, 1},
    };
    char label[256];

    test_hand_computed();

    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        Image img;
        image_alloc(&img, sizes[i][0], sizes[i][1], sizes[i][2]);
        image_fill_random(&img, 1234u + (unsigned)i);
        snprintf(label, sizeof label, "random %dx%d c=%d", sizes[i][0],
                 sizes[i][1], sizes[i][2]);
        test_image(&img, label);
        image_free(&img);
    }

    for (int i = 1; i < argc; i++) {
        Image img;
        if (image_read_pnm(argv[i], &img)) {
            g_failures++;
            continue;
        }
        snprintf(label, sizeof label, "%s (%dx%d)", argv[i], img.width, img.height);
        test_image(&img, label);
        image_free(&img);
    }

    printf("\n%ld comparisons, %llu samples checked, %ld failure%s\n", g_tests,
           g_samples, g_failures, g_failures == 1 ? "" : "s");
    printf("%s\n", g_failures ? "VERIFY FAILED" : "ALL TESTS PASSED");
    return g_failures ? 1 : 0;
}
