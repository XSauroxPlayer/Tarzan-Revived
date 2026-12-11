/* Tarzan in azione (TARZAN.EXE, 1999-10-22): what the port changes, through the exe's import table only.

   - The CD: the installer copies TARZAN.EXE, TARZAN.CFG and TARZAN.FSD (the game's data) to the hard disk; the films
     (*.ECM) stay in \DATA on the CD. The game looks for a CD-ROM drive (GetLogicalDrives, GetDriveTypeA) holding
     data\tarzan.fsd, data\disney.ecm and data\eurocom.ecm. The port shows one more CD-ROM drive, a free letter,
     whose files are the game folder's ("X:\data\clip01.ecm" -> "<game>\data\clip01.ecm", "X:\data\tarzan.fsd" ->
     "<game>\TARZAN.FSD"); the real CD-ROM drives are hidden.
   - Local disk: the game runs only from a fixed disk (GetDriveTypeA of its own drive): its drive is always one.
   - CD audio: cdaudio.c answers the MCI "cdaudio" device with music\trackNN.ogg.
   - DirectDraw: the Direct3D mode loads "ddraw.dll" with LoadLibraryA: it gets this DLL (main.c, ddraw.c...).
     Glide (glide2x.dll) is never loaded: the game falls back from it to Direct3D.
   - Volume: the options set the music and the effects volume on the Windows mixer (the CD line, the wave line). On
     Windows 10/11 that would change the volume of the whole process or nothing: a mixer of our own answers instead;
     the CD line is the music's volume (cdaudio.c), the wave line the effects' (dsound.c).
   - Films: the open *.ECM file tells the DirectDraw side that a film plays (surface.c, film_lines).
   - Window: in front with the keyboard focus when created.
   - Widescreen ([display] widescreen): the camera's X narrowed in the game's GTE emulation, the HUD put back (below). */
#include "dd.h"
#include "game.h"
#include "present.h"
#include "cdaudio.h"
#include <mmsystem.h>
#include <stdio.h>

static char g_dir[MAX_PATH];            /* the game folder */
static HMODULE g_self;                  /* this DLL, the game's "ddraw.dll" */
static char g_cd;                       /* the letter of our CD-ROM drive, upper case */
static char g_exe_drive;                /* the letter of the game folder's drive, upper case, 0 for a UNC path */
static DWORD g_real_cd_drives;          /* bits of the real CD-ROM drives, hidden from the game */

