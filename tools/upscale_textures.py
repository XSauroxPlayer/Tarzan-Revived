"""Makes the upscaled texture pack: 4x versions of the game's textures, with Real-ESRGAN.

    python tools/upscale_textures.py [--sources scratch/tex_src] [--dumps game/textures_dump ...] [--out game/textures]
                                     [--esrgan PATH] [--model realesrgan-x4plus]

Two kinds of input (wrapper/src/texpack.c says how winmm.dll uses them):
  - --sources: the single textures of the game's data, written by tools/extract_textures.py as RGBA PNGs. Each is
    upscaled with a border of 16 texels taken from its opposite side (cut off afterwards), so the textures that
    repeat over the ground stay seamless;
  - --dumps: whole pages saved while playing (TZW_DUMP_TEXTURES=1: textures_dump\\<hash>_<w>x<h>.bmp, 32-bit, alpha 0
    on the transparent texels), for the loading screens and menus, which are not made of those textures: a page
    whose visible texels are at least half those textures (--out\\index.bin) is left out.
For each one not yet in --out this script:
  1. fills the transparent texels with the colors of their neighbours (so their black does not leak into the
     upscaled edges),
  2. upscales the colors 4x with realesrgan-ncnn-vulkan (https://github.com/xinntao/Real-ESRGAN, portable),
  3. upscales the transparency mask smoothly and stores it as the alpha channel,
and writes --out\\<hash>_<w>x<h>.png, the name winmm.dll looks for.
"""
import argparse
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from extract_textures import fnv  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
BORDER = 16      # texels of wrap-around border for the single textures


def load_dump(path):
    """A dump as RGBA (Pillow reads 32-bit BI_RGB bitmaps without their alpha): top-down BGRA rows."""
    data = path.read_bytes()
    off = int.from_bytes(data[10:14], "little")
    w = int.from_bytes(data[18:22], "little", signed=True)
    h = int.from_bytes(data[22:26], "little", signed=True)
    px = np.frombuffer(data, np.uint8, abs(w) * abs(h) * 4, off).reshape(abs(h), abs(w), 4)
    if h > 0:
        px = px[::-1]
    return px[..., [2, 1, 0, 3]]


def load_index(path):
    """index.bin of tools/extract_textures.py: anchor hash -> [(hash, w, h, ax, ay)]"""
    index = {}
    if path.exists():
        data = path.read_bytes()
        for i in range(struct.unpack_from("<I", data, 8)[0]):
            anchor, *rest = struct.unpack_from("<IIHHHH", data, 12 + 16 * i)
            index.setdefault(anchor, []).append(rest)
    return index


def covered(rgba, index):
    """How much of a page's visible texels are textures of the index (as winmm.dll finds them)."""
    p = rgba[..., 3].astype(np.uint32) << 24 | rgba[..., 0].astype(np.uint32) << 16 | \
        rgba[..., 1].astype(np.uint32) << 8 | rgba[..., 2]
    h, w = p.shape
    found = np.zeros((h, w), bool)
    for y in range(0, h - 7, 8):
        for x in range(0, w - 7, 8):
            for th, tw, tht, ax, ay in index.get(fnv(p[y:y + 8, x:x + 8]), []):
                tx, ty = x - ax, y - ay
                if tx >= 0 and ty >= 0 and tx + tw <= w and ty + tht <= h and fnv(p[ty:ty + tht, tx:tx + tw]) == th:
                    found[ty:ty + tht, tx:tx + tw] = True
    visible = p >> 24 != 0
    return (visible & found).sum() / max(1, visible.sum())


def fill_keyed(rgb, opaque):
    """Colors of the keyed texels taken from opaque neighbours, growing outwards."""
    rgb = rgb.astype(np.float32)
    known = opaque.copy()
    for _ in range(64):
        if known.all():
            break
        acc = np.zeros_like(rgb)
        cnt = np.zeros(known.shape, np.float32)
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1)):
            k = np.roll(known, (dy, dx), (0, 1))
            acc += np.roll(rgb, (dy, dx), (0, 1)) * k[..., None]
            cnt += k
        grow = ~known & (cnt > 0)
        rgb[grow] = acc[grow] / cnt[grow][:, None]
        known |= grow
    return rgb.clip(0, 255).astype(np.uint8)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sources", type=Path, default=ROOT / "scratch" / "tex_src")
    ap.add_argument("--dumps", type=Path, nargs="*", default=[ROOT / "game" / "textures_dump"])
    ap.add_argument("--out", type=Path, default=ROOT / "game" / "textures")
    ap.add_argument("--esrgan", type=Path, default=ROOT / "scratch" / "esrgan" / "realesrgan-ncnn-vulkan.exe")
    ap.add_argument("--model", default="realesrgan-x4plus")
    args = ap.parse_args()
    if not args.esrgan.exists():
        sys.exit(f"{args.esrgan} not found: get realesrgan-ncnn-vulkan (portable) from the Real-ESRGAN releases")
    args.out.mkdir(parents=True, exist_ok=True)

    todo = {}   # name: (RGBA array, border)
    for f in sorted(args.sources.glob("*.png")) if args.sources.is_dir() else []:
        if not (args.out / f.name).exists():
            todo[f.stem] = (np.asarray(Image.open(f).convert("RGBA")), BORDER)
    index = load_index(args.out / "index.bin")
    for d in args.dumps:
        for f in sorted(d.glob("*.bmp")):
            if f.stem not in todo and not (args.out / (f.stem + ".png")).exists():
                a = load_dump(f)
                if covered(a, index) < 0.5:
                    todo[f.stem] = (a, 0)
    print(f"{len(todo)} pictures to upscale")
    if not todo:
        return

    with tempfile.TemporaryDirectory(dir=ROOT / "scratch") as tmp:
        src, dst = Path(tmp) / "in", Path(tmp) / "out"
        src.mkdir()
        dst.mkdir()
        for name, (a, border) in todo.items():
            opaque = a[..., 3] > 0
            rgb = a[..., :3] if opaque.all() else fill_keyed(a[..., :3], opaque)
            if border:
                rgb = np.pad(rgb, ((border, border), (border, border), (0, 0)), mode="wrap")
            Image.fromarray(rgb, "RGB").save(src / (name + ".png"))
        subprocess.run([str(args.esrgan), "-i", str(src), "-o", str(dst), "-n", args.model, "-s", "4", "-f", "png"],
                       check=True, cwd=args.esrgan.parent, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for name, (a, border) in todo.items():
            h, w = a.shape[:2]
            up = Image.open(dst / (name + ".png")).convert("RGB")
            if border:
                up = up.crop((border * 4, border * 4, (border + w) * 4, (border + h) * 4))
            opaque = a[..., 3] > 0
            if opaque.all():
                alpha = Image.new("L", up.size, 255)
            else:
                alpha = Image.fromarray(opaque.astype(np.uint8) * 255, "L").resize(up.size, Image.BILINEAR)
            up.putalpha(alpha)
            up.save(args.out / (name + ".png"), optimize=True)
    print(f"written to {args.out}")


if __name__ == "__main__":
    main()
