/* Entry point of our winmm.dll. TARZAN.EXE imports WINMM.dll, and winmm.dll is not a KnownDLL: Windows loads this
   file from the game folder at start, before any code of the game runs. It passes every winmm export on to the
   system DLL (winmm_fwd.c, made by tools/gen_winmm_proxy.py), puts the port's hooks into the exe's import table
   (game.c, present.c, input.c) and is the game's DirectDraw: the game loads "ddraw.dll" with LoadLibraryA when it
   starts its Direct3D mode, and game.c answers with this module, whose DirectDrawCreate is ours (ddraw.c). */
#include "dd.h"
#include "present.h"
#include "game.h"
#include "gpu.h"
#include <psapi.h>
#include <intrin.h>

void winmm_forward_init(HMODULE sys);

static char g_game_dir[MAX_PATH], g_ini[MAX_PATH];
static BYTE *g_game_lo, *g_game_hi;     /* TARZAN.EXE in memory */
static HMODULE g_sys_winmm;

static const char *caller_of(void *ret)
{
    HMODULE m;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, ret, &m)) {
        GetModuleBaseNameA(GetCurrentProcess(), m, name, sizeof name);
        return fmt("%s+0x%lx", name, (unsigned long)((BYTE *)ret - (BYTE *)m));
    }
    return fmt("%p", ret);
}

/* ---- DirectDraw entry points (exported, see winmm.def) ---- */

HRESULT WINAPI px_DirectDrawCreate(GUID *guid, void **out, IUnknown *outer)
{
    log_debug("DirectDrawCreate(%s) from %s", fmt_guid(guid), caller_of(_ReturnAddress()));
    DDraw *dd;
    HRESULT hr = ddraw_create(&dd);
    *out = SUCCEEDED(hr) ? &dd->dd1 : NULL;
    return hr;
}

HRESULT WINAPI px_DirectDrawCreateEx(GUID *guid, void **out, REFIID iid, IUnknown *outer)
{
    log_line("DirectDrawCreateEx(%s) from %s: not supported", fmt_guid(iid), caller_of(_ReturnAddress()));
    *out = NULL;
    return DDERR_UNSUPPORTED;
}

HRESULT WINAPI px_DirectDrawEnumerateA(LPDDENUMCALLBACKA cb, void *ctx)
{
    cb(NULL, "Primary Display Driver", "display", ctx);
    return DD_OK;
}

HRESULT WINAPI px_DirectDrawCreateClipper(DWORD flags, void **out, IUnknown *outer)
{
    Clipper *c;
    HRESULT hr = clipper_create(&c);
    *out = SUCCEEDED(hr) ? &c->iface : NULL;
    return hr;
}

/* ---- import table hooks ---- */

void hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig)
{
    BYTE *base = (BYTE *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        if (lstrcmpiA((char *)base + d->Name, dll)) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *addrs = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (lstrcmpA((char *)ibn->Name, fn)) continue;
            DWORD old;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            if (orig) *orig = (void *)addrs->u1.Function;
            addrs->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
            return;
        }
    }
    log_debug("hook_iat: %s!%s not imported", dll, fn);
}

/* ---- watchdog (log level 2) ---- */

volatile LONG g_stat_frames, g_stat_draws, g_stat_blts, g_stat_locks, g_stat_rt2d;

/* 2D writes to a 3D render target matter for rendering the 3D at a higher resolution */
void stat_2d_write(Surface *s)
{
    if (s->caps & DDSCAPS_3DDEVICE) g_stat_rt2d++;
}
static HANDLE g_main_thread;

static DWORD WINAPI watchdog(void *arg)
{
    LONG last[5] = { 0 };
    for (;;) {
        Sleep(2000);
        LONG now[5] = { g_stat_frames, g_stat_draws, g_stat_blts, g_stat_locks, g_stat_rt2d };
        LONG d[5];
        for (int i = 0; i < 5; i++) d[i] = now[i] - last[i], last[i] = now[i];
        if (d[0] || d[1] || d[2] || d[3]) {
            log_line("last 2 s: %ld frames, %ld draws, %ld blits, %ld locks, %ld 2D writes to 3D targets", d[0], d[1],
                     d[2], d[3], d[4]);
            continue;
        }
        CONTEXT c = { 0 };
        c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(g_main_thread) != (DWORD)-1) {
            GetThreadContext(g_main_thread, &c);
            ResumeThread(g_main_thread);
            const ULONG_PTR *sp = (const ULONG_PTR *)c.Esp;
            char trail[512] = "";
            int n = 0;
            for (int i = 0; i < 48 && n < 6; i++) {
                if (!IsBadReadPtr(sp + i, 4) && (BYTE *)sp[i] >= g_game_lo && (BYTE *)sp[i] < g_game_hi) {
                    lstrcatA(trail, fmt(" %08lx", (unsigned long)sp[i]));
                    n++;
                }
            }
            log_line("idle 2 s: main thread at %s, game addresses on stack:%s", caller_of((void *)c.Eip), trail);
        }
    }
}

