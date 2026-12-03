# Holiday Island – Source Port & Launcher

Holiday Island (Sunflowers, 1996) is a Win16 Delphi game that only runs on current Windows through detours. This
port rebuilds it in C++17 with SDL3 for Windows 10/11 – same island, same rules, windows, movies, sounds and music,
in high resolution, fullscreen or windowed, with a launcher and a one-file setup. The simulation follows the
original's code routine by routine and was compared tick by tick against the running original.

Unofficial fan project; you need your own installation of the original game. German summary below.

![The port, tutorial island at 2x scaling](docs/screens/game_tutorial.jpg)

![The launcher, graphics page](docs/screens/launcher_graphics_en.png)

## What it does

| Area | Solution |
|---|---|
| 16-bit program | rebuilt as a 64-bit Windows program (C++17, SDL3), no emulator, no otvdm |
| Simulation | every routine rebuilt from the original's code; random numbers, sprites, buildings, money and the computer opponents checked tick by tick against the running original |
| Save games | read and written byte for byte like the original – interchangeable both ways |
| Resolution | integer scaling to any monitor, fullscreen or window, VSync |
| Movies | own Cinepak and MS-ADPCM decoder: intro, news movies, end movies |
| Sound | all 42 sounds at the original's moments, speech in the news window, MIDI music through Windows' MIDI output, volumes from the game's options |
| Original bugs | fixed only behind switches; "As the original" turns every fix off |
| Install | per user to `%LOCALAPPDATA%\Programs`, no admin rights, no runtimes to install; the setup copies the game data from your installation and/or the CD; uninstall removes everything it added |
| Updates | the launcher looks for a new release once a day (can be turned off), downloads the setup, checks its SHA-256 and updates in place; settings and save games stay |
| Relaunch 1997 | the extended version ("Erweiterte Version") is detected by its `UPGRADE` folder: twelve scenarios, "B & B only", second high score list, deleting save games and the 1997 behaviour changes; its save games load as well |

## Installation

