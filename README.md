# Tarzan Revived

*[Leggi in italiano](README.it.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![The first level at 1920x1440](docs/screenshot.png)

**Disney's Tarzan** (Disney Interactive / Eurocom, 1999), in English and in its Italian edition "Tarzan in azione",
running on Windows 10 and 11. The game was made for Windows 95/98 with Direct3D 5 or 3dfx Glide, its music played from the CD. This project
gives it a new `winmm.dll`, placed next to the unchanged `TARZAN.EXE`: it draws the game's 3D with Direct3D 11 at the
resolution of your monitor, plays the CD music from files and lets the game run from its folder without the disc.

## Play

1. Download `Tarzan-Revived.zip` from the [Releases](../../releases) page and unzip it.
2. Run `Tarzan\Tarzan.exe` and choose the language: Italiano or English. On a wide monitor the same window has the
   Widescreen box (a wider view in the levels). Tick "Don't ask again" to skip the window next time;
   `Tarzan.exe --ask` brings it back.

You don't need to install anything, mount an image or have the CD, and nothing is written outside the game folder (the
game never used the registry). The Disney and Eurocom logos play first (Esc skips them), then the game runs in a
borderless full-screen window, scaled to your monitor with its original 4:3 shape.

Default keys (they can be changed in the options menu, F2 > Keyboard / Tastiera):

| Key | Action |
| --- | --- |
| Arrows | move, climb |
| Ctrl | jump |
| Space | attack |
| Shift / Alt | throw high / low |
| S / A | next / previous weapon |
| Z / X | slash / stab |
| Tab | show status |
| Esc | pause menu |
| F2 | options: keyboard, joystick, graphics, sound |

The game also takes a joystick or gamepad (F2 > Joystick).

## What it fixes