static DWORD (WINAPI *real_GetLogicalDrives)(void);
static UINT (WINAPI *real_GetDriveTypeA)(LPCSTR);
static HANDLE (WINAPI *real_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static DWORD (WINAPI *real_GetFileAttributesA)(LPCSTR);
static BOOL (WINAPI *real_SetFileAttributesA)(LPCSTR, DWORD);
static HMODULE (WINAPI *real_LoadLibraryA)(LPCSTR);
static BOOL (WINAPI *real_FreeLibrary)(HMODULE);
static HWND (WINAPI *real_CreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);

/* ---- drives ---- */

static char upper(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static DWORD WINAPI my_GetLogicalDrives(void)
{
    return (real_GetLogicalDrives() & ~g_real_cd_drives) | (1u << (g_cd - 'A'));
}

static UINT WINAPI my_GetDriveTypeA(LPCSTR root)
{
    char letter = root && root[0] && root[1] == ':' ? upper(root[0]) : root ? 0 : g_exe_drive;
    UINT type;
    if (letter && letter == g_cd) type = DRIVE_CDROM;
    else if (letter && letter == g_exe_drive) type = DRIVE_FIXED;
    else {
        type = real_GetDriveTypeA(root);
        if (type == DRIVE_CDROM) type = DRIVE_NO_ROOT_DIR;
    }
    log_trace("GetDriveTypeA(%s) = %u", root ? root : "(null)", type);
    return type;
}

static void pick_cd_letter(void)
{
    DWORD drives = real_GetLogicalDrives();
    char root[] = "A:\\";
    for (int i = 0; i < 26; i++) {
        root[0] = (char)('A' + i);
        if ((drives >> i & 1) && real_GetDriveTypeA(root) == DRIVE_CDROM) g_real_cd_drives |= 1u << i;
    }
    for (int i = 25; i >= 3; i--) {
        if (!(drives >> i & 1)) {
            g_cd = (char)('A' + i);
            return;
        }
    }
    g_cd = 'Z';                         /* every letter taken: Z: stands for the CD whatever it is */
}

/* ---- files: "X:\..." on our CD drive -> "<game>\..." ---- */

static const char *redirect(const char *path, char *buf)
{
    if (!path || upper(path[0]) != g_cd || path[1] != ':') return path;
    const char *rest = path + 2;
    /* the CD's data\tarzan.fsd (looked for as the CD check) is the installed TARZAN.FSD: one copy for both */
    if (!lstrcmpiA(rest, "\\data\\tarzan.fsd")) {
        wsprintfA(buf, "%s\\TARZAN.FSD", g_dir);
        return buf;
    }
    if (*rest != '\\' && *rest != '/') {
        wsprintfA(buf, "%s\\%s", g_dir, rest);
    } else {
        wsprintfA(buf, "%s%s", g_dir, rest);
    }
    return buf;
}

/* the film the game plays (*.ECM), while it has it open */
static HANDLE g_film;

BOOL game_film_playing(void) { return g_film != NULL; }

/* ---- the builds: the Italian one (1999-10-22) and the English one (1999-05-27, the UK disc); names in the comments
   are the Italian build's (NOTES.md), the English addresses were found by matching the code (tools/findsig.py) ---- */
typedef struct {
    DWORD stamp;
    const char *name;
    DWORD iat_timeGetTime, iat_Sleep;                   /* the exe's import slots */
    DWORD film_wait_at, film_sleep_at;                  /* in the film player FUN_0048d2c0 */
    DWORD film_frame, film_sound, film_start, film_deadline;
    DWORD level_start_at, level_step;                   /* FUN_004733f0, the step of the level list */
    DWORD set_rot, set_trans, gte_rot, gte_trans;       /* SetRotMatrix, SetTransMatrix and their matrices */
    DWORD queue_add, prim_count, prims;                 /* FUN_0049e220 and the primitive queue */
    DWORD level_thunk, level_objects;                   /* jmp FUN_00437b00 */
    DWORD hud_object, hud_sprite, hud_sprite2;          /* FUN_004386a0, FUN_004a02c0, FUN_004a0450 */
    DWORD hud_calls[8];                                 /* their calls in the HUD part of FUN_00437b00 */
} Build;

static const Build g_builds[] = {
    { 0x38102bc9, "Tarzan in azione, Italian, 1999-10-22", 0x4af218, 0x4af144, 0x48d441, 0x48d0ba,
      0x70a918, 0x70a924, 0x709aec, 0x70a910, 0x4733f0, 0x523a0f, 0x49ed00, 0x49edf0, 0x71345c, 0x713480,
      0x49e220, 0x9f6a28, 0x9f9910, 0x41cc10, 0x437b00, 0x4386a0, 0x4a02c0, 0x4a0450,
      { 0x437c17, 0x437c4f, 0x437c77, 0x437c7e } },
    { 0x374d3468, "Tarzan, English, 1999-05-27", 0x4ba220, 0x4ba148, 0x4986a1, 0x49831a,
      0x719d80, 0x719d8c, 0x718f54, 0x719d78, 0x47ece0, 0x533fe4, 0x4a9f00, 0x4a9ff0, 0x7228c4, 0x7228e8,
      0x4a9450, 0xa05a80, 0xa08968, 0x4291b0, 0x4446f0, 0x445290, 0x4ab2e0, 0x4ab4a0,
      { 0x4447eb, 0x444824, 0x444835, 0x44483c, 0x444864, 0x44486b } },
};
static const Build *B;                  /* the running build, NULL if unknown (then nothing is patched) */

static void write_code(void *at, const void *code, SIZE_T n)
{
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(at, code, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
}

/* an instruction with a 32-bit address in it: the bytes before, the address, the bytes after */
static BOOL code_is(DWORD at, const BYTE *head, int nhead, DWORD addr, const BYTE *tail, int ntail)
{
    const BYTE *p = (const BYTE *)at;
    return !memcmp(p, head, nhead) && *(const DWORD *)(p + nhead) == addr && !memcmp(p + nhead + 4, tail, ntail);
}

/* Films keep pace with their sound. The ECM player (FUN_0048d2c0) streams the film's sound into a 4-second
   DirectSound buffer (22050 Hz, 16-bit mono: 2940 bytes a frame at 15 frames a second) and times the pictures with
   timeGetTime: it draws frame n at the time of frame n-1, one frame early, and DirectSound on Windows 10/11 starts
   later than it did in 1999. Measured: the sound was 1.5 frames (100 ms) behind the lips. At 0x48d441 the player
   reads timeGetTime and sleeps until the time of the frame; that block now calls film_wait, which waits for the
   buffer's play cursor to reach frame n instead and moves the player's start time (0x709aec) so that frame n is on
   time for it (its late-frame check would otherwise drop every other frame). */
#define FILM_FRAME B->film_frame       /* the frame just decoded, drawn when film_wait returns */
#define FILM_SOUND B->film_sound       /* IDirectSoundBuffer * of the film, or NULL */
#define FILM_START B->film_start       /* timeGetTime of frame 0 */
#define FILM_DEADLINE B->film_deadline /* timeGetTime of the previous frame */
#define FILM_FRAME_BYTES 2940
#define FILM_BUFFER_BYTES 176400
static DWORD (WINAPI *sys_timeGetTime)(void);

static void film_wait(void)
{
    int frame = *(volatile int *)FILM_FRAME;
    void **buf = *(void ***)FILM_SOUND;
    DWORD status = 0, play, write;
    typedef HRESULT (WINAPI *GetCurrentPosition_t)(void *, DWORD *, DWORD *);
    typedef HRESULT (WINAPI *GetStatus_t)(void *, DWORD *);
    GetCurrentPosition_t get_position = buf ? (GetCurrentPosition_t)(*(void ***)buf)[4] : NULL;
    if (!buf || frame <= 0 || FAILED(((GetStatus_t)(*(void ***)buf)[9])(buf, &status)) || !(status & 1)) {
        int ms = *(volatile int *)FILM_DEADLINE - (int)sys_timeGetTime() - 1;   /* the game's own wait */
        if (ms > 0) Sleep(ms);
        return;
    }
    DWORD target = (DWORD)frame * FILM_FRAME_BYTES % FILM_BUFFER_BYTES, start = sys_timeGetTime();
    while (SUCCEEDED(get_position(buf, &play, &write))) {
        DWORD ahead = (target + FILM_BUFFER_BYTES - play) % FILM_BUFFER_BYTES;
        if (ahead == 0 || ahead > FILM_BUFFER_BYTES / 2 || sys_timeGetTime() - start > 250) break;
        DWORD ms = ahead * 1000 / 44100;
        Sleep(ms > 2 ? ms - 2 : 1);
    }
    DWORD now = sys_timeGetTime();
    *(volatile DWORD *)FILM_START = now - (DWORD)(frame - 1) * 1000 / 15;
    if (frame % 15 == 0) log_debug("film frame %d shown after waiting %lu ms for its sound", frame, now - start);
}

static void *g_film_wait_ptr = film_wait;

/* The film's decoding thread writes each second of sound into the buffer 3 seconds ahead, after waiting for the play
   cursor to leave that part of the buffer: Sleep(5), read the cursor again, and stop waiting if it has not moved
   (the buffer is not playing). On Windows 10/11 the cursor moves in steps of about 10 ms, so the wait ended at once
   and the thread overwrote the last 60 ms of the second being played (measured: 0..44100 written with the cursor at
   41522), a click every second. That Sleep (0x48d0bc) now waits until the cursor really moves, at most 100 ms. */
static void WINAPI film_sound_sleep(DWORD ms)
{
    void **buf = *(void ***)FILM_SOUND;
    typedef HRESULT (WINAPI *GetCurrentPosition_t)(void *, DWORD *, DWORD *);
    DWORD first, play, write, start = sys_timeGetTime();
    if (!buf || FAILED(((GetCurrentPosition_t)(*(void ***)buf)[4])(buf, &first, &write))) { Sleep(ms); return; }
    do Sleep(1);
    while (SUCCEEDED(((GetCurrentPosition_t)(*(void ***)buf)[4])(buf, &play, &write)) && play == first &&
           sys_timeGetTime() - start < 100);
}

static void *g_film_sound_sleep_ptr = film_sound_sleep;

static void patch_film_timing(void)
{
    /* call [timeGetTime]; mov ecx, eax  ->  call [g_film_wait_ptr]; jmp 0x48d458 (past the game's Sleep) */
    static const BYTE call_ind[] = {0xFF, 0x15}, mov_ecx_mov_eax[] = {0x8B, 0xC8, 0xA1};
    BYTE *at = (BYTE *)B->film_wait_at;
    if (!code_is(B->film_wait_at, call_ind, 2, B->iat_timeGetTime, mov_ecx_mov_eax, 3) ||
        *(DWORD *)(at + 9) != B->film_deadline) {
        log_line("film timing: unexpected code at 0x%lx, not patched", B->film_wait_at);
        return;
    }
    BYTE code[8] = {0xFF, 0x15, 0, 0, 0, 0, 0xEB, 0x0F};
    void **slot = &g_film_wait_ptr;
    memcpy(code + 2, &slot, 4);
    write_code(at, code, sizeof code);

    /* push 5; call [Sleep]  ->  push 5; call [g_film_sound_sleep_ptr] */
    static const BYTE push5_call[] = {0x6A, 0x05, 0xFF, 0x15};
    if (!code_is(B->film_sleep_at, push5_call, 4, B->iat_Sleep, NULL, 0)) {
        log_line("film sound: unexpected code at 0x%lx, not patched", B->film_sleep_at);
        return;
    }
    void **slot2 = &g_film_sound_sleep_ptr;
    write_code((BYTE *)B->film_sleep_at + 4, &slot2, 4);
}

/* tests: TZW_START_LEVEL=n plays step n of the game's level list (0x4e2098, 25 steps of 0x3c bytes: the even ones
   the 13 levels, the odd ones the bonus levels) as the first level of the session. The step is the signed byte at
   0x523a0f; FUN_004733f0 starts a level and begins with mov al, [0x523a0f]: that instruction becomes a call to
   level_start, which sets the step the first time and returns it in eax. */
static int g_start_level = -1;

static int level_start(void)
{
    if (g_start_level >= 0) {
        *(volatile signed char *)B->level_step = (signed char)g_start_level;
        log_line("tests: this level is step %d of the level list", g_start_level);
        g_start_level = -1;
    }
    return *(volatile signed char *)B->level_step;
}

static void patch_start_level(void)
{
    char buf[16];
    if (!GetEnvironmentVariableA("TZW_START_LEVEL", buf, sizeof buf)) return;
    static const BYTE mov_al[] = {0xA0};
    BYTE *at = (BYTE *)B->level_start_at;
    int n = atoi(buf);
    if (n < 0 || n > 24 || !code_is(B->level_start_at, mov_al, 1, B->level_step, NULL, 0)) return;
    g_start_level = n;
    BYTE code[5] = {0xE8};
    LONG rel = (LONG)((BYTE *)level_start - (at + 5));
    memcpy(code + 1, &rel, 4);
    write_code(at, code, sizeof code);
}

/* Widescreen. The 3D goes through the game's emulation of the PlayStation's GTE: SetRotMatrix (0x49ed00) and
   SetTransMatrix (0x49edf0) load the camera matrix (0x71345c, 3x3 floats) and translation (0x713480), and the
   projection functions (0x490560...0x490c00) make x = OFX + H * X / Z. Only those functions read the matrix. With
   the first row and the x of the translation scaled by 1 / f the game projects a view f times wider into its 640
   columns (and its own clipping and culling, done on those columns, follow), and present.c shows the picture f
   times wider. */
static float g_gte_x = 1.0f;            /* scale of the camera's X now, 1 / the widening */
static float g_gte_x_level = 1.0f;      /* the same for the level (the HUD is drawn at 1) */
static LONG g_level_draws;              /* FUN_00437b00 calls (the objects and HUD of a level) since the last frame */

static void __cdecl my_SetRotMatrix(const short *m)
{
    float *r = (float *)B->gte_rot;
    for (int i = 0; i < 9; i++) r[i] = (float)m[i] * (1.0f / 4096.0f);
    r[0] *= g_gte_x;
    r[1] *= g_gte_x;
    r[2] *= g_gte_x;
}

static void __cdecl my_SetTransMatrix(const BYTE *m)
{
    float *t = (float *)B->gte_trans;
    t[0] = (float)*(const int *)(m + 0x14) * g_gte_x;
    t[1] = (float)*(const int *)(m + 0x18);
    t[2] = (float)*(const int *)(m + 0x1c);
}

static void jump_to(BYTE *at, void *fn)
{
    BYTE code[5] = {0xE9};
    LONG rel = (LONG)((BYTE *)fn - (at + 5));
    memcpy(code + 1, &rel, 4);
    write_code(at, code, sizeof code);
}

static void patch_gte(void)
{
    static const BYTE rot[] = {0x83, 0xEC, 0x30, 0x8B, 0x44, 0x24, 0x34, 0x56, 0x57};
    static const BYTE trans[] = {0x8B, 0x44, 0x24, 0x04, 0xDB, 0x40, 0x14, 0xD9, 0x1D};
    if (memcmp((void *)B->set_rot, rot, sizeof rot) || !code_is(B->set_trans, trans, sizeof trans, B->gte_trans, NULL, 0)) {
        log_line("widescreen: unexpected code at 0x%lx / 0x%lx, not patched", B->set_rot, B->set_trans);
        return;
    }
    jump_to((BYTE *)B->set_rot, (void *)my_SetRotMatrix);
    jump_to((BYTE *)B->set_trans, (void *)my_SetTransMatrix);
}

/* the camera's X scale becomes s: also the matrix the game loaded last */
static void gte_x_scale(float s)
{
    if (!B) return;
    float r = s / g_gte_x, *m = (float *)B->gte_rot, *t = (float *)B->gte_trans;
    m[0] *= r;
    m[1] *= r;
    m[2] *= r;
    t[0] *= r;
    g_gte_x = s;
}

void game_set_widening(float f)
{
    g_gte_x_level = f > 1.0f ? 1.0f / f : 1.0f;
    gte_x_scale(g_gte_x_level);
}

/* The HUD keeps its shape. FUN_00437b00 (called through the thunk at 0x41cc10) draws the objects of a level, then
   (from 0x437bef) the HUD: its 3D objects (Tarzan's face, the leaves: FUN_004386a0) and its sprites (the pieces of
   the health vine: FUN_004a02c0, FUN_004a0450). Those calls go through hud_object / hud_sprite: each element is
   drawn with the original projection and its primitives in the game's queue (0x9f9910, 0x3c bytes each, x of the
   corners at +0, +4, +8, y at +0xc..; count at 0x9f6a28) are noted. After FUN_00437b00 the elements that touch make
   groups (the pieces of the vine, the face on its leaf); each group is narrowed back to its width on the wide screen
   and goes to the left edge, the right edge or the middle, from where it was on the 4:3 screen. */
#define PRIM_COUNT (*(volatile int *)B->prim_count)
#define PRIM(i) ((float *)(B->prims + (i) * 0x3c))
#define HUD_MAX 96

static struct { int first, last, group; float x0, x1, y0, y1; } g_hud[HUD_MAX];
static int g_hud_count;

static void hud_begin(int *first)
{
    *first = PRIM_COUNT;
    gte_x_scale(1.0f);
}

static void hud_end(int first)
{
    gte_x_scale(g_gte_x_level);
    int last = PRIM_COUNT;
    if (last <= first || g_hud_count == HUD_MAX) return;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = first; i < last; i++)
        for (int k = 0; k < 3; k++) {
            x0 = min(x0, PRIM(i)[k]);
            x1 = max(x1, PRIM(i)[k]);
            y0 = min(y0, PRIM(i)[3 + k]);
            y1 = max(y1, PRIM(i)[3 + k]);
        }
    int n = g_hud_count++;
    g_hud[n].first = first;
    g_hud[n].last = last;
    g_hud[n].group = n;
    g_hud[n].x0 = x0;
    g_hud[n].x1 = x1;
    g_hud[n].y0 = y0;
    g_hud[n].y1 = y1;
}

static int hud_group(int i)
{
    while (g_hud[i].group != i) i = g_hud[i].group = g_hud[g_hud[i].group].group;
    return i;
}

static void hud_place(void)
{
    int n = g_hud_count;
    float f = 1.0f / g_gte_x_level;
    g_hud_count = 0;
    if (f <= 1.0f) return;
    const float gap = 4.0f;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < i; j++)
            if (g_hud[i].x0 <= g_hud[j].x1 + gap && g_hud[j].x0 <= g_hud[i].x1 + gap &&
                g_hud[i].y0 <= g_hud[j].y1 + gap && g_hud[j].y0 <= g_hud[i].y1 + gap)
                g_hud[hud_group(i)].group = hud_group(j);
    for (int g = 0; g < n; g++) {
        if (hud_group(g) != g) continue;
        float x0 = 1e9f, x1 = -1e9f;
        for (int i = 0; i < n; i++)
            if (hud_group(i) == g) {
                x0 = min(x0, g_hud[i].x0);
                x1 = max(x1, g_hud[i].x1);
            }
        float mid = (x0 + x1) * 0.5f;
        float shift = mid < 640.0f / 3 ? 0.0f : mid > 1280.0f / 3 ? 640.0f - 640.0f / f : 320.0f - 320.0f / f;
        for (int i = 0; i < n; i++)
            if (hud_group(i) == g)
                for (int p = g_hud[i].first; p < g_hud[i].last; p++)
                    for (int k = 0; k < 3; k++) PRIM(p)[k] = PRIM(p)[k] / f + shift;
    }
}

static void __cdecl draw_level_objects(void)
{
    g_hud_count = 0;
    g_level_draws++;
    ((void (__cdecl *)(void))B->level_objects)();
    hud_place();
}

static void __cdecl hud_object(void *obj)
{
    int first;
    hud_begin(&first);
    ((void (__cdecl *)(void *))B->hud_object)(obj);
    hud_end(first);
}

static void __cdecl hud_sprite(void *sprite, int flags)
{
    int first;
    hud_begin(&first);
    ((void (__cdecl *)(void *, int))B->hud_sprite)(sprite, flags);
    hud_end(first);
}

static void __cdecl hud_sprite2(void *sprite, int flags)
{
    int first;
    hud_begin(&first);
    ((void (__cdecl *)(void *, int))B->hud_sprite2)(sprite, flags);
    hud_end(first);
}

/* a call rel32 or a jmp rel32 (op 0xE8 / 0xE9) at `at` to `target` */
static BOOL goes_to(DWORD at, BYTE op, DWORD target)
{
    const BYTE *p = (const BYTE *)at;
    return p[0] == op && (DWORD)(at + 5 + *(const LONG *)(p + 1)) == target;
}

/* the call rel32 at `at` goes to `to` */
static void redirect_call(DWORD at, void *to)
{
    LONG rel = (LONG)((BYTE *)to - ((BYTE *)at + 5));
    write_code((BYTE *)at + 1, &rel, 4);
}

static void patch_hud(void)
{
    BOOL ok = goes_to(B->level_thunk, 0xE9, B->level_objects);
    for (int i = 0; i < 8 && B->hud_calls[i]; i++)
        ok = ok && (goes_to(B->hud_calls[i], 0xE8, B->hud_object) || goes_to(B->hud_calls[i], 0xE8, B->hud_sprite) ||
                    goes_to(B->hud_calls[i], 0xE8, B->hud_sprite2));
    if (!ok) {
        log_line("widescreen: unexpected code in the HUD calls, the HUD is stretched");
        return;
    }
    for (int i = 0; i < 8 && B->hud_calls[i]; i++) {
        DWORD at = B->hud_calls[i];
        redirect_call(at, goes_to(at, 0xE8, B->hud_object) ? (void *)hud_object
                          : goes_to(at, 0xE8, B->hud_sprite) ? (void *)hud_sprite : (void *)hud_sprite2);
    }
    jump_to((BYTE *)B->level_thunk, (void *)draw_level_objects);
}

BOOL game_level_drawn(void)
{
    return InterlockedExchange(&g_level_draws, 0) > 0;
}

/* tests: TZW_DUMP_TRIS=n writes every triangle the game queues in frame n (FUN_0049e220) with the return addresses
   into the exe found on the stack, to dump_tris.txt */
static FILE *g_tri_file;
static LONG g_tri_frame = -1;

static void __stdcall tri_probe(const DWORD *stack)
{
    if (g_tri_frame < 0 || g_stat_frames < g_tri_frame) return;
    if (g_stat_frames > g_tri_frame) {
        if (g_tri_file) fclose(g_tri_file);
        g_tri_file = NULL;
        g_tri_frame = -1;
        return;
    }
    if (!g_tri_file && !(g_tri_file = fopen(port_path("dump_tris.txt"), "w"))) { g_tri_frame = -1; return; }
    const float *t = (const float *)stack[2];
    fprintf(g_tri_file, "tri %.1f %.1f  %.1f %.1f  %.1f %.1f  z %.1f flags %04x |", t[0], t[3], t[1], t[4], t[2], t[5],
            t[6], *(const WORD *)(t + 14));
    for (int i = 1, n = 0; i < 160 && n < 10; i++) {
        DWORD v = stack[i];
        if (v < 0x401005 || v > 0x4c0000) continue;
        const BYTE *p = (const BYTE *)v;
        if (p[-5] == 0xE8 || (p[-6] == 0xFF && p[-5] == 0x15) || (p[-2] == 0xFF && (p[-1] & 0xF8) == 0xD0) ||
            (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10)) {
            fprintf(g_tri_file, " %lx", v);
            n++;
        }
    }
    fputc('\n', g_tri_file);
}

static DWORD g_prim_count_at;

static __declspec(naked) void tri_stub(void)
{
    __asm {
        pushad
        lea eax, [esp + 32]
        push eax
        call tri_probe
        popad
        mov edx, g_prim_count_at
        mov edx, dword ptr [edx]
        ret
    }
}

static void patch_tri_probe(void)
{
    char buf[16];
    static const BYTE mov_edx[] = {0x8B, 0x15};    /* mov edx, [count] */
    BYTE *at = (BYTE *)B->queue_add;
    if (!GetEnvironmentVariableA("TZW_DUMP_TRIS", buf, sizeof buf) || !code_is(B->queue_add, mov_edx, 2, B->prim_count, NULL, 0))
        return;
    g_tri_frame = atol(buf);
    g_prim_count_at = B->prim_count;
    BYTE code[6] = {0xE8, 0, 0, 0, 0, 0x90};
    LONG rel = (LONG)((BYTE *)tri_stub - (at + 5));
    memcpy(code + 1, &rel, 4);
    write_code(at, code, sizeof code);
}

static BOOL is_film(const char *path)
{
    int n = lstrlenA(path);
    return n > 4 && !lstrcmpiA(path + n - 4, ".ecm");
}

static BOOL (WINAPI *real_CloseHandle)(HANDLE);

static BOOL WINAPI my_CloseHandle(HANDLE h)
{
    if (h && h == g_film) {
        log_debug("film closed");
        g_film = NULL;
    }
    return real_CloseHandle(h);
}

static HANDLE WINAPI my_CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                    DWORD flags, HANDLE tmpl)
{
    char buf[MAX_PATH * 2];
    const char *path = redirect(name, buf);
    HANDLE h = real_CreateFileA(path, access, share, sa, disp, flags, tmpl);
    if (h == INVALID_HANDLE_VALUE) log_debug("open %s failed: %lu", path, GetLastError());
    else log_trace("open %s", path);
    if (h != INVALID_HANDLE_VALUE && is_film(path)) {
        log_debug("film %s", path);
        g_film = h;
    }
    return h;
}

