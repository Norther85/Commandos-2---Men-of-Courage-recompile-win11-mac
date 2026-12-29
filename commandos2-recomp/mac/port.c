/*
 * Commandos 2: Men of Courage, natively on macOS (and Linux): the port's whole host, on
 * pcrecomp's win32hle (runtime/win32hle/apphost.h; pcrecomp/docs/MACOS.md). What it does
 * and why is src/runtime/host.c's, the Windows host: the same sizes of the mission's
 * picture, the same wait and the same zoom with the wheel, with the reasons in docs/plan.md.
 *
 * C:\ is the game's folder (--game), the GOG release as innoextract unpacks it. DirectDraw,
 * DirectSound, DirectInput and the movies (Indeo 5, through ffmpeg) are win32hle's.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "apphost.h"
#include "dplay4/dp4hle.h"

#define VK_ADD      0x6Bu
#define VK_SUBTRACT 0x6Du
#define WM_CLOSE     0x0010u
#define WM_MOUSEMOVE 0x0200u

/* win32hle's own answer to a call this port answers first. */
static recomp_func_t theirs(const win32hle_shim *t, const char *name) {
    while (t->name && strcmp(t->name, name)) t++;
    return t->fn;
}

/* printf(format, ...) of the video code, cdecl: the release build puts the line together
 * and drops it. Not lifted (HOST_BODIES in run_lift.py), like the rest named sub_ here. */
void sub_004212E0(void) {
    char t[600];
    hle_guest_format(t, sizeof t, ASTR(0), g_esp + 8);
    fprintf(stderr, "[video] %s\n", t);
    g_esp += 4;
}

/* ---- the wait, and how evenly the pictures come -------------------------------
 * wait(float ms), cdecl: the rest of each picture's 40 ms (0x00454999, 0x00454B43). The
 * game's own asks the clock until they have passed, a whole core busy; this one sleeps and
 * asks only at the very end. --pace: every 250 waits, how far apart they ended and how
 * long the game worked between them.
 *
 * The very first start draws 500 pictures under "Measuring performance" and takes the mean
 * of what each cost, the wait left out (0x00454A34): under 39 ms is the best of its three
 * grades. So those need no wait, and it is a second instead of 20. */
