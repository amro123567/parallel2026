CSC447 Fall 2026 - Creative Space Project 3: Parallel Image Filtering (OpenMP)
==========================================================================

Group: <group name>
Members: <name 1 / ID>, <name 2 / ID>, <name 3 / ID>, <name 4 / ID>

What it does
------------
Applies a 3x3 box blur or a 3x3 sharpening filter to one large image.
There is a sequential version and an OpenMP version (#pragma omp parallel for),
and the outputs are checked to be bit-identical.

  Box blur : kernel 1/9 * [1 1 1; 1 1 1; 1 1 1]
             out = (S + 4) / 9   (integer division = round half up), range 0..255
  Sharpen  : kernel [0 -1 0; -1 5 -1; 0 -1 0]
             out = clamp(S, 0, 255) (exact integer arithmetic, no rounding)
  Edges    : clamp-to-edge (replicate the nearest border row/column)
  Channels : R, G, B (or grey) filtered independently, 8 bits per sample
  Buffers  : read-only input buffer, separate output buffer

Parallel work division (the -s option):
  rows  : #pragma omp parallel for schedule(static) over output rows (default)
  tiles : output split into T x T tiles, #pragma omp parallel for collapse(2)
          schedule(static) over the tiles (-T sets T, default 128)
Each thread writes only its own output rows/tiles and reads any neighbouring
input pixels it needs (including across tile boundaries) from the shared input.

Directory layout
----------------
  src/image.[ch]     PGM/PPM (P5/P6) reading and writing, no external library
  src/filter.[ch]    kernels: filter_sequential, filter_parallel_rows,
                     filter_parallel_tiles, and an independent naive
                     filter_reference used only by the tests
  src/imgfilter.c    main application: load -> filter -> save, with timing
  src/imgcmp.c       compares two images pixel by pixel
  src/verify.c       exhaustive correctness test
  src/timer.h        wall-clock timer (clock_gettime CLOCK_MONOTONIC)
  scripts/imgtool.py       makes test images; converts PNG/JPEG <-> PPM (Pillow)
  scripts/run_benchmarks.py  runs the main experiments -> results/*.csv
  scripts/plot_results.py    makes the figures and table -> results/
  scripts/demo.sh            live demonstration script
  Makefile

Dependencies
------------
  - Linux, gcc with OpenMP support (tested: gcc 13.3, Ubuntu 24.04)
  - make
  - Python 3 with Pillow, only for making/converting images and for plots
    (Ubuntu: sudo apt install python3-pil)

Build
-----
  make                 # builds bin/imgfilter, bin/imgcmp, bin/verify

Input preparation
-----------------
  make images          # makes 4 synthetic test images in images/:
                       #   1280x720, 1920x1080, 3840x2160, 7680x4320 (RGB PPM)
  # To use a Creative Space sample photo (or any PNG/JPEG) instead:
  python3 scripts/imgtool.py convert photo.jpg images/photo.ppm

Run
---
  ./bin/imgfilter -i INPUT.ppm -o OUTPUT.ppm -f blur|sharpen
                  [-m seq|par] [-t THREADS] [-s rows|tiles] [-T TILE] [--csv]

  Examples:
  ./bin/imgfilter -i images/uhd_3840x2160.ppm -o seq.ppm -f blur -m seq
  ./bin/imgfilter -i images/uhd_3840x2160.ppm -o par.ppm -f blur -m par -t 4
  ./bin/imgfilter -i images/uhd_3840x2160.ppm -o tiles.ppm -f sharpen -t 8 -s tiles -T 128
  python3 scripts/imgtool.py topng par.ppm par.png      # to view the result

Reproduce one correctness test
------------------------------
  ./bin/imgfilter -i images/uhd_3840x2160.ppm -o seq.ppm -f sharpen -m seq
  ./bin/imgfilter -i images/uhd_3840x2160.ppm -o par.ppm -f sharpen -m par -t 8
  ./bin/imgcmp seq.ppm par.ppm          # prints IDENTICAL, exit status 0

Full test suite:
  make test            # = ./bin/verify images/*.ppm
It checks, for both filters and every sample of every image (borders included):
  * hand-computed values on a 3x3 image (centre, corner and edge pixels)
  * sequential == independent naive reference implementation
  * parallel == sequential for 1,2,3,4,7,8,16 threads, rows and tiles
    (tile sizes 1, 16, 64, 128)
  * output buffer pre-filled with a sentinel, so a pixel nobody writes fails
  * input buffer unchanged after filtering
  * sizes include 1x1, 7x1, 1x7, 2x2, odd sizes, greyscale and RGB, and more
    threads than rows

Reproduce the main experiments
------------------------------
  make images
  make bench           # = python3 scripts/run_benchmarks.py (about 5 minutes)
  make plots           # = python3 scripts/plot_results.py
  Options: python3 scripts/run_benchmarks.py --reps 7 --threads 1,2,4,6,8 --tile 128

  Worker settings: threads 1, 2, 4, 6, 8 (machine has 4 cores / 8 hardware
  threads), rows and 128x128 tiles, 7 repetitions per configuration, runs
  interleaved; medians reported. Every run is a separate process.
  Benchmark outputs are saved to /dev/shm (RAM-backed tmpfs; --outdir to
  change) so disk write-back of 100 MB files does not add noise; inputs are
  read through the warm page cache. imgfilter itself writes wherever -o says.

  Outputs: results/raw.csv (every run), results/summary.csv (medians, speedup,
  throughput), results/machine.txt, results/fig*.png, results/results_table.md

Timing boundary
---------------
Application time: the timer starts just before the input image is read and
stops after the output file has been written and closed. It includes file
I/O, output allocation, OpenMP thread-team creation and the end-of-loop
barrier. Argument parsing, correctness checks and printing are outside it.
The filter-only time (just the filter loop) is reported too.
Speedup = sequential median time / parallel median time for the same image,
filter and timing boundary. Throughput = images/s (application) and
megapixels/s of input pixels (input and output have the same size).

Live demo
---------
  ./scripts/demo.sh [image.ppm] [blur|sharpen]

Report and submission
---------------------
  report/report.html       report source (edit names/IDs/contributions here)
  report/Report_draft.pdf  rendered draft (4 pages, A4, 11 pt)
  Re-render after editing:
    google-chrome --headless=new --no-pdf-header-footer \
      --print-to-pdf=report/Report.pdf "file://$PWD/report/report.html"
  Then: make dist GROUP=YourGroupName  -> dist/CSC447_Project03_YourGroupName.zip
  (contains Report.pdf, src/, scripts/, Makefile, README.txt, results/;
   test images are not included - regenerate them with `make images`)
