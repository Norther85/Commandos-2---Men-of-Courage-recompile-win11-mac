# Commandos 2: Men of Courage: static recompilation

Goal: run Commandos 2: Men of Courage (Pyro Studios, 2001) as native code recompiled from the
user's own GOG copy, on Windows 11 and on Macs with Apple silicon.

**Read `docs/plan.md` first**: findings, current state and next step live there.
**On the Mac read `docs/mac-port.md` next**: how the port is made, how to build and test it, what is left.

## This game

- `commandos2-recomp/` is the project. `game`, `work`, `src/recomp/gen` and `build` in it are generated.
- One program, `comm2.exe` (GOG 1.20 (23265), Visual C++ 6, static CRT, no packer, no copy
  protection), lifted at its linked base 0x00400000. No DLLs of its own.
- DirectDraw 7 in 16 bits, DirectSound, DirectInput 7, DirectPlay 4; movies through
  AMMultiMediaStream. The movies are Indeo 5 `.avi` files named `.pop`, which Windows 11 cannot
  play: `tools/movies.py` converts them with ffmpeg and the host opens the copies. The Mac plays the originals.
- Registry: `HKLM\SOFTWARE\Pyro\Comm2\1.0`, served from `commandos2.reg` beside the program.
- Settings, profiles and saves are in `OUTPUT` in the game's folder. Tests must not write to the
  user's own: give them a copy of the game (`--game`). On the Mac they are in
  `~/Library/Application Support/Commandos 2 - Men of Courage`, and tests get `--data DIR`.
