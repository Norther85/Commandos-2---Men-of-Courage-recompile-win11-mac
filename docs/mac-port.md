# The Mac port

Made on 2026-12-29 on a Mac mini M4 with macOS 26.5, after the handoff that used to be in this file. **Everything was checked by script.
The user's first try by hand found the mouse lost in wide missions; that is fixed, and not played again yet (section 4).** Results, measurements and findings are in `docs/plan.md`, "The Mac port"; the tool's guide is `pcrecomp/docs/MACOS.md`.
What is left is in section 4.

## 1. Build

`./build-mac.sh` in the repository's root, with GOG's installer given to it or in `cd/`, or a game already unpacked in `extract/`. It checks the Mac, unpacks the
game, lifts the exe, builds, and makes `commandos2-recomp/build-mac/Commandos 2 - Men of Courage.app`. A second run redoes only what has
changed. `--smoke` adds a short hidden run with a report, `--quick` leaves out the optimiser, `--relift` makes the C again.

By hand, in `commandos2-recomp/`, once the script has run:

```bash
ninja -C build-mac                                                   # after a change of mac/port.c or the toolkit
python3 -I ../pcrecomp/tools/macport/macport.py smoke .              # hidden run and report (empties build-mac/smoke first)
build-mac/commandos2 --game game --dry                               # are all imports answered?
```

## 2. What is where

| File | What |
|---|---|
| `commandos2-recomp/mac/port.c` | the whole host, on `pcrecomp/runtime/win32hle`: the wait, the size of the mission's picture, zoom with the wheel, the pointer, the registry, the network's log and check |
| `commandos2-recomp/mac/macport.json` | what the tool has to know of the game: its files, and the smoke test's keys and times |
| `commandos2-recomp/CMakeLists.txt`, `if(NOT WIN32)` | the Mac's part. `-ffp-contract=off`: else clang joins `a * b + c` into one step with one rounding, and the sums differ from a PC's |
| `pcrecomp/runtime/dplay4/dp4hle.c` | the game's DirectPlay objects, on our own DirectPlay 4 |
| `pcrecomp/runtime/recomp32/x87math.c` | sin, cos, atan2 and the like, the same on a Mac and a PC |

Unlike Windows:

- The movies are the game's own Indeo 5 files; no converted copies are made.
- DirectPlay is always ours, there is no `--dplay`. There is no `--native` either: to ask "is it the lift or the game?", use Windows.
- The game does not wait while it measures the machine on its first start: a second instead of 20.
- The settings are in the top bar and behind Cmd+comma, and are kept in `commandos2.window` (`mission=` is the size of the picture).
- Everything the game writes goes to `~/Library/Application Support/Commandos 2 - Men of Courage`, or to `--data DIR`.

## 3. Testing

- **`tools/mac_drive.py`** (in `commandos2-recomp/`; its first lines say how) makes hidden, silent runs that end themselves, with pictures and a log
  in `work/runs/`. `--pair` plays two games against each other in Training Camp 2, orders from both, and compares every turn. With `-join EXE` or
  `-host EXE` one of them is a PC's `build\commandos2.exe`, run under Wine without a window: the quickest check that a Mac and a PC still agree.
- Hidden runs unless the player asks. By hand: `--headless --data DIR --control FILE`, and `SDL_AUDIODRIVER=dummy` for silence. A line added to FILE is
  done at once: `click X Y`, `rclick X Y`, `move X Y`, `wheel N`, `key KEY`, `type TEXT`, `shot FILE`, `quit`; all of them are in `MACOS.md`.
- **Never in the player's own data**: always with `--data`.
- Also: `--size WxH`, `--pace` (how evenly the pictures come), `--net` (the players' messages), `--check` (are the missions the same).
- The places to click are those of Windows (`docs/plan.md`, "How to test").
- Two games on one Mac need nothing but a `--data` of their own. In the menus, at 640x480: Multiplayer `319 250`; LAN `220 121` (`220 144` with Microsoft's DirectPlay, which lists IPX first), or Internet
  `220 143` with the address typed at `320 404`; the host Create `375 372`, the others Refresh `534 372` and the first game `150 117`, then Join
  `308 465`; a mission `100 143`, Start `311 463`; the portraits `50 140`, `125 140`, `205 140`, Start `308 465`. A fresh player has only
  Training Camp 1 in the list.
- DirectPlay without the game: `pcrecomp/runtime/dplay4/tests/dp4posix.c`; the maths: `pcrecomp/runtime/recomp32/x87math_selftest.c`; win32hle:
  `pcrecomp/runtime/win32hle/build_selftests.sh`.
- A window opened while the Mac's screen is locked cannot go to full screen. That is macOS.

## 4. Left

- [ ] By hand, **the mouse first**: the user's first try (2026-12-29) found it lost outside the top left 640x480 and off the picture. Fixed, checked by
      script only ("The mouse was lost" in `docs/plan.md`). To try: scrolling at all four edges, in a window and in full screen; Ctrl+Cmd lets go of
      the mouse, a click takes it back; binoculars, a scope, looking out of a window.
- The black corners in the view from the Eiffel Tower stay as they are: the original has them, too, at 1280x1024 (`docs/plan.md`).
- [ ] By hand: the wheel and a trackpad, full screen and back, the close button, how even the scrolling looks, the menus' moving parts
      (they are drawn without any wait), a mission to its end.
- [ ] Listening: the sound was only measured.
- [ ] **On the PC, build again** (`build.cmd`). The lifted code takes its sin, cos and atan2 from `x87math.c` there as well now. That was written on
      the Mac and has not been built on Windows. If it makes trouble, `-DCOMM2_X87_MATH=OFF` brings Microsoft's functions back.
      In a 32-bit developer prompt in `pcrecomp\runtime\recomp32`: `cl /O2 x87math_selftest.c x87math.c`, then run it. It has to say
      "the same as on other systems", and it says how often the processor's own instructions differ.
- [ ] A Mac with that PC: Training Camp 2, both on the same line of the connection menu, both with `--check`. The log has to go on saying
      "0 not". Windows' firewall and macOS both ask about the network: allow it. (The same with the Windows program under Wine and CrossOver on
      the Mac, either of them as the host: done, all turns the same.)
- [ ] A Mac with the original Windows game on a real PC. In CrossOver the original machine code with Microsoft's own DirectPlay stayed the same as
      the Mac's, as player and as host (`docs/plan.md`). Left: the original takes sin and cos from the processor, and a real one was not measured.

## 5. Rules that stay

Never commit or publish game files or anything made from them. Commit, push and change `status` in `.recomp.json` only when
the user asks. Mark something as working only with evidence, and say who checked it.
