/* Upscaled textures. The game's textures are 256x256 pages, stretched over whole hillsides: at high resolution
   they are blurred and grainy. The textures folder of the game holds 4x versions (Real-ESRGAN) of two kinds:

   - single textures, from the game's data (tools/extract_textures.py): the game expands the images of its .TEX
     files into an emulated PlayStation video memory, wherever there is room (on an 8-texel grid), and each 256x256
     part of it becomes a page. textures\index.bin lists them with one 8x8 block of each (its anchor); a page is
     searched block by block for the anchors, every texture found where its pixels match exactly is drawn from its
     4x picture, the rest of the page is scaled up smoothly;
   - whole pages that are not made of those (loading screens, menus), saved while playing: [debug] dump_textures=1
     (or TZW_DUMP_TEXTURES=1) writes every page the game loads to textures_dump\<hash>_<w>x<h>.bmp, 32-bit BGRA,
     alpha 0 on the transparent texels.

   A page with a 4x picture of its own uses it; otherwise its textures are used. tools/upscale_textures.py makes the
   PNGs, textures\<hash>_<w>x<h>.png (hash: texpack_hash of the original pixels). Which texels are transparent is
   always taken from the game's page at load (gpu.c), smoothly scaled up. [display] textures=original turns all of
   this off. */
#include "dd.h"
#include "log.h"
#include <stdlib.h>
#include <math.h>
#define COBJMACROS
#include <wincodec.h>

#define CACHE 2048                  /* decoded 4x pictures kept in memory */
#define CACHE_BYTES (256u << 20)    /* and their most bytes */
#define SCALE 4

static BOOL g_on, g_dump;
static char g_dir[MAX_PATH];
static DWORD *g_avail;              /* hashes of the PNGs in textures\, sorted */
static int g_navail;
static struct { DWORD hash, used; int w, h; DWORD *px; } g_cache[CACHE];
static size_t g_cache_bytes;
static DWORD g_clock;

/* textures\index.bin: "TZTX", version 1, count, then the textures sorted by anchor */
typedef struct { DWORD anchor, hash; WORD w, h, ax, ay; } TexEntry;
static TexEntry *g_tex;
static int g_ntex;
static IWICImagingFactory *g_wic;
static void start_reader(void);
static void load_index(void);

/* FNV-1a of the pixels of a w x h rectangle (rows stride pixels apart) and its size */
static DWORD hash_rect(const DWORD *px, int w, int h, int stride)
{
    DWORD hsh = 2166136261u ^ (DWORD)(w << 16 | h);
    for (int y = 0; y < h; y++, px += stride)
        for (int x = 0; x < w; x++) hsh = (hsh ^ px[x]) * 16777619u;
    return hsh;
}

DWORD texpack_hash(const DWORD *px, int w, int h)
{
    return hash_rect(px, w, h, w);
}

static int cmp_dword(const void *a, const void *b)
{
    DWORD x = *(const DWORD *)a, y = *(const DWORD *)b;
    return x < y ? -1 : x > y;
}

static void load_index(void)
{
    char path[MAX_PATH];
    wsprintfA(path, "%s\\index.bin", g_dir);
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD head[3], n = 0;
    if (ReadFile(f, head, sizeof head, &n, NULL) && n == sizeof head && head[0] == 0x58545A54 && head[1] == 1 &&
        head[2] < 1000000 && (g_tex = malloc(head[2] * sizeof *g_tex)) != NULL) {
        if (ReadFile(f, g_tex, head[2] * sizeof *g_tex, &n, NULL) && n == head[2] * sizeof *g_tex) g_ntex = (int)head[2];
        else log_line("textures: %s is cut short", path);
    }
    CloseHandle(f);
}

