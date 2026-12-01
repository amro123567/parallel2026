#!/usr/bin/env python3
"""Make the report figures and results table from results/summary.csv.

Needs only Pillow (no matplotlib). Writes into results/:
  fig1_kernel_speedup.png    filter-only speedup vs threads (row division)
  fig2_app_speedup.png       full application speedup vs threads
  fig3_throughput_size.png   filter throughput (MP/s) vs workload size
  fig4_rows_vs_tiles.png     rows vs tiles division, largest image
  results_table.md           compact table for the report
"""
import csv
import os

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(ROOT, "results")

# Reference categorical palette, fixed order (light mode, for print)
SERIES = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#e87ba4", "#008300"]
SURFACE = "#fcfcfb"
TEXT = "#0b0b0b"
TEXT2 = "#52514e"
GRID = "#e4e3df"
AXIS = "#a3a29c"
IDEAL = "#8a8983"

S = 2  # supersampling factor for crisp lines

FONT_DIR = "/usr/share/fonts/truetype/dejavu"


def font(size, bold=False):
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    try:
        return ImageFont.truetype(os.path.join(FONT_DIR, name), size * S)
    except OSError:
        return ImageFont.load_default()


def load():
    with open(os.path.join(RES, "summary.csv")) as f:
        rows = list(csv.DictReader(f))
    for r in rows:
        for k in ("width", "height", "threads", "runs"):
            r[k] = int(r[k])
        for k in ("megapixels", "load_s", "kernel_s", "save_s", "app_s",
                  "app_speedup", "kernel_speedup", "app_images_per_s",
                  "app_mp_per_s", "kernel_mp_per_s"):
            r[k] = float(r[k])
    return rows


def res_label(r):
    return f"{r['width']}x{r['height']}"


