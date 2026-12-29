/*
 * Commandos 2: Men of Courage - static recompilation host for Windows.
 * Derived from the Robin Hood host (DirectDraw 7, DirectInput 7, the hidden tests)
 * with the pointer and window shims of the Commandos Ammo Pack's, the same
 * studio's earlier engine.
 *
 * A 32-bit host on pcrecomp's runtime/native32 (the native bridge, callbacks and
 * machine lock; see its header). One guest module, lifted: comm2.exe (Pyro Studios,
 * GOG 1.20 (23265), linked 2001-10-02, Visual C++ 6 with a static CRT), at its linked
 * base 0x00400000. Everything else it uses is Windows' own.
 *
 * What this file stands in for:
 *   - HKLM\SOFTWARE\Pyro\Comm2\1.0 (0x008D5E00): DirIns and DirCd, served from
 *     commandos2.reg beside the host, never the real registry;
 *   - the picture: DirectDraw kept in the window (native32_dd_windowed) and each
 *     frame shown by pcrecomp's presenter;
 *   - the pointer, which the game reads in screen pixels of a full-screen window.
 *
 * Two ways to run:
 *   - installed: this program IS the game's comm2.exe. It finds comm2.recomp.img
 *     (the rebased image) beside itself, takes its own folder as the game's, and
 *     passes every argument it does not know to the game.
 *   - development: build\commandos2.exe --run [--game game] [--rebased work\rebased]
 *
 * It is linked for the Windows subsystem. Its log goes to the standard handles when
 * they were redirected or a console is there to attach to, otherwise to
 * commandos2_recomp.log beside it; a crash report to commandos2_crash.log.
 *
 * Linked at /BASE:0x60000000 (CMakeLists.txt) so 0x00400000 is free.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dbghelp.h>
#include <mmsystem.h>
#include <dsound.h>
#include <share.h>
#pragma comment(lib, "winmm.lib")

#include "native32.h"
#include "recomp_trace.h"
#include "present/present.h"

/* ---- the guest module: same base as tools/rebase.py ---------------------- */
#define EXE_NAME "comm2.exe"
#define EXE_BASE 0x00400000u
#define IMAGE_NAME "comm2.recomp.img"  /* the installed image, beside the host */

static char g_game_dir[MAX_PATH];
static char g_host_dir[MAX_PATH];
static char g_image[MAX_PATH];
static char g_guest_cmdline[4096];
static DWORD g_watchdog_s;
static int g_installed;
static int g_classic;                 /* --classic: the game's own blits, no presenter */
/* Bisecting a lift bug (pcrecomp docs/HYBRID.md): --native runs the original
 * exe's own machine code, --lift-range LO HI runs the lifted body of every
 * function in [LO, HI) inside it (more than one range allowed). */
static int g_native;
static uint32_t g_lift_lo[16], g_lift_hi[16];
static int g_lift_n;

#define ARG(n) MEM32(g_esp + 4 + 4 * (n))

static IMAGE_NT_HEADERS32* nt_of(uint32_t base) {
    uint8_t* b = (uint8_t*)(uintptr_t)base;
    return (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
}

static int is_exe_name(const char* path) {
    const char* p = path;
    for (const char* s = path; *s; s++)
        if (*s == '\\' || *s == '/' || *s == ':') p = s + 1;
    return !_stricmp(p, EXE_NAME);
}

static int file_exists(const char* p) {
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* ---- the loader's shims (stdcall, arguments from g_esp) ----------------- */

static void shim_GetModuleHandleA(void) {
    const char* name = (const char*)(uintptr_t)ARG(0);
    g_eax = (!name || is_exe_name(name)) ? EXE_BASE : (uint32_t)(uintptr_t)GetModuleHandleA(name);
    g_esp += 4 + 1 * 4;
}

static void shim_GetModuleFileNameA(void) {
    char* out = (char*)(uintptr_t)ARG(1);
    uint32_t size = ARG(2);
    if (!ARG(0) || ARG(0) == EXE_BASE) {
        char path[MAX_PATH];
        _snprintf(path, sizeof path - 1, "%s\\%s", g_game_dir, EXE_NAME);
        path[MAX_PATH - 1] = 0;
        uint32_t len = (uint32_t)strlen(path);
        if (size) {
            uint32_t k = len < size ? len : size - 1;
            memcpy(out, path, k);
            out[k] = 0;
            len = k;
        }
        g_eax = len;
    } else {
        g_eax = GetModuleFileNameA((HMODULE)(uintptr_t)ARG(0), out, size);
    }
    g_esp += 4 + 3 * 4;
}

/* A message box is logged as well as shown: the game's errors (no sound device,
 * an old DirectX) are what a test run needs to see. Nobody could answer one on
 * the hidden desktop of --headless. */
static int g_headless;                /* --headless */
static void shim_MessageBoxA(void) {
    fprintf(stderr, "[messagebox] %s: %s\n", (char*)(uintptr_t)ARG(2), (char*)(uintptr_t)ARG(1));
    if (g_headless) g_eax = IDOK;
    else {
        int n = mach_release();          /* it pumps messages, for the game's window too */
        int r = MessageBoxA((HWND)(uintptr_t)ARG(0), (char*)(uintptr_t)ARG(1), (char*)(uintptr_t)ARG(2), ARG(3));
        mach_reacquire(n);
        g_eax = (uint32_t)r;
    }
    g_esp += 4 + 4 * 4;
}

/* The game's own exit: logged with where it came from, then the real call. */
static void shim_ExitProcess(void) {
    fprintf(stderr, "[exit] ExitProcess(%u) in sub_%08X, last native call %s\n", ARG(0), g_cur_func, g_cur_import);
    fflush(stderr);
    fflush(stdout);
    ExitProcess(ARG(0));
}

/* The guest CRT installs its own unhandled-exception filter: a lifted
 * address native code cannot call, and it would replace the host's report. */
static void shim_SetUnhandledExceptionFilter(void) { g_eax = 0; g_esp += 4 + 4; }

/* The log names every file opened for writing (the saves, the settings) and every
 * open that fails. */
static void shim_CreateFileA(void) {
    const char* p = (const char*)(uintptr_t)ARG(0);
    g_eax = (uint32_t)(uintptr_t)CreateFileA(p, ARG(1), ARG(2), (LPSECURITY_ATTRIBUTES)(uintptr_t)ARG(3), ARG(4),
                                             ARG(5), (HANDLE)(uintptr_t)ARG(6));
    DWORD err = GetLastError();
    if ((ARG(1) & GENERIC_WRITE) || g_eax == (uint32_t)-1)
        fprintf(stderr, "[file] %s %s (disposition %u): %s %lu\n", (ARG(1) & GENERIC_WRITE) ? "write" : "read", p, ARG(4),
                g_eax == (uint32_t)-1 ? "failed, error" : "ok", g_eax == (uint32_t)-1 ? err : 0ul);
    SetLastError(err);
    g_esp += 4 + 7 * 4;
}

/* ---- the registry --------------------------------------------------------
 * HKLM\SOFTWARE\Pyro\Comm2\1.0, as GOG's installer writes it: DirIns, the game's
 * folder, and DirCd, ".\" (read at 0x008D5E00). Served from commandos2.reg beside the
 * host, made on the first run and again when the game's folder has moved. */
static void reg_escape(char* out, size_t n, const char* in) {
    size_t k = 0;
    for (; *in && k + 2 < n; in++) {
        if (*in == '\\' || *in == '"') out[k++] = '\\';
        out[k++] = *in;
    }
    out[k] = 0;
}

static int registry_setup(void) {
    char file[MAX_PATH];
    _snprintf(file, sizeof file - 1, "%s\\commandos2.reg", g_host_dir);
    file[sizeof file - 1] = 0;
    char dir[2 * MAX_PATH], line[2 * MAX_PATH + 32], want[2 * MAX_PATH + 32];
    int same = 0;
    reg_escape(dir, sizeof dir, g_game_dir);
    _snprintf(want, sizeof want - 1, "\"DirIns\"=\"%s\\\\\"", dir);
    want[sizeof want - 1] = 0;
    FILE* have = fopen(file, "r");
    if (have) {
        while (fgets(line, sizeof line, have)) if (!_strnicmp(line, want, strlen(want))) same = 1;
        fclose(have);
    }
    if (!same) {
        FILE* f = fopen(file, "w");
        if (!f) { fprintf(stderr, "cannot write %s\n", file); return 0; }
        fprintf(f, "REGEDIT4\n\n[HKEY_LOCAL_MACHINE\\SOFTWARE\\Pyro\\Comm2\\1.0]\n"
                   "\"DirCd\"=\".\\\\\"\n\"DirIns\"=\"%s\\\\\"\n\n", dir);
        fclose(f);
        printf("  made %s\n", file);
    }
    return native32_registry(file);
}

/* ---- the picture: pcrecomp's presenter ----------------------------------- */
static void size_menu(void* m);
static void size_command(int id);
present_hooks present_title = {
    .menu = size_menu, .command = size_command,
    .name = "Commandos 2: Men of Courage", .ini = "commandos2_recomp.ini", .section = "display",
    .shape_w = 4, .shape_h = 3,
    .scale = PRESENT_FSR,      /* painted art, as in Robin Hood; F10 or F12 for the others */
};

static uint32_t* g_frame;            /* the last picture, 0x00RRGGBB */
static int g_frame_w, g_frame_h;
static HWND g_game_hwnd;
static unsigned g_frames;

/* Not a window of no size: Windows 11 puts one of its own into a program for touch
 * input (UAC_InputIndicatorOverlayWnd), visible and 0x0. On the hidden desktop it
 * came first, and the tests' keys and clicks went to it. */
static BOOL CALLBACK find_game_window(HWND w, LPARAM out) {
    DWORD pid;
    RECT r;
    GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(w) && !GetParent(w) &&
        GetWindowRect(w, &r) && !IsRectEmpty(&r)) { *(HWND*)out = w; return FALSE; }
    return TRUE;
}

static int mask_shift(uint32_t m) { int s = 0; while (m && !(m & 1)) m >>= 1, s++; return s; }
static int mask_bits(uint32_t m) { int b = 0; m >>= mask_shift(m); while (m & 1) m >>= 1, b++; return b; }
static uint32_t expand(uint32_t v, uint32_t m) {
    int b = mask_bits(m);
    v = (v & m) >> mask_shift(m);
    return b >= 8 ? v >> (b - 8) : (v << (8 - b)) | (v >> (2 * b - 8 > 0 ? 2 * b - 8 : 0));
}

/* --fps N: at most N pictures a second, 0 for no limit. Without it the game's own limiter
 * (sub_00415140) decides and each picture is shown as it is drawn (native32_dd_at_once). */
static int g_fps = -1;

/* Always active. The game stops while WM_ACTIVATEAPP says it is not the
 * active application (its window object's +0x380, sub_005B5100) and, on the
 * next activation, releases and remakes every surface: right for an exclusive
 * full-screen game, wrong for one in a window beside others (and a window
 * that started behind another never ran at all). So between the presenter's
 * procedure and the game's, a deactivation is not passed on, and the game is
 * told once that it is active. */
static WNDPROC g_active_proc;
static int g_told_active;
/* The mouse wheel zooms. The game knows no wheel, only its keys numpad + and - (ZOOM_IN, ZOOM_OUT in
 * its MAPEADOINPUT.MSB), so each notch is one press of them. Pressed and let go on a timer: a press
 * has to last over one of the game's 40 ms steps, and quick notches come one after the other.
 * The game asks GetKeyState for these two (shim_GetKeyState). Not DirectInput, GetAsyncKeyState or
 * messages, each tried alone; so nothing types a "+" into a save's name either. */
#define WHEEL_TIMER 0x5743
static int g_wheel, g_wheel_todo;      /* rest of a notch; presses still to make, + in, - out */
static UINT g_wheel_key;               /* the one that is down */
static void wheel_step(HWND h) {
    if (g_wheel_key)
        g_wheel_key = 0;
    else if (g_wheel_todo) {
        g_wheel_key = g_wheel_todo > 0 ? VK_ADD : VK_SUBTRACT;
        g_wheel_todo += g_wheel_todo > 0 ? -1 : 1;
    } else
        KillTimer(h, WHEEL_TIMER);
}
static void wheel_turn(HWND h, int delta) {
    int n;
    if (present_menu_open) return;
    if ((delta > 0) != (g_wheel_todo > 0)) g_wheel_todo = 0;      /* turned back: forget the rest */
    if ((delta > 0) != (g_wheel > 0)) g_wheel = 0;
    g_wheel += delta;
    n = g_wheel / WHEEL_DELTA;
    g_wheel -= n * WHEEL_DELTA;
    if (!n) return;
    g_wheel_todo += n;
    if (g_wheel_todo > 4) g_wheel_todo = 4;
    if (g_wheel_todo < -4) g_wheel_todo = -4;
    if (!g_wheel_key) wheel_step(h);
    SetTimer(h, WHEEL_TIMER, 60, NULL);
}
static LRESULT CALLBACK active_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_ACTIVATEAPP) {
        /* and each later activation neither (0x004537B0): it made every surface again, so each click
         * back into the window was a hitch */
        if (!wp || g_told_active) return 0;
        g_told_active = 1;
    }
    /* The window's size and place are the presenter's (F11, a drag): the
     * game, which holds its full-screen window at 640x480, does not see them
     * asked for (F11 moved the window to the corner and left it small). */
    if (m == WM_WINDOWPOSCHANGING || m == WM_GETMINMAXINFO || m == WM_SIZING || m == WM_NCCALCSIZE)
        return DefWindowProcA(h, m, wp, lp);
    if (m == WM_MOUSEWHEEL) { wheel_turn(h, GET_WHEEL_DELTA_WPARAM(wp)); return 0; }
    if (m == WM_TIMER && wp == WHEEL_TIMER) { wheel_step(h); return 0; }
    return CallWindowProcA(g_active_proc, h, m, wp, lp);
}
static void keep_active(HWND w) {
    g_active_proc = (WNDPROC)SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)active_proc);
    PostMessageA(w, WM_ACTIVATEAPP, TRUE, 0);   /* through the game's loop, on its thread */
    if (g_headless) SetActiveWindow(w), SetFocus(w);   /* nobody else will, on the hidden desktop */
}