void texpack_init(const char *game_dir, const char *ini)
{
    char buf[32];
    g_dump = GetEnvironmentVariableA("TZW_DUMP_TEXTURES", NULL, 0) > 0 ||
             GetPrivateProfileIntA("debug", "dump_textures", 0, ini) != 0;
    GetPrivateProfileStringA("display", "textures", "upscaled", buf, sizeof buf, ini);
    if (lstrcmpiA(buf, "upscaled")) return;
    wsprintfA(g_dir, "%s\\textures", game_dir);
    char pattern[MAX_PATH];
    wsprintfA(pattern, "%s\\*.png", g_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    int cap = 0;
    do {
        DWORD hash;
        char *end;
        hash = strtoul(fd.cFileName, &end, 16);
        if (end != fd.cFileName + 8 || *end != '_') continue;
        if (g_navail == cap) {
            DWORD *n = realloc(g_avail, (cap = cap ? cap * 2 : 256) * sizeof *n);
            if (!n) break;
            g_avail = n;
        }
        g_avail[g_navail++] = hash;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    qsort(g_avail, g_navail, sizeof *g_avail, cmp_dword);
    load_index();
    g_on = g_navail > 0;
    if (g_on) start_reader();
    log_line("textures: %d upscaled pictures in %s, %d of them textures of the game's data", g_navail, g_dir, g_ntex);
}

/* the PNG as BGRA rows; the caller frees */
static DWORD *load_png(const char *path, int *w, int *h)
{
    WCHAR wpath[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH);
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *conv = NULL;
    DWORD *px = NULL;
    UINT uw, uh;
    if (SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(g_wic, wpath, NULL, GENERIC_READ,
                                                               WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frame)) &&
        SUCCEEDED(IWICImagingFactory_CreateFormatConverter(g_wic, &conv)) &&
        SUCCEEDED(IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)frame, &GUID_WICPixelFormat32bppBGRA,
                                                 WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(IWICFormatConverter_GetSize(conv, &uw, &uh)) && (px = malloc((size_t)uw * uh * 4)) != NULL) {
        if (FAILED(IWICFormatConverter_CopyPixels(conv, NULL, uw * 4, uw * uh * 4, (BYTE *)px))) {
            free(px);
            px = NULL;
        }
        *w = (int)uw;
        *h = (int)uh;
    }
    if (conv) IWICFormatConverter_Release(conv);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (dec) IWICBitmapDecoder_Release(dec);
    if (!px) log_line("textures: cannot read %s", path);
    return px;
}

/* The PNGs are read by a thread of their own: a page read while the game draws (or while it times Direct3D at
   start, which a 30 ms pause made it give up for its software renderer) would stall it. Until its page is ready a
   texture is drawn as the game made it. */
static CRITICAL_SECTION g_lock;
static HANDLE g_wake;
static struct { DWORD hash; int w, h; } g_queue[1024];
static int g_nqueue;
static DWORD g_failed[256];
static int g_nfailed;

static int cached(DWORD hash)
{
    for (int i = 0; i < CACHE; i++) if (g_cache[i].px && g_cache[i].hash == hash) return i;
    return -1;
}

static DWORD WINAPI reader(void *arg)
{
    (void)arg;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory,
                                (void **)&g_wic))) {
        log_line("textures: no Windows Imaging Component, upscaled textures off");
        g_on = FALSE;
        return 0;
    }
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        for (;;) {
            EnterCriticalSection(&g_lock);
            if (!g_nqueue) { LeaveCriticalSection(&g_lock); break; }
            DWORD hash = g_queue[0].hash;
            int w = g_queue[0].w, h = g_queue[0].h;
            LeaveCriticalSection(&g_lock);

            char path[MAX_PATH];
            wsprintfA(path, "%s\\%08lx_%dx%d.png", g_dir, hash, w, h);
            int pw = 0, ph = 0;
            DWORD *px = load_png(path, &pw, &ph);
            if (px && (pw % w || ph % h || pw / w != ph / h)) {
                log_line("textures: %s is %dx%d, not a multiple of %dx%d", path, pw, ph, w, h);
                free(px);
                px = NULL;
            }
            EnterCriticalSection(&g_lock);
            if (px) {
                size_t bytes = (size_t)pw * ph * 4;
                for (;;) {  /* the least recently used go, to make room */
                    int slot = -1, empty = -1;
                    for (int i = 0; i < CACHE; i++) {
                        if (!g_cache[i].px) { if (empty < 0) empty = i; continue; }
                        if (slot < 0 || g_cache[i].used < g_cache[slot].used) slot = i;
                    }
                    if (empty >= 0 && g_cache_bytes + bytes <= CACHE_BYTES) {
                        g_cache[empty].hash = hash;
                        g_cache[empty].px = px;
                        g_cache[empty].w = pw;
                        g_cache[empty].h = ph;
                        g_cache[empty].used = ++g_clock;
                        g_cache_bytes += bytes;
                        break;
                    }
                    if (slot < 0) { free(px); break; }
                    g_cache_bytes -= (size_t)g_cache[slot].w * g_cache[slot].h * 4;
                    free(g_cache[slot].px);
                    g_cache[slot].px = NULL;
                }
            } else if (g_nfailed < (int)ARRAYSIZE(g_failed)) {  /* unreadable: never asked for again */
                g_failed[g_nfailed++] = hash;
            }
            memmove(g_queue, g_queue + 1, --g_nqueue * sizeof *g_queue);
            LeaveCriticalSection(&g_lock);
            if (px) log_debug("textures: %08lx read, %dx%d", hash, pw, ph);
        }
    }
}

static void start_reader(void)
{
    InitializeCriticalSection(&g_lock);
    g_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = CreateThread(NULL, 0, reader, NULL, 0, NULL);
    if (!t) { g_on = FALSE; return; }
    SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);
    CloseHandle(t);
}

