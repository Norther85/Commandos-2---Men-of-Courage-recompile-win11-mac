# The Mac port: start here

Written on the Windows machine on 2026-12-29, before moving to the Mac. Nothing of the port exists yet, and **nothing below was run on
a Mac**: it comes from reading the code, `macport.py census` on Windows, and the Robin Hood port, which is the model.

For Claude on the Mac: read `CLAUDE.md`, this file, then `docs/plan.md` (addresses, findings) and `pcrecomp/docs/MACOS.md`
(the guide to the tool). Write what you find into `docs/plan.md`.

## Where Windows stands

Playable by hand: movies, sound, menus, missions, saves, wide picture up to 2560x1440, zoom with the wheel. Multiplayer by script on one PC,
with a DirectPlay 4 of our own that also plays with the original Windows game. Not tried: two PCs, a mission to its end.
The commandos' portraits at the top left are off at every mission start, in the original too: a left click on the big face
at the bottom right shows them. Do not take that for a fault.

## 1. What has to be on the Mac

- [ ] This repository.
- [ ] `cd/setup_commandos_2_-_men_of_courage_1.20_(23265).exe` (1.59 GB). It is **not in git and must not be**: copy it by hand (USB
      disk, shared folder), or download it again from your own GOG account. Never run it, only unpack it.
- [ ] To try more missions: `patch/pc-commandos-2-men-of-courage-savegame.7z` (all missions open), by hand too. The 1.6 GB HD patch
      is not needed.
- [ ] Beside this folder, as references (read only): Robin Hood (RH) and Commandos Ammo Pack (CMD); Dungeon Siege (DS) for multiplayer.
      `CLAUDE.md` has their full names; all at https://github.com/Norther85.
- [ ] Xcode's command line tools, Homebrew, and with it innoextract. `macport.py doctor` names the rest.

`extract/`, `game`, `work/`, `src/recomp/gen` and the builds are made again on the Mac; do not copy them. `game` holds hard links on
Windows. Its own `OUTPUT` has the saves: copy that one by hand if you want to go on playing from them (not tried on a Mac).

## 2. The steps

From `commandos2-recomp/`, with `V=../pcrecomp/.venv/bin/python` and `M="python3 -I ../pcrecomp/tools/macport/macport.py"`:

1. `$M doctor --fix`
2. Unpack: `innoextract --gog --output-dir ../extract "../cd/setup_..."`. Then `game/` with these from `extract/`: `comm2.exe`, `DATA/`,
   `DATA.PCK`, `DATA2.PCK`, and an empty `OUTPUT/`. `cp -Rc` makes copies on a Mac that take no space.
3. `$V -I tools/rebase.py`, `$V -I tools/catalog.py`, `$V -I run_lift.py`. Expected: 45,803 functions, **0 lift errors**. The sha256 of
   `comm2.exe` is checked by `rebase.py`. If `-I` breaks an import, look at how RH's `build-mac.sh` calls them.
4. `$M init . --title "Commandos 2 - Men of Courage" --exe comm2.exe`: writes `mac/port.c`, `mac/macport.json` and a Mac branch in
   `CMakeLists.txt`. Ours stops with "Windows only so far" when not on Windows: that line has to go. RH's `robin-recomp/CMakeLists.txt`
   shows the finished branch.
5. Write `mac/port.c` (section 3), then `$M build .`, the program with `--dry`, `$M smoke .`, `$M run .`, `$M app .`

First goal: the main menu with a picture and sound. Then Training Camp 1, then the wide picture, then `build-mac.sh`
in the repository's root (from RH's), then multiplayer.

## 3. What `mac/port.c` needs

Everything special about this game is in `commandos2-recomp/src/runtime/host.c`, with the reasons in its comments.

**Must be there, or it does not link or start**

| What | Windows host | On the Mac |
|---|---|---|
| Seven bodies that are not lifted (`HOST_BODIES` in `run_lift.py`) | `sub_004212E0` (video log), `sub_00415140` (wait), `sub_004ECF30`, `4ECF80`, `4ECFD0`, `4ED010`, `4ED070` (size of the picture) | the same logic, guest memory through `MEM32`/`hle_ptr`. `sub_00415140` takes a float in ms and must **sleep**, not spin |
| Registry `HKLM\SOFTWARE\Pyro\Comm2\1.0` | `registry_setup`: `DirCd` = `.\`, `DirIns` = the game's folder with `\` at the end | `.registry` in `port.c`; `$GAME` is the folder. Check the `\` at the end |
| Imports nobody answers | Windows' own | `ChooseFontA`, `GetSaveFileNameA`, `CheckRadioButton` (probably only the programmers' dialogs: answer 0), `SetStretchBltMode`, `DPLAYX.dll#4` (only for multiplayer) |

The census says 7 are missing. `COMCTL32#17` and `DSOUND#1` are two of them, but `advapi32.c` and `dsound.c` do answer them: by
reading, the census only misses the names. `--dry` will tell.