/* --pace: how evenly the pictures come. Each one that is more than 55 ms after the last is named
 * in the log with the work the game did for it (from the end of its last wait to the start of this
 * one); every 250 pictures a summary. */
static int g_pace;
static LONGLONG g_pace_woke;                    /* the end of the game's last wait */
static double g_pace_work, g_pace_over;         /* the last picture's work; the longest wait beyond the one asked for */
static double pace_ms(LONGLONG ticks) {
    static LARGE_INTEGER f;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    return (double)ticks * 1000.0 / (double)f.QuadPart;
}
static int pace_cmp(const void* a, const void* b) { double x = *(const double*)a, y = *(const double*)b; return (x > y) - (x < y); }
static void pace_picture(void) {
    static LARGE_INTEGER last; static double gap[250], work[250]; static int n; static unsigned late;
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    if (last.QuadPart) {
        gap[n] = pace_ms(t.QuadPart - last.QuadPart);
        work[n] = g_pace_work;
        if (gap[n] > 55.0) {
            late++;
            fprintf(stderr, "[pace] frame %u: %.1f ms after the last; work before the wait %.1f, since it %.1f\n", g_frames, gap[n],
                    g_pace_work, g_pace_woke ? pace_ms(t.QuadPart - g_pace_woke) : 0.0);
        }
        if (++n == 250) {
            qsort(gap, 250, sizeof *gap, pace_cmp); qsort(work, 250, sizeof *work, pace_cmp);
            fprintf(stderr, "[pace] 250 pictures: gap median %.1f, 5%% %.1f, 95%% %.1f, longest %.1f ms; %u late; work median %.1f, 95%% %.1f, longest %.1f; wait over by at most %.2f\n",
                    gap[125], gap[12], gap[237], gap[249], late, work[125], work[237], work[249], g_pace_over);
            n = 0, late = 0, g_pace_over = 0;
        }
    }
    last = t;
}
/* The same for the pictures on the display: when each was handed to it, and how long that took. */
static void pace_shown(LONGLONG t0) {
    static LONGLONG last; static double gap[250], took[250]; static int n;
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    if (last) {
        gap[n] = pace_ms(t.QuadPart - last), took[n] = pace_ms(t.QuadPart - t0);
        if (gap[n] > 70.0) fprintf(stderr, "[pace] shown: %.1f ms after the last, showing it took %.1f\n", gap[n], took[n]);
        if (++n == 250) {
            qsort(gap, 250, sizeof *gap, pace_cmp); qsort(took, 250, sizeof *took, pace_cmp);
            fprintf(stderr, "[pace] 250 shown: gap median %.1f, 5%% %.1f, 95%% %.1f, longest %.1f ms; showing median %.1f, longest %.1f\n",
                    gap[125], gap[12], gap[237], gap[249], took[125], took[249]);
            n = 0;
        }
    }
    last = t.QuadPart;
}

/* The presenter's thread. Showing a frame (Direct3D's Present) waits for the
 * display when frames come faster than it takes them, and on the game's
 * thread that held the game to the display's rate or worse. So the game's
 * thread only copies the frame (g_frame, under g_pcs) and wakes this thread,
 * which shows the newest. */
static CRITICAL_SECTION g_pcs;
static HANDLE g_pev, g_pthread;
static DWORD WINAPI presenter_thread(void* arg) {
    (void)arg;
    uint32_t* buf = NULL;
    int bw = 0, bh = 0;
    for (;;) {
        WaitForSingleObject(g_pev, INFINITE);
        EnterCriticalSection(&g_pcs);
        HWND hw = g_game_hwnd;
        int w = g_frame_w, h = g_frame_h;
        if (w != bw || h != bh) { free(buf); buf = (uint32_t*)malloc((size_t)w * h * 4); bw = w, bh = h; }
        if (buf && g_frame) memcpy(buf, g_frame, (size_t)w * h * 4);
        LeaveCriticalSection(&g_pcs);
        if (!hw || !buf) continue;
        present_frame f = { buf, w, h, 32, w * 4, NULL, 0, 0 };
        LARGE_INTEGER t0; QueryPerformanceCounter(&t0);
        present_show(hw, &f);
        if (g_pace) pace_shown(t0.QuadPart);
    }
    return 0;
}

/* The blit of the back buffer to the primary: copy what it covers into the
 * frame, convert, and show the whole frame. 8-, 16- and 32-bit surfaces; the
 * 8-bit palette comes from the surface's own (IDirectDrawSurface::GetPalette). */
static int take_present(void* surface, int version, const void* src_rect) {
    typedef HRESULT (WINAPI *lock_t)(void*, RECT*, void*, DWORD, HANDLE);
    typedef HRESULT (WINAPI *unlock_t)(void*, RECT*);
    typedef HRESULT (WINAPI *getpal_t)(void*, void**);
    typedef HRESULT (WINAPI *getentries_t)(void*, DWORD, DWORD, DWORD, void*);
    void** vt = *(void***)surface;
    if (!vt) return 0;   /* released while a frame was pending (the game quitting) */
    uint8_t d[0x7C] = { 0 };
    *(DWORD*)d = version >= 4 ? 0x7C : 0x6C;
    /* No DDLOCK_WAIT: the game may hold its own lock on this surface while it
     * pumps messages, and a waiting lock on the same thread never returns. */
    if (((lock_t)vt[25])(surface, NULL, d, 0x10 /* READONLY */ | 0x800 /* NOSYSLOCK */, NULL) < 0) return 0;
    int h = *(int*)(d + 0x08), w = *(int*)(d + 0x0C), pitch = *(int*)(d + 0x10);
    const uint8_t* px = *(const uint8_t**)(d + 0x24);
    uint32_t bits = *(uint32_t*)(d + 0x54), rm = *(uint32_t*)(d + 0x58), gm = *(uint32_t*)(d + 0x5C),
             bm = *(uint32_t*)(d + 0x60);
    if (g_pace) pace_picture();
    if (g_frames++ == 0)
        fprintf(stderr, "[present] %dx%d %ubpp masks %08X %08X %08X\n", w, h, bits, rm, gm, bm);
    if (g_frames <= 3 || (g_frames % 600) == 0) {
        unsigned sum = 0;
        for (int i = 0; i < 256 && i < w; i++) sum += *(const uint16_t*)(px + (size_t)(h / 2) * pitch + 2 * i);
        fprintf(stderr, "[present] frame %u surface %p px %p pitch %d rowsum %08X\n",
                g_frames, surface, (const void*)px, pitch, sum);
    }
    if (bits != 8 && bits != 16 && bits != 32) {
        ((unlock_t)vt[32])(surface, NULL);
        return 0;
    }
    if (!g_pev) { InitializeCriticalSection(&g_pcs); g_pev = CreateEventA(NULL, FALSE, FALSE, NULL); }
    EnterCriticalSection(&g_pcs);
    if (w != g_frame_w || h != g_frame_h) {
        free(g_frame);
        g_frame = (uint32_t*)calloc((size_t)w * h, 4);
        g_frame_w = w, g_frame_h = h;
    }
    RECT r = { 0, 0, w, h };
    if (src_rect) {
        r = *(const RECT*)src_rect;
        if (r.left < 0) r.left = 0;
        if (r.top < 0) r.top = 0;
        if (r.right > w) r.right = w;
        if (r.bottom > h) r.bottom = h;
    }
    if (bits == 8) {
        /* the surface's own palette (IDirectDrawPalette::GetEntries) */
        static uint32_t pal[256];
        void* p = NULL;
        uint8_t e[1024];
        if (((getpal_t)vt[20])(surface, &p) >= 0 && p) {
            void** pv = *(void***)p;
            if (((getentries_t)pv[4])(p, 0, 0, 256, e) >= 0)
                for (int i = 0; i < 256; i++)
                    pal[i] = ((uint32_t)e[4 * i] << 16) | ((uint32_t)e[4 * i + 1] << 8) | e[4 * i + 2];
        }
        for (int y = r.top; y < r.bottom; y++) {
            const uint8_t* row = px + (size_t)y * pitch;
            uint32_t* o = g_frame + (size_t)y * w;
            for (int x = r.left; x < r.right; x++) o[x] = pal[row[x]];
        }
    } else if (bits == 16) {
        /* through a table of all 65536 pixels, made once per format (the
         * masks worked out per pixel cost some 7 ms a frame). */
        static uint32_t* lut;
        static uint32_t lut_rm, lut_gm, lut_bm;
        if (!lut || lut_rm != rm || lut_gm != gm || lut_bm != bm) {
            if (!lut) lut = (uint32_t*)malloc(65536 * 4);
            for (uint32_t v = 0; v < 65536; v++) lut[v] = (expand(v, rm) << 16) | (expand(v, gm) << 8) | expand(v, bm);
            lut_rm = rm, lut_gm = gm, lut_bm = bm;
        }
        for (int y = r.top; y < r.bottom; y++) {
            const uint16_t* s = (const uint16_t*)(px + (size_t)y * pitch);
            uint32_t* o = g_frame + (size_t)y * w;
            for (int x = r.left; x < r.right; x++) o[x] = lut[s[x]];
        }
    } else {
        for (int y = r.top; y < r.bottom; y++) {
            const uint32_t* s = (const uint32_t*)(px + (size_t)y * pitch);
            uint32_t* o = g_frame + (size_t)y * w;
            for (int x = r.left; x < r.right; x++) o[x] = s[x] & 0xFFFFFFu;
        }
    }
    LeaveCriticalSection(&g_pcs);
    ((unlock_t)vt[32])(surface, NULL);
    /* The game may make a new window (its own one per display mode): the
     * presenter follows whichever is the game's now. */
    if (g_game_hwnd && !IsWindow(g_game_hwnd)) g_game_hwnd = NULL, g_active_proc = NULL, g_told_active = 0;
    if (!g_game_hwnd) {
        EnumWindows(find_game_window, (LPARAM)&g_game_hwnd);
        if (g_game_hwnd) fprintf(stderr, "[host] the game's window: %p\n", (void*)g_game_hwnd);
    }
    if (!g_game_hwnd) return 0;
    if (!g_active_proc) keep_active(g_game_hwnd);
    if (!g_pthread) {
        /* The first frame here: the presenter takes the window over on the
         * window's own thread; from then on its thread shows the frames. */
        present_frame f = { g_frame, w, h, 32, w * 4, NULL, 0, 0 };   /* square pixels */
        present_show(g_game_hwnd, &f);
        g_pthread = CreateThread(NULL, 0, presenter_thread, NULL, 0, NULL);
    } else
        SetEvent(g_pev);
    return 1;
}

