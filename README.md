# Commandos 2: Men of Courage — static recompilation

A project to **statically recompile to C** Commandos 2: Men of Courage (Pyro Studios, 2001; v1.20, the one
GOG sells), so it runs as native code on Windows 11 and on Macs with Apple silicon.

**In progress: the first training mission starts and takes orders on Windows and on Macs, with movies, sound and saves.
The Windows version has been played by hand once, briefly; the Mac version for a few minutes, and what that found has been fixed but only checked by scripts since.**

> **No game files are included, and none are downloaded for you.** You need your own copy.
> The recompiled C is generated on your machine from your copy and stays there: it is
> gitignored, like the game itself.

![Bridge over the River Kwai in 1920x1080](docs/screenshots/river-kwai.jpg)

![Target: Burma in 1920x1080](docs/screenshots/burma.jpg)

<img src="docs/screenshots/menu.png" width="480" alt="The main menu, 640x480 as in the original">

*Our build on Windows 11: two missions in 1920x1080 (the original stops at 1024x768) and the main menu, which stays 640x480 and is
scaled to the window. A click on the big face at the bottom right shows or hides the portraits at the top left.*

![The Giant in Haiphong in 2560x1440, on a Mac](docs/screenshots/mac-haiphong.jpg)

![Night of the Wolves in 2560x1440, on a Mac](docs/screenshots/mac-night-of-the-wolves.jpg)

*The Mac version on an M4: The Giant in Haiphong and Night of the Wolves in 2560x1440.*

## Status

| | Status |
|---|---|
| Game exe identified | `comm2.exe`, GOG 1.20 (23265), linked 2001-10-02, Visual C++ 6 with a static CRT, DirectDraw |
| Recompiled to C | 45,803 functions, **0 lift errors** |
| Windows: works, checked by script | movies, menus, sound (measured, not listened to), Training Camp 1 (briefing, choosing and moving a commando, enemies that shoot back, zoom, split views), quicksave and named saves, 640x480 and 1024x768, 25 pictures a second, leaving; building, installing and putting the original back |
| Windows: played by hand | movies, sound, menus and the training mission in a window; runs smoothly at the game's own 25 pictures a second |
| Windows: wide missions | 1280x720 to 2560x1440 (F10, Mission picture, from the next start); checked by script in four missions, 1920x1080 and 2560x1440 also looked at by hand; the mouse wheel zooms (by script only) |
| Windows: not checked | full screen and scaling, a mission to its end, every other mission |
| Mac: works, checked by script (M4, macOS 26) | movies, menus, sound (measured, not listened to), the two training missions, the ten others start, quicksave and named saves, three saves made on a PC, scrolling at the edges in a window and in full screen, wide missions up to 2560x1440, zoom, split views, an even 25 pictures a second |
| Mac: how hard the computer works (measured on an M4) | at worst two thirds of one core (Paris, 2560x1440, zoomed out as far as it goes), under a tenth of the graphics chip, up to 470 MB of memory |
| Mac: played by hand | a few minutes; the mouse did not work in the wide missions, which is fixed but not yet played again |
| Mac: not checked | binoculars, a mission to its end |
| Multiplayer | works by script between two games on one PC, between two and three on one Mac, and between the Mac version and the Windows version, either of them as the host (run under Wine and CrossOver on the same Mac), also with a wide picture; **not yet tried between two computers**. Every player must pick the same line, LAN or Internet. On Windows it uses the optional feature DirectPlay, or a DirectPlay of our own (`--dplay ours`), which also plays with the original game code and Microsoft's DirectPlay; the Mac uses ours. `--check` (every player) says in the log whether the missions stay the same |

The movies are in a format (Indeo 5) that the Windows 11 this was made on cannot play. The Windows build makes converted
copies with ffmpeg; the game's own files stay as they are. The Mac version plays the originals.

## Which version of the game

The **GOG release**, `setup_commandos_2_-_men_of_courage_1.20_(23265).exe`. `comm2.exe` is 8,192,056 bytes, sha256
`f4ca330c86ad3fad293a26ba2d3425dbb69002494e6fb524e13936fcb60253be`.

## Build and play on Windows

You need Windows 11, about 6 GB of free space, and your own GOG copy of the game: installed, or as GOG's offline installer.