static DWORD WINAPI my_GetFileAttributesA(LPCSTR name)
{
    char buf[MAX_PATH * 2];
    const char *path = redirect(name, buf);
    DWORD a = real_GetFileAttributesA(path);
    log_trace("GetFileAttributesA(%s) = 0x%lx", path, a);
    return a;
}

static BOOL WINAPI my_SetFileAttributesA(LPCSTR name, DWORD attr)
{
    char buf[MAX_PATH * 2];
    return real_SetFileAttributesA(redirect(name, buf), attr);
}

/* ---- DirectDraw: "ddraw.dll" is this DLL; no Glide ---- */

static HMODULE WINAPI my_LoadLibraryA(LPCSTR name)
{
    const char *base = name ? strrchr(name, '\\') : NULL;
    base = base ? base + 1 : name;
    if (base && !lstrcmpiA(base, "ddraw.dll")) {
        log_line("the game loads ddraw.dll: the port's DirectDraw");
        return g_self;
    }
    if (base && !lstrcmpiA(base, "glide2x.dll")) {
        log_debug("the game looks for Glide: not offered");
        SetLastError(ERROR_MOD_NOT_FOUND);
        return NULL;
    }
    HMODULE m = real_LoadLibraryA(name);
    log_debug("LoadLibraryA(%s) = %p", name ? name : "(null)", m);
    return m;
}