static int input_blocked(void) { return present_menu_open; }

/* The window. Commandos is an exclusive full-screen game: it takes its window
 * to be the whole 640x480 screen at (0, 0), reads the pointer in screen
 * pixels, and sizes its window to the screen. Kept in a window
 * (native32_dd_windowed) and scaled by the presenter, it is told just that:
 * the pointer in frame pixels, the screen and its window the frame's size,
 * and its own moves of the window ignored. Before the presenter has the
 * window (and with --classic) every call is the real one. */
static int ours(HWND w) {
    if (g_classic || !g_present_owns_window || !g_game_hwnd) return 0;
    return !w || w == g_game_hwnd;
}
static int frame_w(void) { return g_frame_w ? g_frame_w : 640; }
static int frame_h(void) { return g_frame_h ? g_frame_h : 480; }

/* A frame drawn since the last present goes out once per pass of the game's loop. */
static volatile LONG g_peeks;
static void check_off(void);
static void shim_PeekMessageA(void) {
    InterlockedIncrement(&g_peeks);
    check_off();
    if (!g_classic) native32_dd_flush();
    void* msg = (void*)(uintptr_t)ARG(0);
    void* w = (void*)(uintptr_t)ARG(1);
    unsigned lo = ARG(2), hi = ARG(3), rm = ARG(4);
    g_eax = (uint32_t)native32_peek_message(msg, w, lo, hi, rm);   /* other guest threads may run meanwhile */
    g_esp += 4 + 5 * 4;
}
static volatile LONG g_test_pointer, g_test_x, g_test_y;
/* A test's key (--key): posted, so Windows' own key state does not have it, and
 * the games ask for that to skip a video. */
static volatile LONG g_test_key;
/* On the hidden desktop (--headless) no window gets the focus, and the games
 * take keys and the pointer only with it: there it is always theirs. */
static HWND test_focus(HWND real) { return !real && g_headless && g_game_hwnd ? g_game_hwnd : real; }
static void shim_GetFocus(void) { g_eax = (uint32_t)(uintptr_t)test_focus(GetFocus()); g_esp += 4; }
static void shim_GetKeyState(void) {
    g_eax = (g_test_key && (LONG)ARG(0) == g_test_key) || (g_wheel_key && ARG(0) == g_wheel_key) ? 0xFFFF8000u : (uint32_t)(int32_t)GetKeyState((int)ARG(0));
    g_esp += 4 + 1 * 4;
}
static void shim_GetCursorPos(void) {
    POINT* p = (POINT*)(uintptr_t)ARG(0);
    if (g_test_pointer) {                /* --click: the test's pointer, in frame pixels */
        p->x = g_test_x, p->y = g_test_y;
        g_eax = 1;
        g_esp += 4 + 1 * 4;
        return;
    }
    g_eax = GetCursorPos(p);
    if (g_eax && ours(NULL)) {
        int x, y;
        ScreenToClient(g_game_hwnd, p);
        x = p->x, y = p->y;
        if (present_client_to_frame(g_game_hwnd, &x, &y)) p->x = x, p->y = y;
    }
    g_esp += 4 + 1 * 4;
}
/* Frame pixels to the screen: present_client_to_frame is a scale and an
 * offset, measured from two client points inside the picture. */
static void shim_SetCursorPos(void) {
    int fx = (int)ARG(0), fy = (int)ARG(1);
    if (g_headless || g_test_pointer || (g_game_hwnd && GetForegroundWindow() != g_game_hwnd)) {
        /* a test, or another program in front: Windows' pointer is the user's */
        if (g_headless || g_test_pointer) g_test_x = fx, g_test_y = fy, g_test_pointer = 1;
        g_eax = 1;
        g_esp += 4 + 2 * 4;
        return;
    }
    if (ours(NULL)) {
        RECT rc;
        GetClientRect(g_game_hwnd, &rc);
        int cx = rc.right / 2, cy = rc.bottom / 2, d = 64;
        int ax = cx, ay = cy, bx = cx + d, by = cy + d;
        present_client_to_frame(g_game_hwnd, &ax, &ay);
        present_client_to_frame(g_game_hwnd, &bx, &by);
        if (bx != ax && by != ay) {
            POINT p = { cx + (fx - ax) * d / (bx - ax), cy + (fy - ay) * d / (by - ay) };
            ClientToScreen(g_game_hwnd, &p);
            fx = p.x, fy = p.y;
        }
    }
    g_eax = SetCursorPos(fx, fy);
    g_esp += 4 + 2 * 4;
}
static void shim_WindowFromPoint(void) {
    POINT p = { (LONG)ARG(0), (LONG)ARG(1) };
    g_eax = ours(NULL) ? (uint32_t)(uintptr_t)g_game_hwnd : (uint32_t)(uintptr_t)WindowFromPoint(p);
    g_esp += 4 + 2 * 4;
}
static void shim_ClientToScreen(void) {
    HWND w = (HWND)(uintptr_t)ARG(0);
    g_eax = ours(w) && w ? 1 : ClientToScreen(w, (POINT*)(uintptr_t)ARG(1));   /* the window is at (0, 0) */
    g_esp += 4 + 2 * 4;
}
/* To the game its window is the whole screen at (0, 0),
 * and the pointer (shim_GetCursorPos) is already in frame pixels, so both
 * are the identity for the game's window. */
static void shim_ScreenToClient(void) {
    HWND w = (HWND)(uintptr_t)ARG(0);
    g_eax = ours(w) && w ? 1 : ScreenToClient(w, (POINT*)(uintptr_t)ARG(1));
    g_esp += 4 + 2 * 4;
}
static void shim_MapWindowPoints(void) {
    HWND from = (HWND)(uintptr_t)ARG(0), to = (HWND)(uintptr_t)ARG(1);
    if (ours(NULL) && (from == g_game_hwnd || to == g_game_hwnd) && (!from || !to || from == to)) g_eax = 0;
    else g_eax = (uint32_t)MapWindowPoints(from, to, (POINT*)(uintptr_t)ARG(2), ARG(3));
    g_esp += 4 + 4 * 4;
}
static void shim_GetClientRect(void) {
    HWND w = (HWND)(uintptr_t)ARG(0);
    RECT* r = (RECT*)(uintptr_t)ARG(1);
    if (w && ours(w)) { SetRect(r, 0, 0, frame_w(), frame_h()); g_eax = 1; }
    else g_eax = GetClientRect(w, r);
    g_esp += 4 + 2 * 4;
}
static void shim_GetWindowRect(void) {
    HWND w = (HWND)(uintptr_t)ARG(0);
    RECT* r = (RECT*)(uintptr_t)ARG(1);
    if (w && ours(w)) { SetRect(r, 0, 0, frame_w(), frame_h()); g_eax = 1; }
    else g_eax = GetWindowRect(w, r);
    g_esp += 4 + 2 * 4;
}
static void shim_SetWindowPos(void) {
    HWND w = (HWND)(uintptr_t)ARG(0);
    g_eax = w && ours(w) ? 1 : SetWindowPos(w, (HWND)(uintptr_t)ARG(1), (int)ARG(2), (int)ARG(3), (int)ARG(4),
                                             (int)ARG(5), ARG(6));
    g_esp += 4 + 7 * 4;
}
/* Its style: the game makes its window a borderless popup for each mode it
 * sets (after the intro, for the menu), which took the presenter's frame,
 * title bar and F11 away. The style is the presenter's once it has the
 * window. */
static void shim_SetWindowLongA(void) {
    HWND w = (HWND)(uintptr_t)ARG(0);
    int idx = (int)ARG(1);
    if (w && ours(w) && (idx == GWL_STYLE || idx == GWL_EXSTYLE)) g_eax = (uint32_t)GetWindowLongA(w, idx);
    else g_eax = (uint32_t)SetWindowLongA(w, idx, (LONG)ARG(2));
    g_esp += 4 + 3 * 4;
}
static void shim_MoveWindow(void) {
    HWND w = (HWND)(uintptr_t)ARG(0);
    g_eax = w && ours(w) ? 1 : MoveWindow(w, (int)ARG(1), (int)ARG(2), (int)ARG(3), (int)ARG(4), (BOOL)ARG(5));
    g_esp += 4 + 6 * 4;
}

/* The window's X, or Alt+F4: to the game, which was full screen, only a destroyed window. */
static void shim_DefWindowProcA(void) {
    HWND h = (HWND)(uintptr_t)ARG(0);
    UINT m = ARG(1);
    WPARAM w = ARG(2);
    LPARAM l = (LPARAM)ARG(3);
    if (m == WM_CLOSE && h == g_game_hwnd) {
        fprintf(stderr, "[exit] the window was closed\n");
        fflush(stderr), fflush(stdout);
        TerminateProcess(GetCurrentProcess(), 0);
    }
    int n = mach_release();
    LRESULT res = DefWindowProcA(h, m, w, l);
    mach_reacquire(n);
    g_eax = (uint32_t)res;
    g_esp += 4 + 4 * 4;
}

