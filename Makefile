# CSC447 Project 3 - Parallel image filtering with OpenMP
CC      ?= gcc
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -D_POSIX_C_SOURCE=200809L
OMP     := -fopenmp
BIN     := bin

COMMON  := src/image.c src/filter.c
HEADERS := src/image.h src/filter.h src/timer.h

all: $(BIN)/imgfilter $(BIN)/imgcmp $(BIN)/verify

$(BIN):
	mkdir -p $(BIN)

$(BIN)/imgfilter: src/imgfilter.c $(COMMON) $(HEADERS) | $(BIN)
	$(CC) $(CFLAGS) $(OMP) -o $@ src/imgfilter.c $(COMMON)

$(BIN)/imgcmp: src/imgcmp.c src/image.c src/image.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ src/imgcmp.c src/image.c

$(BIN)/verify: src/verify.c $(COMMON) $(HEADERS) | $(BIN)
	$(CC) $(CFLAGS) $(OMP) -o $@ src/verify.c $(COMMON)

# Generate the synthetic test images (needs Python 3 + Pillow)
images:
	python3 scripts/imgtool.py gen images

test: all
	./$(BIN)/verify $(wildcard images/*.ppm)

bench: all
	python3 scripts/run_benchmarks.py

plots:
	python3 scripts/plot_results.py

# Submission ZIP: make dist GROUP=YourGroupName  (put the final report in report/Report.pdf)
GROUP ?= GroupName
dist:
	@test -f report/Report.pdf || { echo "missing report/Report.pdf"; exit 1; }
	rm -rf dist && mkdir -p dist/CSC447_Project03_$(GROUP)
	cp -r src scripts Makefile README.txt report/Report.pdf dist/CSC447_Project03_$(GROUP)/
	mkdir -p dist/CSC447_Project03_$(GROUP)/results
	cp results/*.csv results/*.png results/*.md results/machine.txt dist/CSC447_Project03_$(GROUP)/results/
	cd dist && zip -qr CSC447_Project03_$(GROUP).zip CSC447_Project03_$(GROUP)
	@echo "wrote dist/CSC447_Project03_$(GROUP).zip"

clean:
	rm -rf $(BIN) results/out results/demo

.PHONY: all images test bench plots dist clean
