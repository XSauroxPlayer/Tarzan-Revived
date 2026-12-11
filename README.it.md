# Tarzan Revived

*[Read in English](README.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![Il primo livello a 1920x1440](docs/screenshot.png)

**Tarzan in azione** (Disney Interactive / Eurocom, 1999), in italiano e nell'edizione inglese "Disney's Tarzan", su
Windows 10 e 11. Il gioco era fatto per Windows 95/98
con Direct3D 5 o 3dfx Glide, con la musica suonata dal CD. Questo progetto gli dà un nuovo `winmm.dll`, messo accanto
a `TARZAN.EXE` che resta quello originale: disegna il 3D del gioco con Direct3D 11 alla risoluzione del monitor, suona
la musica del CD da file e fa partire il gioco dalla sua cartella senza il disco.

## Giocare

1. Scarica `Tarzan-Revived.zip` dalla pagina [Releases](../../releases) ed estrailo.
2. Avvia `Tarzan\Tarzan.exe` e scegli la lingua: Italiano o English. Su un monitor largo la stessa finestra ha la
   casella Widescreen (visuale più ampia nei livelli). Spunta "Non chiedere più" per saltare la finestra le volte
   successive; `Tarzan.exe --ask` la fa tornare.

Non serve installare niente, montare immagini o avere il CD, e niente viene scritto fuori dalla cartella del gioco (il
gioco non ha mai usato il registro). Prima partono i loghi Disney ed Eurocom (Esc li salta), poi il gioco va in una
finestra senza bordi a schermo intero, scalata sul monitor con le proporzioni 4:3 originali.

Tasti predefiniti (si cambiano nel menu opzioni, F2 > Tastiera):

| Tasto | Azione |
| --- | --- |
| Frecce | muoversi, arrampicarsi |
| Ctrl | salto |
| Spazio | colpo |
| Maiusc / Alt | lancio alto / basso |
| S / A | arma successiva / precedente |
| Z / X | fendente / pugnalata |
| Tab | mostra stato |
| Esc | menu di pausa |
| F2 | opzioni: tastiera, joystick, grafica, suoni |

Il gioco accetta anche joystick e gamepad (F2 > Joystick).

## Cosa sistema

- **Due lingue.** Il disco italiano e quello inglese in un'unica cartella (`it\`, `en\`), ognuno con i suoi filmati,
  le sue voci e le sue partite salvate; `Tarzan.exe` chiede quale giocare. Impostazioni, musica e texture sono in
  comune.
- **Grafica.** La modalità Direct3D del gioco viene disegnata dalla scheda video alla grandezza che ha sullo schermo
  (1920x1440 su un monitor 1440p) invece che a 640x480. Glide, che richiede una scheda 3dfx, è spento; funzionano
  anche le modalità software (F8, F9) e quella in finestra (F10).
- **Schermo intero.** La finestra del gioco riempie il monitor e resta davanti; oppure una finestra, con
  `mode=window`.
- **Widescreen** (`widescreen=1`). I livelli riempiono uno schermo 16:9 o 21:9 con una visuale più ampia della
  giungla, non con l'immagine stirata; l'HUD mantiene la sua forma ai bordi dello schermo. Menu, schermate di
  caricamento e filmati restano 4:3.
- **Il CD.** Il gioco legge dati e filmati dalla sua cartella e non chiede più il disco. La musica CD audio (tracce
  2-21) è convertita in file Ogg Vorbis e suonata come farebbe il CD.
- **Volume.** Il volume di musica ed effetti del menu opzioni cambiava il mixer di Windows; ora cambia solo quello del
  gioco.
- **Texture.** Le texture del paesaggio, tessere da 64x64 pixel stese su intere colline, ad alta risoluzione erano
  sfocate e sgranate: ogni texture del gioco, presa dai suoi dati, è ingrandita 4 volte con Real-ESRGAN e
  disegnata al posto dell'originale (cartella `textures`; `textures=original` la disattiva).
- **Righe.** Le immagini dei menu e dei caricamenti sono fatte a tessere, che ad alta risoluzione mostravano sottili
  righe tra l'una e l'altra.
- **Filmati.** Riempivano solo una riga dello schermo su due, con un'immagine a strisce e scura: ora ogni riga è
  mostrata due volte (`film_lines=original` lascia l'aspetto di allora). Il loro audio arrivava circa 100 ms dopo le
  immagini: ora le immagini seguono l'audio, e gli scatti che l'audio aveva ogni secondo sono spariti.
- **Tastiera.** I tasti premuti in altre finestre non muovono più Tarzan.

## Impostazioni

`TarzanRevived.ini`, accanto a `Tarzan.exe`:

| Sezione | Chiave | Valori (il primo è il predefinito) | Effetto |
| --- | --- | --- | --- |
| `[game]` | `language` | `it`, `en` | l'edizione che avvia `Tarzan.exe` (vi scrive l'ultima scelta) |
| `[launcher]` | `ask` | `1`, `0` | chiedere la lingua a ogni avvio |
| `[display]` | `mode` | `fullscreen`, `window` | fullscreen è una finestra senza bordi scalata sul monitor |
| `[display]` | `topmost` | `1`, `0` | tiene la finestra del gioco sopra le altre |
| `[display]` | `filter` | `sharp`, `smooth` | scalatura dell'immagine 2D |
| `[display]` | `integer_scale` | `1`, `0` | scala l'immagine 2D solo per numeri interi |
| `[display]` | `render_scale` | `0`, `1`..`8` | risoluzione del 3D: 0 = la più alta che lo schermo permette, 1 = 640x480, n = n volte |
| `[display]` | `widescreen` | `0`, `1` | i livelli riempiono uno schermo più largo del 4:3 (fino al 21:9) con una visuale più ampia |
| `[display]` | `renderer` | `gpu`, `cpu` | Direct3D 11, oppure il renderer software se la scheda video dà problemi |
| `[display]` | `fill_cracks` | `1`, `0` | chiude le sottili fessure tra i poligoni che si vedono ad alta risoluzione |
| `[display]` | `film_lines` | `double`, `original` | filmati con ogni riga mostrata due volte, oppure con le righe nere come nel 1999 |
| `[display]` | `max_fps` | `0`, *n* | massimo di fotogrammi al secondo: 0 = la frequenza del monitor |
| `[display]` | `textures` | `upscaled`, `original` | le texture 4x della cartella `textures`, oppure quelle del gioco |
| `[mouse]` | `capture` | `auto`, `on`, `off` | tiene il cursore nel gioco (auto = solo a schermo intero) |
| `[debug]` | `log` | `1`, `0`, `2` | `TarzanRevived_log.txt`: 0 niente, 1 problemi, 2 tutto |
| `[debug]` | `dump_textures` | `0`, `1` | salva in `textures_dump\` ogni pagina di texture che il gioco carica |

Le impostazioni del gioco, i comandi e le partite salvate sono in `TARZAN.CFG`, uno per lingua (`it\`, `en\`).

## Compilare

Servono Python 3, ffmpeg, 7-Zip e Visual Studio 2022 con C++. Le immagini dei dischi non sono in questo repository:
metti `Tarzan.nrg` (il disco italiano; oppure `Tarzan.iso`, lo stesso disco con la traccia dati in settori da 2048 byte
seguita dalle tracce audio) e `TARZANAG.cue` con il suo `.bin` (il disco inglese) nella cartella del repository, o
passane i percorsi.

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-It "percorso\di\Tarzan.nrg"] [-En "percorso\di\TARZANAG.cue"]
```

Esegue `build.bat` (la DLL e il launcher), `tools\build.py` (la cartella del gioco, letta direttamente dalle immagini
dei dischi: file e filmati di ogni edizione in `it\` ed `en\`, le tracce audio come `music\trackNN.ogg`), poi scrive `dist\Tarzan\` e
`dist\Tarzan-Revived.zip`. Per lo sviluppo, `python tools\build.py` e `build.bat` preparano il gioco in `game\`.

Le texture ingrandite richiedono altri tre passi, tutti su `game\`: `python tools\extract_textures.py` estrae ogni
texture dai `TARZAN.FSD` delle due edizioni; `tools\collect_textures.ps1` gioca l'inizio di ogni livello su un desktop nascosto e salva in
`game\textures_dump\` le pagine che non sono fatte di quelle texture (caricamenti, menu; circa 30 minuti);
`python tools\upscale_textures.py` ingrandisce entrambe con [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN)
(`realesrgan-ncnn-vulkan`, portatile, in `scratch\esrgan\` o `--esrgan percorso`) in `game\textures\`.
`make_dist.ps1` copia quella cartella nella release.

| Percorso | Contenuto |
| --- | --- |
| `wrapper\src\` | i sorgenti di `winmm.dll` (C): `game.c` CD, file e mixer, `cdaudio.c` la musica del CD, `dsound.c` il volume degli effetti, `texpack.c` le texture ingrandite, `ddraw.c` `surface.c` `d3d.c` `gpu.c` `raster.c` `present.c` DirectDraw e Direct3D, `winmm_fwd.c` l'inoltro al winmm di sistema |
| `wrapper\TarzanRevived.ini` | le impostazioni predefinite |
| `launcher\` | `Tarzan.exe`, il launcher della lingua |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (prove automatiche), `extract_textures.py`, `collect_textures.ps1`, `upscale_textures.py`, `deskrun.c`, `gen_winmm_proxy.py`, `disasm.py`, `fn.py`, script di esportazione in `ghidra\` |
| `NOTES.md` | come funzionano il gioco e il port, e le analisi dietro ogni correzione (in inglese) |

## Prove

`tools\run_test.ps1` avvia il gioco su un desktop nascosto (schermo e tastiera vera restano liberi; `-Lang en` per l'edizione inglese), preme i tasti
indicati ai secondi indicati, lo chiude e riassume cosa è successo. Salta i loghi, inizia una partita e cammina a
destra:

```
powershell -File tools/run_test.ps1 -Seconds 55 -ShotsEvery 3 -Keys "6:Esc 9:Esc 12:Esc 22:Return 25:Return 28:Return 31:Return 34:Return 40:Right+2500"
```

Variabili d'ambiente lette da `winmm.dll`:

| Variabile | Effetto |
| --- | --- |
| `TZW_LOG_LEVEL=n` | livello del log, al posto di `[debug] log` (3 registra anche ogni file aperto) |
| `TZW_LOG=percorso` | file di log al posto di `TarzanRevived_log.txt` |
| `TZW_TEST_KEYS=...` | tasti programmati, es. `6:Esc 40:Right+2500` (vedi `wrapper\src\input.c`) |
| `TZW_SHOTS=n` | salva il fotogramma mostrato ogni n secondi in `shots\` |
| `TZW_DUMP_FRAME=n` | scrive ogni disegno 3D del fotogramma n in `dump_frame.txt` |
| `TZW_DUMP_TEXTURES=1` | come `[debug] dump_textures=1` |
| `TZW_MUTE=1` | niente audio (`run_test.ps1` lo imposta, tranne con `-Sound`) |
| `TZW_START_LEVEL=n` | il primo livello giocato è il passo n (0-24) dell'elenco dei livelli: pari = i 13 livelli, dispari = i bonus |

## Licenza

Il codice di questo repository è sotto [licenza MIT](LICENSE); `wrapper\src\third_party\stb_vorbis.c` è di pubblico
dominio (Sean Barrett). Le texture ingrandite sono fatte con Real-ESRGAN (licenza BSD 3-Clause, Xintao Wang); il
programma non fa parte della release. Tarzan e i suoi dati appartengono ai rispettivi titolari dei diritti.

## Supporto

Questo progetto è gratuito. Se ti è utile, puoi [offrirmi un caffè su Ko-fi](https://ko-fi.com/xsauroxplayer).
