<div align="center">

# Miami Stories Recompiled

**GTA: Vice City Stories (PS2, SLUS-21590, USA) recompiled to C++ and drawn natively, with optional enhancements on top.**

[![Platforms](https://img.shields.io/badge/Windows_10%2F11_%7C_Linux_%7C_macOS_(Apple_Silicon)-00d4ff?style=for-the-badge&labelColor=181425)](#getting-it)
[![Renderer](https://img.shields.io/badge/D3D12_%7C_D3D11_%7C_Vulkan_%7C_Metal-a855f7?style=for-the-badge&labelColor=181425)](docs/NATIVE_RENDERER.md)
[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-f59e0b?style=for-the-badge&labelColor=181425)](LICENSE)

[Getting it](#getting-it) · [What's different](#whats-different) · [Keys](#in-game-keys) ·
[Problems](#problems) · [Credits](#credits)

</div>

---

**Miami Stories Recompiled** is a native port of **Grand Theft Auto: Vice City Stories**: the game's PS2 code recompiled
to C++ and run on the PC, the world drawn by a native renderer. It grew from
[gothamor/gta-vcs-recomp](https://github.com/gothamor/gta-vcs-recomp), gathers the best work of the other builds made
from it (each [credited](#credits)), and adds its own on top. **The original is the baseline**: most of what changes how
the game looks or plays is a setting in the F2 menu; plain fixes are always on.

> [!IMPORTANT]
> **No game code or game data is in this repository.** You need your own **USA (SLUS-21590)** disc as an `.iso`: the
> build reads the executable from it, and the game reads everything else from it while it runs.

## Getting it

**The easy way**: download the newest [release](https://github.com/Minty1804/miami-stories-recompiled/releases/latest)
(Windows: the `-windows.zip`; Linux: the AppImage; no macOS download: on a Mac, build from git below), extract it into a
short local folder, start `VCSLauncher.exe` and follow **Folder -> Disc -> Build tools -> Build -> Play**. The launcher's *Updates*
follows this repository's releases.

**From git** (the newest changes, between releases):

1. Install **Python 3** and **Git**. Windows needs nothing else: the build downloads its own compiler (~190 MB, once).
   Linux and macOS: `python3 tools/build.py --check-deps` says what to install
   ([docs/LINUX.md](docs/LINUX.md), [docs/MACOS.md](docs/MACOS.md)).
2. Clone into a short local folder (not Program Files, not OneDrive):

   ```bash
   git clone https://github.com/Minty1804/miami-stories-recompiled.git miami-stories
   cd miami-stories
   ```

3. Build and play: `python tools/build.py --launcher`, then start `VCSLauncher.exe` and follow **Folder → Disc →
   Build tools → Build → Play**. By hand: put the `.iso` in the folder, run `python tools/build.py --recompile` and
   start `build\vcs.exe`. The first build takes 15-60 minutes.

**Updating**: `git pull`, then `python tools/build.py --recompile-if-needed`. Saves are in `%LOCALAPPDATA%\VCSRecomp`
(Linux `~/.local/share/VCSRecomp`, macOS `~/Library/Application Support/VCSRecomp`) and are backed up before every
change.

## What's different

Compared with [gothamor's port](https://github.com/gothamor/gta-vcs-recomp) 0.3.0, the version this one grew from. The
**From** column says whose work it is: **here** is made for this project; a name is someone else's work brought over, or
their idea; both, theirs taken further. Each setting and its default, and how the original behaves:
[docs/FORK.md](docs/FORK.md).

Part of this is newer than release 0.4.0: build from git to have all of it.

### World and draw distance

| What | From |
|---|---|
| **Detailed city distance**: full-detail buildings of the neighbouring areas instead of the low-detail city | willzmkv + here |
| Pedestrians and traffic up to twice as far, parked cars too; cars keep their detail further | here + willzmkv |
| **Streaming memory** up to 30 MB (the PS2 has 5.4), and about twice as many different car models in traffic | willzmkv + here |
| **Round far limit**: far towers no longer lose and regain parts as the camera turns | here |
| People and cars stay when you look away; optionally, traffic stays while you are wanted | here |
| ~4,400 **distant street lights** at night; the gang businesses' lights seen from afar | Project2DFX + here |
| Splashes, wet-road reflections, litter and airliners seen much further; twice as many airliners | here |
| Far palms, fences, cables and masts drawn whole and solid; the city in view from inside buildings | here |
| Clouds that don't turn with the camera, headlight streaks that don't cross walls, rain on moving cars | here |
| Options: deep water, vehicle shadow distance, no character shadows, plane trails or weapon trails | here |

### Graphics

| What | From |
|---|---|
| **HD texture packs** in PCSX2's format, PNG and DDS, loaded in the background | here + willzmkv |
| **Direct3D 12**, with its compiled pipelines kept between runs | willzmkv + here |
| Fog distance past the original, haze distance, exposure | willzmkv + here |
| Presets picked for your PC (*For this PC*, Low to Ultra) | willzmkv + here |
| Sharp trails at full resolution | aap + here |
| Finer car reflections, no colour bands in the sky, no dark line down people's faces | here |

### Controls and combat

| What | From |
|---|---|
| The **PC games' keyboard scheme**, every key rebindable | SkipperSkipTR + here |
| Keyboard and gamepad set **by action**, as in San Andreas, with aircraft controls of their own | here |
| **Weapon / radio wheel** as in GTA V, with the game's own icons | here (idea: LSDCXX) |
| **Manual drive-by**: aim freely from cars, motorcycles, the BMX, the quad and the jet ski; Vic leans out with the game's own animations | ChrisM-Pek + here (idea: batinium) |
| A reload key, one tap to get out of a moving car, a camera that stays where the mouse left it | here |
| Headshots that kill, faster aim, smaller aiming circles, aim that isn't lost when you are hit | here |
| Free aim that hits the circle up close and straight up, and fires at once | here |
| Button prompts for the device you use | here, icons by Kenney through willzmkv |
| A left stick without the PS2's dead zone; vibration that always stops | willzmkv, NicoWayne95 |

### Map, saving and cutscenes

| What | From |
|---|---|
| **GPS route** along the roads, on the radar and the map | olaftnt |
| **Quick save** anywhere outside a mission | olaftnt + here |
| Radar range up to 300 %, and a key that zooms it out | here |
| Cutscenes in the PS2's framing on a wide screen; the sky fades in with the scene | willzmkv |
| Sharp subtitles in Oswald, with size, outline and background | willzmkv |
| Loading artworks that stay 3 s; optionally a longer loading screen with the game's theme | here (idea: IV Longer Loading Screen) |

### Mods

| What | From |
|---|---|
| **Mod loader** as PC GTA's: `modloader/`, priorities, switched in F2 while you play | willzmkv + here |
| PC Vice City cars and VC / SA weapons converted while the game loads; the game's own files replaced ([docs/MODS.md](docs/MODS.md)) | willzmkv |
| **Cutscene characters**: Vic and 22 story characters in gameplay with their cutscene faces and hands, made from your disc | here (idea: willzmkv's HD Hands) |

### Speed, fixes and menus

| What | From |
|---|---|
| About half the draw calls, and fewer state changes in Direct3D 11 | willzmkv, re-done here |
| Shared vehicle meshes, native car paint, textures passed without copies, an inflate cache for faster starts | NicoWayne95, re-done here |
| Faster PS2 runtime code and a crash fix; glow that adds nothing skipped | batinium, PerikiyoXD |
| **Above 30 fps**: empty cars weigh what they should when you run into them | here |
| **Above 30 fps**: the taxi tip bar, sirens, the radio's name and cutscene fades keep their speed | willzmkv |
| The HUD no longer flickers in the rain; the low BMX camera, mission titles, Fort Baxter's ground and RC cars fixed | here, willzmkv |
| The F2 menu, the trainer and the launcher redesigned: flat, black and orange | here |

Already in gothamor's port, and kept: 60+ fps with correct timing, Hor+ widescreen, up to 8x resolution, native sound and
movies, the F5 trainer, the launcher, and the Linux and macOS versions. What works and what is open:
[docs/PROGRESS.md](docs/PROGRESS.md).

## In-game keys

| Key | What |
|---|---|
| **F2** *(Back + Start)* | Settings (saved in `vcs.ini`) |
| **F3** | Performance and game-state overlay |
| **F5** *(Back + RB)* | Trainer |
| **F6** *(Back + LB)* | Free camera |
| **F8** | Screenshot |
| **F12** | Quick save, when turned on |
| **M** | Radar zoom-out for a few seconds |
| **Alt + Enter** | Full screen / window |

## Problems

<details>
<summary><b>What you see, and what to do</b></summary>

<br />

| What you see | What to do |
|---|---|
| A download fails during the build | Check the connection and build again; it resumes. |
| `unsupported executable build` / `SLUS_215.90 not found` | Only the USA disc (SLUS-21590) works. |
| A step fails at once with `0xC000001D` | Built for a newer processor: build again on this PC. |
| `build.ninja still dirty` | Files dated in the future: fix the clock and build again. |
| `vcs.exe` does nothing | Put `iso=C:\path\to\your.iso` in `vcs.ini` next to it. |
| Linux: no window / `no GPU with Vulkan 1.3` | Install your GPU's Vulkan driver. |

`python tools/doctor.py` checks everything and says the next step; `python tools/report.py` zips the logs for a bug
report (no game files, no saves).

</details>

## For developers

[AGENTS.md](AGENTS.md) is the guide to the code, its rules and every tool; [docs/](docs) has how the game works
inside ([game-internals.md](docs/game-internals.md)), the decisions and the open bugs.

## Credits

This project stands on other people's work. Code brought over keeps its author on the commit; every item, with its
original commit and what was done with it here, is in [docs/FORK_IMPORTS.md](docs/FORK_IMPORTS.md).

### The port underneath

- **[gothamor](https://github.com/gothamor)**: [gta-vcs-recomp](https://github.com/gothamor/gta-vcs-recomp), the native
  port this one grew from - the recompiled game, its renderer, sound, timing, launcher, trainer and tools.
- **[Ruben Bala](https://github.com/rubenbala)**: in that port, the Linux version and the Vulkan renderer's groundwork,
  shorter input delay and frame timing.
- **[ran-j](https://github.com/ran-j)** and contributors: [PS2Recomp](https://github.com/ran-j/PS2Recomp), the PS2
  recompiler and runtime.

### Code from other builds

- **[willzmkv](https://github.com/willzmkv)** (dejot), [their build](https://github.com/willzmkv/gta-vcs-recomp):
  - *World*: the detailed city's distance and its fixes (Fort Baxter, the DIA_C3 freeze), streaming memory, parked cars
    and traffic at the Car distance.
  - *Graphics*: Direct3D 12, fog, exposure, hardware presets, the Direct3D 11 state cache and joined draws, compressed
    DDS packs and their cache.
  - *Game*: cutscene framing and the fade-in sky, the sniper scope's bars, Oswald subtitles and Kenney's prompts; the
    fixes to the taxi tip, sirens, radio name, car aim, BMX camera, mission titles, RC cars and the stick's dead zone.
  - *Mods*: the mod loader, game files from mods, PC car and weapon mods; the idea for cutscene characters (HD Hands).
  - *The rest*: downloads through curl, the menus' earlier look, this README's first layout.
- **[olaftnt](https://github.com/olaftnt)**: the GPS route and quick save (gothamor's PRs #183 and #184).
- **[SkipperSkipTR](https://github.com/SkipperSkipTR)**: the PC keyboard scheme (PR #78).
- **[ChrisM-Pek](https://github.com/ChrisM-Pek)**: free aim while driving, and the mouse wheel's weapons in a vehicle.
- **[PerikiyoXD](https://github.com/PerikiyoXD)**: skipping glow that adds nothing to the picture (PR #178).
- **[batinium](https://github.com/batinium)**: runtime speed-ups and a crash fix, from
  [gta-stories-recompiled](https://github.com/batinium/gta-stories-recompiled).
- **[NicoWayne95](https://github.com/NicoWayne95)**: from [LCS Recomp](https://github.com/NicoWayne95/lcs-ps2-recomp)
  v0.3.0 - vibration that stops, the mesh cache's eviction, more texture helper threads, a lock-free scheduler checkpoint,
  card backups off the game thread, texture uploads by reference, CLUT and upload reuse, shared vehicle meshes, native
  car paint and the inflate cache.
- **[aap](https://github.com/aap)**: [sharptrails](https://github.com/aap/sharptrails) (MIT), re-done for this game.
- **[ThirteenAG](https://github.com/ThirteenAG)** and the Project2DFX authors: the distant lights' table and rules, from
  [WidescreenFixesPack](https://github.com/ThirteenAG/WidescreenFixesPack) (MIT; downloaded by the build).

### Ideas and references (no code or images taken)

- **LSDCXX**'s Weapon Wheel for PC Vice City, and GTA V's: the weapon / radio wheel.
- **IV Longer Loading Screen** ([Nexus Mods](https://www.nexusmods.com/gta4/mods/1394)): the longer loading screen.
- **batinium**'s [gta-sa-ps2-recompiled](https://github.com/batinium/gta-sa-ps2-recompiled): the driver aiming with a
  passenger's drive-by.
- **zro**'s [Ignition](https://github.com/zro-zro-zro-zro/Ignition) and the Rockstar Games Launcher: the menus' and the
  launcher's look.
- **PCSX2**: the texture packs' file names and layout. **Sanny Builder Library**: the script commands' names.

### Art and libraries

- **Oswald** (SIL Open Font License), the subtitles' font; **[Kenney](https://kenney.nl)**'s Input Prompts (CC0), the
  button icons.
- [SDL3](https://github.com/libsdl-org/SDL), [Dear ImGui](https://github.com/ocornut/imgui),
  [FFmpeg](https://ffmpeg.org), [stb](https://github.com/nothings/stb), [bcdec](https://github.com/iOrange/bcdec),
  [xxHash](https://github.com/Cyan4973/xxHash), [sse2neon](https://github.com/DLTcollab/sse2neon),
  [volk](https://github.com/zeux/volk),
  [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator),
  [glslang](https://github.com/KhronosGroup/glslang), [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross),
  [parallel-gs](https://github.com/Arntzen-Software/parallel-gs), [fmt](https://github.com/fmtlib/fmt),
  [nlohmann/json](https://github.com/nlohmann/json), [toml11](https://github.com/ToruNiina/toml11),
  [ELFIO](https://github.com/serge1/ELFIO) and [rabbitizer](https://github.com/Decompollaborate/rabbitizer).

Licensed under the [GPL-3.0](LICENSE). Grand Theft Auto: Vice City Stories belongs to Rockstar Games and Take-Two
Interactive; this project is not affiliated with or endorsed by them.

**Is your work here without your name, or credited wrongly?** Open an
[issue](https://github.com/Minty1804/miami-stories-recompiled/issues) and it will be fixed.