- **Two languages.** The English and the Italian disc in one folder (`en\`, `it\`), each with its own films, voices
  and saved games; `Tarzan.exe` asks which one to play. Settings, music and textures are shared.
- **Graphics.** The game's Direct3D mode is drawn by the graphics card at the size it has on screen (1920x1440 on a
  1440p monitor) instead of 640x480. Glide, which needs a 3dfx card, is turned off; the software modes (F8, F9) and
  the windowed mode (F10) work as well.
- **Full screen.** The game window fills the monitor and stays in front; or a window, with `mode=window`.
- **Widescreen** (`widescreen=1`). The levels fill a 16:9 or 21:9 screen with a wider view of the jungle, not a
  stretched picture; the HUD keeps its shape at the edges of the screen. Menus, loading pictures and films stay 4:3.
- **The CD.** The game reads its data and films from its folder and no longer asks for the disc. Its CD audio music
  (tracks 2-21) is converted to Ogg Vorbis files and played as the CD would.
- **Volume.** The music and effects volume of the options menu used to change the Windows mixer; now they change the
  game's own volume only.
- **Textures.** The landscape textures, 64x64-pixel tiles stretched over whole hillsides, are blurred and grainy at
  high resolution: every texture of the game, taken from its data, is upscaled 4x with Real-ESRGAN and drawn in
  place of the original (`textures` folder; `textures=original` turns it off).
- **Seams.** The menu and loading pictures are made of tiles, which showed thin lines between them at high
  resolution.
- **Films.** They filled only every other line of the screen, leaving the picture striped and dark: each line is now
  shown twice (`film_lines=original` keeps the old look). Their sound came about 100 ms after the pictures: they now
  follow the sound, and the clicks they had every second are gone.
- **Keyboard.** Keys typed in other windows no longer move Tarzan.

## Settings

`TarzanRevived.ini`, next to `Tarzan.exe`:

| Section | Key | Values (default first) | Effect |
| --- | --- | --- | --- |
| `[game]` | `language` | `it`, `en` | the edition `Tarzan.exe` starts (it writes the last choice) |
| `[launcher]` | `ask` | `1`, `0` | ask the language at every start |
| `[display]` | `mode` | `fullscreen`, `window` | fullscreen is a borderless window scaled to the monitor |
| `[display]` | `topmost` | `1`, `0` | keep the game window above other windows |
| `[display]` | `filter` | `sharp`, `smooth` | scaling of the 2D picture |
| `[display]` | `integer_scale` | `1`, `0` | scale the 2D picture by whole numbers only |
| `[display]` | `render_scale` | `0`, `1`..`8` | 3D resolution: 0 = as high as the screen allows, 1 = 640x480, n = n times |
| `[display]` | `widescreen` | `0`, `1` | the levels fill a screen wider than 4:3 (up to 21:9) with a wider view |
| `[display]` | `renderer` | `gpu`, `cpu` | Direct3D 11, or the software renderer if the graphics card gives trouble |
| `[display]` | `fill_cracks` | `1`, `0` | close the thin gaps between polygons that show at high resolution |
| `[display]` | `film_lines` | `double`, `original` | films with each line shown twice, or with black lines as in 1999 |
| `[display]` | `max_fps` | `0`, *n* | most frames a second: 0 = the monitor's refresh rate |
| `[display]` | `textures` | `upscaled`, `original` | the 4x textures of the `textures` folder, or the game's own |
| `[mouse]` | `capture` | `auto`, `on`, `off` | keep the cursor in the game (auto = in fullscreen only) |
| `[debug]` | `log` | `1`, `0`, `2` | `TarzanRevived_log.txt`: 0 none, 1 problems, 2 everything |
| `[debug]` | `dump_textures` | `0`, `1` | save every texture page the game loads to `textures_dump\` |

The game's own settings, the controls and the saved games are in `TARZAN.CFG`, one for each language (`it\`, `en\`).

## Building

Needs Python 3, ffmpeg, 7-Zip and Visual Studio 2022 with C++. The disc images are not in this repository: put
`Tarzan.nrg` (the Italian disc; or `Tarzan.iso`, the same disc with the data track in 2048-byte sectors followed by
the audio tracks) and `TARZANAG.cue` with its `.bin` (the English disc) in the repository folder, or pass their paths.

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-It "path\to\Tarzan.nrg"] [-En "path\to\TARZANAG.cue"]
```

It runs `build.bat` (the DLL and the launcher), `tools\build.py` (the game folder, read straight from the disc images:
each edition's game files and films in `it\` and `en\`, the audio tracks as `music\trackNN.ogg`), then writes
`dist\Tarzan\` and `dist\Tarzan-Revived.zip`. For development, `python tools\build.py` and `build.bat` make the game in `game\`.

The upscaled textures take three more steps, all on `game\`: `python tools\extract_textures.py` takes every texture
out of both editions' `TARZAN.FSD`; `tools\collect_textures.ps1` plays the start of every level on a hidden desktop and saves the
pages that are not made of those textures (loading screens, menus) to `game\textures_dump\` (about 30 minutes);
`python tools\upscale_textures.py` upscales both with [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN)
(`realesrgan-ncnn-vulkan`, portable, in `scratch\esrgan\` or `--esrgan path`) to `game\textures\`. `make_dist.ps1`
copies that folder into the release.

| Path | Contents |
| --- | --- |
| `wrapper\src\` | the `winmm.dll` sources (C): `game.c` the CD, files and mixer, `cdaudio.c` the CD music, `dsound.c` the effects volume, `texpack.c` the upscaled textures, `ddraw.c` `surface.c` `d3d.c` `gpu.c` `raster.c` `present.c` DirectDraw and Direct3D, `winmm_fwd.c` the forwarding to the system winmm |
| `wrapper\TarzanRevived.ini` | the default settings |
| `launcher\` | `Tarzan.exe`, the language launcher |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (automated test runs), `extract_textures.py`, `collect_textures.ps1`, `upscale_textures.py`, `deskrun.c`, `gen_winmm_proxy.py`, `disasm.py`, `fn.py`, `ghidra\` export script |
| `NOTES.md` | how the game and the port work, and the findings behind each fix |

## Testing

`tools\run_test.ps1` starts the game on a hidden desktop (the screen and the real keyboard stay free; `-Lang en` for the English edition), plays scripted
keys at given seconds, closes it and prints what happened. Skip the logos, start a new game and walk right:

```
powershell -File tools/run_test.ps1 -Seconds 55 -ShotsEvery 3 -Keys "6:Esc 9:Esc 12:Esc 22:Return 25:Return 28:Return 31:Return 34:Return 40:Right+2500"
```

Environment variables read by `winmm.dll`:

| Variable | Effect |
| --- | --- |
| `TZW_LOG_LEVEL=n` | log level, overrides `[debug] log` (3 also logs every file opened) |
| `TZW_LOG=path` | log file instead of `TarzanRevived_log.txt` |
| `TZW_TEST_KEYS=...` | scripted keys, e.g. `6:Esc 40:Right+2500` (see `wrapper\src\input.c`) |
| `TZW_SHOTS=n` | save the shown frame every n seconds in `shots\` |
| `TZW_DUMP_FRAME=n` | write every 3D draw of frame n to `dump_frame.txt` |
| `TZW_DUMP_TEXTURES=1` | as `[debug] dump_textures=1` |
| `TZW_MUTE=1` | no sound (`run_test.ps1` sets it unless `-Sound`) |
| `TZW_START_LEVEL=n` | the first level played is step n (0-24) of the game's level list: even = the 13 levels, odd = bonus levels |

## License

The code in this repository is under the [MIT License](LICENSE); `wrapper\src\third_party\stb_vorbis.c` is public
domain (Sean Barrett). The upscaled textures are made with Real-ESRGAN (BSD 3-Clause License, Xintao Wang); the
upscaler is not part of the release. Tarzan and its data belong to their rights holders.

## Support

This project is free. If it is useful to you, you can [buy me a coffee on Ko-fi](https://ko-fi.com/xsauroxplayer).
