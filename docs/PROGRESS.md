# Status

Where the port stands, what is open, and what nobody has checked yet. How each part works is in
[game-internals.md](game-internals.md) and [NATIVE_RENDERER.md](NATIVE_RENDERER.md), why in
[DECISIONS.md](DECISIONS.md), what the player gets in [FORK.md](FORK.md), the numbers in
[PERFORMANCE.md](PERFORMANCE.md), the debug switches in [SWITCHES.md](SWITCHES.md). The day-by-day history this file
used to hold is in git up to commit 0a0b153.

## What works

| Area | State |
|---|---|
| **The game** | Playable from start to credits; all 95 missions start and run (`tools/missions.py`), Last Stand's end and the credits checked (`tools/finale_check.py`) |
| **World, people, vehicles, HUD, menus, effects** | Drawn natively: in a normal frame no emulated GS draw, VU1 program or IOP code runs. The emulated path stays as the reference (`PS2X_HLE=0` and the switches) |
| **Renderers** | D3D11 (Windows' default), D3D12, Vulkan (Linux), Metal (macOS) |
| **Timing** | Frame-rate independent, 30 to 240 fps; the PS2's own pacing only for tests (`VCS_TIMING=0`) |
| **Picture** | 4:3 to 32:9 (Hor+), 1x - 8x or the window's resolution, MSAA, anisotropic filtering, texture packs (PCSX2's format) |
| **Sound and movies** | Native (Rockstar's sound code on our libsd / SPU2; FFmpeg for the movies) |
| **Saves** | The game's own memory card, backed up before every change; quick save |
| **Controls** | Keyboard / mouse by action and situation, gamepad, free aim, weapon / radio wheel, button prompts |
| **Mods** | `modloader/`: textures, the game's files, PC cars and weapons, cutscene characters ([MODS.md](MODS.md)) |
| **Platforms** | Windows (release), Linux (release, [LINUX.md](LINUX.md)), macOS on Apple Silicon (from source only, [MACOS.md](MACOS.md)) |

## Open bugs

- **(-925, 1175) falls through the world** when the world tour reaches it after the points before it, in every
  configuration; a fresh teleport there from Fort Baxter lands (z 14.5). Collision streaming order / timing at that spot
  needs a look.
- **`tools/pc_scheme_check.py`: 6 checks fail** (found 2026-11-23, the same on the build before; not investigated). Both
  runs started from the `user` card copy, with the test's own settings:
  1. *In an aircraft: on-foot and car-only keys do nothing* - Shift gives Cross (0x4000) in the Maverick. Shift is
     Sprint on foot (Cross) and the horn in a car (L3); no Aircraft action has it, so it should give nothing. W / S
     etc. gave the Aircraft buttons in the same run, so the situation was the aircraft's.
  2. *Gamepad in an aircraft: still in it* - after the gamepad's buttons (X, B, RB, LB, LT, RT, RS, Back, A) Vic is in
     ped state 0x3A, not 0x37 (driving): out of, or leaving, the helicopter, though Y (Triangle) was not pressed.
  3. *Gamepad in an aircraft: the left stick's click given to Climb is Cross* - `pad.pc_air_up 6` set, LS still gives
     L3 (0x0002), not Cross.
  4. *Gamepad in a car: A does nothing (Accelerate moved to RT)* - A still gives Cross after `pad.pc_accelerate 21`
     (the setting replied 21 on foot).
  5. *Gamepad in a car: RT given to Accelerate is Cross (and still Look right)* - RT gives only R2 (0x0200).
  6. *Escape and P open the pause menu* - `menustate` says `open=0` 1.5 s after each key was held.

  3 to 5 look like one fault: a gamepad action rebound by the `setting` command does not reach the pad read in a
  vehicle (on foot the defaults are all the check sees). 2 may follow from 1 / the button map in the aircraft. The
  first things to look at: whether `rebuild()` runs for `pad.*` set through the control channel, the `alias` of the
  split rows (pc_air_up takes pc_accelerate's), and the gamepad by action in readPad; for 6, the pause through
  injected keys in a hidden run (`press escape` works later in the same check) and the card the run started from.
- **Fire, explosions and flames invisible on AMD GPUs** (gothamor issue 4: RX 6600, a laptop's Radeon iGPU): likely
  fixed 2026-11-04 (no depth written from the pixel shader; DECISIONS.md, game-internals.md 6l), never confirmed by the
  reporters.
- **The ship's mast tops** are still broken lines from afar; the cables are whole (game-internals.md 6ac).

## Left at high frame rates

- A running player slips off a parked car's bumper after ~3 s at 30 fps and stays behind it at 60 / 144, so he can push
  it on for good (at the 30 fps speed): the ped's side of the contact (game-internals.md 4 "A ped pushing a vehicle").
- A bike stops in 1.63 s at 30 fps and 1.12 s at 240: at 30 it pitches further and its rear wheel can lift - the
  integration's step, not a per-frame term.
- The sprint is 11 % slower at 240 fps; falls and jumps differ by 6 - 9 % between rates (integration, not a bug).
- `max(step, 0.5)` in CPed::ProcessControl (people in water) is not patched; vehicles, bikes and boats are.
- The rocket's trail (AddParticlesAlongLine) adds at least one particle a frame; four blinking readers outside the 2D
  pass count frames; some missions' object / camera / text animations too (looks only, game-internals.md 11f).
- Why Purple Haze's truck hits the thug only at shorter steps is not known (the mission is fixed another way;
  game-internals.md 13).

## Not done

- Free aim: the shotguns fire through another path than the other guns (right at range, a little off up close); the
  flame-thrower was never checked. No aim assist on the gamepad.
- Button prompts: no Nintendo set (a Nintendo pad shows Xbox glyphs); the pause menu's Controls page keeps its picture of
  the PS2 controller.
- Render targets patched by an upload instead of dropped (`PS2X_HW_PATCH_TARGETS=1`, unfinished: the bloom buffers);
  rigid / skinned models crossing the clip planes use GPU clipping (no wrong picture seen).
- What the vehicle's +0x278 is: damage takes from +0x27C, but the trainer's invincibility / repair and the F3 panel use
  +0x278 (game-internals.md 4).
- Speed: PERFORMANCE.md "Next". From other forks: FORK_IMPORTS.md "Open or skipped" and "Later".

## Not checked

- Setting up on a PC with nothing installed, `rip_disc.py` with a real DVD drive, a code-signed launcher.
- Linux and macOS: the "Open" lists of [LINUX.md](LINUX.md) and [MACOS.md](MACOS.md). The changes made since
  2026-11-14 were built and played on Windows only.
- Mods: the PC car and weapon converters against a real mod's files (`carmod_check`, `carmod_verify`, `weaponmod_check`,
  `rwconv_check` need one; the converters' self-tests pass - MODS.md).
- For the player to see: no smoke trail behind a thrown grenade with *Disable thrown weapon trails* on; splashes on far
  cars in the rain.

## Keeping it working

`tools/quickcheck.py` lists the checks a change needs from the files it touched; `tools/regress.py` compares with
`build/regress/baseline`; `tools/docs_check.py` compares the documents with the code. The world tour's usual result
(`--every 9 --limit 18`) is 15 ok, 2 relocated, 1 falling - (-925, 1175) above.
