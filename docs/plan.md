# Commandos 2: Men of Courage: findings, state, next step

## State (2026-12-28)

Windows: the lifted game boots, plays its movies, has sound, starts a mission, takes orders, saves,
loads and exits. Everything below was checked **by script only** (hidden window, `tools/drive.sh`;
pictures looked at by Claude). 
The user played it by hand in a window on 2026-12-28: "game works, video works, audio works, all works except"
hiccups and lost pictures, from the menu into the mission. Fixed (below), and confirmed by the user on 2026-12-29: "game is running smooth".
The log of that run (`--pace`) has no late picture outside loading (up to 1.4 s).
**The Mac version is made** (2026-12-29) and checked by script. The user's first try by hand, the same day, found two faults of the mouse; both are
fixed, and the fix is checked by script only: see "The Mac port".

| What | Result | Evidence |
|---|---|---|
| Import binding | 0 unresolved (169 native, 39 shimmed) | `--dry-run` |
| First start | "Measuring performance" about 20 s, then writes `OUTPUT\COMM2.CFG` | run `boot` |
| Movies | DataEI, DataRO, DataLE00 (Eidos, Pyro, intro) show; Esc skips | `menu` |
| Menus | main, players, missions, load, save, options, in-game, notebook | `sp`, `s1`, `a1`, `b*` |
| Sound | peak 0.4 to 0.9 in movies, menu and mission (session meter; muted, so not listened to) | `tools/audio_meter.c` |
| Training Camp 1 | briefing with talking heads, patrols, zoom, scrolling, split views (F3 to F6) | `m1`, `a2` |
| Commando | selected with the right button, walks and crawls, is seen, shot at and wounded | `f2`, `h1` |
| Saves | quicksave and a named slot; both load, also in a fresh process | `h1`, `c1`, `c2` |
| 1024x768 | menu and mission | `c3` |
| Exit | in-game menu, main menu, `ExitProcess(0)` | `d2` |
| Speed | 25.4 pictures a second in the mission (381 in 15 s), one core 14% busy | `q2` |
| `build.ps1` | check, all stages from scratch (7 min; movies were there already), install into a scratch copy, the installed exe starts from its own folder, restore gives the original back (checksum) | `work\ps.log`, `in` |

Not checked: a pistol shot (the pointer showed the "no" sign at that distance and nothing was fired), a
mission to its end, the installer `.exe` as the script's only input, any mission but Training Camp 1, 800x600 in a mission, multiplayer, a visible window,
full screen, F10 menu, the real mouse, CD-less paths on another machine.

## Next steps

1. By hand: full screen, a whole mission, the missions after it.
2. The wide picture is made, see "Wide picture". Left: wider than 16:9, which the user put aside.
3. Multiplayer: works by script on one PC, see "Multiplayer". Left: two PCs, by hand, a whole mission, save and load.
4. The Mac port is made. Left: the user's second try (the mouse), a mission to its end, and a Mac with a real PC (`docs/mac-port.md`).
5. Built again on the PC after the Mac port, and tested by script: "Windows after the Mac port" below.

## What already exists

Looked for on 2026-12-28 by web search and in the user's own repositories.

- No recompilation or decompilation of this game was found.
- https://github.com/dakk/opencmd2: an open source engine for the game's data, in OCaml by its build files.
  Last commit 2020-07-16. It does not say that anything is playable; no licence file found.
- *Commandos 2 - HD Remaster* (2020) is a commercial remake.
- cnc-ddraw lists Commandos 2 as supported (a DirectDraw wrapper for the original exe). A widescreen patch
  is mentioned in Steam's forum; its source was not found. PCGamingWiki could not be read (HTTP 403).
- The user's `commandos-engine` and `commandos-bel` are engines for the first game only.

## The program

`comm2.exe` from `setup_commandos_2_-_men_of_courage_1.20_(23265).exe` (GOG id 1207662213):
8,192,056 bytes, sha1 `7b3eb230100544efe3876851e32845695159c1c6`,
sha256 `f4ca330c86ad3fad293a26ba2d3425dbb69002494e6fb524e13936fcb60253be`.

- Linked 2001-10-02, linker 6.0 (Visual C++ 6), static CRT. Base 0x00400000, entry 0x008F7599,
  SizeOfImage 0x821000, relocations present. No packer (`.text` entropy 5.96), no sign of copy protection.