static BOOL available(DWORD hash)
{
    return hash && bsearch(&hash, g_avail, g_navail, sizeof *g_avail, cmp_dword);
}

static BOOL failed(DWORD hash)
{
    for (int f = 0; f < g_nfailed; f++) if (g_failed[f] == hash) return TRUE;
    return FALSE;
}

/* asks the reader for a picture (under g_lock); TRUE if there is nothing to wait for: it is in the cache already,
   or it cannot be read */
static BOOL request(DWORD hash, int w, int h)
{
    int i = cached(hash);
    if (i >= 0) {
        g_cache[i].used = ++g_clock;
        return TRUE;
    }
    for (int q = 0; q < g_nqueue; q++) if (g_queue[q].hash == hash) return FALSE;
    if (failed(hash)) return TRUE;  /* nothing to wait for */
    if (g_nqueue < (int)ARRAYSIZE(g_queue)) {
        g_queue[g_nqueue].hash = hash;
        g_queue[g_nqueue].w = w;
        g_queue[g_nqueue].h = h;
        g_nqueue++;
        SetEvent(g_wake);
    }
    return FALSE;
}

/* the textures of the index found in a page */
typedef struct { const TexEntry *e; int x, y; } Found;

static int find_textures(const DWORD *argb, int w, int h, Found *out, int max)
{
    int n = 0;
    for (int y = 0; y + 8 <= h; y += 8)
        for (int x = 0; x + 8 <= w; x += 8) {
            TexEntry key = { hash_rect(argb + y * w + x, 8, 8, w) };
            int lo = 0, hi = g_ntex;
            while (lo < hi) {   /* the first entry with this anchor */
                int mid = (lo + hi) / 2;
                if (g_tex[mid].anchor < key.anchor) lo = mid + 1; else hi = mid;
            }
            for (int i = lo; i < g_ntex && g_tex[i].anchor == key.anchor && n < max; i++) {
                const TexEntry *e = &g_tex[i];
                int tx = x - e->ax, ty = y - e->ay;
                if (tx < 0 || ty < 0 || tx + e->w > w || ty + e->h > h) continue;
                if (hash_rect(argb + ty * w + tx, e->w, e->h, w) != e->hash || !available(e->hash)) continue;
                out[n].e = e;
                out[n].x = tx;
                out[n].y = ty;
                n++;
            }
        }
    return n;
}

/* the page scaled up smoothly, transparent texels left out of the mix (BGRA, like the pictures) */
static void scale_smooth(const DWORD *argb, int w, int h, DWORD *out)
{
    int ow = w * SCALE, oh = h * SCALE;
    for (int Y = 0; Y < oh; Y++) {
        float fy = (Y + 0.5f) / SCALE - 0.5f;
        int y0 = (int)floorf(fy);
        float ty = fy - y0;
        for (int X = 0; X < ow; X++) {
            float fx = (X + 0.5f) / SCALE - 0.5f;
            int x0 = (int)floorf(fx);
            float tx = fx - x0, acc[3] = { 0 }, wsum = 0;
            for (int k = 0; k < 4; k++) {
                int sx = min(max(x0 + (k & 1), 0), w - 1), sy = min(max(y0 + (k >> 1), 0), h - 1);
                DWORD c = argb[sy * w + sx];
                if (!(c >> 24)) continue;
                float wt = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
                acc[0] += wt * (c & 0xFF);
                acc[1] += wt * (c >> 8 & 0xFF);
                acc[2] += wt * (c >> 16 & 0xFF);
                wsum += wt;
            }
            out[Y * ow + X] = wsum > 0 ? 0xFF000000 | (DWORD)(acc[2] / wsum + 0.5f) << 16 |
                                         (DWORD)(acc[1] / wsum + 0.5f) << 8 | (DWORD)(acc[0] / wsum + 0.5f) : 0;
        }
    }
}

/* pages waiting for textures, for texpack_ready */
static struct { DWORD page; int n; DWORD *wait; } g_waiting[32];
static int g_next_waiting;

/* 0: nothing upscaled for these pixels; 1: being read, *hash says which page (see texpack_ready); 2: *out is the
   page at 4x (BGRA, the caller frees), *out_w, *out_h its size. */