#define G_GAME 0x00B58488u                               /* +0xEC: 1 while it measures */
static int g_pace;
static int by_size(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static void pace(uint64_t from, uint64_t to) {
    static uint64_t last;
    static double gap[250], work[250];
    static int n;
    if (last) {
        gap[n] = (double)(to - last) / 1e6, work[n] = (double)(from - last) / 1e6;
        if (gap[n] > 55.0) fprintf(stderr, "[pace] %.1f ms after the last, %.1f of them work\n", gap[n], work[n]);
        if (++n == 250) {
            qsort(gap, 250, sizeof *gap, by_size), qsort(work, 250, sizeof *work, by_size);
            fprintf(stderr, "[pace] 250 pictures: gap median %.1f, 5%% %.1f, 95%% %.1f, longest %.1f ms; work median %.1f, 95%% %.1f, longest %.1f\n",
                    gap[125], gap[12], gap[237], gap[249], work[125], work[237], work[249]);
            n = 0;
        }
    }
    last = to;
}
void sub_00415140(void) {
    float ms = MEMF(g_esp + 4);
    uint32_t game = MEM32(G_GAME);
    if (game && MEM32(game + 0xEC) == 1) ms = 0;
    uint64_t from = hle_mono_ns(), now = from, need = ms > 0 ? (uint64_t)((double)ms * 1e6) : 0;
    if (need > 500000) {                                 /* the machine to the other threads meanwhile: movies, sound */
        hle_block_begin();
        hle_sleep_us((need - 300000) / 1000);
        hle_block_end();
    }
    while ((now = hle_mono_ns()) - from < need) {}
    if (g_pace) pace(from, now);
    g_esp += 4;
}

/* ---- the size of the mission's picture -----------------------------------------
 * The game asks these five small functions for the size of a video mode (COMM2.CFG's
 * .MODOVIDEO, +0x54 of the settings object) everywhere, and its menus ask two others
 * (always 640x480), so a mission can have any size. From the start only: a mission's views
 * are made for the size it began in. `mission=` in commandos2.window, chosen in the
 * settings; as on Windows the game's own video options decide until then. */
enum { ID_SIZE = APPHOST_MENU };
static const int k_mode_w[4] = { 640, 800, 1024, 1280 }, k_mode_h[4] = { 480, 600, 768, 1024 };
static const struct { int w, h; } k_sizes[] = { { 0, 0 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 } };
#define SIZES ((int)(sizeof k_sizes / sizeof *k_sizes))
static hle_menu_item_t g_sizes[SIZES] = {
    { "As in the game's video options", NULL, ID_SIZE }, { "1280 x 720", NULL, ID_SIZE + 1 }, { "1600 x 900", NULL, ID_SIZE + 2 },
    { "1920 x 1080", NULL, ID_SIZE + 3 }, { "2560 x 1440", NULL, ID_SIZE + 4 },
};
static hle_menu_item_t g_menu[] = { { "Mission picture (from the next start)", NULL, 0, 0, g_sizes, SIZES } };
static int g_size_w, g_size_h;                           /* 0: the game's own */
static const char *g_size_arg;                           /* --size WxH */

static uint32_t mode_w(uint32_t m) { return (uint32_t)(g_size_w ? g_size_w : k_mode_w[m > 3 ? 0 : m]); }
static uint32_t mode_h(uint32_t m) { return (uint32_t)(g_size_w ? g_size_h : k_mode_h[m > 3 ? 0 : m]); }
void sub_004ECF30(void) { g_eax = mode_w(MEM32(g_esp + 4)); g_esp += 4 + 4; }
void sub_004ECF80(void) { g_eax = mode_h(MEM32(g_esp + 4)); g_esp += 4 + 4; }
void sub_004ECFD0(void) { g_eax = mode_w(MEM32(g_ecx + 0x54)); g_esp += 4; }
void sub_004ED010(void) { g_eax = mode_h(MEM32(g_ecx + 0x54)); g_esp += 4; }
void sub_004ED070(void) {
    uint32_t out = MEM32(g_esp + 4), m = MEM32(g_ecx + 0x54);
    MEM32(out) = mode_w(m), MEM32(out + 4) = mode_h(m);
    g_eax = out;
    g_esp += 4 + 4;
}

static void size_check(int w, int h) {
    for (int i = 0; i < SIZES; i++) g_sizes[i].checked = k_sizes[i].w == w && k_sizes[i].h == h;
}
static void size_start(void) {
    const char *v = g_size_arg ? g_size_arg : apphost_setting("mission");
    int w = 0, h = 0;
    size_check(0, 0);
    if (!v || sscanf(v, "%dx%d", &w, &h) != 2) return;
    /* The map renderer's lists end there (tools/rebase.py, widen). */
    if (w < 640 || h < 480 || w > 3840 || h > 2048 || (w & 7)) { fprintf(stderr, "[size] %s: not used\n", v); return; }
    g_size_w = w, g_size_h = h;
    size_check(w, h);
    fprintf(stderr, "[size] the mission's picture is %dx%d\n", w, h);
    /* The window in the mission's shape, as big as it fits; the menus are 4:3 in it. */
    SDL_Window *win = hle_screen_sdl_window();
    SDL_Rect desk;
    if (!win || w * 3 == h * 4 || SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &desk)) return;
    int ww = w, wh = h, max_w = desk.w * 9 / 10, max_h = desk.h * 9 / 10;
    if (ww > max_w) wh = (int)((long long)wh * max_w / ww), ww = max_w;
    if (wh > max_h) ww = (int)((long long)ww * max_h / wh), wh = max_h;
    SDL_SetWindowSize(win, ww, wh);
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}
static void menu_chosen(int id) {
    int i = id - ID_SIZE;
    char t[32] = "game", note[80];
    if (i < 0 || i >= SIZES) return;
    if (i) snprintf(t, sizeof t, "%dx%d", k_sizes[i].w, k_sizes[i].h);
    apphost_set("mission", t);
    size_check(k_sizes[i].w, k_sizes[i].h);
    snprintf(note, sizeof note, "mission picture %s from the next start", i ? t : "as in the game's options");
    apphost_note(note);
}

