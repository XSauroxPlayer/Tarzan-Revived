/* The effects volume. The game's options set it on the Windows mixer's wave line, which on Windows 95/98 was the
   volume of everything played with DirectSound (the effects, the voices, the films' sound). game.c answers the
   mixer itself, so the volume is applied here: every sound buffer of the game (not the primary buffer) plays that
   much quieter. The game loads dsound.dll with LoadLibraryA and takes DirectSoundCreate with GetProcAddress; the
   port gives it a DirectSoundCreate that patches the method slots CreateSoundBuffer and SetVolume of the objects
   it returns. */
#include "dd.h"
#include "game.h"
#include "present.h"
#include <math.h>

typedef struct IDirectSound IDirectSound;
typedef struct IDirectSoundBuffer IDirectSoundBuffer;
typedef struct { DWORD dwSize, dwFlags, dwBufferBytes, dwReserved; void *lpwfxFormat; } DSBUFFERDESC1;
#define DSBCAPS_PRIMARYBUFFER 0x00000001
#define DSBCAPS_CTRLVOLUME 0x00000080
#define SLOT_CREATE_SOUND_BUFFER 3
#define SLOT_SET_VOLUME 15

typedef HRESULT (WINAPI *DirectSoundCreateFn)(GUID *, IDirectSound **, IUnknown *);
typedef HRESULT (WINAPI *CreateSoundBufferFn)(IDirectSound *, const DSBUFFERDESC1 *, IDirectSoundBuffer **, IUnknown *);
typedef HRESULT (WINAPI *SetVolumeFn)(IDirectSoundBuffer *, LONG);

static DirectSoundCreateFn real_DirectSoundCreate;
static FARPROC (WINAPI *real_GetProcAddress)(HMODULE, LPCSTR);

/* every vtable patched, with the method it had */
static struct { void **vtbl; void *real; } g_create[4], g_setvol[4];
static IDirectSoundBuffer *g_primary;

static void *find(const void *table, int n, void **vtbl)
{
    const struct { void **vtbl; void *real; } *t = table;
    for (int i = 0; i < n; i++) if (t[i].vtbl == vtbl) return t[i].real;
    return NULL;
}

static BOOL patch_slot(void *table, int n, void **vtbl, int slot, void *repl)
{
    struct { void **vtbl; void *real; } *t = table;
    if (find(t, n, vtbl)) return TRUE;
    for (int i = 0; i < n; i++) {
        if (t[i].vtbl) continue;
        DWORD old;
        if (!VirtualProtect(&vtbl[slot], sizeof(void *), PAGE_READWRITE, &old)) return FALSE;
        t[i].real = vtbl[slot];
        t[i].vtbl = vtbl;
        vtbl[slot] = repl;
        VirtualProtect(&vtbl[slot], sizeof(void *), old, &old);
        return TRUE;
    }
    return FALSE;
}

/* the attenuation of the effects volume, in hundredths of a decibel */
static LONG attenuation(void)
{
    int p = test_muted() ? 0 : game_sfx_volume();
    return p >= 100 ? 0 : p <= 0 ? -10000 : (LONG)(2000.0 * log10(p / 100.0));
}

static HRESULT WINAPI my_SetVolume(IDirectSoundBuffer *b, LONG vol)
{
    SetVolumeFn real = find(g_setvol, ARRAYSIZE(g_setvol), *(void ***)b);
    if (!real) return E_FAIL;
    if (b != g_primary) vol = max(-10000, vol + attenuation());
    return real(b, vol);
}

static HRESULT WINAPI my_CreateSoundBuffer(IDirectSound *ds, const DSBUFFERDESC1 *desc, IDirectSoundBuffer **out, IUnknown *outer)
{
    CreateSoundBufferFn real = find(g_create, ARRAYSIZE(g_create), *(void ***)ds);
    if (!real) return E_FAIL;
    DSBUFFERDESC1 d;
    if (test_muted() && desc && !(desc->dwFlags & DSBCAPS_PRIMARYBUFFER)) { /* a volume to turn down */
        d = *desc;
        d.dwFlags |= DSBCAPS_CTRLVOLUME;
        desc = &d;
    }
    HRESULT hr = real(ds, desc, out, outer);
    if (FAILED(hr) || !out || !*out || !desc) return hr;
    if (desc->dwFlags & DSBCAPS_PRIMARYBUFFER) {
        g_primary = *out;
        return hr;
    }
    void **vtbl = *(void ***)*out;
    if (!patch_slot(g_setvol, ARRAYSIZE(g_setvol), vtbl, SLOT_SET_VOLUME, my_SetVolume)) {
        log_once("dsound: cannot patch SetVolume: no effects volume");
        return hr;
    }
    if (desc->dwFlags & DSBCAPS_CTRLVOLUME) my_SetVolume(*out, 0);
    log_debug("dsound: buffer of %lu bytes, flags 0x%lx, attenuation %ld", desc->dwBufferBytes, desc->dwFlags, attenuation());
    return hr;
}

static HRESULT WINAPI my_DirectSoundCreate(GUID *guid, IDirectSound **out, IUnknown *outer)
{
    HRESULT hr = real_DirectSoundCreate(guid, out, outer);
    if (SUCCEEDED(hr) && out && *out &&
        !patch_slot(g_create, ARRAYSIZE(g_create), *(void ***)*out, SLOT_CREATE_SOUND_BUFFER, my_CreateSoundBuffer))
        log_line("dsound: cannot patch CreateSoundBuffer: no effects volume");
    log_debug("DirectSoundCreate = 0x%08lx", hr);
    return hr;
}

static FARPROC WINAPI my_GetProcAddress(HMODULE m, LPCSTR name)
{
    FARPROC p = real_GetProcAddress(m, name);
    if (p && HIWORD(name) && !lstrcmpA(name, "DirectSoundCreate")) {
        real_DirectSoundCreate = (DirectSoundCreateFn)p;
        return (FARPROC)my_DirectSoundCreate;
    }
    return p;
}

void dsound_install_hooks(HMODULE exe)
{
    hook_iat(exe, "KERNEL32.dll", "GetProcAddress", my_GetProcAddress, (void **)&real_GetProcAddress);
}