/* The movies: DATA\\WOFIP\\*.pop are .avi files with Indeo 5 pictures, which Windows 11
 * cannot play. The game widens a movie's path for IAMMultiMediaStream::OpenFile
 * (0x009136E8), the only .pop that passes here, and gets the converted copy
 * (tools/movies.py) in its place: movies\\ beside the host, or work\\movies. */
static char g_movies[MAX_PATH];
static void shim_MultiByteToWideChar(void) {
    const char* t = (const char*)(uintptr_t)ARG(2);
    int n = (int)ARG(3);
    char own[MAX_PATH];
    size_t k = n == -1 && t ? strlen(t) : 0;
    if (k > 4 && !_stricmp(t + k - 4, ".pop")) {
        const char* f = strrchr(t, '\\');
        _snprintf(own, sizeof own - 1, "%s\\%s", g_movies, f ? f + 1 : t);
        own[sizeof own - 1] = 0;
        int there = file_exists(own);
        fprintf(stderr, "[movie] %s -> %s\n", t, there ? own : "no converted copy, the original");
        if (there) t = own;
    }
    g_eax = (uint32_t)MultiByteToWideChar(ARG(0), ARG(1), t, n, (LPWSTR)(uintptr_t)ARG(4), (int)ARG(5));
    g_esp += 4 + 6 * 4;
}
/* printf(format, ...) of the video code (cdecl): the release build puts the line together and
 * drops it. Written here, not lifted (HOST_BODIES in run_lift.py). */
void sub_004212E0(void) {
    char t[600];
    _vsnprintf(t, sizeof t - 1, (const char*)(uintptr_t)ARG(0), (va_list)(uintptr_t)(g_esp + 8));
    t[sizeof t - 1] = 0;
    fprintf(stderr, "[video] %s\n", t);
    g_esp += 4;
}
/* --size WxH: the mission's picture in any size, for the last of the game's video modes and the wide
 * ones it never had. The game asks these five small functions for the size of a mode
 * (COMM2.CFG's .MODOVIDEO, +0x54 of the settings object) everywhere; its menus ask two others
 * (0x004ED050, 0x004ED060: always 640x480) and stay as they are. */
static int g_size_w, g_size_h;
static const int k_mode_w[4] = { 640, 800, 1024, 1280 }, k_mode_h[4] = { 480, 600, 768, 1024 };
static int g_size_next = -1;          /* chosen in the menu, for the next start: k_sizes' row; -1: nothing */
static const struct { int w, h; } k_sizes[] = {
    { 0, 0 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 },
};
#define SIZES ((int)(sizeof k_sizes / sizeof k_sizes[0]))
#define ID_SIZE 100
/* From the start only: a mission's views and the figures' buffers are made for the size it began in. */
static void size_set(const char* text) {
    int w, h;
    if (sscanf(text, "%dx%d", &w, &h) != 2) { g_size_w = g_size_h = 0; return; }
    /* The map renderer's lists end at 6400x2048 (tools/rebase.py, widen). */
    if (w < 640 || h < 480 || w > 3840 || h > 2048 || (w & 7)) { fprintf(stderr, "size %s: not used\n", text); return; }
    g_size_w = w, g_size_h = h;
}
static void size_menu(void* m) {
    HMENU sub = CreatePopupMenu();
    char t[64];
    for (int i = 0; i < SIZES; i++) {
        int on = g_size_next >= 0 ? g_size_next == i : k_sizes[i].w == g_size_w && k_sizes[i].h == g_size_h;
        if (i) _snprintf(t, sizeof t, "%d x %d", k_sizes[i].w, k_sizes[i].h);
        else strcpy_s(t, sizeof t, "As in the game's video options");
        AppendMenuA(sub, MF_STRING | (on ? MF_CHECKED : 0), ID_SIZE + i, t);
    }
    AppendMenuA((HMENU)m, MF_POPUP, (UINT_PTR)sub, "Mission picture (from the next start)");
}
static void size_command(int id) {
    char t[32] = "game";
    if (id < ID_SIZE || id >= ID_SIZE + SIZES) return;
    g_size_next = id - ID_SIZE;
    if (g_size_next) _snprintf(t, sizeof t, "%dx%d", k_sizes[g_size_next].w, k_sizes[g_size_next].h);
    present_ini_set("display", "mission", t);
}
static uint32_t mode_w(uint32_t m) { return g_size_w ? g_size_w : k_mode_w[m > 3 ? 0 : m]; }
static uint32_t mode_h(uint32_t m) { return g_size_w ? g_size_h : k_mode_h[m > 3 ? 0 : m]; }
void sub_004ECF30(void) { g_eax = mode_w(*(uint32_t*)(uintptr_t)(g_esp + 4)); g_esp += 4 + 4; }
void sub_004ECF80(void) { g_eax = mode_h(*(uint32_t*)(uintptr_t)(g_esp + 4)); g_esp += 4 + 4; }
void sub_004ECFD0(void) { g_eax = mode_w(*(uint32_t*)(uintptr_t)(g_ecx + 0x54)); g_esp += 4; }
void sub_004ED010(void) { g_eax = mode_h(*(uint32_t*)(uintptr_t)(g_ecx + 0x54)); g_esp += 4; }
void sub_004ED070(void) {
    uint32_t* out = *(uint32_t**)(uintptr_t)(g_esp + 4); uint32_t m = *(uint32_t*)(uintptr_t)(g_ecx + 0x54);
    out[0] = mode_w(m), out[1] = mode_h(m);
    g_eax = (uint32_t)(uintptr_t)out;
    g_esp += 4 + 4;
}
/* Sleep(1) as 1 ms. Windows 11 ignores timeBeginPeriod for a program it takes for one in the
 * background (its window covered or minimized), and a sleep is 15 ms then; this asks it not to. */
static void steady_timers(void) {
    struct { ULONG version, control, state; } off = { 1, 0x4 /* IGNORE_TIMER_RESOLUTION */ | 0x1 /* EXECUTION_SPEED */, 0 };
    BOOL (WINAPI *set)(HANDLE, int, void*, DWORD) = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessInformation");
    if (set) set(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &off, sizeof off);
    timeBeginPeriod(1);
}
/* wait(float ms), cdecl: the rest of each picture's time (0x00454999, 0x00454B43). The game's own asks
 * QueryPerformanceCounter until it has passed, which kept a whole core busy. This one sleeps until
 * 2 ms before the end and asks only then, so the pictures still come on time. */