def nice_ticks(lo, hi, n=5):
    span = hi - lo
    raw = span / n
    mag = 10 ** len(str(int(raw))) / 10 if raw >= 1 else 0.1
    for m in (1, 2, 2.5, 5, 10):
        step = m * mag
        if span / step <= n:
            break
    t = (lo // step) * step
    ticks = []
    while t <= hi + 1e-9:
        if t >= lo - 1e-9:
            ticks.append(round(t, 6))
        t += step
    return ticks


class Panel:
    """One line-chart panel drawn into a region of a canvas."""

    def __init__(self, draw, box, title, xlabel, ylabel, xs, xticklabels,
                 ymax, ymin=0.0, numeric=False):
        self.d = draw
        x0, y0, x1, y1 = [v * S for v in box]
        self.title, self.xlabel, self.ylabel = title, xlabel, ylabel
        self.xs, self.xtl = xs, xticklabels
        self.ymin, self.ymax = ymin, ymax
        self.numeric = numeric  # x positions proportional to value, not index
        # plot area inside the panel box
        self.px0, self.py0 = x0 + 62 * S, y0 + 34 * S
        self.px1, self.py1 = x1 - 128 * S, y1 - 48 * S
        self.box = (x0, y0, x1, y1)

    def X(self, i):
        n = len(self.xs)
        if self.numeric:
            lo, hi = self.xs[0], self.xs[-1]
            return self.px0 + (self.px1 - self.px0) * (self.xs[i] - lo) / (hi - lo)
        return self.px0 + (self.px1 - self.px0) * (i / (n - 1) if n > 1 else 0.5)

    def Y(self, v):
        return self.py1 - (self.py1 - self.py0) * (v - self.ymin) / (self.ymax - self.ymin)

    def axes(self):
        d = self.d
        x0, y0, _, _ = self.box
        d.text((x0 + 4 * S, y0 + 4 * S), self.title, fill=TEXT, font=font(14, True))
        for t in nice_ticks(self.ymin, self.ymax):
            y = self.Y(t)
            d.line([(self.px0, y), (self.px1, y)], fill=GRID, width=1 * S)
            lbl = f"{t:g}"
            w = d.textlength(lbl, font=font(11))
            d.text((self.px0 - w - 8 * S, y - 7 * S), lbl, fill=TEXT2, font=font(11))
        d.line([(self.px0, self.py1), (self.px1, self.py1)], fill=AXIS, width=1 * S)
        for i, lbl in enumerate(self.xtl):
            x = self.X(i)
            d.line([(x, self.py1), (x, self.py1 + 4 * S)], fill=AXIS, width=1 * S)
            w = d.textlength(lbl, font=font(11))
            d.text((x - w / 2, self.py1 + 7 * S), lbl, fill=TEXT2, font=font(11))
        w = d.textlength(self.xlabel, font=font(12))
        d.text(((self.px0 + self.px1) / 2 - w / 2, self.py1 + 26 * S), self.xlabel,
               fill=TEXT2, font=font(12))
        # rotated y label
        f = font(12)
        tw = int(d.textlength(self.ylabel, font=f)) + 4
        tmp = Image.new("RGBA", (tw, 18 * S), (0, 0, 0, 0))
        ImageDraw.Draw(tmp).text((0, 0), self.ylabel, fill=TEXT2, font=f)
        tmp = tmp.rotate(90, expand=True)
        self.d._image.paste(tmp, (int(x0 + 2 * S),
                                  int((self.py0 + self.py1) / 2 - tmp.height / 2)), tmp)

    def vmark(self, i, text):
        """Thin vertical reference line at x index i with a small caption."""
        x = self.X(i)
        for y in range(int(self.py0), int(self.py1), 8 * S):
            self.d.line([(x, y), (x, min(y + 4 * S, self.py1))], fill=AXIS, width=S)
        self.d.text((x + 4 * S, self.py0 - 2 * S), text, fill=TEXT2, font=font(10))

    def line(self, values, color, label=None, dashed=False, marker=True):
        pts = [(self.X(i), self.Y(v)) for i, v in enumerate(values) if v is not None]
        d = self.d
        if dashed:
            for (ax, ay), (bx, by) in zip(pts, pts[1:]):
                n = 14
                for k in range(0, n, 2):
                    t0, t1 = k / n, (k + 1) / n
                    d.line([(ax + (bx - ax) * t0, ay + (by - ay) * t0),
                            (ax + (bx - ax) * t1, ay + (by - ay) * t1)],
                           fill=color, width=int(1.5 * S))
        else:
            d.line(pts, fill=color, width=2 * S, joint="curve")
        if marker:
            r = 4.5 * S
            for x, y in pts:
                d.ellipse([x - r - S, y - r - S, x + r + S, y + r + S], fill=SURFACE)
                d.ellipse([x - r, y - r, x + r, y + r], fill=color)
        if label:
            x, y = pts[-1]
            return (x + 10 * S, y, label)
        return None

    def end_labels(self, labels):
        """Direct labels at line ends, nudged apart so they never overlap."""
        labels = sorted(labels, key=lambda t: t[1])
        gap = 15 * S
        for i in range(1, len(labels)):
            if labels[i][1] - labels[i - 1][1] < gap:
                labels[i] = (labels[i][0], labels[i - 1][1] + gap, labels[i][2])
        for x, y, text in labels:
            self.d.text((x, y - 7 * S), text, fill=TEXT2, font=font(11))


def canvas(w, h):
    img = Image.new("RGB", (w * S, h * S), SURFACE)
    return img, ImageDraw.Draw(img)


def legend(d, x, y, items):
    """items: list of (label, color, dashed)"""
    x *= S
    y *= S
    for label, color, dashed in items:
        if dashed:
            for k in range(0, 4):
                d.line([(x + k * 6 * S, y + 7 * S), (x + k * 6 * S + 3 * S, y + 7 * S)],
                       fill=color, width=int(1.5 * S))
        else:
            d.line([(x, y + 7 * S), (x + 22 * S, y + 7 * S)], fill=color, width=2 * S)
            d.ellipse([x + 7 * S, y + 3 * S, x + 15 * S, y + 11 * S], fill=color)
        d.text((x + 28 * S, y), label, fill=TEXT, font=font(11))
        x += (28 + d.textlength(label, font=font(11)) / S + 22) * S


def save(img, name):
    img = img.resize((img.width // S, img.height // S), Image.LANCZOS)
    path = os.path.join(RES, name)
    img.save(path, dpi=(150, 150))
    print("wrote", path)


def speedup_figure(rows, key, title, name):
    images = sorted({(r["megapixels"], res_label(r)) for r in rows})
    threads = sorted({r["threads"] for r in rows if r["mode"] == "rows"})
    ymax = max(max(threads), max(r[key] for r in rows if r["mode"] == "rows")) * 1.05
    img, d = canvas(1200, 430)
    d.text((16 * S, 10 * S), title, fill=TEXT, font=font(16, True))
    items = [(lbl, SERIES[i], False) for i, (_, lbl) in enumerate(images)]
    items.append(("ideal (linear)", IDEAL, True))
    legend(d, 18, 36, items)
    for p, flt in enumerate(("blur", "sharpen")):
        pan = Panel(d, (10 + p * 595, 60, 595 + p * 595, 420),
                    f"3x3 {'box blur' if flt == 'blur' else 'sharpen'}",
                    "OpenMP threads (row division)", "speedup (seq median / par median)",
                    threads, [str(t) for t in threads], ymax, numeric=True)
        pan.axes()
        if 4 in threads:
            pan.vmark(threads.index(4), "4 physical cores")
        pan.line(threads, IDEAL, dashed=True, marker=False)
        labels = []
        for i, (mp, lbl) in enumerate(images):
            vals = []
            for t in threads:
                m = [r for r in rows if r["megapixels"] == mp and r["filter"] == flt
                     and r["mode"] == "rows" and r["threads"] == t]
                vals.append(m[0][key] if m else None)
            labels.append(pan.line(vals, SERIES[i], f"{lbl}  {vals[-1]:.2f}x"))
        pan.end_labels(labels)
    save(img, name)


def throughput_figure(rows, name):
    images = sorted({(r["megapixels"], res_label(r)) for r in rows})
    threads = sorted({r["threads"] for r in rows if r["mode"] == "rows"})
    picks = [("sequential", "seq", 1)] + [(f"{t} threads", "rows", t)
                                          for t in threads if t in (2, 4, 8)]
    ymax = max(r["kernel_mp_per_s"] for r in rows) * 1.1
    img, d = canvas(1200, 430)
    d.text((16 * S, 10 * S), "Filter throughput vs workload size", fill=TEXT,
           font=font(16, True))
    legend(d, 18, 36, [(p[0], SERIES[i], False) for i, p in enumerate(picks)])
    for p, flt in enumerate(("blur", "sharpen")):
        pan = Panel(d, (10 + p * 595, 60, 595 + p * 595, 420),
                    f"3x3 {'box blur' if flt == 'blur' else 'sharpen'}",
                    "image size (megapixels; categories, not to scale)",
                    "megapixels / s (input pixels)",
                    [m for m, _ in images],
                    [f"{m:.1f} MP" for m, _ in images],
                    ymax)
        pan.axes()
        labels = []
        for i, (lbl, mode, t) in enumerate(picks):
            vals = []
            for mp, _ in images:
                m = [r for r in rows if r["megapixels"] == mp and r["filter"] == flt
                     and r["mode"] == mode and r["threads"] == t]
                vals.append(m[0]["kernel_mp_per_s"] if m else None)
            labels.append(pan.line(vals, SERIES[i], f"{vals[-1]:.0f}"))
        pan.end_labels(labels)
    save(img, name)


def rows_vs_tiles_figure(rows, name):
    big = max(r["megapixels"] for r in rows)
    sub = [r for r in rows if r["megapixels"] == big]
    threads = sorted({r["threads"] for r in sub if r["mode"] != "seq"})
    ymax = max(max(threads), max(r["kernel_speedup"] for r in sub)) * 1.05
    img, d = canvas(1200, 430)
    d.text((16 * S, 10 * S), f"Row vs tile division, {res_label(sub[0])} image "
           "(filter-only speedup)", fill=TEXT, font=font(16, True))
    legend(d, 18, 36, [("rows (static)", SERIES[0], False),
                       ("128x128 tiles (static, collapse(2))", SERIES[1], False),
                       ("ideal (linear)", IDEAL, True)])
    for p, flt in enumerate(("blur", "sharpen")):
        pan = Panel(d, (10 + p * 595, 60, 595 + p * 595, 420),
                    f"3x3 {'box blur' if flt == 'blur' else 'sharpen'}",
                    "OpenMP threads", "speedup", threads, [str(t) for t in threads],
                    ymax, numeric=True)
        pan.axes()
        if 4 in threads:
            pan.vmark(threads.index(4), "4 physical cores")
        pan.line(threads, IDEAL, dashed=True, marker=False)
        labels = []
        for i, mode in enumerate(("rows", "tiles")):
            vals = [next((r["kernel_speedup"] for r in sub if r["filter"] == flt and
                          r["mode"] == mode and r["threads"] == t), None)
                    for t in threads]
            labels.append(pan.line(vals, SERIES[i], f"{mode} {vals[-1]:.2f}x"))
        pan.end_labels(labels)
    save(img, name)


def table(rows):
    out = ["| Image | Filter | Version | Threads | Filter time (s) | App time (s) "
           "| Filter speedup | App speedup | Filter MP/s | App images/s |",
           "|---|---|---|---:|---:|---:|---:|---:|---:|---:|"]
    for r in rows:
        if r["mode"] == "tiles" or (r["mode"] == "rows" and r["threads"] not in (1, 2, 4, 8)):
            continue
        out.append(
            f"| {res_label(r)} | {r['filter']} | "
            f"{'sequential' if r['mode'] == 'seq' else 'OpenMP rows'} | {r['threads']} | "
            f"{r['kernel_s']:.4f} | {r['app_s']:.4f} | {r['kernel_speedup']:.2f} | "
            f"{r['app_speedup']:.2f} | {r['kernel_mp_per_s']:.0f} | "
            f"{r['app_images_per_s']:.2f} |")
    out.append("")
    out.append("Rows vs tiles (largest image, filter-only speedup):")
    out.append("")
    big = max(r["megapixels"] for r in rows)
    out.append("| Filter | Threads | rows | tiles 128x128 |")
    out.append("|---|---:|---:|---:|")
    for flt in ("blur", "sharpen"):
        for t in sorted({r["threads"] for r in rows if r["mode"] == "rows"}):
            g = {r["mode"]: r for r in rows if r["megapixels"] == big and
                 r["filter"] == flt and r["threads"] == t and r["mode"] != "seq"}
            out.append(f"| {flt} | {t} | {g['rows']['kernel_speedup']:.2f} | "
                       f"{g['tiles']['kernel_speedup']:.2f} |")
    path = os.path.join(RES, "results_table.md")
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", path)


def main():
    rows = load()
    speedup_figure(rows, "kernel_speedup",
                   "Filter-only speedup vs threads (median of runs)",
                   "fig1_kernel_speedup.png")
    speedup_figure(rows, "app_speedup",
                   "Application speedup vs threads (load + filter + save)",
                   "fig2_app_speedup.png")
    throughput_figure(rows, "fig3_throughput_size.png")
    rows_vs_tiles_figure(rows, "fig4_rows_vs_tiles.png")
    table(rows)


if __name__ == "__main__":
    main()
