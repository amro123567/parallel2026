/* imgfilter.c - command-line application: load -> filter -> save.
 *
 *   imgfilter -i in.ppm -o out.ppm -f blur|sharpen [-m seq|par] [-t threads]
 *             [-s rows|tiles] [-T tile] [--csv]
 *
 * Timing boundary (application time): the timer starts immediately before the
 * input image is read and stops after the output file has been written and
 * closed. It therefore includes file I/O, OpenMP thread-team creation and the
 * implicit barrier. Argument parsing and the final printing are outside it.
 * The filter-only time (kernel) is measured separately inside that interval.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filter.h"
#include "image.h"
#include "timer.h"

static void usage(const char *prog)
{
    fprintf(stderr,
            "usage: %s -i input.ppm -o output.ppm -f blur|sharpen\n"
            "          [-m seq|par] [-t threads] [-s rows|tiles] [-T tile] [--csv]\n"
            "  -m   seq = sequential baseline, par = OpenMP (default par)\n"
            "  -t   OpenMP team size (default 4)\n"
            "  -s   work division for par: rows (default) or tiles\n"
            "  -T   tile edge in pixels for -s tiles (default 128)\n"
            "  --csv  print one machine-readable line instead of a report\n",
            prog);
}

int main(int argc, char **argv)
{
    const char *in_path = NULL, *out_path = NULL;
    FilterType f = FILTER_BLUR;
    int have_filter = 0, parallel = 1, threads = 4, tile = 128, csv = 0;
    Schedule sched = SCHED_ROWS;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--csv")) { csv = 1; continue; }
        if (!strcmp(a, "-h") || !strcmp(a, "--help")) { usage(argv[0]); return 0; }
        if (!v) { usage(argv[0]); return 2; }
        if (!strcmp(a, "-i")) in_path = v;
        else if (!strcmp(a, "-o")) out_path = v;
        else if (!strcmp(a, "-f")) {
            if (filter_parse(v, &f)) { fprintf(stderr, "bad filter '%s'\n", v); return 2; }
            have_filter = 1;
        } else if (!strcmp(a, "-m")) {
            if (!strcmp(v, "seq")) parallel = 0;
            else if (!strcmp(v, "par")) parallel = 1;
            else { fprintf(stderr, "bad mode '%s'\n", v); return 2; }
        } else if (!strcmp(a, "-t")) threads = atoi(v);
        else if (!strcmp(a, "-s")) {
            if (schedule_parse(v, &sched)) { fprintf(stderr, "bad schedule '%s'\n", v); return 2; }
        } else if (!strcmp(a, "-T")) tile = atoi(v);
        else { usage(argv[0]); return 2; }
        i++;
    }
    if (!in_path || !out_path || !have_filter || threads < 1 || tile < 1) {
        usage(argv[0]);
        return 2;
    }
    if (!parallel)
        threads = 1;

    Image in = {0}, out = {0};

    /* ===== timed application interval begins ===== */
    double t0 = wall_seconds();
    if (image_read_pnm(in_path, &in))
        return 1;
    double t1 = wall_seconds();
    if (image_alloc(&out, in.width, in.height, in.channels)) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    double t2 = wall_seconds();
    if (!parallel)
        filter_sequential(&in, &out, f);
    else if (sched == SCHED_ROWS)
        filter_parallel_rows(&in, &out, f, threads);
    else
        filter_parallel_tiles(&in, &out, f, threads, tile);
    double t3 = wall_seconds();
    if (image_write_pnm(out_path, &out))
        return 1;
    double t4 = wall_seconds();
    /* ===== timed application interval ends ===== */

    double app = t4 - t0, kernel = t3 - t2;
    double mpix = (double)in.width * in.height / 1e6;  /* input = output pixels */
    const char *mode = parallel ? schedule_name(sched) : "seq";

    if (csv) {
        /* file,width,height,channels,filter,mode,threads,tile,load_s,kernel_s,save_s,app_s */
        printf("%s,%d,%d,%d,%s,%s,%d,%d,%.6f,%.6f,%.6f,%.6f\n", in_path, in.width,
               in.height, in.channels, filter_name(f), mode, threads,
               parallel && sched == SCHED_TILES ? tile : 0, t1 - t0, kernel,
               t4 - t3, app);
    } else {
        printf("input      : %s (%d x %d, %d channel%s, %.2f MP)\n", in_path,
               in.width, in.height, in.channels, in.channels > 1 ? "s" : "", mpix);
        printf("filter     : %s\n", filter_name(f));
        if (parallel)
            printf("version    : OpenMP parallel for, %d thread%s, %s division\n",
                   threads, threads > 1 ? "s" : "", mode);
        else
            printf("version    : sequential\n");
        if (sched == SCHED_TILES && parallel)
            printf("tile size  : %d x %d\n", tile, tile);
        printf("load       : %.4f s\n", t1 - t0);
        printf("filter     : %.4f s  (%.1f MP/s, input pixels)\n", kernel,
               mpix / kernel);
        printf("save       : %.4f s\n", t4 - t3);
        printf("application: %.4f s  (throughput %.2f images/s)\n", app, 1.0 / app);
        printf("output     : %s\n", out_path);
    }

    image_free(&in);
    image_free(&out);
    return 0;
}
