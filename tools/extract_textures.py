"""Extracts every texture of the game from TARZAN.FSD, for the upscaled texture pack.

    python tools/extract_textures.py [--fsd game/it/TARZAN.FSD game/en/TARZAN.FSD] [--src scratch/tex_src]
                                     [--out game/textures]

TARZAN.FSD starts with a directory of 0x6000 bytes: entries of three 32-bit words (hash of the file's path, offset,
size), sorted by hash, ending with a zero hash. The .TEX files in it (version 5, the second word their size) hold
palettes and images in the PlayStation's formats: at +8 the number of images and of palettes (16-bit), at +0x10 the
offset of the palettes minus 0x10. Each palette is a count n, a word, then n 15-bit colors; each image a 16-byte
header (width in 16-bit words, height, ..., the palette number in the low byte of word 6 and in the high byte
nonzero for 8-bit texels, 4-bit otherwise) then its words (FUN_004a29c0 reads them). The game expands each image
with its palette into an emulated video memory of 15-bit pixels (red in the low bits; color 0 is transparent) and
makes 256x256 parts of it the texture pages, with the alpha bit set where the color is not 0 (FUN_0048ade0).

The two editions share most of their textures; the pack holds those of both (--fsd: every FSD given that exists).
This script writes each distinct image, expanded the same way, to --src\\<hash>_<w>x<h>.png (RGBA, alpha 0 on the
transparent texels), and --out\\index.bin, the list winmm.dll searches the pages with (wrapper/src/texpack.c):
for each image of at least 8x8 texels its hash, size and anchor, the 8x8 block on its 8-texel grid that the fewest
other images also have. The hash is FNV-1a of the texels as the renderer sees them (32-bit ARGB, 8-bit channels as
c * 255 / 31). Then tools/upscale_textures.py --textures --src makes the 4x PNGs.
"""
import argparse
import struct
from collections import Counter
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent


def fsd_files(path):
    """The contents of every entry of the FSD."""
    with open(path, "rb") as f:
        head = f.read(0x6000)
        for i in range(0, 0x6000, 12):
            h, off, size = struct.unpack_from("<III", head, i)
            if not h:
                break
            f.seek(off)
            yield f.read(size)


def tex_images(data):
    """The images of a .TEX file as 15-bit pixels (2-D uint16 arrays)."""
    nimg, npal = struct.unpack_from("<HH", data, 8)
    p = struct.unpack_from("<I", data, 0x10)[0] + 0x10
    pals = []
    for _ in range(npal):
        n = struct.unpack_from("<H", data, p)[0]
        pals.append(np.frombuffer(data, np.uint16, n, p + 4))
        p += (n + 2) * 2
    for _ in range(nimg):
        words, h, _, _, _, _, palflags, _ = struct.unpack_from("<8H", data, p)
        raw = np.frombuffer(data, np.uint16, words * h, p + 16).reshape(h, words)
        p += 16 + words * h * 2
        if palflags >> 8 & 0x7F:
            idx = np.stack([raw & 0xFF, raw >> 8], -1).reshape(h, words * 2)
        else:
            idx = np.stack([raw & 15, raw >> 4 & 15, raw >> 8 & 15, raw >> 12], -1).reshape(h, words * 4)
        pal = pals[0 if palflags & 0xFF == 0xFF else palflags & 0xFF]
        yield pal[np.minimum(idx, len(pal) - 1)]


def to_argb(px):
    """15-bit pixels to the 32-bit ARGB of the game's page (alpha bit where the color is not 0)."""
    c = lambda v: v.astype(np.uint32) * 255 // 31
    a = np.where(px & 0x7FFF, 255, 0).astype(np.uint32)
    return a << 24 | c(px & 31) << 16 | c(px >> 5 & 31) << 8 | c(px >> 10 & 31)


def fnv(argb):
    h, w = argb.shape
    v = 2166136261 ^ (w << 16 | h)
    for p in argb.ravel().tolist():
        v = ((v ^ p) * 16777619) & 0xFFFFFFFF
    return v


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fsd", type=Path, nargs="+",
                    default=[ROOT / "game" / lang / "TARZAN.FSD" for lang in ("it", "en")])
    ap.add_argument("--src", type=Path, default=ROOT / "scratch" / "tex_src")
    ap.add_argument("--out", type=Path, default=ROOT / "game" / "textures")
    args = ap.parse_args()

    images = {}
    nfiles = 0
    for data in (d for fsd in args.fsd if fsd.exists() for d in fsd_files(fsd)):
        if len(data) < 0x18 or struct.unpack_from("<II", data) != (5, len(data)):
            continue
        nfiles += 1
        for px in tex_images(data):
            a = to_argb(px)
            images.setdefault(a.tobytes() + struct.pack("<HH", *a.shape), a)
    images = list(images.values())
    print(f"{nfiles} .TEX files, {len(images)} distinct images")

    big = [a for a in images if a.shape[0] >= 8 and a.shape[1] >= 8]
    blocks = lambda a: ((x, y) for y in range(0, a.shape[0] - 7, 8) for x in range(0, a.shape[1] - 7, 8))
    count = Counter(a[y:y + 8, x:x + 8].tobytes() for a in big for x, y in blocks(a))
    args.src.mkdir(parents=True, exist_ok=True)
    args.out.mkdir(parents=True, exist_ok=True)
    entries = []
    for a in images:
        h, w = a.shape
        name = f"{fnv(a):08x}_{w}x{h}"
        if a.shape[0] >= 8 and a.shape[1] >= 8:
            _, ax, ay = min((count[a[y:y + 8, x:x + 8].tobytes()], x, y) for x, y in blocks(a))
            entries.append((fnv(a[ay:ay + 8, ax:ax + 8]), fnv(a), w, h, ax, ay))
            path = args.src / (name + ".png")
            if not path.exists():
                rgba = np.stack([a >> 16 & 255, a >> 8 & 255, a & 255, a >> 24], -1).astype(np.uint8)
                Image.fromarray(rgba, "RGBA").save(path)
    entries.sort()
    with open(args.out / "index.bin", "wb") as f:
        f.write(struct.pack("<4sII", b"TZTX", 1, len(entries)))
        for e in entries:
            f.write(struct.pack("<IIHHHH", *e))
    print(f"{len(entries)} images of 8x8 or more in {args.src}, index in {args.out / 'index.bin'}")


if __name__ == "__main__":
    main()
