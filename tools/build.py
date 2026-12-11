"""Builds the game folder from the original disc images, read directly (no mounting, no installer).

    python tools/build.py [--it Tarzan.nrg] [--en TARZANAG.cue] [--out game] [--quality 6]

Two editions: "Tarzan in azione" (Italian, 1999-10-22) and "Tarzan" (English, the UK disc, 1999-05-27). Each disc is a
mixed-mode CD: track 1 holds the files (ISO 9660), tracks 2-21 the music, played by the game as CD audio. The
installer copies TARZAN.EXE, TARZAN.CFG and TARZAN.FSD (all the game's data) to the hard disk; the films (*.ECM) are
read from \\DATA on the CD. The game folder is:
    Tarzan.exe               the language launcher (built by build.bat)
    music/trackNN.ogg        the CD audio tracks (Ogg Vorbis, made with ffmpeg), the same in both editions
    it/, en/                 one edition each: TARZAN.EXE, TARZAN.CFG, TARZAN.FSD as the installer leaves them,
                             TARZAN.HLP (F1), data/ the films from \\DATA (the port's DLL shows it as the CD's)
The port's own files (winmm.dll in it/ and en/, the ini) are copied by build.bat / tools/make_dist.ps1. An edition
whose image is missing is left out.

Accepted images: Tarzan.nrg (Nero, with its track table) or Tarzan.iso (track 1 in 2048-byte sectors followed by
the raw audio tracks: the track table is then taken from the NRG layout below) for the Italian disc; TARZANAG.cue
with its BIN for the English one. The music is taken from the Italian disc when there is one: in the English BIN/CUE
image we have, tracks 15-21 are copies of tracks 8-13 (tracks 2-14 are the Italian disc's).
"""
import argparse
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RAW = 2352
SECTOR = 2048
# Sector counts of the audio tracks 2..21 (track 2 with its 150-sector pregap), from the NRG's DAOX chunk.
ISO_AUDIO_SECTORS = [4720, 9602, 11285, 10470, 11703, 4726, 8156, 5214, 5359, 9877, 9408, 12153, 7453, 9677, 9953,
                     9639, 5371, 8100, 4784, 5495]
ISO_DATA_SECTORS = 168330


class Disc:
    """Track 1 (2048-byte sectors) and the audio tracks of an NRG or ISO image."""

    def __init__(self, image):
        self.f = open(image, "rb")
        self.data_offset = 0
        self.data_sector = SECTOR  # bytes of a data sector in the image (2352 in a BIN: 16-byte header first)
        self.audio = []  # (offset of index 1, length in bytes) per audio track, track 2 first
        if image.suffix.lower() == ".nrg":
            self._nrg()
        elif image.suffix.lower() in (".cue", ".bin"):
            self._cue(image.with_suffix(".cue"))
        else:
            pos = ISO_DATA_SECTORS * SECTOR
            for i, n in enumerate(ISO_AUDIO_SECTORS):
                gap = 150 * RAW if i == 0 else 0
                self.audio.append((pos + gap, n * RAW - gap))
                pos += n * RAW
            if pos != image.stat().st_size:
                raise ValueError(f"{image}: not the expected image ({image.stat().st_size} bytes, expected {pos})")
        self.files = {}
        vd = self.read(16, SECTOR)
        if vd[1:6] != b"CD001":
            raise ValueError(f"{image}: no ISO 9660 volume in track 1")
        root = vd[156:190]
        self._walk(struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0], "")

    def _nrg(self):
        self.f.seek(-12, 2)
        tail = self.f.read(12)
        if tail[:4] != b"NER5":
            raise ValueError("not a Nero 5.5+ image")
        self.f.seek(struct.unpack(">Q", tail[4:])[0])
        while True:
            cid, size = self.f.read(4), struct.unpack(">I", self.f.read(4))[0]
            body = self.f.read(size)
            if cid == b"DAOX":
                for i in range(22, len(body), 42):
                    sector, mode = struct.unpack_from(">HH", body, i + 12)
                    _, index1, end = struct.unpack_from(">QQQ", body, i + 18)
                    if sector == SECTOR and not self.audio:
                        self.data_offset = index1
                    elif sector == RAW:
                        self.audio.append((index1, end - index1))
            if cid in (b"END!", b""):
                break
        if len(self.audio) != 20:
            raise ValueError(f"expected 20 audio tracks, found {len(self.audio)}")

    def _cue(self, cue):
        """a BIN/CUE image: one BIN, track 1 MODE1/2352, then the audio tracks"""
        text = cue.read_text(encoding="latin-1")
        m = re.search(r'FILE\s+"([^"]+)"', text)
        self.f.close()
        self.f = open(cue.parent / m.group(1), "rb")
        size = (cue.parent / m.group(1)).stat().st_size
        starts = []
        for block in re.split(r"\bTRACK\s+", text)[1:]:
            kind = block.split()[1]
            mm, ss, ff = map(int, re.search(r"INDEX\s+01\s+(\d+):(\d+):(\d+)", block).groups())
            starts.append((kind, ((mm * 60 + ss) * 75 + ff) * RAW))
        if starts[0][0] != "MODE1/2352":
            raise ValueError(f"{cue}: track 1 is {starts[0][0]}, expected MODE1/2352")
        self.data_offset, self.data_sector = starts[0][1] + 16, RAW
        ends = [s for _, s in starts[1:]] + [size]
        self.audio = [(s, e - s) for (kind, s), e in zip(starts[1:], ends[1:]) if kind == "AUDIO"]
        if len(self.audio) != 20:
            raise ValueError(f"expected 20 audio tracks, found {len(self.audio)}")

    def read(self, lba, size):
        if self.data_sector == SECTOR:
            self.f.seek(self.data_offset + lba * SECTOR)
            return self.f.read(size)
        out = bytearray()
        while len(out) < size:  # raw sectors: 2048 bytes of data after a 16-byte header
            self.f.seek(self.data_offset + lba * self.data_sector)
            out += self.f.read(min(SECTOR, size - len(out)))
            lba += 1
        return bytes(out)

    def _walk(self, lba, size, prefix):
        data = self.read(lba, size)
        pos = 0
        while pos < len(data):
            n = data[pos]
            if n == 0:  # records do not cross sectors: skip to the next one
                pos = (pos // SECTOR + 1) * SECTOR
                continue
            rec = data[pos:pos + n]
            pos += n
            extent, length, flags, name_len = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0], rec[25], rec[32]
            raw = rec[33:33 + name_len]
            if raw in (b"\0", b"\1"):
                continue
            name = raw.decode("ascii").split(";")[0].rstrip(".")
            if flags & 2:
                self._walk(extent, length, prefix + name + "/")
            else:
                self.files[prefix + name] = (extent, length)

    def pcm(self, track):
        """raw 44.1 kHz 16-bit stereo PCM of audio track (2..21, as on the CD)"""
        offset, length = self.audio[track - 2]
        self.f.seek(offset)
        return self.f.read(length)