/* ---- the wheel zooms --------------------------------------------------------
 * The game knows no wheel, only its keys numpad + and - (ZOOM_IN, ZOOM_OUT in its
 * MAPEADOINPUT.MSB), and asks GetKeyState for them. So a notch is one press of one, long
 * enough for the game's 40 ms steps to see it; quick notches come one after the other. */
#define PRESS_MS 60
#define WHEEL_NOTCH 120
static int g_wheel_rest, g_wheel_todo;                   /* of a notch; presses still to make, + in, - out */
static uint32_t g_wheel_key, g_wheel_next;               /* the one that is down; when to go on */
static void wheel(void) {
    static int seen;
    int total = hle_input_wheel_total(), turn = total - seen;
    uint32_t now = hle_ticks_ms();
    seen = total;
    if (turn && !hle_screen_menu_open()) {
        if ((turn > 0) != (g_wheel_todo > 0)) g_wheel_todo = 0;   /* turned back: forget the rest */
        if ((turn > 0) != (g_wheel_rest > 0)) g_wheel_rest = 0;
        g_wheel_rest += turn;
        g_wheel_todo += g_wheel_rest / WHEEL_NOTCH;
        g_wheel_rest %= WHEEL_NOTCH;
        g_wheel_todo = g_wheel_todo > 4 ? 4 : g_wheel_todo < -4 ? -4 : g_wheel_todo;
    }
    if (!(g_wheel_key || g_wheel_todo) || (int32_t)(now - g_wheel_next) < 0) return;
    if (g_wheel_key) g_wheel_key = 0;
    else g_wheel_key = g_wheel_todo > 0 ? VK_ADD : VK_SUBTRACT, g_wheel_todo += g_wheel_todo > 0 ? -1 : 1;
    g_wheel_next = now + PRESS_MS;
}
static void p_GetKeyState(void) {
    static recomp_func_t rest;
    if (g_wheel_key && A32(0) == g_wheel_key) RET(0xFFFF8000u, 1);
    if (!rest) rest = theirs(win32hle_user32, "GetKeyState");
    rest();
}

/* ---- the mouse ----------------------------------------------------------------
 * Held in the picture while the window has the focus (screen.c), as a full screen holds it:
 * the game scrolls while its pointer is on the picture's outermost pixel, and a free mouse
 * only passes that on its way out. Let go of (Ctrl+Cmd, or its line in the settings), the
 * window tells of it only while it is over it: just outside still counts as the edge,
 * further away, or with another app in front, the player is somewhere else.
 * A picture of another size (the menus' 640x480, a mission's) puts a mouse that has not
 * moved somewhere else in the game, which hears of it here. */
static void (*g_poll)(void);
static int g_outside;
static void poll(void) {
    if (g_poll) g_poll();
    wheel();
    SDL_Window *win = hle_screen_sdl_window();
    if (!win) return;
    static int last_x, last_y;
    int mx, my, ww, wh, x, y, nx, ny, w, h, bpp;
    hle_screen_pointer(&mx, &my);
    SDL_GetWindowSize(win, &ww, &wh);
    g_outside = !hle_screen_to_game(mx, my, &x, &y);
    if (hle_screen_menu_open() || hle_screen_relative()) return;
    hle_input_position(&nx, &ny);
    if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS)) {
        x = nx, y = ny;                                  /* where it was */
    } else if (mx >= 0 && my >= 0 && mx < ww && my < wh) {
        int same = x == last_x && y == last_y;
        last_x = x, last_y = y;
        if (!same && (x != nx || y != ny)) hle_input_mouse(WM_MOUSEMOVE, x, y);
        return;
    } else if (mx >= -40 && my >= -40 && mx < ww + 40 && my < wh + 40) {
        if (x != nx || y != ny) hle_input_mouse(WM_MOUSEMOVE, x, y);
        return;
    }
    hle_dd_mode(&w, &h, &bpp);                           /* off the edge: the view stands still */
    x = x < 8 ? 8 : x > w - 9 ? w - 9 : x, y = y < 8 ? 8 : y > h - 9 ? h - 9 : y;
    if (x != nx || y != ny) hle_input_mouse(WM_MOUSEMOVE, x, y);
}
static int show_pointer(void) { return g_outside; }      /* over the picture the game draws its own */