- `game\` holds hard links to the big files in `extract\`: never write into them.
- Multiplayer: lockstep over DirectPlay 4, each game computes the whole mission itself, so all have to agree to
  the last bit. We have a DirectPlay 4 of our own, `pcrecomp/runtime/dplay4` (its README has the protocol, with what
  Microsoft's documents leave out). It plays with the original game code and Microsoft's DLL, as host and as
  player; the self-tests lost and changed nothing in most pairings (its limits are in the README).
  `--dplay ours|ms` picks one, `--check` compares the missions turn by turn (over 650 the same), `--net` logs
  the messages, `--dptest` tests without the game. All by script: on one PC, with two and three games on one Mac,
  and the Mac build with the PC's build under Wine and CrossOver on that Mac. Two computers are still to be tried.
- The lifted code's sin, cos, atan2 and the like come from `pcrecomp/runtime/recomp32/x87math.c` on both systems: Apple's own are
  often off in the last bit, so they cannot be counted on to agree with a PC's. Players' programs have to be built from the same version of it.

## Pipeline

From `commandos2-recomp\`:

```powershell
py -3 tools\rebase.py; py -3 tools\catalog.py; py -3 run_lift.py; py -3 tools\movies.py; .\build.cmd
```

`build\commandos2.exe --dry-run` must end with `imports: 0 unresolved`. Hidden, silent test:
`bash tools/drive.sh NAME SECONDS "line" "line" ...`; pictures and log go to `work/t/NAME*`. The
lines are the host's `--control` commands (`host.c`, above `control_thread`).

On the Mac: `./build-mac.sh` in the repository's root does all of it and makes the app; after a change of `mac/port.c` or the
toolkit `ninja -C build-mac` in `commandos2-recomp/` is enough to test. Hidden tests: `tools/mac_drive.py` there; with `--pair -join EXE`
it plays the Mac build against a PC's `commandos2.exe` under Wine and compares every turn.

# Rules for every recompilation project

This part is not about this game. Copy it to the next project as it is.

## Game files

- Never commit or publish game files or anything generated from them: exe, dll,
  data, videos, installers, rebased images, catalogs, lifted C, saves. No links
  to where to get them either.
- Keep the installer in `cd\` untouched. Unpack it with innoextract into
  `extract\`; do not run it.
- Before a push, read `git ls-files` and check that nothing above is in it.

## Working

- Commit, push, open issues or reply to people only when the user asks.
- Say when a test window will open and for how long.
- Measure before guessing: logs, `--profile`, screenshots, a tracing build.
- Mark something as working only with evidence, and say who checked it: a
  script, or the user playing by hand.
- Write findings in `docs/plan.md` as you go, with addresses, including what
  failed and why.
- Explain in code comments why a host shim or patch exists.
- `pcrecomp/` is a copy of the shared toolkit. Start a new project from the
  newest copy (compare them, do not assume). List every local fix in
  `docs/plan.md`, so it can go to the other projects and upstream
  (https://github.com/sp00nznet/pcrecomp).

## Steps for a new game

1. Check what already exists: source ports, ScummVM, other recompilations.
2. Unpack, hash and analyse the exe and its DLLs: 32-bit PE, packed or not,
   linker, bases, relocations, imports, copy protection.
3. Rebase, catalog, lift. Aim for 0 lift errors, then compare the function
   catalog with Ghidra's (REA): lift errors do not show functions never found.
4. Host: bind every import, dry run, then first boot.
5. Menu, gameplay, sound, video, saves; then windowed mode and scaling.
6. `build.ps1` with check, build, install and restore.
7. Mac port.

## Already made: look here before writing something new

All at https://github.com/Norther85. Take a feature from the project named, from GitHub: a folder on
the disk can be older. When a project gets a new one, add a line here and copy this section to the
other projects. Collected 2026-12-27.

| Short | Repository | What it is |
|---|---|---|
| RH | `Robin-Hood-The-Legend-of-Sherwood-recompile-win11-mac` | DirectDraw 7, DirectInput 7, FMOD, Bink |
| JA2 | `Jagged-Alliance-2-recompile-win11-mac` | DirectDraw, Miles, Smacker; Windows and Mac |
| CMD | `Commandos-Ammo-Pack-recompilation-win11-mac` | two games, Cinepak, TCP; Windows and Mac |
| TLJ | `The-Longest-Journey-recompile-win11-mac` | six modules, MFC, Direct3D, Bink; Windows and Mac |
| DS | `Dungeon-Siege-recompile-win11-mac` | Direct3D 7, Miles 6, DirectPlay 8; Windows and Mac |
| DESP | `Desperados-WDoA-recompile-win11-mac` | SDL2, OpenGL, Visual C++ 2013; Windows and Mac |
| D2K | `Dune2000-recompile` | DirectDraw flip chain, VQA movies; Windows |
| XF | `X-Files-1998-recompile` | QuickTime, seven CDs; Windows |
| DWN | `discworld-noir-recompilation` | Borland, processes on small stacks; Windows |
| SHOGO | `shogo-mad-recompile` | LithTech; Windows, server on Linux |
| ES2 | `EarthSiege-2-recompile-win11-mac` | two Borland programs, GDI, CD audio; Windows |
| C2 | `Commandos-2---Men-of-Courage-recompile-win11-mac` | DirectDraw 7, DirectInput 7, DirectPlay 4, Indeo movies; Windows and Mac |

`n32/`, `hle/`, `present/`, `recomp32/` are folders in `pcrecomp/runtime/`: `n32` is `native32` (Windows), `hle` is
`win32hle` (Mac, Linux).

**Movies**

| Feature | Where |
|---|---|
| Bink on a Mac (ffmpeg) | JA2 `hle/bink.c`; older Bink 0.8 and half-height movies: TLJ `hle/bink.c` |
| Smacker on a Mac (ffmpeg) | JA2 `hle/smack.c`; another one: TLJ `tlj-recomp/src/posix/smack.c` |
| Cinepak `.avi` through ActiveMovie, Mac | CMD `hle/amstream.c` |
| QuickTime 3 lifted with the game (Cinepak, IMA, QDesign), Windows | XF `xfiles-recomp/run_lift.py`, `xfiles-recomp/src/runtime/host.c` |
| VQA in the right colours (555) | D2K `dune2000-recomp/src/runtime/host.c` |
| Movies that take a whole core or ignore Esc (`BinkWait`) | RH `robin-recomp/src/runtime/host.c`, `shim_BinkWait` |
| Bink on a Mac without a busy core, Esc works (`BinkWait` rests) | RH `hle/bink.c` |
| Indeo 3, Cinepak, Video 1 and RLE `.avi` without any codec, played for MCI (Indeo 4 and 5: not made) | ES2 `es2-recomp/src/runtime/movie.c`, checked against ffmpeg by `es2-recomp/tools/movie_check.py` |
| Indeo 5 `.avi` played through AMMultiMediaStream: copies made with ffmpeg, the file swapped as the game opens it | C2 `commandos2-recomp/tools/movies.py`, `shim_MultiByteToWideChar` in `commandos2-recomp/src/runtime/host.c`; on a Mac CMD's `hle/amstream.c` plays the originals |

**Sound**

| Feature | Where |
|---|---|
| Miles on a Mac | JA2 `hle/mss.c`; Miles 6 with 3D sound: DS `hle/mss6.c` |
| DirectSound on a Mac | JA2 `hle/dsound.c`; with notifications (`IDirectSoundNotify`, for streams that wait for an event): C2 `hle/dsound.c` |
| CD audio from a disc image | CMD `pcrecomp/runtime/cdda/cdda.c`, `hle/cdrom.c` |
| FMOD 3 on a Mac (samples, streams, Ogg and WAV, pan, level meter) | RH `hle/fmod.c` |
| `waveOut` in place of DirectSound that crackles; a volume setting | XF `xfiles-recomp/src/runtime/host.c` |
| A program that Windows keeps silent is repaired | RH `n32/native32.c`, `session_mute` (first made for SHOGO) |
| Measuring what really plays | SHOGO `shogo-recomp/tools/audio_meter.c`, `shogo-recomp/tools/audio_where.c` |

**Picture and window**

| Feature | Where |
|---|---|
| Presenter: F9 vivid, F10 menu, F11 full screen, F12 scaling, FSR | RH `present/present_d3d.c`, `present/present_win.c` (JA2's plus our menu and pointer) |
| The same on a Mac: FSR in Metal, top bar, Cmd+comma | RH `hle/screen_fsr.m`, `hle/menubar.m`, `hle/apphost.c` (JA2's and CMD's, the newest) |
| A game's own lines in that menu on a Mac, kept for the next start | RH `hle/apphost.h` (`.menu`, `apphost_set`), used in `robin-recomp/mac/port.c` |
| Wide picture in a game that only knows 4:3 | RH `robin-recomp/src/runtime/host.c`, `sub_0055DBB0`, `draw_button`; Mac: `robin-recomp/mac/port.c` |
| Wide picture by making the game's files and code wider; a server that tells its players the size | CMD `commandos-recomp/src/runtime/wide.c`; Mac: `mac.c` there, `commandos-recomp/server/mac/port.c` |
| Wide picture where the renderer's fixed lists are too short: longer ones by patching stack frames and tables before the lift | C2 `commandos2-recomp/tools/rebase.py`, `widen`; the sizes: `size_set` in `commandos2-recomp/src/runtime/host.c`, Mac: `size_start` in `commandos2-recomp/mac/port.c` |
| Full-screen DirectDraw in a window, flip chain | RH `n32/native32.c`; flips held to 60 a second: D2K `n32/native32.c` |
| DirectDraw 7 on a Mac | RH `hle/ddraw.c` (from DS, without Direct3D) |
| Direct3D 7 on a Mac | DS `hle/ddraw.c`, `hle/d3d7.c`, `hle/d3d_metal.m` |
| Direct3D of DirectX 5 on a Mac | TLJ `hle/d3d.c` |
| OpenGL and SDL2 games: Windows / Mac | DESP `desperados-recomp/src/runtime/glpresent.c` / `desperados-recomp/mac/glpresent.c`, `hle/opengl.c`, `hle/sdl2.c` |
| Scaling on top of GOG's `ddraw.dll` | DS `ds-recomp/src/runtime/d3dhook.c` |
| Picture taken from a GDI game's `BitBlt` (8-bit with a palette) | ES2 `es2-recomp/src/runtime/picture.c` |
| The world a second time in twice the resolution, wide and with pictures between the steps, under a 4:3 cockpit (software 3D, 8-bit) | ES2 `es2-recomp/src/runtime/world.c` |
| Smooth textures for a software rasterizer: its strips written down and drawn again in true colour | ES2 `es2-recomp/src/runtime/texture.c` |
| Instruments in a view that has none: the game paints its cockpit into a hidden picture, the panels are copied from it | ES2 `es2-recomp/src/runtime/outside.c` |
| Pointer or small changes drawn on the primary just after the picture, shown at once and not 40 ms late, Mac | C2 `hle/screen.c`, `hle_screen_at_once` |
| Window given to DirectDraw covers the full screen in every mode, wherever the game had put it, Mac | C2 `hle/user32.c`, `hle_set_full_window`; `hle/ddraw.c` |
| Presenter's keys behind Ctrl, for a game that uses F9 to F12 itself | ES2 `present/present_win.c`, `PRESENT_KEY_CTRL` |
| Black picture once installed (a compatibility flag) | RH `n32/native32.c`, `dd_shimmed` |

**Mouse, keyboard, language, CD, registry**

| Feature | Where |
|---|---|
| Mouse free to leave the window though the game takes it | RH `n32/dinput32.c`, `native32_input_shared`; Mac: `hle/dinput.c`, `hle_dinput_follow_hook`, and `poll` in `robin-recomp/mac/port.c` |
| Mouse held in the picture, for scrolling at its edges, Mac | `hle/screen.c`, `confine_update` (as it is, without `hle_screen_confine(0)`); let go of, `poll` in `commandos2-recomp/mac/port.c` |
| Mouse that is not exclusive, taken only to look around: movement alone, Mac | C2 `hle/dinput.c`, `hle_dinput_shared_moves` |
| Mouse wheel for a game that has only keys for it (zoom): a notch is one press, held long enough for the game's step | C2 `wheel_turn` in `commandos2-recomp/src/runtime/host.c`; Mac: `wheel` in `commandos2-recomp/mac/port.c` |
| WASD and mouse aim for a game steered by keys, the mouse free on maps and in menus | ES2 `es2-recomp/src/runtime/controls.c` |
| Input for hidden tests without touching the real mouse | RH `n32/dinput32.c`; a test's commands: `robin-recomp/src/runtime/host.c`, `--control`; Mac: `hle/apphost.c`, with the button held (`drag`) and the pointer outside the window too (`point`, `tap`) |
| Several hidden tests at once, for a game that starts only once (its mutex) | C2 `shim_CreateMutexA` in `commandos2-recomp/src/runtime/host.c` |
| The game stops while another program is in front, Mac | RH `robin-recomp/mac/port.c`, `in_front` |
| Language switch in the menu, one exe for both | RH `robin-recomp/src/runtime/host.c`, `language_start`; added by `build.ps1`, `Add-Language`; Mac: `robin-recomp/mac/port.c`, added by `build-mac.sh` |
| One file read in place of another, Mac | RH `hle/hle_path.c`, `hle_path_hook` |
| Polish letters typed with Option on a Mac | RH `hle/user32.c`, `vk_polish` |
| Language switch with a program for each | TLJ `tlj-recomp/src/runtime/host.c`; Mac: `tlj-recomp/src/posix/host.c`, `tlj-recomp/src/posix/macmenu.m` |
| A folder as the CD | D2K `dune2000-recomp/src/runtime/host.c`; seven at once: XF `xfiles-recomp/src/runtime/host.c`; Mac: CMD `hle/cdrom.c` |
| Copy protection files of the user's own CD made again | CMD `commandos-recomp/tools/make_afp.py` |
| Registry in a file, no administrator | every Windows host, `registry_setup` in RH |

**Network**

| Feature | Where |
|---|---|
| TCP games, Windows with Mac; the game's own server on a Mac | CMD `hle/wsock32.c`, `commandos-recomp/server/mac/port.c` |
| DirectPlay 8, a Mac with the original Windows game | DS `hle/dpnet/dplay8.cpp`, `docs/directplay.md` |
| DirectPlay 4 of our own (sessions, players, reliable UDP), playing with the original Windows game and Microsoft's DLL both ways; tested on one Windows PC and on one Mac: ours with ours, and the Mac build with the Windows build and the original code there, ours or Microsoft's | C2 `pcrecomp/runtime/dplay4`, the protocol in its `README.md`, self-tests in `tests/dp4test.c` and, for a Mac, `tests/dp4posix.c`; the Mac's COM objects: `dp4hle.c` |
| Do two players' missions stay the same (lockstep)? The game's own hidden check, switched on | C2 `check_sum` in `commandos2-recomp/src/runtime/host.c`; Mac: `commandos2-recomp/mac/port.c` |
| Dedicated server on Linux and in Docker | SHOGO `shogo-recomp/linux/shogosrv_linux.c`, `shogo-recomp/linux/Dockerfile` |

**Running old code**

| Feature | Where |
|---|---|
| C++ exceptions: Windows / Mac | RH `n32/eh32.c` / RH `hle/eh_hle.c` (DS's), TLJ `tlj-recomp/src/posix/eh.c` |
| C runtimes on a Mac: MSVCRT and MSVCP60 / Visual C++ 2013 | TLJ `tlj-recomp/src/posix/crt.c`, `tlj-recomp/src/posix/cxxrt.c` / DESP `hle/msvcrt.c`, `hle/msvcp.c` |
| MFC42 lifted, for a Mac | TLJ `tlj-recomp/src/posix/winmore.c`, `tlj-recomp/tools/rebase.py` |
| x87 rounding as the game sets it (needed for equal results over a network) | DS `recomp32/recomp_types.h`, `fp_set_cw` |
| sin, cos, tan, atan2, log and powers of 2 the same to the last bit on Apple silicon and Intel, which the systems' own functions need not be: for lockstep games | C2 `recomp32/x87math.c`, `RECOMP_X87_MATH`; with `-ffp-contract=off` on a Mac |
| A number too big for an integer, infinity and NaN become what x86 makes of them; a plain cast on Apple silicon gives something else (-1 where the game counts on 0). **Every Mac port needs it** | C2 `recomp32/recomp_types.h`, `fp_st0_to_i64` |
| SSE4.1 and SSSE3 in the lifter | DESP `pcrecomp/tools/lift/lift32_sse.py` |
| Cooperative processes with their own stacks | DWN `discworld-recomp/src/runtime/sched.c` |
| Functions named only by a pointer in the data (needs relocations) | ES2 `es2-recomp/tools/pointers.py` |
| Unrolled loops entered in the middle (`jmp reg` at "end - n * step") | ES2 `es2-recomp/tools/unrolled.py`, `UNROLLED` in `es2-recomp/run_lift.py` |
| Loops in which one thread waits for another by looking (they hang: one thread runs lifted code at a time) | ES2 `es2-recomp/tools/spins.py`, fixes in `es2-recomp/src/runtime/media.c` |
| One program for a game made of several exes, which start each other by exit code | ES2 `es2-recomp/src/runtime/host.c`, `--role` |
| Wrong code from Microsoft's compiler at /O2 (`reg * 2 + constant` in loops): the switch against it, and a check of the objects. **Every project that builds generated code with /O2 needs it** | ES2 `pcrecomp/cmake/pcrecomp_gen.cmake`, `pcrecomp/tools/check_msvc_code.py` |
| Borland `switch` tables | DWN `discworld-recomp/run_lift.py`, `register_jump_tables` |
| Files read in only when touched (faults) | DS `ds-recomp/src/runtime/host.c`; Mac: `ds-recomp/src/mac/vm_mac.c` |
| Old threads that race on many cores kept on one | SHOGO `shogo-recomp/src/runtime/host.c` |
| Busy waiting: a core at 100%, or a wrong speed | RH `shim_GetTickCount` in `robin-recomp/src/runtime/host.c`; Mac: CMD `hle/kernel32.c`, `HLE_PACETRACE` |
| Busy waiting on `QueryPerformanceCounter` in a function of its own, replaced by one that sleeps | C2 `sub_00415140` in `commandos2-recomp/src/runtime/host.c`; Mac: in `commandos2-recomp/mac/port.c` |

**Building and checking**

| Feature | Where |
|---|---|
| One-step build, install and restore on Windows | RH `build.ps1` (JA2's, improved); from a CD image, installing the missing tools too, with a double click: ES2 `build.ps1`, `install.cmd` |
| Windows help (`.hlp`) as a web page: text, links, pictures with their hot spots | ES2 `es2-recomp/tools/manual.py` |
| One-step build and app on a Mac | RH `build-mac.sh` (JA2's, with two languages in one app); another way: TLJ `build.command`, `tlj-recomp/tools/mac_app.py` |
| Files left out of the app, or put into it from elsewhere | RH `pcrecomp/tools/macport/macport.py`, `app --skip`, `--add` |
| A Windows build tested on a Mac under Wine, with neither window nor sound, also in a network game with the Mac build | C2 `commandos2-recomp/tools/mac_drive.py` |
| A Mac port from one small file; census of what is missing; smoke test | JA2 `pcrecomp/tools/macport/macport.py`, `ja2-recomp/mac/port.c` |
| Function list compared with Ghidra's | TLJ `tlj-recomp/tools/score_ghidra.py` |
| Finding one wrongly lifted function | DESP `desperados-recomp/tools/bisect_lift.py` |

The toolkit copies differ. The newest whole one is C2's (2026-12-29), for Windows and for the Mac: RH's (`win32hle`: JA2's, with
CMD's and DS's parts) with ES2's additions and the fixes of C2's Mac port. DS and TLJ split off earlier and hold parts nobody
else has: merge those by hand, never copy the folder over.
Each project's `docs/plan.md` lists its toolkit fixes.

## Public repository

People read these repositories and https://recomp.fyi lists them, so what they
say has to be true today.

- `README.md` says what works, what does not, which release is needed, how to
  build, and that no game files are included. Credit pcrecomp.
- `.recomp.json` in the root describes the project
  (spec: https://recomp.fyi/spec). Update it in the same commit that changes the
  status, and keep it in step with the README.
- `status`: `exploring` (feasibility), `in-progress` (actively worked on),
  `playable` (start to finish, rough edges), `released` (public build),
  `complete`, `paused`. The user decides it; propose a change, do not make it
  alone. Reaching the menu or one mission is not `playable`.
- Leave out any field that is not known. Never invent one.