- 208 imports: KERNEL32, USER32, GDI32, COMCTL32 (#17), comdlg32, ADVAPI32 (registry, read only), ole32,
  WINMM (`timeGetTime`), IMM32, DDRAW, DSOUND (#1), DINPUT, DPLAYX (#4). No DLLs of its own. GUIDs of DirectDraw 2, 4 and 7,
  DirectInput 7, DirectPlay 4 and DirectSound 3D are in the data.
- GOG's installer also sets registry keys, runs `directplay.cmd` and installs a compatibility database
  (DWM8And16BitMitigation, WINXPSP3). None of it is needed here: the keys come from `commandos2.reg`.
- `DATA\WOFIP\*.pop` are `.avi`: Indeo 5, 640x480, 25 a second, PCM 22050 Hz stereo.
- Files are first looked for loose, then in `DATA.PCK` and `DATA2.PCK`: "failed, error 2" in the log is normal.

| Address | What |
|---|---|
| 0x4024A0 | main; mutex at 0x4024B4, leaves when it exists already |
| 0x421140 / 0x421AC0 / 0x4212E0 | video Init / Restore / its log (made a host function, prints `[video]`) |
| 0x415AA0 / 0x415B00 | assert / fatal error (MessageBox) |
| 0x4EBE90 / 0x4EC740 | `COMM2.CFG` read / defaults (`.MODOVIDEO` 0, 1, 2 = 640, 800, 1024) |
| 0x8D5E00 | registry |
| 0x908690 | DirectSoundCreate thunk |
| 0x913590 / 0x9136E8 | movie open through IAMMultiMediaStream / its path widened (the host swaps the file here) |
| 0x40EE90, 0x410D20, 0x415280 | mouse |
| 0x8D23C0 | DirectPlay |

## Toolkit: which copy, and why

`pcrecomp/` is **EarthSiege 2's** copy (taken 2026-12-28), compared file by file with the others:

- It is Robin Hood's (the newest whole one) plus `tools/check_msvc_code.py`, `/d2SSAOptimizer-` in
  `cmake/pcrecomp_gen.cmake` and the presenter's Ctrl keys.
- Desperados has only Mac, OpenGL, SDL2 and Visual C++ 2013 parts more, and `PCRECOMP_FAULTTRACE`. Its SSE2 shims are here already.
- Commandos Ammo Pack has `native32_dd_mode` more. Not brought over yet.

Local fixes in `pcrecomp/` (for the other projects and upstream):

- `native32_dd_at_once` (`runtime/native32/native32.c`, `.h`): each Blt or Flip to the primary is shown at once and the
  game never waits in `native32_dd_flush`; a lock of the primary is not a new picture. See "Hiccups" below. Other games
  that use `native32_dd_fps(60)`, lock the primary and look at their messages often may have the same fault.

For the Mac port (2026-12-29; also for the other projects):

- `win32hle/dsound.c`: `IDirectSoundNotify`. The game's streams ask for it; without it the program crashed as the main menu opened. The
  mixer marks the places it has read past, and the thread that waits for the events signals them (`hle_wait_poll`, `kernel32.c`), as
  only one thread at a time runs lifted code. Test in `dsound_selftest.c`.
- `win32hle/screen.c`: `hle_screen_at_once`, for a game that keeps its own time ("The pointer was a picture late" below); the trace says
  how long a change waited to be shown.
- `win32hle/apphost.c`: `wheel N` in `--control`. With `--data DIR` the app's log is in DIR too, so a test leaves the player's alone.
- `win32hle/user32.c`, `ddraw.c`: the window a game gives DirectDraw for the full screen covers it in every mode, wherever the game had put
  it, as on Windows ("The mouse was lost" below). Before, only a window that already covered the old mode grew with the next one. Test in
  `ddraw_selftest.c`.
- `win32hle/dinput.c`: `hle_dinput_shared_moves`, for a game that takes a DirectInput mouse that is not exclusive only while it hides the
  pointer: then it gets the movement alone, and no screen edge stops it. Off without it. Test in `dinput_selftest.c`.
- `win32hle/screen.c`: `point X Y` has its movement as well, so a hidden test can turn a view that takes only that.
- `dplay4/dp4.c` builds on macOS (`link` is a function there). New: `dp4hle.c`, the COM objects for `win32hle`, and `tests/dp4posix.c`.
- `recomp32/x87math.c`, new, with `RECOMP_X87_MATH` in `recomp_types.h`: sin, cos, tan, atan2, log and powers of 2 for lifted code, the
  same on every system. Without the define nothing changes.
- `recomp32/recomp_types.h`, `fp_st0_to_i64`: a number that does not fit (or infinity, or NaN) becomes 0x8000000000000000, as on x86. A
  cast on Apple silicon gave the nearest that fits, so -1 instead of 0 in the 32 bits a program takes. Any arm64 port has this.
- `tools/macport/macport.py`: a program that uses DirectPlay counts as a network game, so macOS can say why it asks for the local network.

The host started from Robin Hood's `host.c`, with the window and
pointer handling of Commandos Ammo Pack and the sound fix of The Longest Journey.

## Lift

45,792 functions in the catalogue, 45,803 lifted, **0 lift errors**, 16 instructions not implemented (cli, insb,
hlt and the like: data read as code), 261 bodies without a terminator, 115 files.

Many of the odd bodies are text read as pointers (0x00430049, 0x006E0041 are UTF-16 letters): extra code
that is never reached, not missing code. The 261 were not checked one by one.

Gaps: 83.0% of `.text` is covered, the rest is mostly padding and jump tables. About 2,000 pieces look like
functions and are not in the catalogue. They look like dead code: with the relocations as the list of all
pointers, no catalogued code calls them and none is pointed at, except jump tables and `__except` blocks.
All 12 `__except` blocks of the C runtime are landing pads in the generated code. Not compared with Ghidra's list.

`check_msvc_code.py` names 4 places (sub_0044F0E5, sub_0044F0F0, sub_0090A020, sub_0090A3A0). sub_0044F0F0 was
disassembled and is right (`mov [esp+ecx+30h],0` then `eax = esp+30h`); the others show the same pattern in the
checker's lines but were not disassembled. The check compares patterns only.

## Findings

- **Movies.** No Indeo decoder on this Windows 11 (build 26300): the game's movies cannot play. `tools/movies.py`
  writes them again as Motion JPEG; `shim_MultiByteToWideChar` gives the game the new file.
- **No sound outside the movies.** Measured 0.000 in the menu and the mission, while movies had 0.87. DirectSound silences
  buffers without DSBCAPS_GLOBALFOCUS when the game's window is not in front, and here the presenter's is.
  `ds_CreateSoundBuffer` adds the flag; afterwards 0.4 to 0.9.
- **One core always busy.** `sub_00415140` is wait(float ms), called for the rest of each picture's time (0x00454999,
  0x00454B43); it asked QueryPerformanceCounter until the time was up. The host's version sleeps until 2 ms before the
  end: 0.96 cores became 0.14, with the same 381 pictures in 15 s before and after.
- **Hiccups.** The game shows a picture with one Blt and then locks and unlocks the primary, 0.2 ms later. The toolkit took both for
  pictures, and `native32_dd_flush` (called at every PeekMessage) held them to 60 a second by waiting up to 17 ms. With a
  real mouse moving there is a message at nearly every look, so the game's step was held up or did not run at all. Hidden
  tests send no mouse messages and showed an even 40.0 ms. Made visible with `jiggle 9000` (`WM_MOUSEMOVE`, up to 1000 a second)
  and `--pace`: before, a picture each 16.7 ms and no step of the game; after `native32_dd_at_once`, 40.0 ms, at most 40.1.
  `--fps 60` brings the old way back.
- **A hitch at each click back into the window.** WM_ACTIVATEAPP (0x004537B0) sets the full-screen mode again and makes every surface
  anew. `active_proc` passes on only the first one. In a visible run no picture came for 21 s after such a `Restore()`; not
  explained for certain (the message flood or this).
- **25 pictures a second on a 60 Hz display.** The game's step is 40 ms, so a picture stays for 2 or 3 refreshes: scrolling is
  never quite even there, and the game's own pointer moves 25 times a second. 75, 100, 125, 150 or 175 Hz would divide evenly.
- **One start only.** The game leaves at once when its mutex exists. `--headless` gives it a name of its own, so tests can
  run side by side, each with its own `--game` folder (hard links to the big files, own `OUTPUT`).
- **Nobody could be selected** in the first tests. Not a fault: the *right* button selects. `--native` (the original code
  in the same host) showed the same picture, which ruled out the lift.

## How to test

`bash tools/drive.sh NAME SECONDS "line" ...`, or `bash tools/mission.sh NAME SECONDS "line" ...`, which goes into
Training Camp 1 first. From the start to a commando under orders in Training Camp 1:
Esc three times (2 s apart), `click 319 194`, `click 220 117`, `click 308 465`, `click 120 103`, `click 318 463`, 5 s, Esc,
`rclick 80 298`, `dclick 300 380`. In the in-game menu (Esc): quickload 170, quicksave 210, load 290, save 330 (x 314); OK in
the question is 238 267. These are for 640x480.

The number keys choose a commando, too: 1 in The Giant in Haiphong; 8 in Night of the Wolves, where 1 to 7 did nothing. A click on
the big face (2530 1400 at 2560x1440) then brings the portraits; before anybody was chosen it did nothing. Both README pictures of the Mac
were made that way, hidden, with `--size 2560x1440`.

## Commandos' portraits at the top left: off at every mission start (2026-12-29)

Not lost by the wide picture: the original code (`--native`, 640x480) starts without them too. They are the game's
`GRUPO_CARAS` (interface group 1, `GESTORCARAS` at 20,0 in `DATA\INTERFAZ\INTERFAZ.MSB`). The interface object keeps a byte per
group: +5 the whole interface, +6 the portraits; 0x0049A91B clears +6 at the start of a mission, 0x0049E6A0 shows the group
only when both are set. 0x0049CF37 flips +6: a left click on the big portrait at the bottom right (`CARASELECCIONADA`; with
nobody selected its empty place, `CARASINDEFINIR`, by the code). `TOGGLE_INTERFAZ` (the key left of 1) flips the whole
interface. `CARAS3D` in `COMM2.CFG` does not bring them. Checked by script with the click: original code and ours at
640x480, ours at 1920x1080.

## Wide picture, and the "HD v2.0" patch (2026-12-29)

The user's `patch/Commandos_2_-_Men_of_Courage_HD_v2.0.rar` (1.6 GB, not in git; never run, only unpacked with 7-Zip) was
analysed. Almost nothing in it is needed:

- It is a whole copy of the game (GOG files, English 1.43 GB, Russian 170 MB) with "HD Project 1.0" on top. Compared by CRC with
  our files and the contents of our two `.PCK` (folders nested inline: 48-byte entries, name 36, type 0 file / 1 folder / 255 end,
  size, offset): all mission maps, animations and mission pictures are the same. Changed: menu and briefing backgrounds
  (640x480 to 1400x1050, for a 4:3 screen), fonts, briefing texts, 7 sounds, some interface texts.
- `Commandos 2 HD Project.exe` is **our exe** (same link time) with 24 edits in the code, 518 bytes, and 383 bytes of new code. The
  size of the picture is read from `DATA/VAR.DAT` (`SCREEN_WIDTH`, `SCREEN_HEIGHT`, `FIX_MENU_RESOLUTION`) in place of the
  answers of 0x004ECF30, 0x004ECF80, 0x004ECFD0, 0x004ED010, 0x004ED070 (the mission) and 0x004ED050, 0x004ED060 (the menus).
  `FRAME_RATE` goes to +0x5B0 of the object at 0x005185BD (25 in the original). The other edits are not all understood
  (0x00508165 and 0x005081B9, a list search; 0x005A5A2B, 0x005CCF38, 0x006BF224, limits of 1 made 0; 0x0045DCC5, 0x0046283C).
  `Comm2.exe` there is a .NET starter, `DDraw.dll` and `dxgi.dll` are dgVoodoo and ReShade: not needed, we have a presenter.
- Ours: `--size WxH` (`host.c`, the same five functions as host bodies). The menus stay 640x480 and are scaled. Its exe has none
  of the fixes below.

**Limits of the original that a wide picture ran into**, all in `tools/rebase.py` (`PATCHES`, `widen`), before the lift:

| Where | Was | Seen as | Now |
|---|---|---|---|
| 0x00BA7B98, the tiles of one row | 32 pointers (2048 pixels); after it the scratch of the tile decoder 0x0095D330 | crash in 0x0095DC70 at 3440 | 1024, at 0x00BDD000 (in `.reloc`) |
| frames of 0x0095EF80 and 0x0095F7F0 (zoomed map) | 24 columns, 24 rows | crash in 0x0095F7F0 at 1920, zoomed out | 200 columns, 64 rows |
| 0x009522CE, the store of loaded tiles | at most 24 columns times the rows | black map from tile 24 x rows on, wrong tiles at the right edge | at most 200 columns |

`CARGADINAMICA 0` (no streaming) crashes at once in 0x00953810 at 2560x1080 (the original size was not tried): leave it at 1.
`MEGACACHE` and `NUMENTRADASCACHE` make no difference to the black map.

The size is picked in the F10 menu ("Mission picture", `mission=` in `commandos2_recomp.ini`) and used from the next start.

Tested hidden with an unlocked player from a savegame pack of the user's (profile TAGMAN, all missions open; saves 68, 71, 72 are
there, the other names in its list have no file): Night of the Wolves, Target: Burma and Bridge over the River Kwai at 1920x1080
or 2560x1440: whole map at every zoom tried, no late picture after loading (work 5 to 23 ms, at most 38 of the 40), commando
selected and sent, scrolling, split views F3, F5 and F6, quicksave and quickload, two of the pack's saves (Paris) at 1920x1080. 640x480 as before.
The user looked at 1920x1080 and 2560x1440 by hand (2026-12-29): both look good, zoom with the numpad works.