void sub_00415140(void) {
    static LARGE_INTEGER freq;
    LARGE_INTEGER t0, t; float ms;
    memcpy(&ms, (const void*)(uintptr_t)(g_esp + 4), 4);
    QueryPerformanceCounter(&t0);
    if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); steady_timers(); }
    if (g_pace_woke) g_pace_work = pace_ms(t0.QuadPart - g_pace_woke);
    if (ms > 2.0f) {
        int n = mach_release();
        do {
            Sleep(1);
            QueryPerformanceCounter(&t);
        } while ((double)(t.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart < (double)ms - 2.0);
        mach_reacquire(n);
    }
    do QueryPerformanceCounter(&t);
    while ((double)(t.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart < (double)ms);
    g_pace_woke = t.QuadPart;
    if (pace_ms(t.QuadPart - t0.QuadPart) - ms > g_pace_over) g_pace_over = pace_ms(t.QuadPart - t0.QuadPart) - ms;
    g_esp += 4;
}
/* The game's own messages for its programmers (0x004014A8, 0x004151F7). */
static void shim_OutputDebugStringA(void) {
    const char* t = (const char*)(uintptr_t)ARG(0);
    if (t) fprintf(stderr, "[game] %s%s", t, *t && t[strlen(t) - 1] == '\n' ? "" : "\n");
    g_esp += 4 + 4;
}
/* The game starts once only: it leaves when its mutex exists already. Hidden tests get a name of
 * their own, so that several run beside each other and beside the user's game. */
/* --net: what the players' games send each other, through DirectPlay 4 (the game: 0x008D3D30, 0x008D3D90,
 * 0x008D3DE0 send, 0x008D3690 reads). The first number of a message is its kind, named in the table at
 * 0x00B46EA0; from player 0 it is DirectPlay's own (3 a new player, 5 one gone, 0x31 the host is gone). */
static int g_net;
typedef HRESULT (WINAPI *dp_sendex_t)(void*, DWORD, DWORD, DWORD, void*, DWORD, DWORD, DWORD, void*, DWORD*);
typedef HRESULT (WINAPI *dp_receive_t)(void*, DWORD*, DWORD*, DWORD, void*, DWORD*);
static dp_sendex_t g_dp_sendex;
static dp_receive_t g_dp_receive;
static void net_line(const char* what, DWORD from, DWORD to, const void* data, DWORD n, HRESULT hr) {
    const uint8_t* b = (const uint8_t*)data;
    char hex[3 * 32 + 1] = "";
    for (DWORD i = 0; b && i < n && i < 32; i++) sprintf(hex + 3 * i, "%02X ", b[i]);
    fprintf(stderr, "[net] %lu frame %u %s %lX to %lX: %lu bytes, %lX: %s\n", GetTickCount(), g_frames, what, from, to, n, hr, hex);
}
/* --check: are the players' missions still the same? The game can tell by itself, but it is switched off
 * (USAR_COMPROBACION_CRC in COMM2.CFG): each turn it sums up where everybody is (0x00472440), sends that as
 * SEND_CRC (0x1F: turn, two sums) and writes DES-SINCRONIZACION on the screen when another player's differs
 * (0x00473295). The byte is on only while the game works on a turn, or it would be saved with the settings:
 * net_receive, the first thing in a turn (0x00472870), sets it, the message loop puts it back. Here the sums are
 * compared once more, to say in the log how many turns were the same and which was the first that was not. */
static int g_check, g_check_held; static uint8_t g_check_was;
static void check_on(void) {
    uint8_t* o = *(uint8_t**)(uintptr_t)0x00B58490;
    if (g_check && o && !g_check_held) { g_check_was = o[0xAC]; o[0xAC] = 1; g_check_held = 1; }
}
static void check_off(void) {
    uint8_t* o = *(uint8_t**)(uintptr_t)0x00B58490;
    if (g_check_held && o) o[0xAC] = g_check_was;
    g_check_held = 0;
}
static void check_sum(const uint8_t* b, DWORD n) {
    static struct { uint32_t turn, sum[2]; DWORD at; int got, bad; } t[256], *e;
    static unsigned same, differ; uint32_t v[3]; DWORD now = GetTickCount();
    if (n != 18 || b[0] != 0x1F) return;
    memcpy(v, b + 1, 12); e = &t[v[0] & 255];
    if (!e->at || e->turn != v[0] || now - e->at > 20000) { memset(e, 0, sizeof *e); e->turn = v[0]; e->sum[0] = v[1]; e->sum[1] = v[2]; e->at = now; }
    if (memcmp(e->sum, v + 1, 8) && !e->bad) {
        e->bad = 1;
        if (++differ <= 5) fprintf(stderr, "[check] turn %u is NOT the same: %08X %08X and %08X %08X (%u the same before)\n", v[0], e->sum[0], e->sum[1], v[1], v[2], same);
    }
    /* The host sends everybody's sums to everybody, their own too. So a turn is compared at the third message: at the
     * host its own, the player's and that passed on; at a player its own, that come back and the host's. */
    if (++e->got == 3 && !e->bad && (++same == 1 || same % 250 == 0)) fprintf(stderr, "[check] turn %u: %u turns the same, %u not\n", v[0], same, differ);
}
static HRESULT WINAPI net_sendex(void* self, DWORD from, DWORD to, DWORD flags, void* data, DWORD n, DWORD pri, DWORD ms, void* ctx, DWORD* id) {
    HRESULT hr = g_dp_sendex(self, from, to, flags, data, n, pri, ms, ctx, id);
    if (g_net) net_line("send", from, to, data, n, hr);
    if (g_check) check_sum((const uint8_t*)data, n);
    return hr;
}
static HRESULT WINAPI net_receive(void* self, DWORD* from, DWORD* to, DWORD flags, void* data, DWORD* n) {
    HRESULT hr = g_dp_receive(self, from, to, flags, data, n);
    if (g_check) check_on();
    if (hr == 0 && g_net) net_line("got", *from, *to, data, *n, hr);
    if (hr == 0 && g_check && *from) check_sum((const uint8_t*)data, *n);
    return hr;
}
/* --dplay ours|ms: whose DirectPlay. Ours (pcrecomp/runtime/dplay4) talks to Microsoft's over the network. Without
 * the option Microsoft's, and ours where Windows does not have it: it is an optional feature, off by default. */
int dp4_com_class(const GUID* what, void** out, HRESULT* hr);
static int g_dplay;                      /* 0 as said, 1 ours, 2 Microsoft's */
static void shim_CoCreateInstance(void) {
    static const GUID dplay = { 0xd1eb6d20, 0x8923, 0x11d0, { 0x9d, 0x97, 0x00, 0xa0, 0xc9, 0x0a, 0x43, 0xcb } };
    const GUID* what = (const GUID*)(uintptr_t)ARG(0);
    void** out = (void**)(uintptr_t)ARG(4);
    HRESULT hr = REGDB_E_CLASSNOTREG;
    if (g_dplay != 1) hr = CoCreateInstance(what, (IUnknown*)(uintptr_t)ARG(1), ARG(2), (const IID*)(uintptr_t)ARG(3), out);
    if (hr < 0 && g_dplay != 2) {
        HRESULT own;
        if (dp4_com_class(what, out, &own)) { hr = own; g_dplay = 1; fprintf(stderr, "[net] our own DirectPlay\n"); }   /* and the other class, too: they belong together */
        else if (g_dplay == 1) hr = CoCreateInstance(what, (IUnknown*)(uintptr_t)ARG(1), ARG(2), (const IID*)(uintptr_t)ARG(3), out);
    }
    if ((g_net || g_check) && hr >= 0 && !memcmp(what, &dplay, sizeof dplay)) {
        void** vt = *(void***)*out;
        DWORD old;
        if (vt[25] != (void*)net_receive && VirtualProtect(vt, 53 * sizeof *vt, PAGE_READWRITE, &old)) {
            g_dp_receive = (dp_receive_t)vt[25], vt[25] = (void*)net_receive;
            g_dp_sendex = (dp_sendex_t)vt[49], vt[49] = (void*)net_sendex;
            VirtualProtect(vt, 53 * sizeof *vt, old, &old);
        }
    }
    g_eax = (uint32_t)hr;
    g_esp += 4 + 5 * 4;
}
static void shim_CreateMutexA(void) {
    char own[MAX_PATH]; const char* name = (const char*)(uintptr_t)ARG(2);
    if (g_headless && name) { snprintf(own, sizeof own, "%s.%lu", name, GetCurrentProcessId()); name = own; }
    g_eax = (uint32_t)(uintptr_t)CreateMutexA((SECURITY_ATTRIBUTES*)(uintptr_t)ARG(0), (BOOL)ARG(1), name);
    g_esp += 4 + 3 * 4;
}
static void shim_GetAsyncKeyState(void) {
    g_eax = g_test_key && (LONG)ARG(0) == g_test_key ? 0xFFFF8001u : g_headless ? 0 : (uint32_t)(int32_t)GetAsyncKeyState((int)ARG(0));
    g_esp += 4 + 1 * 4;
}

/* DirectSound silences a buffer while the window given to it is not in front, unless the buffer was
 * made with DSBCAPS_GLOBALFOCUS. The game's window never is (the presenter's is, and in a hidden test
 * none is): the movies had sound, the menu and the missions none. So every buffer but the primary gets
 * the flag. From The Longest Journey. */
typedef HRESULT (WINAPI *ds_buffer_t)(IDirectSound*, LPCDSBUFFERDESC, IDirectSoundBuffer**, IUnknown*);
static ds_buffer_t g_ds_buffer;
static HRESULT WINAPI ds_CreateSoundBuffer(IDirectSound* ds, LPCDSBUFFERDESC d, IDirectSoundBuffer** out, IUnknown* outer) {
    DSBUFFERDESC c; HRESULT hr; static LONG said;
    if (!d) return g_ds_buffer(ds, d, out, outer);
    memset(&c, 0, sizeof c);
    memcpy(&c, d, d->dwSize < sizeof c ? d->dwSize : sizeof c);
    if (!g_classic && !(c.dwFlags & DSBCAPS_PRIMARYBUFFER)) c.dwFlags = (c.dwFlags & ~DSBCAPS_STICKYFOCUS) | DSBCAPS_GLOBALFOCUS;
    hr = g_ds_buffer(ds, &c, out, outer);
    if (InterlockedIncrement(&said) <= 12 || FAILED(hr))
        fprintf(stderr, "[sound] buffer of %lu bytes, flags %lX -> %lX: %08lX\n", d->dwBufferBytes, d->dwFlags, c.dwFlags, hr);
    return hr;
}
static void shim_DirectSoundCreate(void) {
    static HRESULT (WINAPI *create)(const GUID*, IDirectSound**, IUnknown*);
    IDirectSound** out = (IDirectSound**)(uintptr_t)ARG(1);
    if (!create) create = (void*)GetProcAddress(LoadLibraryA("dsound.dll"), "DirectSoundCreate");
    g_eax = create ? (uint32_t)create((const GUID*)(uintptr_t)ARG(0), out, (IUnknown*)(uintptr_t)ARG(2)) : (uint32_t)DSERR_NODRIVER;
    fprintf(stderr, "[sound] DirectSoundCreate: %08X\n", g_eax);
    if (!g_eax && !g_ds_buffer) {
        void** slot = &(*(void***)*out)[3]; DWORD old;
        if (VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
            g_ds_buffer = (ds_buffer_t)*slot; *slot = (void*)ds_CreateSoundBuffer;
            VirtualProtect(slot, 4, old, &old);
        }
    }
    g_esp += 4 + 3 * 4;
}
static native32_shim_t g_shims[] = {
    { "DSOUND.dll#1", shim_DirectSoundCreate },
    { "DefWindowProcA", shim_DefWindowProcA },
    { "ExitProcess", shim_ExitProcess },
    { "GetModuleHandleA", shim_GetModuleHandleA },
    { "GetModuleFileNameA", shim_GetModuleFileNameA },
    { "MessageBoxA", shim_MessageBoxA },
    { "SetUnhandledExceptionFilter", shim_SetUnhandledExceptionFilter },
    { "CreateFileA", shim_CreateFileA },
    { "CreateMutexA", shim_CreateMutexA },
    { "CoCreateInstance", shim_CoCreateInstance },
    { "MultiByteToWideChar", shim_MultiByteToWideChar },
    { "OutputDebugStringA", shim_OutputDebugStringA },
    { "PeekMessageA", shim_PeekMessageA },
    { "GetCursorPos", shim_GetCursorPos },
    { "SetCursorPos", shim_SetCursorPos },
    { "GetKeyState", shim_GetKeyState },
    { "GetAsyncKeyState", shim_GetAsyncKeyState },
    { "GetFocus", shim_GetFocus },
    { "WindowFromPoint", shim_WindowFromPoint },
    { "ClientToScreen", shim_ClientToScreen },
    { "ScreenToClient", shim_ScreenToClient },
    { "MapWindowPoints", shim_MapWindowPoints },
    { "GetClientRect", shim_GetClientRect },
    { "GetWindowRect", shim_GetWindowRect },
    { "SetWindowPos", shim_SetWindowPos },
    { "MoveWindow", shim_MoveWindow },
    { "SetWindowLongA", shim_SetWindowLongA },
};

/* ---- diagnostics ---------------------------------------------------------- */

void recomp_not_lifted(uint32_t va) {
    fprintf(stderr, "\n[not-lifted] sub_%08X  (called from 0x%08X)\n", va, g_cur_func);
    recomp_dump_trace("not-lifted");
    native32_dump_icalls(8);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 2);
}

static const char* module_of(uint32_t va) {
    if (va >= EXE_BASE && native32_in_guest(EXE_BASE) && va < EXE_BASE + nt_of(EXE_BASE)->OptionalHeader.SizeOfImage)
        return EXE_NAME;
    return "";
}

static char g_crash_buf[8192];
static int g_crash_len;
static void crash_emit(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnprintf(g_crash_buf + g_crash_len, sizeof g_crash_buf - 1 - g_crash_len, fmt, ap);
    va_end(ap);
    if (n > 0) g_crash_len += n;
}

/* The report and the end of the process: a fault in lifted code (the host
 * image), an execute fault anywhere, or whatever no handler took. */
