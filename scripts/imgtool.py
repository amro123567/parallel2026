#!/usr/bin/env python3
"""Image preparation helper for CSC447 Project 3 (needs Pillow).

  python3 scripts/imgtool.py gen DIR          synthetic test images at 4 resolutions
  python3 scripts/imgtool.py convert IN OUT   any image (PNG/JPEG/...) -> PPM
  python3 scripts/imgtool.py topng IN OUT     PPM/PGM -> PNG (for viewing / slides)

The C program reads binary PPM (P6) / PGM (P5) only; this script handles the
conversion so the C code has no third-party dependencies. If Creative Space
sample photos are available, convert them with `convert` and pass them to the
benchmark script instead of (or in addition to) the synthetic images.
"""
import os
import random
import sys

from PIL import Image, ImageDraw, ImageFilter

RESOLUTIONS = [
    ("hd_1280x720", 1280, 720),
    ("fhd_1920x1080", 1920, 1080),
    ("uhd_3840x2160", 3840, 2160),
    ("8k_7680x4320", 7680, 4320),
]


def synthetic(w, h, seed):
    """Deterministic photo-like test image: gradients, shapes, edges, noise."""
    rng = random.Random(seed)
    # smooth colour background
    r = Image.linear_gradient("L").resize((w, h))
    g = Image.radial_gradient("L").resize((w, h))
    b = Image.linear_gradient("L").rotate(90).resize((w, h))
    img = Image.merge("RGB", (r, g, b))
    d = ImageDraw.Draw(img)
    # hard-edged shapes (edges make blur/sharpen visible)
    for _ in range(40):
        x0, y0 = rng.randrange(w), rng.randrange(h)
        s = rng.randrange(max(4, w // 40), max(8, w // 6))
        col = tuple(rng.randrange(256) for _ in range(3))
        if rng.random() < 0.5:
            d.ellipse([x0, y0, x0 + s, y0 + s], fill=col)
        else:
            d.rectangle([x0, y0, x0 + s, y0 + s // 2], fill=col)
    # thin lines / fine detail
    for _ in range(60):
        pts = [(rng.randrange(w), rng.randrange(h)) for _ in range(2)]
        d.line(pts, fill=tuple(rng.randrange(256) for _ in range(3)),
               width=max(1, w // 800))
    # sensor-like noise (deterministic)
    noise = Image.frombytes("RGB", (w, h), rng.randbytes(w * h * 3))
    noise = noise.filter(ImageFilter.GaussianBlur(0.6))
    return Image.blend(img, noise, 0.12)


def cmd_gen(outdir):
    os.makedirs(outdir, exist_ok=True)
    for i, (name, w, h) in enumerate(RESOLUTIONS):
        path = os.path.join(outdir, f"{name}.ppm")
        synthetic(w, h, 447 + i).save(path, format="PPM")
        print(f"wrote {path} ({w}x{h}, {w * h / 1e6:.1f} MP)")


def cmd_convert(src, dst):
    im = Image.open(src)
    im = im.convert("L" if im.mode in ("L", "1", "I;16") else "RGB")
    im.save(dst, format="PPM")
    print(f"wrote {dst} ({im.width}x{im.height}, mode {im.mode})")


def cmd_topng(src, dst):
    Image.open(src).save(dst, format="PNG")
    print(f"wrote {dst}")


def main(argv):
    if len(argv) == 3 and argv[1] == "gen":
        cmd_gen(argv[2])
    elif len(argv) == 4 and argv[1] == "convert":
        cmd_convert(argv[2], argv[3])
    elif len(argv) == 4 and argv[1] == "topng":
        cmd_topng(argv[2], argv[3])
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
