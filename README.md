# MX Unleashed - XBE Recomp

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

An unofficial native PC port of the original Xbox version of MX Unleashed (USA), made by static recompilation with [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp).

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## State

Work in progress. Checked with scripted input on Windows 11 with one PC:

| Area | State |
| --- | --- |
| Boot, movies, menus, training videos | Works |
| Nationals, Supercross, Freestyle | Start and play. The longest run was a Nationals race of about two minutes; no race or lap has been finished |
| Rider, bike, track, shadows, HUD | Look right, not compared with a console |
| Speed | Paced to the game's own 30 fps; the race clock keeps real time |
| Widescreen | The game's own 16:9 mode. Automatic (16:9 when the output is 3:2 or wider, else 4:3), on or off |
| Saving and loading | Works from Options > Load/Save Game, and at startup |
| Sound | Music, effects and movie sound are produced and do not clip in recordings. Nobody has listened to them |

Not checked yet: career, split screen, the Store beyond opening it, real controllers and rumble, longer play on the DirectX 11 and Vulkan renderers, texture tools, Fullscreen at other than the desktop's resolution, and how HDR looks on an HDR display.

Known: menus have a black strip along the bottom. It is something the game draws itself.

In testing, making a profile wrote nothing to disk until Options > Load/Save Game > Save Game was used, so save there before quitting.

Keyboard: W A S D is the left stick, the arrows the D-pad, Space A (throttle, select), Q X (brake), E B (back), R Y, Z and C the triggers, Enter Start. Not tried with a person at the keys.

## Installation

- Put your game files in the `assets` folder. This can be an ISO, or the extracted data files.
- Run `MXUnleashed.exe`. The first start compiles the game's code for your PC, this only happens once.
- **Quit**, the last entry of the main menu, closes the game after asking. In a race, the pause menu's own Quit goes back to the main menu first.
- Recomp settings are in the game's own menu: Options, then the right trigger once, to the **Recomp** page. Up and down scroll through the rows, left and right change one, X puts all of them back to their defaults. Changes are made at once and saved.
- The Settings overlay, opened with F10 by default, has the same settings and also works during a race.

## Features

These come from the recompiler's runtime. Those listed as not checked above are untested with this game.

### Startup
- **Skip Intros** - The THQ, Rainbow and intro movies and the safety warning are skipped at startup. Turn it off on the Recomp page to show them. Training videos are not affected.

### Display
- **Monitor** - Picks the monitor the game shows on, for Fullscreen and Borderless (and where Windowed opens). Lists every connected monitor by its Windows number and desktop resolution.
- **Display Mode** - Switch between Fullscreen, Borderless and Windowed. Borderless is the default. The mouse cursor is hidden in Fullscreen and Borderless, except over the F10 settings overlay.
- **Resolution** - Defaults to your desktop resolution, replacing the original 640x480 resolution.
- **Render Resolution** - Renders the game at 20% to 200% of the output resolution, allowing supersampling or downscaling independent of the window size.
- **V-Sync** - Reduces screen tearing.
- **HDR Output** - Enables HDR10 output on displays with Windows HDR turned on, detected automatically. Highlights extend up to the display's peak brightness.
- **Paper White** - How bright the picture is overall in HDR, from 80 to 500 nits. Auto uses Windows' SDR content brightness.
- **Peak Brightness** - How bright the highlights get in HDR, from 200 to 4000 nits. Auto uses what the display reports. For both, stepping left past the lowest value goes back to Auto.
- **Max Frame Rate** - Caps the frame rate to your monitor's refresh rate or a custom value, or removes the cap entirely.
- **Colour Blind Mode** - Adjusts the colours for Protanopia, Deuteranopia or Tritanopia.

### Graphics
- **Renderer** - Choose between DirectX 12, DirectX 11 and Vulkan.
- **Multisample Antialiasing (MSAA)** - Enables 2x, 4x or 8x MSAA to smooth jagged edges while preserving a sharp image.
- **Anisotropic Filtering** - Off, 2x, 4x, 8x or 16x. Keeps the track and signs sharp in the distance and at shallow angles. Applies to every texture that has mipmaps.

### Textures
- **Texture Replacement** - Replaces the game's textures with the .dds or .png images in the textures\replacement folder beside the exe.
- **Texture Dumping** - Saves every texture the game uses into the textures\dumps folder beside the exe.
- **Dump Format** - Choose between PNG or DDS, which keeps the original compression and mipmaps.

### Controller
Supports Xbox, PlayStation and Switch controllers, with hot plugging and rumble.

### General
- **Pause On Focus Loss** - Pauses the game and its sound while the window is in the background or minimized.
- **Audio Mode** - Plays in 5.1 surround, stereo or mono, picked automatically by default.

### Miscellaneous
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.
- **Shader Cache** - Shaders are kept in `shadercache` once built, so each one can hold up the game only the first time. It starts over with each new version of the game, and deleting the folder is safe.
- **Stutter Log** - `logs/mxunleashed.log` gets a line for each frame that takes much longer than the ones before it, with what held it up. The log of the run before is kept as `mxunleashed_previous.log`.

## RecompLauncher

`recomplauncher.json`, at the top of each release zip, lets [RecompLauncher](https://recomplauncher.com) set the game up: you pick your disc image or game folder, the launcher builds the game's code from it, and the settings show on the game's page. For that the exe takes:

- `--game <path>` (or `--game=<path>`): your copy, a disc image (.iso) or the folder with `default.xbe`, in place of the `assets` folder.
- `--prepare`: builds the game's code without a window, prints `progress <0-1> <text>` lines, and exits with 0 when it is built or already was.
- `RECOMPLAUNCHER_DATA` in the environment: the folder for everything the game writes (`settings.toml`, `hdd` with the saves, `logs`, `CrashDumps`, `textures`, and `cache` for the shader cache) instead of the exe's own folder.

Without them nothing changes. Checked on Windows by running these commands as the launcher would, not yet in RecompLauncher itself, nor through Proton on Linux or the Steam Deck.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit
- **GPU** with support for Direct3D 12, Direct3D 11 or Vulkan 1.3

## Building

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Place your extracted game data files in the `assets` folder. `default.xbe` must be there, with the game's folders beside it.

### 3. Install Dependencies
Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a while. The exe is written to `out\build\release`.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis) for decoding x86 instructions, [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.

## Notes for Development

- `config/game.toml` holds the library addresses. It was completed by hand, so do not write it again with `xbe_symbols`.
- `src/game/hooks.cpp` holds the replaced game functions.
- `sdk` is Xbox XBE Recomp at `d4a5888` with this port's fixes already in it (MIT, see `sdk/LICENSE`). `config/sdk-local-changes.patch` holds the same fixes as a patch: 30 fps pacing, two stream sound calls, shader programs loaded over the running one, depth in shaders that leave it unscaled, the HDTV cable that enables 480p and widescreen, the widescreen setting, the HDR sliders, the hidden mouse cursor idle input for controller ports with nothing in them, `--game`, `--prepare` and `RECOMPLAUNCHER_DATA`, the stutter log, and the shader cache. The rest is debug output.
- `release.bat v1.0.0` packs `MXUnleashed-v1.0.0-Windows-x64.zip`, with `recomplauncher.json` at its top. When a setting is added or renamed, change that file too.
- `tools/capture.ps1` runs the game with scripted input and saves frames. The input scripts it is given are kept in a local `analysis` folder that is not in the repository.