def target(path):
    """where a file of the disc goes in the edition's folder, or None"""
    parts = path.split("/")
    name = parts[-1]
    if len(parts) >= 2 and parts[-2] == "DATA" and name in ("TARZAN.EXE", "TARZAN.CFG", "TARZAN.FSD"):
        return Path(name)
    if parts[0] == "DATA" and name.endswith(".ECM"):
        return Path("data") / name.lower()
    if name == "TARZAN.HLP":
        return Path(name)
    return None  # the installer, DirectX 6, the autorun menu


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.stat().st_size != len(data) or path.read_bytes() != data:
        path.write_bytes(data)


EDITIONS = {"it": ("Tarzan.nrg", "Tarzan.iso"), "en": ("TARZANAG.cue",)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for lang, names in EDITIONS.items():
        ap.add_argument(f"--{lang}", type=Path, default=None, help=f"the {lang} disc image (default: {' or '.join(names)})")
    ap.add_argument("--out", type=Path, default=ROOT / "game")
    ap.add_argument("--quality", type=int, default=6, help="Ogg Vorbis quality of the music, 0-10 (default 6)")
    args = ap.parse_args()

    discs = {}
    for lang, names in EDITIONS.items():
        image = getattr(args, lang) or next((ROOT / n for n in names if (ROOT / n).exists()), None)
        if image is not None:
            discs[lang] = Disc(image)
    if not discs:
        print("no disc image: pass --it or --en", file=sys.stderr)
        return 1
    out = args.out
    for lang, disc in discs.items():
        n = 0
        for path, (lba, length) in sorted(disc.files.items()):
            dst = target(path)
            if dst is None:
                continue
            if dst.name == "TARZAN.CFG" and (out / lang / dst).exists():
                continue  # the player's: settings, saves
            write(out / lang / dst, disc.read(lba, length))
            n += 1
        print(f"{out / lang}: {n} files from the data track")
        if not (out / lang / "TARZAN.FSD").exists():
            print(f"{lang}: tarzan.fsd missing: not the Tarzan disc?", file=sys.stderr)
            return 1

    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        print("ffmpeg not found: the music (CD audio) was not converted", file=sys.stderr)
        return 1
    disc = discs.get("it") or discs["en"]
    for track in range(2, 22):
        dst = out / "music" / f"track{track:02d}.ogg"
        if dst.exists() and dst.stat().st_size > 0:
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        pcm = disc.pcm(track)
        part = dst.with_suffix(".part.ogg")
        subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "s16le", "-ar", "44100", "-ac", "2",
                        "-i", "-", "-c:a", "libvorbis", "-q:a", str(args.quality), str(part)], input=pcm, check=True)
        part.replace(dst)
        print(f"{dst.name}: {len(pcm) / 176400:.1f} s, {dst.stat().st_size // 1024} KB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