int texpack_get(const DWORD *argb, int w, int h, DWORD **out, int *out_w, int *out_h, DWORD *hash)
{
    if (!g_on) return 0;
    *hash = texpack_hash(argb, w, h);
    int state = 0;
    if (available(*hash)) {     /* a picture of the whole page */
        EnterCriticalSection(&g_lock);
        state = 1;
        if (failed(*hash)) state = 0;
        else if (request(*hash, w, h)) {
            int i = cached(*hash);
            if ((*out = malloc((size_t)g_cache[i].w * g_cache[i].h * 4)) != NULL) {
                memcpy(*out, g_cache[i].px, (size_t)g_cache[i].w * g_cache[i].h * 4);
                *out_w = g_cache[i].w;
                *out_h = g_cache[i].h;
                state = 2;
            }
        }
        LeaveCriticalSection(&g_lock);
        return state;
    }
    if (!g_ntex || w % 8 || h % 8) return 0;
    int max = (w / 8) * (h / 8);
    Found *found = malloc(max * sizeof *found);
    if (!found) return 0;
    int n = find_textures(argb, w, h, found, max);
    if (!n) { free(found); return 0; }

    EnterCriticalSection(&g_lock);
    DWORD *wait = NULL;
    int nwait = 0;
    for (int i = 0; i < n; i++)
        if (!request(found[i].e->hash, found[i].e->w, found[i].e->h)) {
            if (!wait) wait = malloc(n * sizeof *wait);
            if (wait) wait[nwait++] = found[i].e->hash;
        }
    if (nwait) {
        int slot = g_next_waiting++ % (int)ARRAYSIZE(g_waiting);
        free(g_waiting[slot].wait);
        g_waiting[slot].page = *hash;
        g_waiting[slot].n = nwait;
        g_waiting[slot].wait = wait;
        state = 1;
    } else if ((*out = malloc((size_t)w * h * SCALE * SCALE * 4)) != NULL) {
        int ow = w * SCALE;
        scale_smooth(argb, w, h, *out);
        for (int i = 0; i < n; i++) {
            int c = cached(found[i].e->hash);
            if (c < 0 || g_cache[c].w != found[i].e->w * SCALE || g_cache[c].h != found[i].e->h * SCALE) continue;
            for (int y = 0; y < g_cache[c].h; y++)
                memcpy(*out + (found[i].y * SCALE + y) * ow + found[i].x * SCALE, g_cache[c].px + y * g_cache[c].w,
                       g_cache[c].w * 4);
        }
        *out_w = ow;
        *out_h = h * SCALE;
        state = 2;
    }
    LeaveCriticalSection(&g_lock);
    free(found);
    if (state == 2) log_debug("textures: page %08lx made of %d upscaled textures", *hash, n);
    return state;
}

/* what texpack_get asked for has been read (or will never be) */
BOOL texpack_ready(DWORD hash)
{
    if (!g_on) return TRUE;
    EnterCriticalSection(&g_lock);
    BOOL ready = TRUE;
    BOOL page = FALSE;
    for (int s = 0; s < (int)ARRAYSIZE(g_waiting); s++) {
        if (g_waiting[s].page != hash || !g_waiting[s].wait) continue;
        page = TRUE;
        for (int i = 0; i < g_waiting[s].n && ready; i++)
            for (int q = 0; q < g_nqueue; q++) if (g_queue[q].hash == g_waiting[s].wait[i]) ready = FALSE;
    }
    if (!page) for (int q = 0; q < g_nqueue; q++) if (g_queue[q].hash == hash) ready = FALSE;
    LeaveCriticalSection(&g_lock);
    return ready;
}

/* tests: TZW_DUMP_TEXTURES=1 writes the page to textures_dump\ once */
BOOL texpack_dumping(void)
{
    return g_dump;
}

void texpack_dump(const DWORD *argb, const BYTE *keyed, int w, int h)
{
    if (!g_dump) return;
    char path[MAX_PATH];
    CreateDirectoryA(port_path("textures_dump"), NULL);
    wsprintfA(path, "%s\\%08lx_%dx%d.bmp", port_path("textures_dump"), texpack_hash(argb, w, h), w, h);
    /* the game sets a page's color key after loading it: a dump without the key mask is written again with it */
    static DWORD keyed_done[1024];
    static int nkeyed;
    DWORD hash = texpack_hash(argb, w, h);
    if (keyed) {
        for (int i = 0; i < nkeyed; i++) if (keyed_done[i] == hash) return;
        if (nkeyed < (int)ARRAYSIZE(keyed_done)) keyed_done[nkeyed++] = hash;
    }
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, keyed ? CREATE_ALWAYS : CREATE_NEW, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD *px = malloc((size_t)w * h * 4), n;
    if (px) {
        for (int i = 0; i < w * h; i++) px[i] = keyed && keyed[i] ? argb[i] & 0xFFFFFF : argb[i];
        BITMAPFILEHEADER fh = { 0x4D42, sizeof fh + sizeof(BITMAPINFOHEADER) + w * h * 4, 0, 0,
                                sizeof fh + sizeof(BITMAPINFOHEADER) };
        BITMAPINFOHEADER ih = { sizeof ih, w, -h, 1, 32, BI_RGB };
        WriteFile(f, &fh, sizeof fh, &n, NULL);
        WriteFile(f, &ih, sizeof ih, &n, NULL);
        WriteFile(f, px, w * h * 4, &n, NULL);
        free(px);
    }
    CloseHandle(f);
}