1. Download the release ZIP from [Releases](https://github.com/BockwurstWilly/HolidayIsland-SourcePort/releases), unpack it, run
   `HolidayPort_Setup.exe` and click **Install**.
   The setup copies the game data into the subfolder `Spiel` of the installation: from the original installation
   (the folder with `HOLIDAY.EXE`, `DATA`, `GRAFIK`, `TEXTE`) and/or the CD or a mounted CD image (movies of a
   minimal installation come from the CD). *Change …* picks another source or target folder.
2. Start **Holiday Island Port** from the Start menu and press **PLAY**.
3. Running the setup again updates the port, keeps settings and save games and only adds missing game data.
   From 1.2.0 on the launcher does this itself: *About → Install update …* when a new release is out.
4. Uninstall through *Settings → Apps* or the Start menu entry *Uninstall Holiday Island Port*. It removes the copied
   game data; the box *Back up my save games … first* (on by default) copies the save games to
   `Documents\Holiday Island Spielstände`. The original game is never changed.

## Controls

The game is played with mouse and keyboard, like the original. Extra keys: arrows scroll, Q/E rotate the view,
1–8 scaling, F12 screenshot, M edge scrolling.

## Building

Requirements: Windows 10/11 x64, Visual Studio Build Tools 2022 (workloads "Desktop development with C++" and
".NET desktop build tools"; CMake and Ninja come with the C++ workload), PowerShell 5.1.

```
git clone https://github.com/BockwurstWilly/HolidayIsland-SourcePort.git
cd HolidayIsland-SourcePort
```

SDL3 is not part of the repository. The port is built against **SDL3 3.4.20**, the Visual C++ development package
`SDL3-devel-3.4.20-VC.zip` from the [SDL releases](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.20).
`tools\fetch_deps.ps1` downloads it, checks its SHA-256
(`1ec3009655ee37b1f73e52b3b120acc5afd8abaf9532f3303b1bf1dfe91b5969`) and unpacks it to
`third_party\SDL3-3.4.20\`; `build.bat` runs it on its own when SDL3 is missing. To do it by hand, unpack the ZIP so
that `third_party\SDL3-3.4.20\cmake\SDL3Config.cmake` exists.

```
powershell -ExecutionPolicy Bypass -File tools\fetch_deps.ps1   # SDL3 3.4.20 into third_party\ (optional, build.bat does it)
build.bat                                                       # bin\holiday_port.exe, holiday_tool.exe, holiday_media.exe
powershell -ExecutionPolicy Bypass -File setup\build.ps1         # launcher, setup, out\release\HolidayIslandPort_<version>.zip
powershell -ExecutionPolicy Bypass -File setup\e2e.ps1           # install / update / uninstall test
```

- `build.bat` and `setup\build.ps1` expect the Build Tools in their default folder
  (`C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools`); adjust the path at the top of the scripts
  otherwise.
- The version is in `launcher/common/Text.cs` (`Version.Text`), the `AssemblyInfo.cs` files and `setup/README.txt`.
- Setup switches: `/install /uninstall /dir="…" /silent /nodesktop /nostartmenu /lang=de|en /source="…" /nodata
  /savesto="…" /snapshot=<file.png>`; for updates from the launcher also `/waitpid=<id> /restart`.
  Launcher: `/play`, `/lang=de|en`, `/snapshot=<folder>` (renders every page to PNG), `/update` (update without a
  window; `HOLIDAY_UPDATE_URL` points the check at a test file in the format of the GitHub API).
- `holiday_port.exe` options for testing without a window: `--data <game folder> --map maps\tutorial.map
  --screenshot <file.bmp>` (with `SDL_VIDEODRIVER=dummy`).
- `setup\sandbox\start_sandbox.ps1 -Spiel <game folder>` repeats the release test on a fresh Windows inside
  Windows Sandbox.
- The game runtime is linked statically; the only dependency next to `holiday_port.exe` is `SDL3.dll`.

## Layout

| Folder | Content |
|---|---|
| `src/` | the port: `game` (simulation, opponents), `save`, `render`, `ui` (windows), `audio`, `video`, `platform` (SDL) |
| `launcher/` | C# launcher (.NET Framework 4, WinForms) |
| `setup/` | C# setup, build and test scripts, player readme, third-party licenses |
| `tools/` | `fetch_deps.ps1` (SDL3 download) |

Game files are not part of the repository; the port reads them from your own installation.

## Technical notes

- The original was compared in lockstep: a recorder read the original's data segment under otvdm after every
  tick (RandSeed, sprites, lists); the port replayed the same ticks from the same state with the same seed. The
  comparison tools are not part of this repository.
- Save games are mapped field by field from the original's load routine (`src/save/layout_gen.inc`, generated from
  the EXE's load routine), which is why they round-trip byte for byte.
- Sound timing was checked through the original's sound lock counters (`DS:723C`), which are set whenever a sound
  starts; they match for every tick of the recorded runs.
- The original's music ran through the MCI sequencer on the MIDI mapper; the port sends the same MIDI events to
  Windows' MIDI output, so the instruments are the same (Microsoft GS Wavetable Synth).

## Credits

- SDL3 – zlib license (`setup/licenses/SDL3-LICENSE.txt`)
- Holiday Island © 1996 Sunflowers. No game files or extracted assets are included.
- Made by BockwurstWilly using Claude · Licence: PolyForm Noncommercial 1.0.0 (commercial use only by arrangement)

## Deutsch (Kurzfassung)

Nachbau von Holiday Island (Sunflowers, 1996) für Windows 10/11 in C++/SDL3, nach dem Code des Originals und Takt
für Takt mit ihm verglichen – mit Filmen, Geräuschen, Sprache und Musik, in hoher Auflösung. Benötigt das Original
(Installation und/oder CD); die Erweiterte Version von 1997 (Ordner `UPGRADE`) wird erkannt und mit allen zwölf
Szenarien gespielt.

Installation: Release-ZIP von [Releases](https://github.com/BockwurstWilly/HolidayIsland-SourcePort/releases) entpacken,
`HolidayPort_Setup.exe` starten, „Installieren“, dann den Starter „Holiday Island Port“ öffnen und „SPIELEN“. Das
Setup übernimmt die Spieldaten von der Installation und/oder der CD, braucht keine Administratorrechte und entfernt
sich wieder vollständig (Spielstände auf Wunsch vorher gesichert). Anleitung für Spieler (Deutsch und Englisch): `setup/README.txt`.

Bauen: Visual Studio Build Tools 2022, dann `build.bat` (holt SDL3 3.4.20 selbst) und `setup\build.ps1`.
