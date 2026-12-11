# Tarzan: how the game and the port work

Findings from the decompilation of `TARZAN.EXE` (Ghidra, `decomp/it/`; addresses are of the Italian build, time stamp
0x38102bc9, base 0x400000) and from test runs. Tools: `python tools/fn.py it <address>` prints a decompiled function,
`python tools/disasm.py <address>` disassembles, `--dump <address> <length>` shows bytes.

## The disc

"Tarzan in azione" (Disney Interactive / Eurocom, 1999), Italian CD, mixed mode:

- track 1: ISO 9660 with the installer and `\DATA\TARZAN.EXE`, `TARZAN.CFG`, `TARZAN.FSD` (all the game's data,
  50 MB), `TARZAN.HLP`, the films `*.ECM` (Disney and Eurocom logos, the intro, the story clips and the "game
  over" films: 36 in all, 230 MB);
- tracks 2-21: the music, CD audio (track 2 has a 150-sector pregap).

`Tarzan.nrg` holds the track table (DAOX chunk); `Tarzan.iso` is the same disc with the data track in 2048-byte
sectors followed by the raw audio, so `tools/build.py` takes the audio track lengths from a table copied from the NRG.

The installer only copies `TARZAN.EXE`, `TARZAN.CFG` and `TARZAN.FSD` to the hard disk. The exe imports KERNEL32,
USER32, GDI32 and WINMM only: no ADVAPI32, so no registry at all. `ddraw.dll`, `dsound.dll` and `glide2x.dll` are
loaded with LoadLibraryA / GetProcAddress.

## The English edition

"Disney's Tarzan" (UK disc, `TARZANAG.bin/.cue`): the game files are in `\KANGA\DATA\` (TARZAN.EXE 1171456 bytes,
time stamp 0x374d3468, 1999-05-27, five months before the Italian build; its window is "Tarzan Action Game"), the
films in `\DATA\` under the same names. Compared with the Italian disc: 17 of the 36 films differ (dubbed), the FSD
has 1118 files against 1120 (the textures with text differ: 746 images of 8x8 or more are only in the English one),
`DISNEY.ECM` is identical. The CD audio of tracks 2-14 is the Italian disc's (the envelopes match); in the image we
have, tracks 15-21 hold copies of other tracks, a bad rip: `tools/build.py` takes the music from the Italian disc.

The two exes are the same code at other addresses. `tools/findsig.py en <italian address> <length>` finds an Italian
function in `decomp/en/TARZAN.EXE` by its bytes, with absolute addresses and call targets as wildcards, and prints the
matching pairs of addresses. `wrapper/src/game.c` keeps one table of addresses per build (`g_builds`), chosen by the
time stamp; every patch checks its bytes first. The English HUD part of FUN_004446f0 (= FUN_00437b00) differs: one loop
over all the HUD objects and six sprite calls (four in the Italian one).

The release has both: `Tarzan.exe` (`launcher/launcher.c`) asks the language and starts `it\TARZAN.EXE` or
`en\TARZAN.EXE`, each with its own `TARZAN.CFG`, `TARZAN.HLP` and `data\` films and with our `winmm.dll`. The DLL looks
for `TarzanRevived.ini` next to the exe, then one folder up, and takes the log, the music, the textures and the test
output from where the ini is (`g_port_dir`).

## Files and the CD check

- FSYS (`FUN_0048f070`) opens the exe path with `.fsd`: `TARZAN.FSD` next to `TARZAN.EXE`. Paths inside it look like
  `t:\win\grafix\menu.egf`.
- Settings and saved games: the exe path with `.cfg` (`TARZAN.CFG`, 0x820 bytes, XOR-obfuscated). It holds a "last
  run interrupted" flag: a run that is killed shows the "MODALITÀ RIPRISTINO" (recovery) screen next time.
  `tools/run_test.ps1` starts every run from the disc's CFG for this reason and puts the player's back afterwards.
  `tools/build.py` never overwrites a `TARZAN.CFG` that exists.
- `FUN_004893e0` checksums the exe file itself: the exe must stay unchanged on disk (all changes are in memory).
- CD check `FUN_0048f6c0`: GetLogicalDrives + GetDriveTypeA == DRIVE_CDROM, then `X:\data\tarzan.fsd`,
  `disney.ecm`, `eurocom.ecm` through GetFileAttributesA. The exe's own drive must be DRIVE_FIXED.
- The films are read from `X:\DATA\*.ECM` on the CD (CreateFileA), 640x240 frames written to the even lines of the
  640x480 back buffer.

The port (`wrapper/src/game.c`) picks a free drive letter (Z: down to D:) as the CD: GetLogicalDrives adds it and hides
the real CD drives, GetDriveTypeA answers CDROM for it and FIXED for the game's drive, and the file functions
(CreateFileA, GetFileAttributesA, SetFileAttributesA) send `Z:\data\tarzan.fsd` to `TARZAN.FSD` and every other
`Z:\...` to the game folder (`Z:\DATA\CLIPINTO.ECM` -> `data\clipinto.ecm`).

## Video

`DAT_00505458` holds the video mode (setter `FUN_00491590`; 7 = try them in order):
1 Glide, 2 Direct3D (DirectDraw 1 + IDirect3D2 / IDirect3DDevice2, DrawPrimitive with D3DTLVERTEX triangle lists,
640x480x16, SetCooperativeLevel 0x55), 3 / 4 DirectDraw software at 640x480 / 320x240 (`FUN_0048c4b0`),
5 GDI software in a window. Hot keys: F5 Glide, F6 Direct3D, F8 / F9 software, F10 window.

The port refuses `glide2x.dll` (LoadLibraryA returns NULL), so the game uses Direct3D. LoadLibraryA("ddraw.dll")
returns our own DLL, which exports DirectDrawCreate & co. The DirectDraw / Direct3D 5 implementation is the one from
the Boss Rally port: the 3D is drawn with Direct3D 11 at the resolution the window allows (1920x1440 on a 1440p
monitor), the 2D (menus, films, HUD bitmaps written to the back buffer) is composited over it. All the modes F6, F8,
F9, F10 work and can be switched while playing.

Two fixes specific to Tarzan:

- **Seams in the 2D backgrounds.** Title and loading pictures are 64x64 tiles from texture atlases, drawn as TL quads
  stretched 2x vertically, with texture coordinates at texel centres: (k + 0.5) / size. At high resolution the
  bilinear filter blends in the next tile of the atlas along the edges, a 1-pixel line every 64 texels. The pixel
  shader (`gpu.c`, `ps3d`) clamps the far edge of each primitive's uv box to the centre of its last texel when the
  coordinates fall on texel centres.
- **Films.** They fill only the even lines (on the 1999 PC too). While an `.ECM` file is open (game.c tracks the
  handle from CreateFileA to CloseHandle), Unlock of the back buffer copies each even line to the odd one below
  (`surface.c`, `double_film_lines`); `[display] film_lines=original` keeps the black lines.
- **Film sound in step.** The ECM player (`FUN_0048d2c0`) streams the sound into a 4-second DirectSound buffer
  (22050 Hz mono, 2940 bytes a frame at 15 frames a second, decoded one second at a time by a thread) and times the
  pictures with timeGetTime, drawing frame n at the time of frame n-1. With the later start of DirectSound on
  Windows 10/11 the sound was 1.5 frames (100 ms) behind the pictures (measured: frame 9 shown with the play cursor at
  frame 7.5). The block at 0x48d441 (timeGetTime, then Sleep until the frame's time) now calls `film_wait` in game.c:
  it waits for the play cursor to reach the frame and moves the player's start time (0x709aec) to match, so the
  player's late-frame check does not drop frames. Measured after: frame 12 shown with the cursor at 12.0.
- **Clicks in the film sound.** The decoding thread writes each second of sound 3 seconds ahead in the buffer, after
  waiting for the play cursor to leave that part: Sleep(5), read the cursor again, give up if it has not moved (the
  buffer is stopped). On Windows 10/11 the cursor moves in steps of about 10 ms, so the wait ended at once and the
  thread overwrote the last 60 ms of the second being played (measured: 0..44100 written with the cursor at 41522).
  That Sleep (0x48d0bc) now calls `film_sound_sleep`, which waits until the cursor really moves (at most 100 ms);
  after the fix 0..44100 is written with the cursor at 44168.

## Widescreen

`[display] widescreen=1` (or `TZW_WIDESCREEN=1` in tests): the levels fill the screen's width, up to 21:9, with a
wider view; menus, loading pictures and films stay 4:3.

- **The 3D.** The game emulates the PlayStation's GTE: `SetRotMatrix` (`FUN_0049ed00`, nine shorts / 4096 to the
  floats at 0x71345c) and `SetTransMatrix` (`FUN_0049edf0`, three ints to 0x713480) load the camera, and the
  projection functions (`FUN_00490560`..`FUN_00490c00`, H at 0x713408 = 512, OFX/OFY 0x71340c/0x713410 = 320/240)
  make x = OFX + H X / Z. Nothing else reads the matrix (`FUN_00491120`, camera-space coordinates, only for the
  stereo position of sounds). Both setters jump to game.c, which scales the first row and the x of the translation
  by 1 / f (f = the wide picture's width / the 4:3 one's): the game projects a view f times wider into its 640
  columns, and its own culling, done on screen x (`FUN_0049e220` drops triangles outside 0..640), follows. present.c
  shows those frames f times wider. The 2D backdrop (drawn with rhw 0, x -21..683) is stretched with them.
- **Which frames.** The main menu sets a camera too, so a frame is a level's when the game calls `FUN_00437b00`
  (the objects and HUD of a level, through the thunk at 0x41cc10). The frame after one that did is drawn and shown
  wide; after 4 frames without one, 4:3 again (both the projection and the picture, so they always match).
- **The HUD.** The game queues every triangle in screen space (`FUN_0049e220`: 0x3c bytes each at 0x9f9910, x of
  the corners at +0..+8, y at +0xc..+0x14; count at 0x9f6a28) and draws the queue at the end of the frame
  (`FUN_00499860` -> `FUN_0048bdf0`, a D3D batch). The HUD is the end of `FUN_00437b00` (from 0x437bef): its 3D
  objects (`FUN_004386a0`: Tarzan's face, the leaves, the counters) and sprites (`FUN_004a02c0`, `FUN_004a0450`: the
  pieces of the health vine, the bonus timer). Those four calls go to game.c: each element is drawn with the
  original projection and its triangles in the queue are noted; after `FUN_00437b00` the elements that touch make
  groups (the vine's pieces, the face on its leaf), and each group is narrowed back by f and moved to the left edge,
  the right edge or the middle, from the third of the 4:3 screen it was in.
- **Window.** With `mode=window` the window is 16:9.
- **Render scale.** With widescreen the 3D is drawn at least as wide as the wide picture (3840x2880 for 3360x1440).
  The game clears its back buffer with a Blt color fill every frame; surface.c now clears the GPU picture instead of
  reading the whole high-resolution picture back and uploading it again. That read back held the game at 22 fps (in
  4:3 too) instead of its 30 (`FUN_00490110` waits for 33.3 ms frames).
- **Limits.** At the edges of the wider view some levels show where their scenery ends (never seen at 4:3).
- Tests: `TZW_DUMP_TRIS=n` writes every triangle queued in frame n with the return addresses into the exe found on
  the stack (`dump_tris.txt`): that is how the HUD routines were found.

## Upscaled textures

The textures are 256x256 pages (A1R5G5B5: the alpha bit makes the cut-out parts of leaves, coins and the HUD
transparent; no color key). A 64x64 texture covers a whole hillside, so at 1920x1440 the landscape is a blur.

**Where the pages come from.** The game emulates the PlayStation's video memory: 2 MB at `[0x9c009c]`, 16 parts of
256x256 15-bit pixels (red in the low bits, 0 = transparent). The images of the `.TEX` files are expanded with their
palettes into it wherever there is room, on an 8-texel grid (`FUN_004a1c60` -> `FUN_004a2df0` finds the room,
`FUN_004a1f90` writes), and each part that changed (flags at 0x9bfea8) is copied to its Direct3D texture page with the
alpha bit set where the color is not 0 (`FUN_00499860` -> `FUN_0048ade0`). So a page is a mosaic that changes as the
level loads new parts: the same textures land at different places, and saving whole pages while playing never
covers a level.

**TARZAN.FSD.** A directory of 0x6000 bytes: entries (hash of the upper-cased path, offset, size) sorted by hash, the
hash `FUN_0048f3c0` (each character shifted by 0, 8, 16, 24 bits in turn, summed, plus the length). A `.TEX` file:
version 5, its size, at +8 the number of images and of palettes, at +0x10 the offset of the palettes minus 0x10;
palettes (count, word, colors), then images (16-byte header: width in 16-bit words, height, ..., palette number in
the low byte of word 6, 8-bit texels when its high byte is set; then the texels), read by `FUN_004a29c0`.

**The pack.**
- `tools/extract_textures.py` expands every image of the 166 `.TEX` files as the game does (3052 distinct, 2797 of
  them 8x8 or more) to `scratch/tex_src/<hash>_<w>x<h>.png` and writes `textures/index.bin`: for each image its hash
  (FNV-1a of its ARGB texels), size and anchor, the 8x8 block that the fewest other images share.
- `tools/upscale_textures.py` upscales them 4x with Real-ESRGAN (`realesrgan-x4plus`: the anime model blurs these
  painted textures), each with a 16-texel border taken from its opposite side so the ground stays seamless, and the
  transparent texels first filled with their neighbours' colors (else the upscaler smears their black into the
  edges). It also upscales whole pages saved while playing that are mostly not those images (loading screens,
  menus): `[debug] dump_textures=1` / `TZW_DUMP_TEXTURES=1` saves every page the game loads to `textures_dump\`, and
  `tools/collect_textures.ps1` plays the start of each step of the level list (below) with it.
- `texpack.c`: a page with a picture of its own uses it; otherwise every 8x8 block of the page is looked up among
  the anchors, a texture whose texels all match where the anchor puts it is drawn from its 4x picture, and the rest
  of the page is scaled up smoothly. `gpu.c` takes the transparent texels from the game's own page, scaled up
  bilinearly (smooth alpha), and the shader keeps the game's texture size for its texel-centre clamp. The PNGs are
  read by a thread of their own (a page waits, drawn as the game made it, until all its pictures are in memory):
  read during the game's start-up Direct3D speed test, a 30 ms pause made the game fall back to its 320x240 software
  renderer.

**Level list.** The step of the game is the signed byte at 0x523a0f: -1 before the first level, +1 at the end of each
level, +2 past a bonus level unless every letter of TARZAN was found (0x5239e4). The list at 0x4e2098 has 25 steps of
0x3c bytes (first byte the map: 1..0x0d the 13 levels on the even steps, 0x0e..0x13 the bonus levels on the odd
ones). FUN_004733f0 starts a level and begins with `mov al, [0x523a0f]`; for `TZW_START_LEVEL` that instruction is a
call to game.c's level_start, which sets the step once.

## Window and input

The game creates its window (`FUN_004a37f0`, class `DITARZANAG`, "Tarzan in azione") at the size of its picture; the
port makes it a borderless window covering the monitor (or a 2x window with `mode=window`) and keeps the game's
SetWindowPos calls from moving it. The window procedure swallows WM_SYSKEYDOWN / WM_SYSKEYUP except Alt+F4, so Alt
(a game key) and F10 never open the system menu. Closing the window ends the game cleanly and saves the CFG.

Keys are read with GetAsyncKeyState (`FUN_00492e30` / `FUN_00492e60`, mask 0x8001) and a WH_KEYBOARD hook; joysticks
with joyGetPosEx. The port answers GetAsyncKeyState only while the game is in front, so keys typed in other windows do
not move Tarzan; `TZW_TEST_KEYS` feeds scripted keys to it in test runs (`wrapper/src/input.c`).

Default keys (options menu, F2 > Tastiera): arrows move, Ctrl jump, Space attack, Shift throw high, Alt throw low,
S / A next / previous weapon, Z slash, X stab, Tab status; Esc pause menu.

## Sound

- **CD music**: MCI `cdaudio` (`mciSendCommandA`): open with the drive as element (flags 0x3302), status media
  present, track type (MCI_CDA_STATUS_TYPE_TRACK must answer 0x440 for audio), track lengths in MSF, play from / to in
  TMSF within one track, stop; the game loops a track with its own timer. `wrapper/src/cdaudio.c` answers these and
  plays `music\trackNN.ogg` (stb_vorbis, waveOut of the system winmm).
- **Volumes**: the options menu sets the music and effects volume through the mixer (lines SRC_COMPACTDISC and
  SRC_WAVEOUT, control VOLUME); aux devices only on Windows 9x. The system mixer would change the Windows volume, so
  the port has a virtual mixer (game.c): the CD line sets the music volume of cdaudio.c, the wave line attenuates the
  game's DirectSound buffers (`wrapper/src/dsound.c` patches CreateSoundBuffer and SetVolume of the IDirectSound
  objects the game gets). EAX is reported as unavailable.

## Why winmm.dll

A `ddraw.dll` next to the exe would be loaded only when the game picks its video mode, after the CD check; the hooks
for the CD check, the mixer and MCI must be in place from the start, and those functions are mostly winmm's. `winmm.dll` is not a KnownDLL, so the copy next to the exe is loaded at start: it
forwards all 193 winmm exports to the system's (`tools/gen_winmm_proxy.py` writes `winmm_fwd.c` and `winmm.def`),
installs the IAT hooks of game.c / cdaudio.c / input.c / present.c and contains the DirectDraw implementation. The DLL
itself does not link winmm.lib (it is winmm); waveOut functions are taken from the system winmm with GetProcAddress.

## Testing

`tools/run_test.ps1` runs the game on a hidden desktop (`tools/deskrun.c`), so tests never take the screen:

```
powershell -File tools/run_test.ps1 -Seconds 55 -ShotsEvery 3 -Keys "6:Esc 9:Esc 12:Esc 22:Return 25:Return 28:Return 31:Return 34:Return 40:Right+2500"
```

That skips the logos, starts a new game and walks right in the first level. Frames go to `game\shots`
(`TZW_SHOTS`), the log to `game\TarzanRevived_log.txt`; `-WinShots n` saves the whole window every n seconds to
`scratch\test`. `TZW_DUMP_FRAME=n` writes the draw calls of frame n to `dump_frame.txt`.