static LONG crash_report(EXCEPTION_POINTERS* ep) {
    static volatile LONG once;
    EXCEPTION_RECORD* r = ep->ExceptionRecord;
    if (InterlockedExchange(&once, 1)) {
        char buf[160];
        int n = _snprintf(buf, sizeof buf, "\n[crash] SECOND fault 0x%08lX at %p while reporting; terminating\n",
                          r->ExceptionCode, r->ExceptionAddress);
        DWORD w;
        WriteFile(GetStdHandle(STD_ERROR_HANDLE), buf, n > 0 ? (DWORD)n : 0, &w, NULL);
        TerminateProcess(GetCurrentProcess(), 3);
    }
    crash_emit("\n=== fault 0x%08lX at 0x%p, thread %lu, t=%lu ===\n", r->ExceptionCode, r->ExceptionAddress,
               GetCurrentThreadId(), GetTickCount());
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
        ULONG_PTR op = r->ExceptionInformation[0];
        uint32_t at = (uint32_t)r->ExceptionInformation[1];
        crash_emit("  %s of 0x%08X %s\n", op == 0 ? "read" : op == 1 ? "write" : "execute", at, module_of(at));
    }
    crash_emit("  in lifted sub_%08X (%s), last native call %s\n", g_cur_func, module_of(g_cur_func),
               g_cur_import);
    if (r->ExceptionCode == EXCEPTION_STACK_OVERFLOW) {
        crash_emit("  stack overflow: esp 0x%p\n", (void*)(uintptr_t)ep->ContextRecord->Esp);
    } else {
        HANDLE proc = GetCurrentProcess(), thr = GetCurrentThread();
        STACKFRAME64 sf;
        CONTEXT ctx = *ep->ContextRecord;
        memset(&sf, 0, sizeof sf);
        sf.AddrPC.Offset = ctx.Eip; sf.AddrPC.Mode = AddrModeFlat;
        sf.AddrFrame.Offset = ctx.Ebp; sf.AddrFrame.Mode = AddrModeFlat;
        sf.AddrStack.Offset = ctx.Esp; sf.AddrStack.Mode = AddrModeFlat;
        SymSetOptions(SymGetOptions() | SYMOPT_LOAD_LINES);
        SymInitialize(proc, NULL, TRUE);
        __try {
            char sym[256] = "";
            DWORD64 disp = 0;
            SYMBOL_INFO* si = (SYMBOL_INFO*)sym;
            si->SizeOfStruct = sizeof(SYMBOL_INFO);
            si->MaxNameLen = sizeof(sym) - sizeof(SYMBOL_INFO);
            if (SymFromAddr(proc, (DWORD64)(uintptr_t)r->ExceptionAddress, &disp, si))
                crash_emit("  faulting instruction in %s+0x%X\n", si->Name, (unsigned)disp);
            IMAGEHLP_LINE64 ln;
            DWORD ld = 0;
            memset(&ln, 0, sizeof ln);
            ln.SizeOfStruct = sizeof ln;
            if (SymGetLineFromAddr64(proc, (DWORD64)(uintptr_t)r->ExceptionAddress, &ld, &ln))
                crash_emit("  at %s:%lu\n", ln.FileName, ln.LineNumber);
            crash_emit("  native stack:\n");
            for (int i = 0; i < 16; i++) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_I386, proc, thr, &sf, &ctx, NULL,
                                 SymFunctionTableAccess64, SymGetModuleBase64, NULL) || !sf.AddrPC.Offset)
                    break;
                char sname[160] = "";
                DWORD64 sd = 0;
                SYMBOL_INFO* si2 = (SYMBOL_INFO*)sname;
                si2->SizeOfStruct = sizeof(SYMBOL_INFO);
                si2->MaxNameLen = sizeof(sname) - sizeof(SYMBOL_INFO);
                if (SymFromAddr(proc, sf.AddrPC.Offset, &sd, si2))
                    crash_emit("    %p  %s+0x%X\n", (void*)(uintptr_t)sf.AddrPC.Offset, si2->Name, (unsigned)sd);
                else
                    crash_emit("    %p\n", (void*)(uintptr_t)sf.AddrPC.Offset);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            crash_emit("  (native stack walk faulted; the rest of the report stands)\n");
        }
    }
    crash_emit("  eax=%08X ecx=%08X edx=%08X ebx=%08X esp=%08X ebp=%08X esi=%08X edi=%08X\n",
               g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi);
    crash_emit("  native: eax=%08X ecx=%08X edx=%08X ebx=%08X esp=%08X ebp=%08X esi=%08X edi=%08X eip=%08X\n",
               (unsigned)ep->ContextRecord->Eax, (unsigned)ep->ContextRecord->Ecx, (unsigned)ep->ContextRecord->Edx,
               (unsigned)ep->ContextRecord->Ebx, (unsigned)ep->ContextRecord->Esp, (unsigned)ep->ContextRecord->Ebp,
               (unsigned)ep->ContextRecord->Esi, (unsigned)ep->ContextRecord->Edi, (unsigned)ep->ContextRecord->Eip);
    crash_emit("last indirect calls (newest first):\n");
    for (int i = 1; i <= 12 && i <= (int)g_icall_trace_idx; i++) {
        uint32_t k = (g_icall_trace_idx - i) & (ICALL_TRACE_SIZE - 1);
        const char* nm = native32_name(g_icall_trace[k]);
        if (!nm) nm = native32_shim_name_by_va(g_icall_trace[k]);
        crash_emit("  0x%08X  from 0x%08X  %s%s\n", g_icall_trace[k], g_icall_from[k], nm ? nm : "",
                   nm ? "" : module_of(g_icall_trace[k]));
    }
    fputs(g_crash_buf, stderr);
    fflush(stderr);
    char path[MAX_PATH];
    _snprintf(path, sizeof path - 1, "%s\\commandos2_crash.log", g_host_dir);
    path[sizeof path - 1] = 0;
    HANDLE f = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w;
        WriteFile(f, g_crash_buf, (DWORD)g_crash_len, &w, NULL);
        CloseHandle(f);
    }
    recomp_trace_flush();
    if (g_installed) {
        char msg[MAX_PATH + 200];
        _snprintf(msg, sizeof msg - 1,
                  "The recompiled game stopped with a fault.\n\nThe report is in\n%s", path);
        msg[sizeof msg - 1] = 0;
        MessageBoxA(NULL, msg, "Commandos 2 (recompiled)", MB_OK | MB_ICONERROR);
    }
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}

static LONG CALLBACK crash(EXCEPTION_POINTERS* ep) {
    EXCEPTION_RECORD* r = ep->ExceptionRecord;
    if ((r->ExceptionCode & 0xF0000000u) != 0xC0000000u) return EXCEPTION_CONTINUE_SEARCH;
    /* A fault inside a native DLL that is not an execute fault is first-chance:
     * leave it to the DLL's own __try; one nobody handles reaches
     * crash_unhandled. */
    if (!(r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2 &&
          r->ExceptionInformation[0] == 8)) {
        HMODULE fm = NULL;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)r->ExceptionAddress, &fm) && fm && fm != GetModuleHandleA(NULL))
            return EXCEPTION_CONTINUE_SEARCH;
    }
    return crash_report(ep);
}

static LONG WINAPI crash_unhandled(EXCEPTION_POINTERS* ep) { return crash_report(ep); }

/* ---- --shot S FILE: the presenter's last frame, as a .bmp ---------------- */
static DWORD g_shot_s[8];
static char g_shot_file[8][MAX_PATH];
static int g_shots;

static void shot(const char* file) {
    if (g_pev) EnterCriticalSection(&g_pcs);      /* the game's thread may be drawing the next one */
    int w = g_frame_w, h = g_frame_h;
    if (!g_frame || !w || !h) {
        if (g_pev) LeaveCriticalSection(&g_pcs);
        printf("[shot] no frame yet\n");
        return;
    }
    DWORD stride = (w * 3 + 3) & ~3u, size = stride * h;
    uint8_t* out = (uint8_t*)calloc(1, size);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t p = g_frame[(size_t)y * w + x];
            uint8_t* o = out + (size_t)(h - 1 - y) * stride + x * 3;
            o[0] = (uint8_t)p, o[1] = (uint8_t)(p >> 8), o[2] = (uint8_t)(p >> 16);
        }
    LeaveCriticalSection(&g_pcs);
    BITMAPINFOHEADER bh = { sizeof bh, w, h, 1, 24, BI_RGB };
    BITMAPFILEHEADER fh = { 0x4D42, sizeof fh + sizeof bh + size, 0, 0, sizeof fh + sizeof bh };
    FILE* f = fopen(file, "wb");
    if (f) {
        fwrite(&fh, sizeof fh, 1, f);
        fwrite(&bh, sizeof bh, 1, f);
        fwrite(out, size, 1, f);
        fclose(f);
        printf("[shot] frame %dx%d -> %s\n", w, h, file);
    }
    free(out);
}

static DWORD WINAPI shot_thread(LPVOID unused) {
    (void)unused;
    DWORD t0 = GetTickCount();
    for (int i = 0; i < g_shots; i++) {
        DWORD at = t0 + g_shot_s[i] * 1000, now = GetTickCount();
        if (at > now) Sleep(at - now);
        shot(g_shot_file[i]);
    }
    return 0;
}

/* ---- --control FILE: a test drives the running game by adding lines to it ---
 * "move X Y", "click X Y", "rclick X Y", "dclick X Y" in the game's pixels, "key VK" (a Windows
 * code: 0x1B Esc, 0x0D Enter), "hold VK MS", "wheel N" (notches, + away from you), "type TEXT", "wait MS", "shot FILE.bmp",
 * "until X Y MS" (until that place of the picture is bright), "frames N" (until N more frames),
 * "jiggle MS" (mouse messages), "refocus" (away and back), "mem ADDRESS", "peek ADDRESS OFFSET ...", "poke VALUE ADDRESS OFFSET ...", "profile N", "trace 0|1", "close" (the window's X), "quit".
 * Input goes to native32's stand-in for the DirectInput devices and as messages to the
 * window: the real mouse and keyboard are left alone. */
