#!/usr/bin/env python3
"""Run the main experiments for CSC447 Project 3 (standard library only).

Every measurement is a separate run of bin/imgfilter, so each one is a full
application run: load -> filter -> save, including OpenMP thread-team creation.
Runs are interleaved (all configurations once, then repeat) so that slow drift
in machine state affects every configuration equally.

  python3 scripts/run_benchmarks.py [--reps 7] [--threads 1,2,4,6,8]
                                    [--tile 128] [--outdir DIR] [images ...]

Output images go to /dev/shm (RAM-backed tmpfs) by default: writing 100 MB
files to a laptop disk makes save times depend on kernel write-back, which
adds noise unrelated to the filter. Input images are read through the page
cache (warm after the first run).

Outputs:
  results/raw.csv      one line per run
  results/summary.csv  medians, speedup and throughput per configuration
"""
import argparse
import csv
import glob
import os
import platform
import statistics
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "bin", "imgfilter")
FIELDS = ["file", "width", "height", "channels", "filter", "mode", "threads",
          "tile", "load_s", "kernel_s", "save_s", "app_s"]


def run(img, flt, mode, threads, tile, outdir):
    # one file, overwritten by every run, so at most one output is kept in RAM
    out = os.path.join(outdir, "out.ppm")
    # Remove the previous output first (outside the timed interval): otherwise
    # truncating a leftover 100 MB file is charged to the next run's save time.
    try:
        os.remove(out)
    except OSError:
        pass
    cmd = [BIN, "-i", img, "-o", out, "-f", flt, "--csv"]
    if mode == "seq":
        cmd += ["-m", "seq"]
    else:
        cmd += ["-m", "par", "-t", str(threads), "-s", mode, "-T", str(tile)]
    line = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    return dict(zip(FIELDS, line.strip().split(",")))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--reps", type=int, default=7)
    ap.add_argument("--threads", default="1,2,4,6,8")
    ap.add_argument("--tile", type=int, default=128)
    ap.add_argument("--outdir", default="/dev/shm/csc447_p3_out"
                    if os.path.isdir("/dev/shm") else os.path.join(ROOT, "results", "out"),
                    help="where output images are saved (default: RAM-backed "
                         "/dev/shm, so disk write-back does not add noise)")
    ap.add_argument("images", nargs="*")
    a = ap.parse_args()

    images = a.images or sorted(glob.glob(os.path.join(ROOT, "images", "*.ppm")),
                                key=os.path.getsize)
    if not images:
        sys.exit("no images: run `make images` first")
    threads = [int(t) for t in a.threads.split(",")]
    outdir = a.outdir
    os.makedirs(outdir, exist_ok=True)

    configs = []
    for img in images:
        for flt in ("blur", "sharpen"):
            configs.append((img, flt, "seq", 1))
            for mode in ("rows", "tiles"):
                for t in threads:
                    configs.append((img, flt, mode, t))

    rows = []
    total = len(configs) * a.reps
    for rep in range(a.reps):
        for i, (img, flt, mode, t) in enumerate(configs):
            r = run(img, flt, mode, t, a.tile, outdir)
            r["rep"] = rep
            rows.append(r)
            done = rep * len(configs) + i + 1
            print(f"\r{done}/{total} runs", end="", flush=True)
    print()
    try:
        os.remove(os.path.join(outdir, "out.ppm"))
    except OSError:
        pass

    raw_path = os.path.join(ROOT, "results", "raw.csv")
    with open(raw_path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS + ["rep"])
        w.writeheader()
        w.writerows(rows)

    # ---- summary: medians, speedup vs sequential median ----
    groups = {}
    for r in rows:
        key = (r["file"], r["filter"], r["mode"], int(r["threads"]))
        groups.setdefault(key, []).append(r)

    summary = []
    for (img, flt, mode, t), rs in groups.items():
        med = {k: statistics.median(float(r[k]) for r in rs)
               for k in ("load_s", "kernel_s", "save_s", "app_s")}
        seq = groups[(img, flt, "seq", 1)]
        seq_app = statistics.median(float(r["app_s"]) for r in seq)
        seq_kernel = statistics.median(float(r["kernel_s"]) for r in seq)
        w, h = int(rs[0]["width"]), int(rs[0]["height"])
        mp = w * h / 1e6
        summary.append({
            "image": os.path.basename(img), "width": w, "height": h,
            "megapixels": round(mp, 3), "filter": flt, "mode": mode,
            "threads": t,
            "load_s": med["load_s"], "kernel_s": med["kernel_s"],
            "save_s": med["save_s"], "app_s": med["app_s"],
            "app_speedup": seq_app / med["app_s"],
            "kernel_speedup": seq_kernel / med["kernel_s"],
            "app_images_per_s": 1.0 / med["app_s"],
            "app_mp_per_s": mp / med["app_s"],
            "kernel_mp_per_s": mp / med["kernel_s"],
            "runs": len(rs),
        })
    order = {"seq": 0, "rows": 1, "tiles": 2}
    summary.sort(key=lambda s: (s["megapixels"], s["filter"], order[s["mode"]],
                                s["threads"]))
    sum_path = os.path.join(ROOT, "results", "summary.csv")
    with open(sum_path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(summary[0].keys()))
        w.writeheader()
        for s in summary:
            w.writerow({k: (f"{v:.6f}" if isinstance(v, float) else v)
                        for k, v in s.items()})

    with open(os.path.join(ROOT, "results", "machine.txt"), "w") as f:
        f.write(f"platform: {platform.platform()}\n")
        try:
            cpu = subprocess.run(["lscpu"], capture_output=True, text=True).stdout
            f.write(cpu)
        except OSError:
            pass
        cc = subprocess.run(["gcc", "--version"], capture_output=True, text=True)
        f.write("\n" + cc.stdout.splitlines()[0] + "\n")
        f.write(f"repetitions per configuration: {a.reps}\n")
        f.write(f"tile size (tiles mode): {a.tile}\n")
        f.write(f"output directory: {outdir}\n")
    print(f"wrote {raw_path}\nwrote {sum_path}")


if __name__ == "__main__":
    main()