/* ---- the network ----------------------------------------------------------------
 * DirectPlay is pcrecomp/runtime/dplay4's, which talks to Microsoft's on a PC as well.
 * --net: what the players' games send each other. The first number of a message is its
 * kind, named in the table at 0x00B46EA0; from player 0 it is DirectPlay's own (3 a new
 * player, 5 one gone, 0x31 the host is gone). */
static int g_net;
static void net_line(const char *what, uint32_t from, uint32_t to, const void *data, uint32_t n, uint32_t hr) {
    const uint8_t *b = data;
    char hex[3 * 32 + 1] = "";
    for (uint32_t i = 0; b && i < n && i < 32; i++) sprintf(hex + 3 * i, "%02X ", b[i]);
    fprintf(stderr, "[net] %u %s %X to %X: %u bytes, %X: %s\n", hle_ticks_ms(), what, from, to, n, hr, hex);
}
/* --check: are the players' missions still the same? The game can tell by itself, but it is
 * switched off (USAR_COMPROBACION_CRC in COMM2.CFG): each turn it sums up where everybody is
 * (0x00472440), sends that as SEND_CRC (0x1F: turn, two sums) and writes DES-SINCRONIZACION on
 * the screen when another player's differs (0x00473295). The byte is on only while the game
 * works on a turn, or it would be saved with the settings: a Receive, the first thing in a
 * turn (0x00472870), sets it, the message loop puts it back. Here the sums are compared once
 * more, to say in the log how many turns were the same and which was the first that was not. */
#define G_SETTINGS 0x00B58490u                           /* +0xAC: the switch */
static int g_check, g_check_held;
static uint8_t g_check_was;
static void check_on(void) {
    uint32_t o = MEM32(G_SETTINGS);
    if (o && !g_check_held) g_check_was = MEM8(o + 0xAC), MEM8(o + 0xAC) = 1, g_check_held = 1;
}
static void check_off(void) {
    uint32_t o = MEM32(G_SETTINGS);
    if (g_check_held && o) MEM8(o + 0xAC) = g_check_was;
    g_check_held = 0;
}
static void check_sum(const uint8_t *b, uint32_t n) {
    static struct { uint32_t turn, sum[2], at; int got, bad; } t[256], *e;
    static unsigned same, differ;
    uint32_t v[3], now = hle_ticks_ms();
    if (!b || n != 18 || b[0] != 0x1F) return;
    memcpy(v, b + 1, 12), e = &t[v[0] & 255];
    if (!e->at || e->turn != v[0] || now - e->at > 20000) memset(e, 0, sizeof *e), e->turn = v[0], e->sum[0] = v[1], e->sum[1] = v[2], e->at = now;
    if (memcmp(e->sum, v + 1, 8) && !e->bad) {
        e->bad = 1;
        if (++differ <= 5) fprintf(stderr, "[check] turn %u is NOT the same: %08X %08X and %08X %08X (%u the same before)\n", v[0], e->sum[0], e->sum[1], v[1], v[2], same);
    }
    /* The host sends everybody's sums to everybody, their own too. So a turn is compared at
     * the third message: at the host its own, the player's and that passed on; at a player
     * its own, that come back and the host's. */
    if (++e->got == 3 && !e->bad && (++same == 1 || same % 250 == 0)) fprintf(stderr, "[check] turn %u: %u turns the same, %u not\n", v[0], same, differ);
}
static void net_sent(uint32_t from, uint32_t to, const void *data, uint32_t n, uint32_t hr) {
    if (g_net) net_line("send", from, to, data, n, hr);
    if (g_check) check_sum(data, n);
}
static void net_got(uint32_t from, uint32_t to, const void *data, uint32_t n, uint32_t hr) {
    if (g_check) check_on();
    if (hr) return;
    if (g_net) net_line("got", from, to, data, n, hr);
    if (g_check && from) check_sum(data, n);
}
static void p_PeekMessageA(void) {
    static recomp_func_t rest;
    if (!rest) rest = theirs(win32hle_user32, "PeekMessageA");
    check_off();
    rest();
}