static char g_control[MAX_PATH];
static DWORD WINAPI prof_thread(LPVOID unused);
static DWORD g_prof_s, g_prof_n;
static LPARAM g_test_at;
static void test_move(int fx, int fy) {
    RECT rc;
    int cx = 0, cy = 0, x, y;
    HWND w = g_game_hwnd;
    if (!w) return;
    /* the presenter takes a mouse message's place for window pixels */
    GetClientRect(w, &rc);
    for (; cx < rc.right; cx++) { x = cx, y = 0; if (!present_client_to_frame(w, &x, &y) || x >= fx) break; }
    for (; cy < rc.bottom; cy++) { x = 0, y = cy; if (!present_client_to_frame(w, &x, &y) || y >= fy) break; }
    g_test_at = MAKELPARAM(cx ? cx : fx, cy ? cy : fy);
    native32_input_mouse(fx - g_test_x, fy - g_test_y, 0);
    g_test_x = fx, g_test_y = fy, g_test_pointer = 1;
    PostMessageA(w, WM_MOUSEMOVE, 0, g_test_at);
    Sleep(200);
}
static void test_button(int b) {
    g_test_key = b ? VK_RBUTTON : VK_LBUTTON;
    native32_input_button(b, 1);
    PostMessageA(g_game_hwnd, b ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, b ? MK_RBUTTON : MK_LBUTTON, g_test_at);
    Sleep(120);
    g_test_key = 0;
    native32_input_button(b, 0);
    PostMessageA(g_game_hwnd, b ? WM_RBUTTONUP : WM_LBUTTONUP, 0, g_test_at);
}
static void test_key(UINT vk, DWORD ms) {
    UINT sc = MapVirtualKeyA(vk, 0);
    g_test_key = vk;
    native32_input_key((int)sc, 1);
    PostMessageA(g_game_hwnd, WM_KEYDOWN, vk, 1 | (sc << 16));
    Sleep(ms);
    g_test_key = 0;
    native32_input_key((int)sc, 0);
    PostMessageA(g_game_hwnd, WM_KEYUP, vk, 1 | (sc << 16) | 0xC0000000u);
}
static DWORD WINAPI control_thread(LPVOID unused) {
    (void)unused;
    static char line[1024];
    long pos = 0;
    for (;; Sleep(50)) {
        FILE* f = _fsopen(g_control, "rb", _SH_DENYNO);
        if (!f) continue;
        fseek(f, pos, SEEK_SET);
        while (fgets(line, sizeof line, f) && strchr(line, '\n')) {
            int x, y, ms;
            pos = ftell(f);
            line[strcspn(line, "\r\n")] = 0;
            fprintf(stderr, "[control] %s (frame %u)\n", line, g_frames);
            if (sscanf(line, "move %d %d", &x, &y) == 2) test_move(x, y);
            else if (sscanf(line, "click %d %d", &x, &y) == 2) test_move(x, y), test_button(0);
            else if (sscanf(line, "rclick %d %d", &x, &y) == 2) test_move(x, y), test_button(1);
            else if (sscanf(line, "dclick %d %d", &x, &y) == 2) test_move(x, y), test_button(0), Sleep(60), test_button(0);
            else if (sscanf(line, "wheel %d", &x) == 1) PostMessageA(g_game_hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, x * WHEEL_DELTA), g_test_at);
            else if (sscanf(line, "hold %i %d", &x, &y) == 2) test_key((UINT)x, (DWORD)y);
            else if (sscanf(line, "key %i", &x) == 1) test_key((UINT)x, 80);
            else if (!strncmp(line, "type ", 5)) {
                for (const char* c = line + 5; *c; c++) {
                    SHORT v = VkKeyScanA(*c);
                    if (v != -1) test_key((UINT)(v & 0xFF), 60), Sleep(60);
                }
            }
            else if (sscanf(line, "until %d %d %d", &x, &y, &ms) == 3) {
                DWORD t0 = GetTickCount();
                int lit = 0;
                while (!lit && GetTickCount() - t0 < (DWORD)ms) {
                    if (g_pev) {
                        EnterCriticalSection(&g_pcs);
                        if (g_frame && x < g_frame_w && y < g_frame_h) {
                            uint32_t p = g_frame[(size_t)y * g_frame_w + x];
                            lit = (p & 0xFF) + (p >> 8 & 0xFF) + (p >> 16 & 0xFF) > 96;
                        }
                        LeaveCriticalSection(&g_pcs);
                    }
                    Sleep(50);
                }
                fprintf(stderr, "[until] %s after %lu ms\n", lit ? "bright" : "NOT bright", GetTickCount() - t0);
            }
            else if (sscanf(line, "frames %d", &x) == 1) { for (unsigned to = g_frames + x; g_frames < to; ) Sleep(20); }
            else if (!strncmp(line, "peek ", 5)) {                /* "peek ADDRESS OFFSET ...": from pointer to pointer */
                char* c = line + 5;
                uint32_t a = strtoul(c, &c, 16), v = 0;
                int ok = ReadProcessMemory(GetCurrentProcess(), (void*)(uintptr_t)a, &v, 4, NULL);
                while (ok && *c == ' ') {
                    a = v + strtoul(c, &c, 16);
                    ok = ReadProcessMemory(GetCurrentProcess(), (void*)(uintptr_t)a, &v, 4, NULL);
                }
                fprintf(stderr, "[peek] %s = %08X at %08X%s\n", line + 5, v, a, ok ? "" : " (not there)");
            }
            else if (!strncmp(line, "poke ", 5)) {                /* "poke VALUE ADDRESS OFFSET ...": the same way, and adds VALUE there */
                char* c = line + 5;
                uint32_t by = strtoul(c, &c, 16), a = strtoul(c, &c, 16);
                while (*c == ' ' && !IsBadReadPtr((void*)(uintptr_t)a, 4)) a = *(uint32_t*)(uintptr_t)a + strtoul(c, &c, 16);
                if (!IsBadWritePtr((void*)(uintptr_t)a, 4)) { fprintf(stderr, "[poke] %08X: %08X + %X\n", a, *(uint32_t*)(uintptr_t)a, by); *(uint32_t*)(uintptr_t)a += by; }
                else fprintf(stderr, "[poke] %08X is not there\n", a);
            }
            else if (sscanf(line, "mem %x", &x) == 1) {
                uint32_t v = 0;
                int ok = ReadProcessMemory(GetCurrentProcess(), (void*)(uintptr_t)(uint32_t)x, &v, 4, NULL);
                fprintf(stderr, "[mem] %08X = %08X%s\n", x, v, ok ? "" : " (not there)");
            }
            else if (sscanf(line, "jiggle %d", &x) == 1) {        /* a real mouse: up to 1000 messages a second */
                for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < (DWORD)x; Sleep(1))
                    PostMessageA(g_game_hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(300 + rand() % 40, 200 + rand() % 40));
            }
            else if (!strcmp(line, "refocus")) {                  /* another program, and back */
                PostMessageA(g_game_hwnd, WM_ACTIVATEAPP, FALSE, 0);
                Sleep(200);
                PostMessageA(g_game_hwnd, WM_ACTIVATEAPP, TRUE, 0);
            }
            else if (!strncmp(line, "wait ", 5)) Sleep(strtoul(line + 5, NULL, 0));
            else if (!strncmp(line, "shot ", 5)) shot(line + 5);
            else if (!strncmp(line, "profile ", 8)) g_prof_s = 0, g_prof_n = strtoul(line + 8, NULL, 0), prof_thread(NULL);
            else if (sscanf(line, "trace %d", &x) == 1) native32_trace_native = x;
            else if (!strcmp(line, "close")) PostMessageA(g_game_hwnd, WM_CLOSE, 0, 0);
            else if (!strcmp(line, "quit")) ExitProcess(0);
        }
        fclose(f);
    }
}

/* --headless: the game's window goes to a desktop nobody sees, and its sound is
 * off. The program starts itself again there and waits; the job ends the game
 * when this process is ended. Returns -1 in the program itself. */
#define STARTED_ENV "COMM2_STARTED"
static int starter(void) {
    char v[8], me[MAX_PATH], desk[64];
    if (!g_headless || GetEnvironmentVariableA(STARTED_ENV, v, sizeof v)) return -1;
    STARTUPINFOA si = { sizeof si };
    PROCESS_INFORMATION pi;
    DWORD code = 1;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    _snprintf(desk, sizeof desk, "commandos2_%lu", GetCurrentProcessId());
    if (!CreateDesktopA(desk, NULL, NULL, 0, GENERIC_ALL, NULL)) {
        fprintf(stderr, "no hidden desktop (%lu)\n", GetLastError());
        return 1;
    }
    si.lpDesktop = desk;
    HANDLE job = CreateJobObjectA(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim = { 0 };
    lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &lim, sizeof lim);
    GetModuleFileNameA(NULL, me, MAX_PATH);
    SetEnvironmentVariableA(STARTED_ENV, "1");
    SetEnvironmentVariableA("PCRECOMP_MUTE", "1");   /* native32_init mutes, and unmutes in the next ordinary run */
    if (!CreateProcessA(me, GetCommandLineA(), NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "cannot start the game (%lu)\n", GetLastError());
        return 1;
    }
    AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    return (int)code;
}

/* ---- --profile S N: where the game thread is, sampled each ms for N s ----- */
/* what the whole program has used of the processor, in ms */
static double cpu_ms(void) {
    FILETIME c, e, k, u;
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    return (((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime)) / 1e4;
}
typedef struct { uint32_t key; const char* imp; unsigned n; } prof_t;
static int prof_cmp(const void* a, const void* b) { return (int)((const prof_t*)b)->n - (int)((const prof_t*)a)->n; }
static DWORD WINAPI prof_thread(LPVOID unused) {
    (void)unused;
    enum { N = 4096 };
    static prof_t fn[N], im[256];
    int nf = 0, ni = 0;
    memset(fn, 0, sizeof fn), memset(im, 0, sizeof im);
    unsigned total = 0, frames0;
    LONG peeks0;
    timeBeginPeriod(1);
    Sleep(g_prof_s * 1000);
    frames0 = g_frames;
    peeks0 = g_peeks;
    double cpu0 = cpu_ms();
    DWORD end = GetTickCount() + g_prof_n * 1000;
    while (GetTickCount() < end) {
        uint32_t f = g_cur_func;
        const char* i = g_cur_import;
        int k;
        for (k = 0; k < nf && fn[k].key != f; k++) {}
        if (k == nf && nf < N) fn[nf++].key = f;
        if (k < N) fn[k].n++;
        for (k = 0; k < ni && im[k].imp != i; k++) {}
        if (k == ni && ni < 256) im[ni++].imp = i;
        if (k < 256) im[k].n++;
        total++;
        Sleep(1);
    }
    qsort(fn, nf, sizeof *fn, prof_cmp);
    qsort(im, ni, sizeof *im, prof_cmp);
    fprintf(stderr, "\n[profile] %lu s from %lu s: %u samples, %u frames presented (%.1f/s)\n", g_prof_n, g_prof_s,
            total, g_frames - frames0, (g_frames - frames0) / (double)g_prof_n);
    fprintf(stderr, "  processor: %.1f%% of one core\n", (cpu_ms() - cpu0) / (g_prof_n * 10.0));
    fprintf(stderr, "  PeekMessageA: %.1f/s\n", (g_peeks - peeks0) / (double)g_prof_n);
    for (int k = 0; k < nf && k < 20; k++)
        fprintf(stderr, "  %5.1f%%  sub_%08X\n", 100.0 * fn[k].n / total, fn[k].key);
    fprintf(stderr, "  last native call:\n");
    for (int k = 0; k < ni && k < 12; k++)
        fprintf(stderr, "  %5.1f%%  %s\n", 100.0 * im[k].n / total, im[k].imp ? im[k].imp : "?");
    return 0;
}

static DWORD WINAPI watchdog(LPVOID unused) {
    (void)unused;
    Sleep(g_watchdog_s * 1000);
    fprintf(stderr, "\n[watchdog] %lu s: in sub_%08X (%s), last native call %s, %u indirect calls, %u frames\n",
            g_watchdog_s, g_cur_func, module_of(g_cur_func), g_cur_import, g_icall_count, g_frames);
    native32_dump_icalls(8);
    recomp_trace_flush();
    fflush(stderr);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 4);
    return 0;
}

recomp_func_t recomp_lookup_manual(uint32_t va) {
    (void)va;
    return NULL;
}

/* ---- the log ---------------------------------------------------------------
 * A Windows-subsystem program has no console. Started from a terminal with
 * its output redirected it writes there; started from a console it attaches
 * to that one; otherwise (GOG, Explorer) to commandos2_recomp.log. */
static int std_ok(DWORD which) {
    HANDLE h = GetStdHandle(which);
    return h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN;
}
static void log_setup(void) {
    if (std_ok(STD_ERROR_HANDLE) || std_ok(STD_OUTPUT_HANDLE)) {
        /* redirected: the CRT took the handles at start-up */
    } else if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    } else {
        char path[MAX_PATH];
        _snprintf(path, sizeof path - 1, "%s\\commandos2_recomp.log", g_host_dir);
        path[sizeof path - 1] = 0;
        freopen(path, "w", stdout);
        _dup2(_fileno(stdout), _fileno(stderr));
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);
}

/* The guest's command line: its exe, then each argument the host did not
 * take, quoted as it came. */
static void cmdline_add(const char* a) {
    size_t n = strlen(g_guest_cmdline);
    int q = !*a || strpbrk(a, " \t") != NULL;
    _snprintf(g_guest_cmdline + n, sizeof g_guest_cmdline - 1 - n, q ? " \"%s\"" : " %s", a);
}

static void usage(void) {
    printf("usage: commandos2 [--run] [--game DIR] [--rebased DIR] [--watchdog S] [--shot S FILE.bmp]\n"
           "           [--profile S N] [--classic] [--fps N] [--pace] [--dplay ours|ms] [--check]\n"
           "           [--control FILE] [--headless]\n"
           "           [--native] [--lift-range LO HI]...   (bisecting a lift bug)\n"
           "           [--native-trace] [--callbacks] [-- GAME ARGS...]\n"
           "Installed (game.recomp.img beside it) it runs the game at once; options it does\n"
           "not know go to the game.\n");
    recomp_trace_help();
}