**Movies.** The game opens Indeo 5 files (`DATA\WOFIP\*.pop`) through AMMultiMediaStream. `win32hle/amstream.c` (CMD's) does that with
ffmpeg, which has an Indeo 5 decoder of its own. So the converted copies (`tools/movies.py`) are **probably not needed on the Mac**:
try the originals first. If they fail, use the copies and swap the path as `shim_MultiByteToWideChar` does.

**DirectDraw 7, 16 bits.** `win32hle/ddraw.c` has it (RH's, tested there), though the census still calls it a gap: its list is old. The game
shows a picture with one Blt and then locks and unlocks the primary 0.2 ms later. On Windows both counted as pictures and the
game stuttered ("Hiccups" in `docs/plan.md`). Look for the same on the Mac before believing that it is smooth: 25 pictures a second,
40 ms apart.

**Direct3D and DirectMusic** are named in the exe. Not checked whether the game ever asks for them; the log of the first run will say.

**Sound.** On Windows the menu and missions were silent until buffers got `DSBCAPS_GLOBALFOCUS`. `win32hle/dsound.c` may not
have the rule at all; measure it (the smoke test does).

**Wanted later**

- The wide picture: `size_set`, `size_menu`, `k_sizes` in `host.c`; on the Mac as `.menu` and `apphost_set` in `port.c`, as RH does. The
  patches of the exe it needs are in `tools/rebase.py` and work on any system. Limits: width a multiple of 8, at most 3840x2048.
- The wheel zooms: `wheel_turn`, `wheel_step`. The game only sees it through `GetKeyState` (numpad + and -).
- The mouse. The **right** button selects a commando, and the game scrolls at the picture's edges: try both on a trackpad. RH's `port.c`
  has the free pointer (`hle_dinput_follow_hook`) and the pause while another program is in front (`in_front`; not in multiplayer).
- The keys. The key left of 1 hides the interface; on a Mac keyboard it can have another code. F9 to F12 belong to the presenter, F3 to
  F6 to the game's split views.
- Not needed: `active_proc`, `CreateMutexA`, the keys through `GetFocus` and the window functions. They are for Windows' windows and tests.

## 4. Multiplayer with a PC

Only after single player works. Each game computes the whole mission itself, so a Mac and a PC must agree to the last bit.

1. **Compile without fused multiply-add: `-ffp-contract=off`** for the generated C and `port.c`. Clang may otherwise join `a * b + c`
   into one step with one rounding on Apple silicon, and the results differ from a PC's. Neither `pcrecomp/cmake` nor
   `macport.py` sets it (looked for on 2026-12-29). A toolkit fix: list it in `docs/plan.md`.
2. **Measure `sin`, `cos`, `atan2`** and the other maths functions: the lifted code calls the system's. Write a small program that prints a checksum over
   millions of values, run it on the Mac and on Windows, and compare; the measure is the processor's own `fsin`, `fcos`, `fpatan`, which the
   original game uses. If they differ, use one implementation of our own on both sides.
   The rest of the arithmetic is in 53 bits (control word 0x027F), which a Mac's `double` has too.
3. **DirectPlay.** `pcrecomp/runtime/dplay4/dp4.c` is written for macOS as well but was never built there. `dp4com.c` is for a 32-bit
   Windows program: the Mac needs the same `IDirectPlay4A` as `win32hle` objects (`hle_com_new`, `hle_com_register_class`; look at
   `amstream.c`), about 20 methods, listed in `docs/plan.md`, "A Mac with a PC". Then `DPLAYX.dll#4`.
   Test ours with ours on one Mac first (`tests/dp4test.c`).
4. **The check.** `--check` on Windows (`check_on`, `check_off`, `check_sum`) counts the turns in which both missions are the same. Bring it to
   `port.c`: it is the proof. First Mac with Mac, then Mac with PC in Training Camp 2, both on the same line of the connection menu.

## 5. Testing

- Hidden runs only, unless the player asks: `--headless` and `--control FILE` (`click`, `rclick`, `move`, `key`, `shot`, `quit`; the list
  is in `MACOS.md`, and the names of the keys differ from Windows' numbers).
- The clicks from the start to a commando under orders in Training Camp 1, for 640x480, are in `docs/plan.md`, "How to test". To
  see the portraits afterwards: select, then `click 612 440`.
- The first start measures the machine for about 20 s on Windows and looks stuck.
- Never test in the player's own data: `--data DIR` sends every write elsewhere.
- For looking into the game's code, in `commandos2-recomp/`, after the lift:
  `tools/disasm_at.py` (disassembly), `tools/xrefs.py HEX...` (who names an address), `tools/grep_code.py FROM TO REGEX`
  (instructions that match), `tools/crc.py LOG LOG` (two players' sums, from `--net` logs).
- On the Mac there is no `--native` (the original machine code beside ours). To ask "is it the lift or the game?", use the Windows machine.

## 6. Rules that stay

Never commit or publish game files or anything made from them. Commit, push and change `status` in `.recomp.json` only when
the user asks. Mark something as working only with evidence, and say who checked it.