1. Download this project (the green **Code** button, **Download ZIP**) and unpack it.
2. Only if the game is not installed: make a folder named `cd` in the project's folder and put your GOG installer,
   `setup_commandos_2_….exe`, in it.
3. Double-click `build.cmd`. (Windows may ask first whether to run a downloaded file.) It builds the game and puts the new
   program into the game's folder, in the place of `comm2.exe`.

   If something is missing, it says what, and builds nothing. This gets it: in the project's folder in Explorer, type
   `powershell` in the address bar, press Enter, and run

   ```powershell
   .\build.cmd -InstallMissing
   ```

   That is Python, Microsoft's C++ build tools (several GB), ffmpeg for the movies, and innoextract for the installer. If
   something is still missing at its end, run it once more.
4. **Play**: start the game as always, from GOG Galaxy or its shortcut. If the script unpacked your installer, double-click
   `extract\comm2.exe` in the project's folder.
5. **In the game**: **F10** opens the picture settings, **F11** is full screen, the mouse wheel zooms.

If the game is in `Program Files`, right-click `build.cmd` and choose **Run as administrator**.

| | |
|---|---|
| `.\build.cmd -CheckOnly` | only says what is there and what is missing |
| `.\build.cmd -GameDir "C:\..."` | the folder with `comm2.exe`, if the script does not find it |
| `.\build.cmd -NoInstall` | builds only and leaves the game's folder alone; it says how to start it |
| `.\build.cmd -Restore` | puts the original game back; your saves stay |

## Build and play on a Mac

You need a Mac with Apple silicon, about 6 GB of free space, and your own GOG copy of the game: the offline installer for
Windows, `setup_commandos_2_….exe`. It can stay in Downloads.

1. Download this project (the green **Code** button, **Download ZIP**) and unpack it.
2. Open **Terminal**, type `bash` and a space, drag `build-mac.sh` from the project's folder into the window, then the GOG
   installer, and press Return.

   The script makes an app from the two. It says what is missing: [Homebrew](https://brew.sh) you install yourself, the rest it
   offers to get with it. It took 9 minutes on an M4 the first time; later runs redo only what has changed.
3. **Play**: in Finder, double-click **Commandos 2 - Men of Courage** in the project's folder, in `commandos2-recomp/build-mac/`.
   The game is inside the app, so you can move it where you like, to Applications for example. It uses Homebrew's SDL2 and
   ffmpeg: keep those installed.
4. **In the game**: **Cmd+comma** opens the settings (the size of the mission's picture, scaling, vivid color, full screen). They
   are also in the Mac's top bar, under **Picture**. **Ctrl+Cmd+F** is full screen. The mouse stays in the picture, since the view
   scrolls at its edges: **Ctrl+Cmd** lets go of it, a click takes it back. The mouse wheel zooms. The **right** button chooses a
   commando, and so do the number keys. The split views are **F3** to **F6**: on most Mac keyboards that is with **fn**.

The same with commands:

```bash
git clone https://github.com/Norther85/Commandos-2---Men-of-Courage-recompile-win11-mac.git
cd Commandos-2---Men-of-Courage-recompile-win11-mac
./build-mac.sh ~/Downloads/setup_commandos_2_*.exe
open "commandos2-recomp/build-mac/Commandos 2 - Men of Courage.app"
```

Saves, settings and the log of the last run (`commandos2.log`) are in
`~/Library/Application Support/Commandos 2 - Men of Courage`. The saves are in its folder `OUTPUT`, like those in the game's
`OUTPUT` on Windows, and three of a PC's were loaded on the Mac.

For a network game macOS may ask whether the app may look for devices on the local network: allow it.

| | |
|---|---|
| `bash build-mac.sh --check` | the requirements and the game, nothing else |
| `bash build-mac.sh GAME` | your game: GOG's installer, or a folder with `comm2.exe`. Without it: an installer in the folder `cd`, or what was unpacked before |
| `bash build-mac.sh --help` | the other options |

The app holds your whole game: it is for you, not for sharing.

Findings, addresses and the next steps are in [docs/plan.md](docs/plan.md).

## Credits

The recompiler and the runtime are [sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp) (MIT), kept in
`pcrecomp/`. Commandos 2 belongs to its owners; this project is not connected with them.
