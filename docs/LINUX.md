# Linux

The native Linux build: the same source, the same `python3 tools/build.py` pipeline, and the same game as on
Windows. It is built with the distro's own clang and libraries (a plain host build: no container or Flatpak), and it
draws with a Vulkan backend of the RHI (`src/rhi/vulkan`). Decisions: DECISIONS.md, 2026-10-30. The Steam Deck is
postponed (no work planned); nothing here blocks it.

## Building

```
python3 tools/build.py --check-deps                    # what is missing, and the command that installs it
python3 tools/build.py --recompile "<your disc>.iso"   # disc -> generated C++ -> build/vcs
python3 tools/build.py --quick                         # day-to-day rebuilds (no LTO)
python3 tools/run.py 0 play                            # play (window; build/run/play.log)
```

Needed (the `--check-deps` list, Debian / Ubuntu names):

| What | Packages |
|---|---|
| Compiler: clang 19+, lld, llvm (`llvm-profdata`, `llvm-symbolizer`) | `clang-20 lld-20 llvm-20` (Ubuntu 24.04 / Mint 22; newer from apt.llvm.org) |
| Build tools | `pkg-config git`; `cmake ninja-build` optional: without CMake 3.21+ / Ninja 1.10+ (Debian 11's 3.18, say) the build downloads Kitware's / Ninja's own x86-64 or aarch64 builds into `build/build-tools` (`toolchain.build_tools`) |
| Vulkan shaders (HLSL -> SPIR-V) | `glslang-tools` |
| Movies | `libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libswresample-dev` |
| SDL3, built from source: window (X11, Wayland), audio, gamepads | `libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libwayland-dev wayland-protocols libxkbcommon-dev libdecor-0-dev libpipewire-0.3-dev libpulse-dev libasound2-dev libudev-dev libdbus-1-dev` |
| Optional: Vulkan validation (`PS2X_RHI_DEBUG=1`) | `vulkan-validationlayers` |
| The launcher (`build.py --launcher`), on top of the above | `libvulkan-dev libfreetype-dev libfontconfig-dev` (X11, Wayland, xkbcommon, D-Bus: already listed) |

Fedora / Arch get the right package names from `--check-deps`. On Fedora the movie headers follow the FFmpeg that is
installed: `ffmpeg-free-devel` (Fedora's), or `ffmpeg-devel` when RPMFusion's `ffmpeg-libs` is there - Fedora's
`libavcodec-free` conflicts with it, and dnf then refused the whole install (issue 63; `toolchain._fedora_ffmpeg_devel`).
The check looks for the headers (`pkg-config`), so an FFmpeg installed without its `-devel` package still counts as
missing. A Vulkan 1.3 driver is needed to play (Mesa's RADV /
ANV, NVIDIA's driver): `vulkaninfo --summary` shows it. The Vulkan headers, volk (the loader) and VMA come with the
build (FetchContent), so no Vulkan SDK is needed.

- **The compiler is clang only** (`tools/toolchain.py` takes the newest LLVM 19+ from `/usr/lib/llvm-<N>/bin` or
  PATH). It is the same compiler as on Windows (llvm-mingw's clang, or clang-cl), so the generated code and its numerics are the same; and
  `PS2_GUEST_CC` needs its `preserve_none`. GCC is not supported.
- **The flags match clang-cl's** (`ps2xRuntime/cmake/ReleaseMode.cmake`): `-march=x86-64-v3` (= `/arch:AVX2`; for an
  older CPU `-march=sandybridge` = `/arch:AVX`, or x86-64-v2 - `PS2X_CPU`, picked from `/proc/cpuinfo`),
  `-ffp-contract=off` (the PS2 rounds a multiply-add twice: DECISIONS.md 2026-10-22), `-fno-math-errno`,
  **`-fno-strict-aliasing`** (clang-cl's default; the runtime and generated code read guest memory through casts), no
  stack protector or CET (Ubuntu turns them on).
- **Memory**: a unity batch of generated code takes up to ~2 GB to compile. CMake allows one compile job, and one
  ThinLTO job at the link, per 2 GB of RAM (at most one per core): `VCS_COMPILE_JOBS` and `PS2X_LTO_JOBS` in the CMake
  cache override this.
- The game is `build/vcs` and its settings are `build/vcs.ini`. Saves and caches go to `$XDG_DATA_HOME/VCSRecomp`
  (`~/.local/share/VCSRecomp`); `VCS_DATA_DIR` works as on Windows.

## The launcher

Players get it as an AppImage with every release (`Miami-Stories-Recompiled-<v>-x86_64.AppImage`, glibc 2.35+: Ubuntu 22.04,
Debian 12 and newer; docs/LAUNCHER.md "The Linux release"); it puts the release's files in
`~/.local/share/VCSRecomp/install` and builds the game there. On Debian / Ubuntu releases whose clang is older than 19
the package step adds LLVM's repository (apt.llvm.org) first (`tools/linux_packages.py`).

`python3 tools/build.py --launcher` builds `VCSLauncher` (repository root): the same launcher as on Windows - setup,
build, play - native on X11 and Wayland, drawing with Vulkan and FreeType (docs/LAUNCHER.md "Linux"). Its build tools
step installs missing packages through `pkexec` (`python3 tools/build.py --install-deps`, the desktop's password
prompt) or opens a terminal with the command. `VCS_LAUNCHER_VIDEO=x11|wayland`, `VCS_LAUNCHER_VK_DEBUG=1` and
`VCS_LAUNCHER_VK_DEVICE=<name>` are its switches.

## Running

- The renderer is Vulkan (`[present] Vulkan on <GPU>` in the log). `VCS_RHI=null` draws nothing: the null backend,
  for checking the CPU side on its own.
- **Which graphics card**: Graphics > **Graphics card** lists the cards by name, a dedicated card before an integrated
  one ("(integrated)" after its name), the first the default (since 2026-11-12, DECISIONS.md; `VCS_GPU=<id>` for one
  run). The log's `[rhi] graphics cards, fastest first:` line has the same list, each card with its id and, when it
  cannot be used, what it lacks; after "not in the list:" the devices the menu leaves out (software renderers, Vulkan
  older than 1.3); after "using" the one taken. On the laptop: `Intel(R) HD Graphics 520 (SKL GT2) (integrated)
  [364574466]; not in the list: llvmpipe (LLVM 20.1.2, 256 bits) (software); using Intel(R) HD Graphics 520 (SKL
  GT2)`. `VCS_VK_DEVICE=<number | part of the name>` picks one whatever the setting says ("(VCS_VK_DEVICE)" after the
  name). Mesa's software renderer (llvmpipe) is only taken when nothing else can be used, and the log then says so
  (`[rhi] Vulkan: drawing with the software renderer`): a few frames a second.
- **Hidden test runs** (`PS2X_HIDDEN=1`, everything in `tools/` uses it) make no swapchain at all: the back buffer is
  a texture. Presenting to a hidden window can block forever under Wayland (FIFO waits for a frame callback that never
  comes), and screenshots come from off-screen captures anyway.
- SDL picks Wayland when it runs, X11 otherwise. `SDL_VIDEO_DRIVER=x11` / `wayland` chooses for one run.
- The control channel (`tools/gamectl.py`, the rig) is the same TCP port. The rig copies cards with `shutil` (Linux
  keeps no settable creation time; the card's `.ps2x-order` file holds its directory order) and stops a hung game
  through its process group.

## Debugging

- **Crashes**: SIGSEGV / SIGBUS / SIGILL / SIGFPE print `[crash]` lines with each frame as `module+offset (symbol)`,
  and an `llvm-symbolizer -e <module> <offsets>` line that gives files and lines (`src/debug/crash.cpp`; the exe is
  linked `-rdynamic`, and the runtime and our code carry line tables). The process then dies of the signal itself, so
  the exit status and core dumps stay as they would be. For anything harder: `gdb --args build/vcs <iso>`
  (`tools/minidbg.py` is Windows only).
- **Profiler**: `VCS_PROFILE=5` works as on Windows (`src/debug/profiler.cpp`: one SIGPROF per sample instead of
  SuspendThread), including `VCS_PROFILE_THREAD`, `VCS_PROFILE_SPIKES` and `VCS_PROFILE_GUEST_FILE`.
  `VCS_PROFILE_CALLERS` and `VCS_PROFILE_LINES` are Windows only: `perf record -g build/vcs <iso>` covers them.
- **Vulkan**: `PS2X_RHI_DEBUG=1` turns on the Khronos validation layer and prints its messages as `[rhi] vulkan`.
  `VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true` adds the synchronization checks. `PS2X_RHI_STATS=1` prints draws,
  descriptor writes, passes, suspended passes, barriers, upload volume and the CPU's waits (fence, acquire, submit,
  present) per frame every 5 s. `PS2X_GPU_TIMING=1` gives GPU time per marker as on D3D11 (gs_hw breaks the pass at
  every draw for it); `PS2X_RHI_GPU_TIME=1` times the passes as they are and the whole frame.
- **A locked desktop** (the greeter on another VT; found 2026-11-10): logind takes the card's device nodes
  (`/dev/dri/*`, an ACL for the active session's user) away, so Vulkan finds only llvmpipe (`vulkaninfo --summary`:
  "Unable to open device /dev/dri/renderD128: Permission denied") and the game draws on the processor at ~6 fps; and
  the window manager maps no window, so a shown window waits in `SDL_ShowWindow` for ever (the log ends at
  `[platform] full screen`). Neither is the game's: test with the desktop unlocked. What still works behind the lock,
  from a shell without `DISPLAY`: `DISPLAY=:0 XAUTHORITY=~/.Xauthority VCS_RHI=null` and hidden runs (the tools'
  default) - the game at full speed without a picture, which is enough for every check that reads the game's memory
  or the log (`controls_check.py` then fails its "screenshot key": the PNG is black).
- **Benchmarks**: run without the control channel (`PS2X_PERF_LOG` gives the [perf] lines): the control channel turns
  on the brightness probe, a full GPU wait every frame (PERFORMANCE.md 16).

## Differences from Windows, and why

| Area | Windows | Linux | Why |
|---|---|---|---|
| Renderer | D3D11 (reference) | Vulkan | D3D11 is Windows only. The Vulkan backend builds on Windows too (`-DVCS_RHI_VULKAN=ON`, then Graphics > Graphics API), to compare it with D3D11 on the same PC |
| Shaders | D3DCompile (Windows' d3dcompiler_47.dll) -> DXBC (`tools/hlsl_dxbc.py`; fxc's bytes) | glslang -> SPIR-V (`tools/hlsl_spirv.py`) | One HLSL source. glslang ignores `[[vk::index(1)]]`, so the script moves the second output to Location 0 Index 1 itself. `VCS_SPIRV` adds a point size, which Vulkan needs for points |
| Dear ImGui | `imgui_impl_dx11` | `render/ui_renderer.cpp` (through the RHI) | One pipeline for every target format (the swapchain's BGRA, the RGBA captures) |
| Write watch (`ps2_write_watch.cpp`) | `GetWriteWatch` (dirty bits: free writes) | userfaultfd async write-protect + `PAGEMAP_SCAN`, **opt-in** (`PS2X_WRITE_WATCH=1`) | Correct (0 wrong skips), but each first write to a page after a fold is a page fault on the game thread: no net gain measured (PERFORMANCE.md 20) |
| Card creation time | `GetFileAttributesExW` | `statx` birth time (mtime without one) | Only the order of new entries; `.ps2x-order` is the source of truth |

## State

Checked on an i5 Skylake laptop (Intel HD 520, Mint 22.3, X11), last on 2026-11-14: the recompile works (10,387 files),
the VU0 and native-draw checks are as exact as on Windows, Vulkan's validation is clean, 60 fps holds at a 60 cap
(PERFORMANCE.md 16, 25 - 27), `controls_check.py`, `saves.py`, `shakedown.py` and the launcher's self-test pass. Releases
carry an AppImage, built by CI.

Open:

- `generated/` compared with a Windows recompile (names and contents, line ends aside).
- The game's window has no icon of its own (`SDL_SetWindowIcon`; DECISIONS.md 2026-11-10).
- **Everything since 2026-11-14** was made and played on Windows only: a build and a drive here.
- The picture against D3D11 (`scenes.py compare` of a Windows D3D11 capture with Vulkan's).
- The facing rule and the whole-unit depth per pixel (game-internals.md 6v / 6w), right by construction: the bridge sign
  from (-870, -926) at pitch -4 clean, with blue patches under `PS2X_HW_FACING_BIAS=0`; the awning building's windows
  (-1125, -738) whole, bitten under `PS2X_HW_PIXEL_Z=0`.
- The rest of the rig: regress, tour, trainer, finale, soundcheck, soak, the frame-rate audit, `memcheck.py`'s full run.
- A ThinLTO build; a PC with two graphics cards; GNOME and KDE by hand.
- `bench.py`: the scheduler's guest-thread switches (C++ throws) against Windows.