**The mouse wheel zooms** (`wheel_turn`, `wheel_step` in `host.c`): the game has no wheel, only ZOOM_IN and ZOOM_OUT (numpad + and -,
`MAPEADOINPUT.MSB`) and asks `GetKeyState` for them. One notch is one press of 60 ms, at most 4 waiting. Tried first, without
effect: the key as a message (posted, or given to the window's procedure), through DirectInput, through `GetAsyncKeyState`.
Tested hidden at 640x480, 1920x1080 and 2560x1440 (`wheel N` in `--control`); a real wheel: not yet.

Known: at 2560x1440 the buttons and panels are small (they are drawn 1:1). Training Camp 1 is a map of about 1050x725: black around
it until zoomed in. The 3D view from the top of the Eiffel tower (save 72) shows the ends of its backdrop, and stays so ("The Mac port"). Wider than 16:9:
2560x1080 and 3440x1440 no longer crash, but were not looked at again after the last fix; the user put them aside.

## The Mac port (2026-12-29)

`commandos2-recomp/mac/port.c` on `pcrecomp/runtime/win32hle`; `build-mac.sh` makes the app. Mac mini M4, macOS 26.5. **Everything here was
checked by script** (hidden, or in a window). The user played it for a few minutes by hand on 2026-12-29, in a window and in full screen, and found
the mouse unusable in both ("The mouse was lost" below); after the fix it was not played yet. **Not checked: the mouse by hand since then, the wheel, a
trackpad, looking through binoculars, the close button, the sound by ear, a mission to its end, a Mac with a real PC.**

| What | Result |
|---|---|
| Lift on the Mac | 0 errors, the same C as on Windows but for the line ends; 5 minutes |
| `build-mac.sh --smoke` from nothing | 8.5 minutes; the app is 2.1 GB, copied without taking space on the same disk |
| Imports | all 208 answered |
| Movies | the game's own Indeo 5 files play, through ffmpeg: no converted copies |
| Sound | in 33 of 35 s of the smoke test, loudest -9 dBFS; no gaps but while a mission loads |
| Speed | 40.0 ms from picture to picture (5% to 95%: 40.0). The game works 5.8 of them in Training Camp 1, 1.4 to 2.2 in the others, 5.0 at 2560x1440; 14% of a core. In a window with FSR 8 to 9 ms, 25% |
| Load, the heaviest case found | "Is Paris Burning?" at 2560x1440, zoomed out as far as it goes and scrolling: two thirds of one of an M4's ten cores (25 of each 40 ms are work), 2.5% of the graphics chip, 340 MB, 4.5 W. In full screen, 1920x1080 made larger by FSR: half a core, 9% of the graphics chip, 470 MB. The main menu 13% of a core, the in-game menu 44%. After it all the program was back at 320 MB, and macOS gave no heat warning. In a real window, a second at a time, with the counters macOS keeps for each program |
| Missions | all 12 start; in the training camps commandos take orders |
| Mouse | in a mission of 1920x1080, in a window and in full screen: the pointer is where the mouse is, and all four edges scroll (hidden, through the window's own code). The real app holds the mouse in the picture, in both; no menu bar or Dock comes up at the edges of the full screen |
| Wide picture | 1920x1080 and 2560x1440, zoom with the wheel (`wheel N`) |
| Saves | quicksave and quickload, a named save after a new start, three saves made on a PC (68, 71 and 72 of the pack) |
| Keys | F3 to F6 split views; the key left of 1 hides the panel and brings it back |
| The app itself | starts from its bundle, movie and main menu; writes only to its own folder |

**Several games on one Mac**, Training Camp 2, orders from every player, `--check` on all: 0 turns different each time.

| Games | Turns compared |
|---|---|
| two, LAN | over 500 |
| 1920x1080 and optimised with 640x480, not optimised, Apple's maths | over 500 |
| three, LAN, a commando each | over 500 |
| two, Internet, the address typed | over 500 |

**A Mac with the Windows program**, on the same Mac under Wine 11 and CrossOver 26.2: the `commandos2.exe` built on the PC on 2026-12-29 at
12:58, so with Microsoft's sin and cos, not yet `x87math.c`'s; the 32-bit code runs through Rosetta. "Original" is the game's own machine
code (`--native`), in our program for its window, sound and files. Training Camp 2, LAN, the last time with the Mac version as it was after
the mouse fix (two Macs again as well: over 750, all the same):

| Host | Player | DirectPlay on the Windows side | Turns compared |
|---|---|---|---|
| Mac | recompiled | ours, Wine | over 750, all the same |
| Mac | original | ours, Wine and CrossOver | over 750, all the same |
| recompiled | Mac | ours, Wine and CrossOver | over 500, all the same |
| Mac | original | **Microsoft's**, CrossOver | over 750, all the same |
| original | Mac | **Microsoft's**, CrossOver | over 500, all the same |
| Mac | recompiled | **Microsoft's**, CrossOver | over 750, all the same |
| recompiled | Mac | **Microsoft's**, CrossOver | over 500, all the same |

Microsoft's is what a PC uses without `--dplay ours`. It came from the DirectX 9 installer of another game (`dxnt.cab`: `dplayx.dll` and
`dpwsockx.dll` 5.3.1.904, `dpmodemx.dll`, `dplaysvr.exe`), in a bottle's `syswow64`, with `--dll dplayx,dpwsockx,dpmodemx=n`. With it the
connection menu has a line more, "IPX (N/A)" on top, so LAN is at `220 144` there and not at `220 121`.

Orders came from both players each time, and the men are in the same places in both pictures. What that does not show: a real PC's
processor (its own fsin and fcos, for the original code), a real network, and more than a minute of play.

**CrossOver's own DirectPlay cannot be the other player** (`--dplay ms` there): it finds the Mac's game and is in its lobby, but its SendEx
answers 0x80004001, not implemented, to the guaranteed messages this game sends. So the untouched original plays with nobody there unless it
gets Microsoft's files.

The Mac's search for games goes out on the real network as well: a listener on UDP 47624 heard it through the Wi-Fi, sent to
255.255.255.255 and to the network's own broadcast address.

A player who leaves: the others get the game's "Connection lost" and are back in the main menu. DirectPlay alone (`dp4posix`): 400 messages of 8
to 12000 bytes from each of two players, every byte checked, 0 wrong, 1.3 ms there and back; with 10% of the packets lost 0 wrong, 12 ms.

Findings:

- **The pointer was a picture late.** Once a step 0x0090ACD0 moves the pointer on the primary itself, 1.5 ms after the picture. The toolkit
  kept to 60 pictures a second and left a change that soon after the last one for the next look at the messages: 40 ms late.
  `hle_screen_at_once` shows it at once: 0 ms.
- **The mouse was lost** (found by the user: no scrolling at the edges in a window, in full screen the pointer "under the game" and no control).
  The game puts its window at 1,0 with 640x480 and gives it to DirectDraw, which on Windows makes it cover the screen in every mode. The
  toolkit left it as it was. 0x0040EE90 takes the mouse only inside its own window, so in a mission of 1920x1080 there was one only in the
  top left 640x480, and in one of 1024x768 as well: no pointer, no orders and no edges anywhere else. `hle_set_full_window` does what Windows does.
- **The mouse is held in the picture**, as a full screen holds it on Windows: the view scrolls while the pointer is on the outermost pixel,
  and a free mouse only passes that on its way out, or stands on the black bars. Ctrl+Cmd, Cmd+Tab or "Let go of the mouse" in the
  settings let go, a click takes it back.
- **Looking through binoculars, a scope or a window**, the game takes a shared DirectInput mouse (0x00410CF0) and gives it back later with
  the pointer where it was (0x00410D20): `hle_dinput_shared_moves`. Checked by making the game believe it (0x0059D1D0): taken, given back, the
  pointer is there again. Not with real binoculars.
- **The black corners in the view from the Eiffel Tower** ([72] of the pack) stay: the game is built that way (the user, 2026-12-29). Paris is
  painted on a drum round the tower, the last 48 faces of `PAT00.MBI`, and the painting just fills 1024x768. The original's own code
  (`--native`, in CrossOver) shows the same black at its 1280x1024. By the models, no other of the 354 inside views fills 1024x768 all round and a
  bigger picture not. If it is ever wanted: 0x00634330 takes every new position and zoom of a view, and holding the zoom there at 1.56 or
  more (1920x1080; 2.08 at 2560x1440) left no black at any angle, with the tower that much bigger. Tried and taken out again: `work/tower-zoom`.
- **The first start took 20 s.** The game draws 500 pictures under "Measuring performance" and takes the mean of what each cost, the wait
  left out (0x00454A34). On the Mac `sub_00415140` does not wait meanwhile (`[[0x00B58488]+0xEC] == 1`): a second. `COMM2.CFG` is the same
  with and without. Windows still waits.
- **Main loop**: 0x004024A0; the mouse is asked at 0x0040EE90; step 0x004523D0; drawing 0x004526F0, which ends with the wait; show
  0x00422220.
- The menus' moving parts (0x00493680, 0x004E0EE0, 0x004E1990) show their pictures without any wait. Not looked at on a display yet.
- A window that opens while the screen is locked cannot go to full screen and is not the active one. That is macOS, not the port.

Tests: `tools/mac_drive.py` in `commandos2-recomp/` (hidden runs; `--pair` for two games, `-join EXE` or `-host EXE` for a Windows build under
Wine), on the program's own `--headless --data DIR --control FILE` (`pcrecomp/docs/MACOS.md`).

## Windows after the Mac port (2026-12-29)

All of it compiled again (133 steps, 4 minutes) with the changed `recomp_types.h` and `x87math.c`; the lifter had not changed, so no new lift. By script, hidden:

| What | Result |
|---|---|
| `x87math_selftest.c`, cl, /O2 and /Od | the same checksums as on the Mac. This processor's own fsin gives another double 4 times in a million, fcos 3, fptan 6, fpatan 8; at most one last place |
| Imports, `check_msvc_code.py` | 0 unresolved; the 4 known places, no new one |
| Movies, menus, sound | as before; peaks 0.15 to 0.7 |
| Training Camp 1 beside the original code (`--native`) | the same pictures: selected, portraits, crawled to the same place |
| Pace | 40.0 ms from picture to picture; work 4.6 ms at 640x480, 14 ms at 1920x1080 |
| River Kwai at 1920x1080 | portraits, zoom with the wheel; the same as the exe from before |
| Saves | quicksave, quickload, a named save made by the exe from before |
| `--dptest`, all four pairs of ours and Microsoft's | 400 of 400, 0 wrong |

Training Camp 2, two games, `--check`, three orders each time:

| Host | Player | Turns compared |
|---|---|---|
| ours, 1920x1080 | ours, 1280x720 | 732, all the same |
| ours, our DirectPlay | original code, Microsoft's | 733, all the same |
| original code, Microsoft's DirectPlay | ours, our DirectPlay | 659, all the same |

`--dptest` against Microsoft's host needs 15 seconds: it takes 5 to open, and 9 were too few for all 400 (none was wrong). Not checked: a visible
window, the real mouse, full screen, and a Mac with this PC.

## Multiplayer (2026-12-29)

Works, by script: two hidden games on one PC, Training Camp 2, about 20 seconds of play each time. **Not tested: two PCs, by hand,
three or more players, a whole mission, quicksave and quickload, chat, a player leaving.**

- DirectPlay 4 over TCP/IP, from Windows (`dplayx.dll`, the optional feature DirectPlay; it is on here). TCP 47624 to find a
  session, then 2300 and up between the players; UDP 47624 and 2350. The firewall has to let `commandos2.exe` in.
- Lockstep: each player's orders for a turn (one turn a picture, 40 ms) go to the host, which passes them on. Every game computes the
  whole mission itself. A message begins with its kind, 0 to 0x1F, named in the table at 0x00B46D20: 8 start, 0x13 leave the
  briefing, 0x18 orders, 0x1D end of a voice line, 0x1F `SEND_CRC`, switched off by
  default ("Are the missions the same?" below).
- **Both have to pick the same line in the connection menu.** "LAN" gives orders 5 turns ahead, "Internet" 8. With a host on LAN and a
  player on Internet the lobby works, but turns 5 to 7 never come: "Waiting for other players" for ever. The original code does the
  same (`--native`).
- The mission starts only when every commando has a player. One Esc skips the introduction for all.
- **Any size of picture, a different one for each player**: 1920x1080 with 1280x720, and with the original's 640x480. Unlike
  Commandos 1 nothing had to be done: the size is each game's own (0x004ECF30...) and not sent.
- Orders seen on both screens, the commando in the same place: from the host (ours with ours), and from the joining player (ours, with
  the **original code** as the host).
- Two games started at the same moment read `commandos2.reg` while the other wrote it, and one ended. Now one at a time (a mutex).
- Tests: `--net` writes every message to the log; `peek ADDRESS OFFSET ...` in `--control` reads through pointers.

### A Mac with a PC

All three points are made (2026-12-29): two and three games on one Mac play together, and so do the Mac version and the Windows program under
Wine on that Mac ("The Mac port"). **A real PC is not tried yet.** This is what was needed; the model is Dungeon Siege (DS, `docs/directplay.md`): its Mac version has a DirectPlay of its own
that sends the same packets as Microsoft's, so the **unmodified Windows game** plays with it. (There the Windows side ran in CrossOver;
a real PC was still to be tried.) Needed here, besides the Mac port:

