# Commandos 2: Men of Courage — static recompilation

A project to **statically recompile to C** Commandos 2: Men of Courage (Pyro Studios, 2001; v1.20, the one
GOG sells), so it runs as native code on Windows 11, and later on Macs.

**Early: the first training mission starts and takes orders on Windows, with movies, sound and saves.
It has been played by hand once, briefly; most checks were made by scripts.**

> **No game files are included, and none are downloaded for you.** You need your own copy.
> The recompiled C is generated on your machine from your copy and stays there: it is
> gitignored, like the game itself.

![Bridge over the River Kwai in 1920x1080](docs/screenshots/river-kwai.jpg)

![Target: Burma in 1920x1080](docs/screenshots/burma.jpg)

<img src="docs/screenshots/menu.png" width="480" alt="The main menu, 640x480 as in the original">

*Our build on Windows 11: two missions in 1920x1080 (the original stops at 1024x768) and the main menu, which stays 640x480 and is
scaled to the window. A click on the big face at the bottom right shows or hides the portraits at the top left.*

## Status

| | Status |
|---|---|
| Game exe identified | `comm2.exe`, GOG 1.20 (23265), linked 2001-10-02, Visual C++ 6 with a static CRT, DirectDraw |
| Recompiled to C | 45,803 functions, **0 lift errors** |
| Windows: works, checked by script | movies, menus, sound (measured, not listened to), Training Camp 1 (briefing, choosing and moving a commando, enemies that shoot back, zoom, split views), quicksave and named saves, 640x480 and 1024x768, 25 pictures a second, leaving; building, installing and putting the original back |
| Windows: played by hand | movies, sound, menus and the training mission in a window; runs smoothly at the game's own 25 pictures a second |
| Windows: wide missions | 1280x720 to 2560x1440 (F10, Mission picture, from the next start); checked by script in four missions, 1920x1080 and 2560x1440 also looked at by hand; the mouse wheel zooms (by script only) |
| Windows: not checked | full screen and scaling, a mission to its end, every other mission |
| Multiplayer | works between two games on one PC, by script, also with a wide picture; not yet between two PCs. Both players must pick the same line, LAN or Internet. Uses Windows' optional feature DirectPlay, or a DirectPlay of our own (`--dplay ours`), which also plays with the original game code and Microsoft's DirectPlay. `--check` (every player) says in the log, and on the screen if not, whether the missions stay the same |
| Mac | not started; the plan is in [docs/mac-port.md](docs/mac-port.md) |

The movies are in a format (Indeo 5) that the Windows 11 this was made on cannot play. The build makes converted
copies with ffmpeg; the game's own files stay as they are.

## Which version of the game

The **GOG release**, `setup_commandos_2_-_men_of_courage_1.20_(23265).exe`. `comm2.exe` is 8,192,056 bytes, sha256
`f4ca330c86ad3fad293a26ba2d3425dbb69002494e6fb524e13936fcb60253be`.

## Build and play on Windows

You need Windows 11, your own GOG copy, Python 3 with `pefile` and `capstone`, the Visual Studio 2022 C++ Build
Tools with CMake and Ninja, ffmpeg, and innoextract if the game is not installed. The script says what is
missing; `-InstallMissing` tries to get it.

1. If the game is not installed, put your GOG installer in a folder named `cd` here.
2. In a terminal in this folder:

   ```powershell
   .\build.cmd
   ```

   To build without touching the game's folder: `.\build.cmd -NoInstall`.
3. Start the game as always. **F10** opens the picture settings, **F11** is full screen.

To put the original game back: `.\build.cmd -Restore`.

Findings, addresses and the next steps are in [docs/plan.md](docs/plan.md).

## Credits

The recompiler and the runtime are [sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp) (MIT), kept in
`pcrecomp/`. Commandos 2 belongs to its owners; this project is not connected with them.
