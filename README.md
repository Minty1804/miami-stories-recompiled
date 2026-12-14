# Miami Stories Recompiled

**Grand Theft Auto: Vice City Stories** as a native game for Windows and Linux, at 60 fps and beyond, in widescreen and
up to 8x the PS2's resolution. A fork of [gothamor/gta-vcs-recomp](https://github.com/gothamor/gta-vcs-recomp).

[All changes](docs/FORK.md) · [Controls](docs/CONTROLS.md) · [Mods](docs/MODS.md) ·
[Report a problem](https://github.com/Minty1804/miami-stories-recompiled/issues)

> [!IMPORTANT]
> No game files are included. You need your own **USA disc (SLUS-21590)** as an `.iso`.

## Features

**Draw distance**

The whole city can be seen much further away than on the PS2: its detailed buildings reach almost three times as far, and
so do the businesses you can own. Traffic, parked cars and people appear up to twice as far, and cars keep their full
detail for longer. The small things follow too: the shadows under cars, lights reflected on wet roads, the leaves and
litter on the ground, the airliners in the sky, and some 4,400 street lights glowing across the city at night.

**World**
- About twice as many different cars in traffic
- People and cars still there when you look away and back

**Gameplay**
- A weapon and radio wheel, as in GTA V
- Free aim from cars, motorcycles and the jet ski
- The PC games' keyboard and mouse controls, every key rebindable
- A GPS route along the roads, and quick save anywhere outside a mission

**Graphics**
- HD texture packs made for PCSX2
- Car reflections at the game's full resolution, instead of the PS2's 128x128
- Direct3D 12 on Windows, besides Direct3D 11; Vulkan on Linux

**Mods**
- A mod loader like the PC games', switched on and off while you play
- The story characters with their cutscene faces and hands

Some of these are off until you turn them on in the settings (**F2**).

## Installation

1. Download the [latest release](https://github.com/Minty1804/miami-stories-recompiled/releases/latest).
   - **Windows 10 / 11**: extract the `.zip` into a short local folder, such as `C:\Games\Miami`, and start
     `VCSLauncher.exe`.
   - **Linux**: make the `.AppImage` executable and start it.
2. Follow the launcher. It asks for your disc and prepares the game on your PC, which takes 15-60 minutes the first time.
3. Press **Play**.

New versions arrive through the launcher's **Updates**. Your saves are kept.

## Keys

| Key | |
|---|---|
| **F2** | Settings |
| **F5** | Trainer |
| **F6** | Free camera |
| **F8** | Screenshot |
| **Tab** (hold) | Weapon / radio wheel |

## Credits

- **[gothamor](https://github.com/gothamor)**: the native port this project is built on
- **[ran-j](https://github.com/ran-j)**: [PS2Recomp](https://github.com/ran-j/PS2Recomp), the recompiler underneath
- **[Ruben Bala](https://github.com/rubenbala)**: the Linux version and the Vulkan renderer
- **[willzmkv](https://github.com/willzmkv)**: the detailed city, Direct3D 12, the mod loader and the mod converters
- **[NicoWayne95](https://github.com/NicoWayne95)** and **[batinium](https://github.com/batinium)**: large parts of the
  performance work
- **[SkipperSkipTR](https://github.com/SkipperSkipTR)**: the PC control scheme
- **[olaftnt](https://github.com/olaftnt)**: the GPS route and quick save
- **[ChrisM-Pek](https://github.com/ChrisM-Pek)**: free aim while driving
- **[ThirteenAG](https://github.com/ThirteenAG)** and the Project2DFX authors: the distant street lights

Smaller contributions, art and libraries: [full credits](docs/FORK_IMPORTS.md#full-credits).

[GPL-3.0](LICENSE). Not affiliated with Rockstar Games or Take-Two Interactive, who own Grand Theft Auto: Vice City
Stories.
