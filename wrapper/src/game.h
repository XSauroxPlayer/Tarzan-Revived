#pragma once
#include <windows.h>
/* game.c: Tarzan (TARZAN.EXE) hooks: the CD drive and its files, DirectDraw, the volume mixer, the window */
void game_init(HMODULE exe, HMODULE self, HMODULE sys_winmm, const char *dir, const char *ini);
int game_sfx_volume(void);               /* the game's sound effects volume, percent (the mixer's wave line) */
void dsound_install_hooks(HMODULE exe);  /* dsound.c: the effects volume on the game's DirectSound buffers */
BOOL game_film_playing(void);            /* a film (*.ECM) is open */
void game_set_widening(float f);         /* widescreen: the 3D projects a view f times wider (1 = the original) */
BOOL game_level_drawn(void);             /* the game drew a level since the last call (its objects and HUD) */