static BOOL WINAPI my_FreeLibrary(HMODULE m)
{
    return m == g_self ? TRUE : real_FreeLibrary(m);
}

/* ---- the volume mixer: one mixer, a CD line (the music) and a wave line (the effects) ---- */

enum { LINE_CD = 1, LINE_WAVE = 2 };
#define CONTROL_ID(line) ((line) * 16 + 1)
static int g_sfx_volume = 100;

int game_sfx_volume(void) { return g_sfx_volume; }

static UINT WINAPI my_mixerGetNumDevs(void) { return 1; }

static MMRESULT WINAPI my_mixerGetLineInfoA(HMIXEROBJ mixer, LPMIXERLINEA ml, DWORD flags)
{
    if (!ml || ml->cbStruct < sizeof *ml) return MMSYSERR_INVALPARAM;
    DWORD line;
    switch (flags & MIXER_GETLINEINFOF_QUERYMASK) {
    case MIXER_GETLINEINFOF_COMPONENTTYPE:
        line = ml->dwComponentType == MIXERLINE_COMPONENTTYPE_SRC_COMPACTDISC ? LINE_CD
             : ml->dwComponentType == MIXERLINE_COMPONENTTYPE_SRC_WAVEOUT ? LINE_WAVE : 0;
        break;
    case MIXER_GETLINEINFOF_LINEID:
        line = ml->dwLineID == LINE_CD || ml->dwLineID == LINE_WAVE ? ml->dwLineID : 0;
        break;
    default:
        line = 0;
    }
    if (!line) return MIXERR_INVALLINE;
    DWORD size = ml->cbStruct;
    ZeroMemory(ml, size);
    ml->cbStruct = size;
    ml->dwSource = line - 1;
    ml->dwLineID = line;
    ml->fdwLine = MIXERLINE_LINEF_ACTIVE | MIXERLINE_LINEF_SOURCE;
    ml->dwComponentType = line == LINE_CD ? MIXERLINE_COMPONENTTYPE_SRC_COMPACTDISC : MIXERLINE_COMPONENTTYPE_SRC_WAVEOUT;
    ml->cChannels = 1;
    ml->cControls = 1;
    lstrcpyA(ml->szShortName, line == LINE_CD ? "CD" : "Wave");
    lstrcpyA(ml->szName, line == LINE_CD ? "CD Audio" : "Wave");
    ml->Target.dwType = line == LINE_CD ? MIXERLINE_TARGETTYPE_AUX : MIXERLINE_TARGETTYPE_WAVEOUT;
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI my_mixerGetLineControlsA(HMIXEROBJ mixer, LPMIXERLINECONTROLSA mlc, DWORD flags)
{
    if (!mlc || !mlc->pamxctrl || mlc->cbmxctrl < sizeof(MIXERCONTROLA)) return MMSYSERR_INVALPARAM;
    DWORD line;
    switch (flags & MIXER_GETLINECONTROLSF_QUERYMASK) {
    case MIXER_GETLINECONTROLSF_ALL:
    case MIXER_GETLINECONTROLSF_ONEBYTYPE:
        line = mlc->dwLineID;
        if ((flags & MIXER_GETLINECONTROLSF_QUERYMASK) == MIXER_GETLINECONTROLSF_ONEBYTYPE &&
            mlc->dwControlType != MIXERCONTROL_CONTROLTYPE_VOLUME) return MIXERR_INVALCONTROL;
        break;
    case MIXER_GETLINECONTROLSF_ONEBYID:
        line = mlc->dwControlID / 16;
        break;
    default:
        return MMSYSERR_INVALFLAG;
    }
    if (line != LINE_CD && line != LINE_WAVE) return MIXERR_INVALLINE;
    MIXERCONTROLA *c = mlc->pamxctrl;
    ZeroMemory(c, mlc->cbmxctrl);
    c->cbStruct = mlc->cbmxctrl;
    c->dwControlID = CONTROL_ID(line);
    c->dwControlType = MIXERCONTROL_CONTROLTYPE_VOLUME;
    lstrcpyA(c->szShortName, "Volume");
    lstrcpyA(c->szName, "Volume");
    c->Bounds.dwMinimum = 0;
    c->Bounds.dwMaximum = 65535;
    c->Metrics.cSteps = 65536;
    mlc->dwLineID = line;
    mlc->cControls = 1;
    return MMSYSERR_NOERROR;
}

static int *volume_of(DWORD control, int *music)
{
    if (control == CONTROL_ID(LINE_WAVE)) return &g_sfx_volume;
    if (control == CONTROL_ID(LINE_CD)) {
        *music = cdaudio_get_volume();
        return music;
    }
    return NULL;
}

static MMRESULT WINAPI my_mixerGetControlDetailsA(HMIXEROBJ mixer, LPMIXERCONTROLDETAILS d, DWORD flags)
{
    int music, *v = d ? volume_of(d->dwControlID, &music) : NULL;
    if (!v) return MIXERR_INVALCONTROL;
    if (!d->paDetails || d->cbDetails < sizeof(MIXERCONTROLDETAILS_UNSIGNED)) return MMSYSERR_INVALPARAM;
    DWORD n = max(1, d->cChannels);
    for (DWORD i = 0; i < n; i++)
        ((MIXERCONTROLDETAILS_UNSIGNED *)((BYTE *)d->paDetails + i * d->cbDetails))->dwValue = *v * 65535 / 100;
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI my_mixerSetControlDetails(HMIXEROBJ mixer, LPMIXERCONTROLDETAILS d, DWORD flags)
{
    int music, *v = d ? volume_of(d->dwControlID, &music) : NULL;
    if (!v) return MIXERR_INVALCONTROL;
    if (!d->paDetails || d->cbDetails < sizeof(MIXERCONTROLDETAILS_UNSIGNED)) return MMSYSERR_INVALPARAM;
    DWORD value = ((MIXERCONTROLDETAILS_UNSIGNED *)d->paDetails)->dwValue;
    int percent = (int)min(100, (value * 100 + 32767) / 65535);
    if (v == &music) {
        cdaudio_set_volume(percent);
        log_debug("music volume %d%%", percent);
    } else {
        g_sfx_volume = percent;
        log_debug("effects volume %d%%", percent);
    }
    return MMSYSERR_NOERROR;
}

/* aux devices: the game uses them only on Windows 95/98; none here */
static UINT WINAPI my_auxGetNumDevs(void) { return 0; }

/* ---- window ---- */

static void bring_to_front(HWND hwnd)
{
    HWND fg = GetForegroundWindow();
    DWORD fg_thread = fg ? GetWindowThreadProcessId(fg, NULL) : 0, me = GetCurrentThreadId();
    /* Windows lets a process take the foreground only in some cases: sharing the input state of the thread that
       has it lifts the restriction */
    BOOL attached = fg_thread && fg_thread != me && AttachThreadInput(me, fg_thread, TRUE);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    if (attached) AttachThreadInput(me, fg_thread, FALSE);
}

static HWND WINAPI my_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h,
                                     HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    HWND hwnd = real_CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    log_debug("CreateWindowExA(ex 0x%lx, %s, \"%s\", style 0x%lx, %d,%d %dx%d) = %p", ex, HIWORD(cls) ? cls : "#atom",
              title ? title : "", style, x, y, w, h, hwnd);
    if (hwnd && !(style & WS_CHILD)) bring_to_front(hwnd);
    return hwnd;
}

void game_init(HMODULE exe, HMODULE self, HMODULE sys_winmm, const char *dir, const char *ini)
{
    lstrcpynA(g_dir, dir, sizeof g_dir);
    g_self = self;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    DWORD stamp = nt->FileHeader.TimeDateStamp;
    for (int i = 0; i < (int)(sizeof g_builds / sizeof g_builds[0]); i++)
        if (g_builds[i].stamp == stamp) B = &g_builds[i];
    log_line("TARZAN.EXE time stamp 0x%08lx (%s)", stamp, B ? B->name : "unknown build: no fixes in its code");

    real_GetLogicalDrives = GetLogicalDrives;
    real_GetDriveTypeA = GetDriveTypeA;
    g_exe_drive = dir[1] == ':' ? upper(dir[0]) : 0;
    pick_cd_letter();
    log_line("the game's CD drive is %c: (the game folder); hidden CD-ROM drives 0x%lx", g_cd, g_real_cd_drives);

    hook_iat(exe, "KERNEL32.dll", "GetLogicalDrives", my_GetLogicalDrives, NULL);
    hook_iat(exe, "KERNEL32.dll", "GetDriveTypeA", my_GetDriveTypeA, NULL);
    hook_iat(exe, "KERNEL32.dll", "CreateFileA", my_CreateFileA, (void **)&real_CreateFileA);
    hook_iat(exe, "KERNEL32.dll", "CloseHandle", my_CloseHandle, (void **)&real_CloseHandle);
    hook_iat(exe, "KERNEL32.dll", "GetFileAttributesA", my_GetFileAttributesA, (void **)&real_GetFileAttributesA);
    hook_iat(exe, "KERNEL32.dll", "SetFileAttributesA", my_SetFileAttributesA, (void **)&real_SetFileAttributesA);
    hook_iat(exe, "KERNEL32.dll", "LoadLibraryA", my_LoadLibraryA, (void **)&real_LoadLibraryA);
    hook_iat(exe, "KERNEL32.dll", "FreeLibrary", my_FreeLibrary, (void **)&real_FreeLibrary);
    hook_iat(exe, "USER32.dll", "CreateWindowExA", my_CreateWindowExA, (void **)&real_CreateWindowExA);
    hook_iat(exe, "WINMM.dll", "mixerGetNumDevs", my_mixerGetNumDevs, NULL);
    hook_iat(exe, "WINMM.dll", "mixerGetLineInfoA", my_mixerGetLineInfoA, NULL);
    hook_iat(exe, "WINMM.dll", "mixerGetLineControlsA", my_mixerGetLineControlsA, NULL);
    hook_iat(exe, "WINMM.dll", "mixerGetControlDetailsA", my_mixerGetControlDetailsA, NULL);
    hook_iat(exe, "WINMM.dll", "mixerSetControlDetails", my_mixerSetControlDetails, NULL);
    hook_iat(exe, "WINMM.dll", "auxGetNumDevs", my_auxGetNumDevs, NULL);
    /* the music: the game's own music folder, else the port's (shared by the languages) */
    char music[MAX_PATH];
    wsprintfA(music, "%s\\music", dir);
    cdaudio_install(exe, sys_winmm, GetFileAttributesA(music) != INVALID_FILE_ATTRIBUTES ? dir : g_port_dir, 100);
    dsound_install_hooks(exe);
    sys_timeGetTime = (DWORD (WINAPI *)(void))GetProcAddress(sys_winmm, "timeGetTime");
    if (B) {
        if (sys_timeGetTime) patch_film_timing();
        patch_start_level();
        patch_gte();
        patch_hud();
        patch_tri_probe();
    }
}