#define GAME_STACK (64u << 20)          /* the game thread's stack reserve */
static int g_run;
static DWORD WINAPI game_thread(LPVOID unused);

int dp4_test(int argc, char** argv);      /* pcrecomp/runtime/dplay4/tests: DirectPlay without the game */
int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "--dptest")) return dp4_test(argc - 2, argv + 2);
    const char* game = NULL;
    const char* rebased = NULL;
    GetModuleFileNameA(NULL, g_host_dir, MAX_PATH);
    { char* s = strrchr(g_host_dir, '\\'); if (s) *s = 0; }
    log_setup();
    present_load_settings();   /* the ini beside the program; the command line wins */
    { char t[32]; present_ini_get("display", "mission", "game", t, sizeof t); size_set(t); }

    /* Installed: the image beside the host, the host's folder is the game's. */
    char beside[MAX_PATH];
    _snprintf(beside, sizeof beside - 1, "%s\\%s", g_host_dir, IMAGE_NAME);
    beside[sizeof beside - 1] = 0;
    g_installed = file_exists(beside);
    g_run = g_installed;

    int passthrough = 0;
    char extra[16][MAX_PATH];
    int nextra = 0;
    for (int i = 1; i < argc; i++) {
        if (passthrough) { if (nextra < 16) strcpy_s(extra[nextra++], MAX_PATH, argv[i]); continue; }
        int n = recomp_trace_arg(argc, argv, i);
        if (n) { i += n - 1; continue; }
        if (present_arg(argc, argv, &i)) continue;   /* --fullscreen, --windowed, --vsync 0|1, ... */
        if (!strcmp(argv[i], "--")) passthrough = 1;
        else if (!strcmp(argv[i], "--run")) g_run = 1;
        else if (!strcmp(argv[i], "--dry-run")) g_run = 0;
        else if (!strcmp(argv[i], "--classic")) g_classic = 1;
        else if (!strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "--rebased") && i + 1 < argc) rebased = argv[++i];
        else if (!strcmp(argv[i], "--watchdog") && i + 1 < argc) g_watchdog_s = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc && g_shots < 8) {
            g_shot_s[g_shots] = strtoul(argv[++i], NULL, 0);
            GetFullPathNameA(argv[++i], MAX_PATH, g_shot_file[g_shots++], NULL);
        }
        else if (!strcmp(argv[i], "--pace")) g_pace = 1;
        else if (!strcmp(argv[i], "--net")) g_net = 1;
        else if (!strcmp(argv[i], "--check")) g_check = 1;
        else if (!strcmp(argv[i], "--dplay") && i + 1 < argc) g_dplay = !strcmp(argv[++i], "ours") ? 1 : 2;
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) size_set(argv[++i]);
        else if (!strcmp(argv[i], "--profile") && i + 2 < argc) {
            g_prof_s = strtoul(argv[++i], NULL, 0);
            g_prof_n = strtoul(argv[++i], NULL, 0);
        }
        else if (!strcmp(argv[i], "--control") && i + 1 < argc) GetFullPathNameA(argv[++i], MAX_PATH, g_control, NULL);
        else if (!strcmp(argv[i], "--headless")) g_headless = 1;
        else if (!strcmp(argv[i], "--fps") && i + 1 < argc) g_fps = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--native")) g_native = 1;
        else if (!strcmp(argv[i], "--lift-range") && i + 2 < argc && g_lift_n < 16) {
            g_native = 1;
            g_lift_lo[g_lift_n] = strtoul(argv[++i], NULL, 16);
            g_lift_hi[g_lift_n++] = strtoul(argv[++i], NULL, 16);
        }
        else if (!strcmp(argv[i], "--native-trace")) native32_trace_native = 1;
        else if (!strcmp(argv[i], "--callbacks")) native32_trace_callbacks = 1;
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { usage(); return 0; }
        else if (g_installed || argv[i][0] != '-') {
            if (nextra < 16) strcpy_s(extra[nextra++], MAX_PATH, argv[i]);   /* the game's own option */
        }
        else { usage(); return 1; }
    }
    if (g_run) {
        int code = starter();
        if (code >= 0) return code;
    }
    if (g_installed) {
        strcpy_s(g_game_dir, sizeof g_game_dir, g_host_dir);
        strcpy_s(g_image, sizeof g_image, beside);
    } else {
        GetFullPathNameA(game ? game : "game", MAX_PATH, g_game_dir, NULL);
        char p[MAX_PATH];
        _snprintf(p, sizeof p - 1, "%s\\%s", rebased ? rebased : "work\\rebased", EXE_NAME);
        p[sizeof p - 1] = 0;
        GetFullPathNameA(p, MAX_PATH, g_image, NULL);
    }
    if (g_installed) _snprintf(g_movies, sizeof g_movies - 1, "%s\\movies", g_host_dir);
    else GetFullPathNameA("work\\movies", MAX_PATH, g_movies, NULL);
    if (game && g_installed) GetFullPathNameA(game, MAX_PATH, g_game_dir, NULL);
    _snprintf(g_guest_cmdline, sizeof g_guest_cmdline - 1, "\"%s\\%s\"", g_game_dir, EXE_NAME);
    for (int i = 0; i < nextra; i++) cmdline_add(extra[i]);

    /* The game's span reserved before anything else is placed there. */
    if (!native32_hold_image(g_image, EXE_BASE))
        fprintf(stderr, "warning: could not reserve the game's address range; running without\n");
    /* The lifted code runs on a thread with a large stack (the host links a
     * small /STACK, so that its main stack fits below 0x00400000). */
    HANDLE t = CreateThread(NULL, GAME_STACK, game_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) { fprintf(stderr, "cannot start the game thread (%lu)\n", GetLastError()); return 1; }
    WaitForSingleObject(t, INFINITE);
    DWORD code = 1;
    GetExitCodeThread(t, &code);
    fprintf(stderr, "[host] pid %lu: the game thread ended, %lu\n", GetCurrentProcessId(), code);
    return (int)code;
}

static void fatal(const char* fmt, const char* arg) {
    char msg[1024];
    _snprintf(msg, sizeof msg - 1, fmt, arg);
    msg[sizeof msg - 1] = 0;
    fprintf(stderr, "%s\n", msg);
    if (g_installed) MessageBoxA(NULL, msg, "Commandos 2 (recompiled)", MB_OK | MB_ICONERROR);
}

static DWORD WINAPI game_thread(LPVOID unused) {
    (void)unused;
    present_dpi_aware();
    timeBeginPeriod(1);                  /* the waits of shim_GetTickCount and shim_BinkWait */
    native32_init();
    if (!g_classic) {
        native32_on_present_take(take_present);
        if (g_fps < 0) native32_dd_at_once(1);
        else native32_dd_fps(g_fps);
        native32_dd_windowed();   /* full-screen DirectDraw kept in the window */
    }
    native32_input_blocked(input_blocked);
    if (g_headless || g_control[0]) native32_input_synthetic(1);
    native32_set_command_line(g_guest_cmdline);
    AddVectoredExceptionHandler(0, crash);
    SetUnhandledExceptionFilter(crash_unhandled);
    printf("Commandos 2 recomp host%s\n  lifted functions in dispatch: %u\n"
           "  game %s\n  image %s\n  command line %s\n",
           g_installed ? " (installed)" : "", recomp_dispatch_count, g_game_dir, g_image, g_guest_cmdline);
    {
        /* one at a time: two games started together (a network game on one PC) read what the other was writing */
        HANDLE one = CreateMutexA(NULL, FALSE, "commandos2_recomp registry file");
        if (one) WaitForSingleObject(one, 10000);
        int have = registry_setup();
        if (one) ReleaseMutex(one), CloseHandle(one);
        if (!have) { fprintf(stderr, "no registry file\n"); return 1; }
    }

    /* The system's ddraw.dll first: the game folder's is a wrapper of GOG's,
     * which the recompiled game does not want (native32 wraps the system's).
     * A bare LoadLibraryA("ddraw.dll") later returns the module already
     * loaded under that name, whichever folder it came from. */
    {
        char sys[MAX_PATH], path[MAX_PATH];
        GetSystemDirectoryA(sys, sizeof sys);
        _snprintf(path, sizeof path - 1, "%s\\ddraw.dll", sys);
        path[sizeof path - 1] = 0;
        if (LoadLibraryA(path))
            printf("  ddraw: the system's, from %s\n", path);
        else
            printf("  ddraw: the system's could not be loaded (%lu); the game folder's will be\n", GetLastError());
    }

    SetDllDirectoryA(g_game_dir);

    uint32_t span = native32_map(g_image, EXE_BASE);
    if (!span) { fatal("cannot map the game's image %s", g_image); return 1; }
    printf("  mapped %-14s 0x%08X-0x%08X\n", EXE_NAME, EXE_BASE, EXE_BASE + span);
    int missing = native32_bind(EXE_BASE, g_shims, (int)(sizeof g_shims / sizeof g_shims[0]));
    printf("  imports: %d unresolved\n", missing);
    if (g_native) {
        native32_set_native(EXE_BASE);
        if (g_lift_n) {
            uint32_t* vas = (uint32_t*)malloc(recomp_dispatch_count * sizeof *vas);
            int n = 0;
            for (uint32_t k = 0; k < recomp_dispatch_count; k++)
                for (int r = 0; r < g_lift_n; r++)
                    if (recomp_dispatch_table[k].address >= g_lift_lo[r] && recomp_dispatch_table[k].address < g_lift_hi[r]) {
                        vas[n++] = recomp_dispatch_table[k].address;
                        break;
                    }
            int got = native32_lift_in_native(vas, n);
            printf("  native exe, %d of %d functions in the ranges lifted\n", got, n);
            free(vas);
        } else {
            printf("  native exe: the original machine code runs, nothing lifted\n");
        }
    }
    if (missing && g_installed)
        fatal("%s: some of Windows' DLLs were not found (DirectPlay is an optional feature of Windows)", EXE_NAME);

    uint32_t entry = EXE_BASE + nt_of(EXE_BASE)->OptionalHeader.AddressOfEntryPoint;
    if (!g_run) {
        printf("\n(dry run: mapped and bound; --run enters 0x%08X)\n", entry);
        return missing ? 1 : 0;
    }
    if (!SetCurrentDirectoryA(g_game_dir)) { fatal("cannot enter the game folder %s", g_game_dir); return 1; }
    if (g_watchdog_s) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    if (g_shots) CloseHandle(CreateThread(NULL, 0, shot_thread, NULL, 0, NULL));
    if (g_control[0]) CloseHandle(CreateThread(NULL, 0, control_thread, NULL, 0, NULL));
    if (g_prof_n) CloseHandle(CreateThread(NULL, 0, prof_thread, NULL, 0, NULL));
    printf("  entering 0x%08X\n\n", entry);
    native32_call_guest(entry, 0, NULL);
    printf("\nentry returned eax=%08X\n", g_eax);
    return (DWORD)g_eax;
}