/* ---- crash report ---- */

static LONG g_crashes;

static LONG CALLBACK on_exception(EXCEPTION_POINTERS *ep)
{
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION &&
        code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_STACK_OVERFLOW)
        return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_crashes) > 3) return EXCEPTION_CONTINUE_SEARCH;
    const CONTEXT *c = ep->ContextRecord;
    const ULONG_PTR *info = ep->ExceptionRecord->ExceptionInformation;
    log_line("EXCEPTION 0x%08lx at %s (%s address %p)", code, caller_of(ep->ExceptionRecord->ExceptionAddress),
             info[0] == 1 ? "writing" : info[0] == 8 ? "executing" : "reading", (void *)info[1]);
    log_line("  eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx",
             c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    const ULONG_PTR *sp = (const ULONG_PTR *)c->Esp;
    for (int i = 0; i < 64; i++) {
        HMODULE m;
        if (!IsBadReadPtr(sp + i, 4) &&
            GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (void *)sp[i], &m))
            log_line("  stack[%d] %s", i, caller_of((void *)sp[i]));
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void *reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        char sys[MAX_PATH];
        GetSystemDirectoryA(sys, MAX_PATH);     /* SysWOW64 for a 32-bit process: the file system redirector maps it */
        lstrcatA(sys, "\\winmm.dll");
        g_sys_winmm = LoadLibraryA(sys);
        if (!g_sys_winmm) return FALSE;
        winmm_forward_init(g_sys_winmm);

        GetModuleFileNameA(NULL, g_game_dir, MAX_PATH);
        char *slash = strrchr(g_game_dir, '\\');
        if (slash) *slash = 0;
        SetCurrentDirectoryA(g_game_dir);
        /* with the language launcher the game is in it\ or en\ and the port's shared files are one folder up */
        lstrcpyA(g_port_dir, g_game_dir);
        wsprintfA(g_ini, "%s\\TarzanRevived.ini", g_game_dir);
        if (GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES) {
            char *up = strrchr(g_port_dir, '\\');
            if (up) {
                *up = 0;
                wsprintfA(g_ini, "%s\\TarzanRevived.ini", g_port_dir);
                if (GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES) lstrcpyA(g_port_dir, g_game_dir);
            }
            wsprintfA(g_ini, "%s\\TarzanRevived.ini", g_port_dir);
        }
        char level[8];
        g_log_level = GetEnvironmentVariableA("TZW_LOG_LEVEL", level, sizeof level) ? atoi(level)
                                                                                    : GetPrivateProfileIntA("debug", "log", 1, g_ini);
        if (g_log_level > 0) log_open();
        log_line("Tarzan Revived winmm.dll attached, game folder %s, port folder %s", g_game_dir, g_port_dir);
        AddVectoredExceptionHandler(1, on_exception);
        present_config(g_ini);
        texpack_init(g_port_dir, g_ini);

        HMODULE exe = GetModuleHandleA(NULL);
        MODULEINFO mi;
        if (GetModuleInformation(GetCurrentProcess(), exe, &mi, sizeof mi)) {
            g_game_lo = mi.lpBaseOfDll;
            g_game_hi = g_game_lo + mi.SizeOfImage;
        }
        game_init(exe, inst, g_sys_winmm, g_game_dir, g_ini);
        present_install_hooks(exe);
        input_install_hooks(exe, g_ini);
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread, 0, FALSE,
                        DUPLICATE_SAME_ACCESS);
        if (g_log_level >= 2) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    } else if (reason == DLL_PROCESS_DETACH) {
        log_close();
    }
    return TRUE;
}