/* ---- calls of Windows' this port answers -------------------------------------- */

/* The window's close button: to the game, which was full screen, only a destroyed window. */
static void p_DefWindowProcA(void) {
    if (A32(1) == WM_CLOSE && A32(0) == hle_first_hwnd()) {
        fprintf(stderr, "[port] the window was closed\n");
        hle_exit(0);
    }
    theirs(win32hle_user32, "DefWindowProcA")();
}
/* The programmers' dialogs: a font, a file to save to, round buttons. */
static void p_ChooseFontA(void) { RET(0, 1); }
static void p_GetSaveFileNameA(void) { RET(0, 1); }
static void p_CheckRadioButton(void) { RET(1, 4); }
/* StretchBlt here always takes the nearest pixel: the mode is only remembered. */
static void p_SetStretchBltMode(void) {
    static uint32_t mode = 1;                            /* BLACKONWHITE */
    uint32_t was = mode;
    mode = A32(1);
    RET(was, 2);
}

static const win32hle_shim shims[] = {
    { "GetKeyState", p_GetKeyState }, { "DefWindowProcA", p_DefWindowProcA },
    { "ChooseFontA", p_ChooseFontA }, { "GetSaveFileNameA", p_GetSaveFileNameA },
    { "CheckRadioButton", p_CheckRadioButton }, { "SetStretchBltMode", p_SetStretchBltMode },
    { "dplayx.dll#4", dp4_hle_LobbyCreateA },
    { "PeekMessageA", p_PeekMessageA },
    { NULL, NULL },
};

recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }

/* As GOG's installer writes it (read at 0x008D5E00). */
static const apphost_reg registry[] = {
    { APPHOST_HKLM, "SOFTWARE\\Pyro\\Comm2\\1.0", "DirCd", ".\\" },
    { APPHOST_HKLM, "SOFTWARE\\Pyro\\Comm2\\1.0", "DirIns", "$GAME" },   /* C:\ */
    { 0, NULL, NULL, NULL },
};

static int option(int argc, char **argv, int i) {
    if (!strcmp(argv[i], "--pace")) { g_pace = 1; return 1; }
    if (!strcmp(argv[i], "--net")) { g_net = 1; return 1; }
    if (!strcmp(argv[i], "--check")) { g_check = 1; return 1; }
    if (!strcmp(argv[i], "--size") && i + 1 < argc) { g_size_arg = argv[i + 1]; return 2; }
    return 0;
}
static void setup(int argc, char **argv) {
    (void)argc, (void)argv;
    size_start();
    dp4_hle_register();
    if (g_net || g_check) dp4_hle_sent = net_sent, dp4_hle_got = net_got;
    hle_screen_at_once = 1;                              /* the pointer's new place is drawn just after the picture */
    hle_dinput_shared_moves = 1;                         /* taken only to look around (0x00410CF0), with the pointer hidden */
    g_poll = hle_screen_poll_hook, hle_screen_poll_hook = poll;
    hle_screen_cursor_hook = show_pointer;
}

int main(int argc, char **argv) {
    static const apphost_game game = {
        .title = "Commandos 2: Men of Courage",
        .id = "commandos2",
        .exe = "comm2.exe",
        .shims = shims,
        .registry = registry,
        .setup = setup,
        .option = option,
        .usage = "  --size WxH        the mission's picture, 640x480 to 3840x2048, the width a multiple of 8\n"
                 "  --pace            how evenly the pictures come, in the log\n"
                 "  --net             the players' messages, in the log\n"
                 "  --check           are the players' missions the same, in the log (all of them need it)",
        .scale = "fsr",                                  /* painted art, not pixel by pixel */
        .menu = g_menu, .menu_n = 1, .menu_chosen = menu_chosen,
    };
    return apphost_main(&game, argc, argv);
}