1. **The same for DirectPlay 4.** DS's is DirectPlay 8, client and server over UDP: another protocol, so its code does not fit. What
   carries over is the way: COM interfaces on top, sockets and a network thread below, a self-test, and comparing with Microsoft's DLL.
   DirectPlay 4 is published by Microsoft as well: [MC-DPL4CS] (sessions, players, messages; TCP and UDP) and [MC-DPL4R] (its
   reliable mode, which this game switches on: flag 0x2000). Wine's developers write a `dplayx` from the same documents and report playing with
   Microsoft's (its code is LGPL: to compare with, not to copy). The game uses about 20 methods, all called from 0x008D2280 to
   0x008D3E50: EnumConnections, InitializeConnection, EnumSessions, Open, CreatePlayer, Get/SetSessionDesc, EnumPlayers, Receive
   (polled) and SendEx (always guaranteed).
   This replaces the first idea, a protocol of our own: that would have shut out the original Windows game.
   Make it on Windows first: ours in one game, Microsoft's in the other, on one PC, with the tests that exist already (`--net`).
2. **The same arithmetic on both.** This DS did not have to solve in full: there the host tells the others where everything is. Here
   each game computes the mission itself, so every sum has to be equal to the last bit. DS's fault (single precision, rounded towards
   zero: `fp_set_cw`) is not expected here: the only control words seen set are the C runtime's own, for a moment, else 0x027F.
   sin, cos and atan2 (some 660 to 800 uses each) do differ. Measured on the Mac against exact results (mpfr), 300,000 numbers of each
   kind: Apple's sin and cos are not the nearest double in 4% (5 to 7% for whole degrees), atan2 in 1.8%, tan in 41%; always in the last
   place, never enough to change a float. So both sides now use one implementation, `pcrecomp/runtime/recomp32/x87math.c`: only + - * / of
   doubles, some 70 bits good, pi with the processor's 66 bits, rounded as the processor's results are. It is what a processor with
   perfectly rounded 64 bits gives in all but 19 of some 6 million numbers tried (atan2 of points farther apart than a game's); sin, cos and
   tan of more than 2^63 give NaN. The same checksums from Apple silicon and from an Intel build, optimised or not (`x87math_selftest.c`; on a PC it also asks the processor itself).
   20 to 60 ns a call, not to be seen in a mission's time. It is a precaution: a game with Apple's functions and one with ours stayed the
   same for 500 turns, and so did ours with Microsoft's and with the original code's.
3. A check that compares the two missions while playing. Made: `--check`, below.

### Our own DirectPlay 4 (2026-12-29)

`pcrecomp/runtime/dplay4`, its README has what was found out about the protocol. `--dplay ours` or `--dplay ms` chooses; without it
Microsoft's is used, and ours where Windows does not have DirectPlay (that case itself is not tested: the feature is on here).

Test without the game: `commandos2.exe --dptest host|join ours|ms ADDRESS SECONDS` (it is in this program because the firewall lets it
in). 400 messages of 8 to 12000 bytes, each sent back, every byte checked, all on one PC:

| Host | Player | Result |
|---|---|---|
| Microsoft | Microsoft | 0 wrong, 71 ms there and back |
| ours | ours | 0 wrong, under 1 ms |
| Microsoft | ours | 0 wrong, 3 ms |
| ours | Microsoft | 0 wrong, 6 ms |
| ours | ours and ours; Microsoft and ours | 0 wrong |
| Microsoft | ours and ours; ours and Microsoft | 0 wrong |
| ours | Microsoft and Microsoft | fails, on one PC (see the README there) |

With 10% of the packets lost both ways: 0 wrong; 34 ms ours with ours, 91 ms with Microsoft as host. With ours as host and Microsoft
as player nothing wrong either, but slow with the big messages: 342 of 400 in 12 s (with 5% lost: all, 64 ms). The game's own
messages in a mission are small, 14 to 53 bytes. A player of ours whose program dies is reported at once; a Microsoft one is not.

In the game (Training Camp 2, LAN, `work/pair.sh`, pictures and `--net`): ours as host with the original code and Microsoft's DLL as
player, and the other way round. In each, three orders of our player arrived and the commando lay in the same place on both screens,
after some 650 turns. The first runs showed nothing: the clicks were made for another size of picture and no order was sent.

Failures on the way: command and version swapped in the header (ours understood itself, Microsoft's did not); two players asking in the
same millisecond got the same number; sending to all guessed ports at once reached another player's program.

### Are the missions the same? `--check` (2026-12-29)

The game has this check itself, switched off: `.USAR_COMPROBACION_CRC 0` in `OUTPUT\COMM2.CFG`, the byte at `[0x00B58490]+0xAC`. With
it on, each turn 0x00472020 calls 0x00472440, which puts together two lists of the world (`[0x00B64A28]+0x54C` and `+0x1D0`; of the
second the position, +0xE4, and +0x104 of each object) and 0x0041EA80 makes two 32-bit sums of them, by XOR, no CRC. They go out as
message 0x1F: turn, two sums. 0x00473295 and 0x00473DF5 compare (`+0x55` of the object that runs the turns), and 0x00474710 writes
`!!!!DES-SINCRONIZACION!!!!` on the screen. It covers where everybody is, not the random numbers or health: those show once somebody
moves differently.

`--check` switches it on without writing it into the settings, and says `[check] turn N: M turns the same` in the log, and the first
turns that were not. Every player needs it on; with one alone nothing is compared, no line is written, and no false alarm was seen.

By script, one PC, Training Camp 2, three orders given in each run:

| Host | Player | Result |
|---|---|---|
| ours, 1920x1080 | ours, 1280x720 | 655 turns, all the same (counted from both logs by `work/crc.py`) |
| original code (`--native`), Microsoft's DirectPlay | ours, our DirectPlay | over 500 turns, all the same |
| ours | ours, last bit of one position changed (`poke`) | found in that turn by both, text on the player's screen |

So the lifted code computes the same as the original to the last bit there. Some 25 seconds of one mission: longer play is to be tested by hand.
