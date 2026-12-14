# Switches

Environment variables and commands for comparing, testing and looking into the running game. Not for players: what
they change is in the F2 menu ([FORK.md](FORK.md)). Set one before starting `vcs.exe` (`tools/rig.py start ... ENV=VAL`,
`tools/run.py` pass the environment on). Names starting with `PS2X_` belong to the runtime (`third_party/PS2Recomp`),
`VCS_` to the game's code. `tools/docs_check.py` compares this list with the code.

## Settings for one run

A setting of the F2 menu fixed for the run (the menu shows it read-only) or an always-on change switched off.

| Switch | Effect |
|---|---|
| `VCS_AIM_CIRCLE=0\|1\|2` | Game > Combat > Aiming circle (Original / Small / Spread) for one run |
| `VCS_QUICKSAVE=0\|1\|2`, `VCS_QUICKSAVE_HOOKS=0` | Game > Map and saving > Quick save for one run (Off / the key / the key + the menu after a mission); no hook at all (game-internals.md 12f; `quicksave` command, `tools/quicksave_check.py`) |
| `VCS_FOG_DISTANCE=10..175`, `VCS_FOG_START=0..300`, `VCS_FOG_HOOK=0`, `VCS_TRACE_FOG=1` | Graphics > Fog for one run (percent of the game's fog end / start; above 100 the fog curve, `gsHwSetFogCurve`); the game's fog-range setter left alone; log the ranges the game asks for every 5 s (willzmkv's; game-internals.md 6r; `fogstate` command, `tools/fog_check.py`) |
| `VCS_SMOOTH_GRADIENTS=0` | The PS2's banded sky for one run, without the smooth gradients (always on, no setting since 2026-11-23: untextured Gouraud draws - the sky - rounded through an ordered dither) (game-internals.md 6g; `gsHwSetGradientDither`) |
| `VCS_SHARP_TRAILS=0\|1` | Graphics > Image quality > Sharp trails for one run: the trails / colour pass at the frame's resolution without its smearing blend (after aap's sharptrails; game-internals.md 6g; `gsHwSetSharpTrails`) |
| `VCS_EXPOSURE=50..200` | Graphics > Image quality > Exposure for one run (percent; 100 the original): the game's picture before the HUD, in linear light, white kept (game-internals.md 6s; `gsHwSetExposure`) |
| `VCS_RADAR_RANGE=100..300`, `VCS_RADAR_ZOOM_OUT=150..600`, `VCS_RADAR_ZOOM_SECONDS=1..20`, `VCS_RADAR_HOOKS=0`, `VCS_RADAR_TILES=0` | Game > Map and saving > Radar range / zoom-out for one run; no radar hook at all; the map at the game's 2x2 tiles only (game-internals.md 12h; `radar` command, `radar out` = the key) |
| `VCS_GPS=0\|1\|2`, `VCS_GPS_HOOKS=0` | Game > Map and saving > GPS route (Off / In a vehicle / Always) for one run; no GPS hook at all (game-internals.md 12e; `gps` command) |
| `VCS_AIM_SPEED=1\|2\|3` | Game > Combat > Aim speed (Fast / Faster) for one run; 1 the game's own (no choice in the menu since 2026-12-09) |
| `VCS_KEEP_AIM=0` | keep aiming when hit off for one run (always on, no setting since 2026-12-09); `aimstate`'s keepaim= counts the attack animations set running again - game-internals.md 12c "Hit while aiming" |
| `VCS_VSYNC=0\|1\|2` | Vertical sync for one run: off, on, off with tearing allowed |
| `VCS_REFLECTIONS=0\|1\|2` | Car reflections for one run: Original, Smooth, Auto (Smooth above 1x; always used otherwise, no setting) - game-internals.md 6g |
| `VCS_PERF_OVERLAY=0\|1` | the perf overlay setting for one run |
| `VCS_LOADING_HOLD=<s>` | Game > Start-up > Loading screen: extra seconds for one run (0, 3, 5, 10, 15, 30, 60); `loadinghold` on the control channel: seconds, holding, holds, skips, the last hold's ms, artworks changed, themes played, pictures held, held now |
| `VCS_NO_PLANE_TRAILS=0\|1` | World > Details > Disable plane trails for one run (CPlaneTrail::Render skipped when 1; the setting was `enhance.plane_trails`, inverted, until 2026-12-10 - an old vcs.ini value is taken inverted) - game-internals.md 6k |
| `VCS_WATER=0\|1`, `VCS_WATER_SHADE=0.70`, `VCS_WATER_ALPHA=240` | World > Details > Water for one run (1 Deep); the colour's factor and the least alpha for tuning; `worlddetail`: water=<setting>/<frames changed> - game-internals.md 6ab |
| `VCS_NO_THROWN_TRAILS=0\|1` | World > Details > Disable thrown weapon trails for one run (1: no streaks); `worlddetail` on the control channel: thrown, thrownskipped (streaks not registered) - game-internals.md 4 |
| `VCS_REFLECTIONS_HD=0` | detailed car reflections off for one run (always on, no setting since 2026-12-09; gsHwSetTargetFullRead) - game-internals.md 6g |
| `VCS_WEAPON_SWITCH=0\|1` | Game > Weapon wheel > Weapon and radio switching for one run (0 Original: no wheel, the game's keys; 1 Wheel, the default) - game-internals.md 12k |
| `VCS_WHEEL_SLOW=0\|1` | Game > Weapon wheel > Wheel slows the game for one run; `wheel` on the control channel: open, mode, selected, current, opened, picks - game-internals.md 12k |
| `VCS_HUD=0/2/1` | HUD in widescreen: keep 4:3 in the middle / screen edges / stretch (the menu's Display > HUD) |
| `VCS_ROUND_FAR=0` | the round far limit off for one run (always on, no setting since 2026-12-09): the game's flat far plane and fog by depth (game-internals.md 6z) |
| `VCS_CUTSCENE_FRAMING=1/0` | cutscenes in the PS2's framing (the 4:3 width, Vert-, no bars) / the Hor+ view, for one run (Display > Cutscene framing) |
| `VCS_CUTSCENE_BARS=0/1` | the cutscene letterbox off / on for one run (Display > Cutscene black bars; always on at 4:3) |
| `VCS_PROMPTS=0..4` | Game > Button prompts for this run: 0 Original, 1 Automatic, 2 PlayStation, 3 Xbox, 4 Keyboard & mouse (the menu shows it read-only) |
| `VCS_SUBTITLE_FONT=0\|1` | Game > Subtitles: 0 the game's letters, 1 Oswald (and `VCS_SUBTITLE_SIZE`, `VCS_SUBTITLE_OUTLINE`, `VCS_SUBTITLE_SHADOW`, `VCS_SUBTITLE_BACKGROUND`, `VCS_SUBTITLE_COLOUR` for its options) |
| `VCS_TRAFFIC=100..300`, `VCS_PEDS=100..300`, `VCS_DRAW_DISTANCE=100..300` | World for this run (percent; the menu shows them read-only) |
| `VCS_DRIVEBY_AIM=0\|1` | Game > Combat > Drive-by aiming for this run: 0 Original (look left / right), 1 Manual (the right mouse button, with free aim) |
| `VCS_DRIVEBY_RATE=0\|1` | Game > Combat > Drive-by fire rate for this run: 0 as on the PS2, 1 the gun's own rate (the menu shows it read-only) |
| `VCS_PED_DISTANCE=100..200` | World > Draw distance > Pedestrian distance for this run (percent of the game's spawn / removal distances; game-internals.md 12d) |
| `VCS_CAR_DISTANCE=100..200` | World > Draw distance > Car distance for this run (percent of GenerationDistMultiplier while the car spawner and RemoveDistantCars run; game-internals.md 12d) |
| `VCS_NO_PED_SHADOWS=0\|1` | World > Details > Disable character shadows for this run (1: no `shad_ped` shadow is stored; game-internals.md 12d) |
| `VCS_VEHICLE_SHADOW_DISTANCE=100..500` | World > Details > Vehicle shadow distance for this run (% of the game's 18 m; game-internals.md 12d) |
| `VCS_KEEP_PEDS_OUT_OF_VIEW=0`, `VCS_KEEP_CARS_OUT_OF_VIEW=0` | people / cars out of view removed as in the game for one run (both kept, no setting since 2026-12-09; the control channel's `outofview P C` switches them live; kept: CEntity::IsVisible answers yes to the two removals; game-internals.md 12d) |
| `VCS_WANTED_TRAFFIC=0\|1` | World > Traffic and people > Traffic while wanted for this run (the car cap grows by NumLawEnforcerCars; game-internals.md 12d) |
| `VCS_INTERIOR_FAR_VIEW=0` | the original game's 1000 m far plane indoors for this run (the far view from interiors is always on since 2026-11-20; game-internals.md 6o) |
| `VCS_HEADSHOTS_KILL=0\|1` | Game > Combat > Headshots always kill for this run (game-internals.md 12c) |
| `VCS_SOLID_FAR_PALMS=0` | solid far palms off for one run (always on, no setting since 2026-12-09): the far vegetation's distance fade back (on: off, native draw only; game-internals.md 7b) |
| `VCS_EFFECTS_DISTANCE=0\|1` | World > Draw distance > Effects distance for this run (0 Original, 1 Far; game-internals.md 12n) |
| `VCS_TRAFFIC_MODELS=0` | the game's 12 vehicle models at most, for one run (game-internals.md 12m); `trafficmodels` on the control channel |
| `VCS_AIRLINERS=3\|6\|9` | World > Airliners for this run (game-internals.md 12p) |
| `VCS_RAIN_MOVING_CARS=0` | rain splashes on cars below 20 km/h only, as in the game, for one run (src/game/vcs_rain_splash.cpp; on: at any speed, moving with the car) |
| `VCS_DISTANT_LIGHTS=0\|1` | World > Details > Distant lights for this run (Project2DFX's far street lights at night; game-internals.md 7c) |
| `VCS_STREAMING_MB=0\|12\|20\|30` | World > Memory > Streaming memory for this run (0: the PS2's 5.4 MB in the main heap; above: the streaming heap at 0x2000000 with that size, CStreaming's cap of 51 lifted; game-internals.md 9d) |
| `VCS_HD_RADIUS=0..3` | World > Draw distance > Detailed city distance for this run (0 Original, 1 ~450 m, 2 ~580 m, 3 ~720 m; read at boot for the packet heap, live otherwise; game-internals.md 6t) |
| `VCS_QUICK_FIRST_SHOT=0` | The instant first shot off for this run (always on otherwise since 2026-11-17, no menu option: the Mac 10's and Micro SMG's attack started at the loop start; game-internals.md 12c) |

## Build tools and test runs

| Switch | Effect |
|---|---|
| `VCS_CPU=AVX2\|AVX\|SSE4` | build tools: the CPU the build is for (default: this PC's, `toolchain.cpu_level`); an older one's build runs here (tests) |
| `VCS_TOOLCHAIN=mingw\|msvc` | build tools, Windows: llvm-mingw (default; no Visual Studio) or Visual Studio's clang-cl; switching sets the build tree up again (everything rebuilt) |
| `VCS_LLVM_MINGW=<folder>` | build tools, Windows: an llvm-mingw to use instead of the one in `build/build-tools` (clang 19+) |
| `-DVCS_DXBC_CHECK_FXC=<fxc.exe>` | CMake: every D3D11 shader from `tools/hlsl_dxbc.py` also compiled by that fxc, the build failing on any byte that differs |
| `VCS_DEFAULT_CONTROLS=1` | a test run (hidden, or `VCS_KEEP_SETTINGS=1`) with every key binding and the gamepad's action buttons at their defaults, whatever the player's vcs.ini says; `toolchain.test_window` sets it (the checks press the default keys; 2026-11-19) |
| `PS2X_RECOMP_FULL_PC=1`, `PS2X_RECOMP_NO_RESTRICT=1` | when running the recompiler: a `ctx->pc` store before every load / store and branch as before; generated functions without `__restrict ctx` |
| `VCS_EXE=path` | tools/run.py (and the rig, bench, scenes on top of it) run that build |
| `VCS_SELFTEST=1` | recompiled libgcc helpers vs native; RenderWare's clip flags (`VCLIPw`) on known vertices; the MMI macros for PADDUH, PSUBUH, PABSW / H and PSxxVW against a scalar model (GitHub issue 80) |
| `VCS_DATA_DIR=dir` | save / cache folder instead of %LOCALAPPDATA%/VCSRecomp (Linux: $XDG_DATA_HOME/VCSRecomp) |
| `VCS_AUTO_PRESET=0\|1` | a first start's graphics preset for this PC (Display > Presets): 0 never; 1 in a test run too (the check; vcs.ini is not written there) |
| `PS2X_HIDDEN_WINDOW=WxH` | a hidden test run's window at that size instead of 640x448 (a player's window: the screenshot key at 2560x1440) |
| `PS2X_CONTROL=1`, `PS2X_CONTROL_PORT=<n>` | the control channel (tools/gamectl.py, the rig) and its port (47615); `run.py --control` sets the first |
| `PS2X_HIDDEN=1`, `PS2X_INPUT=injected` | no window; physical keyboard / mouse / pad ignored, only the control channel's input (what hidden test runs use) |
| `VCS_BUILD_DIR=<dir>` | the build folder for the tools and the launcher, instead of `.vcs-build-dir` / `build/` (tools/build_dir.py) |
| `VCS_SELFTEST_XTX=<file>`, `VCS_SELFTEST_NO_GPU=1` | a loading screen's .XTX for the swizzle test; the launcher's self-test reports a missing renderer instead of failing (CI) |
| `VCS_LAUNCHER_SCALE`, `VCS_LAUNCHER_VIDEO=x11\|wayland`, `VCS_LAUNCHER_VK_DEVICE`, `VCS_LAUNCHER_VK_DEBUG=1`, `VCS_LAUNCHER_NO_DIALOGS=1`, `VCS_INSTALL_DIR`, `VCS_BRAND_FONT` | the launcher: its scale, window system, Vulkan device and validation; no dialogs (macOS); where an AppImage / app puts the game's files; the title font's file (docs/LAUNCHER.md) |

## Native draws (HLE, RSL, VU)

The emulated path is the reference (NATIVE_RENDERER.md): `=0` goes back to it, `_VERIFY` runs both and compares.

| Switch | Effect |
|---|---|
| `VCS_SKIN_VERIFY=1` | native ped skinning (SSE) checked against the scalar reference, a line every 16k packets |
| `PS2X_HLE_CLIPPED=1` | draw world packets that cross the clip planes with GPU clipping (wrong in places, game-internals.md 6h) |
| `PS2X_HLE_CLIPPER=0` | clipped world packets on the VU1 instead of the C++ clipper |
| `PS2X_HLE_ENV=0` | the environment-map pass (stage table 0x13) on the VU1 |
| `PS2X_HLE_ENV_PASS1=native` | the env packets' pass 1 drawn natively as before 2026-11-06 (stripes on car paint: its depth is not pass 2's) |
| `PS2X_HLE_ENV_NATIVE=0`, `PS2X_HLE_ENV_VERIFY=1` | the env packets' two passes as the VU-exact kicks, as from 2026-11-06 to 2026-11-27 (default: both native through vs_lit, game-internals.md 6d); verify: the shader's ST worked out on the CPU against the kick's |
| `VCS_HLE_FAST_HASH=0` | the rigid lit mesh key as the serial FNV chain, as before 2026-11-27 (default XXH3) |
| `VCS_HLE_MESH_SHARE=0`, `VCS_HLE_MESH_SHARE_MB=<n>`, `VCS_HLE_MESH_SHARE_VERIFY=1`, `VCS_HLE_MESH_LOG=1` | a rigid lit draw's vertices built and copied through the ring every draw, as before 2026-11-27; the shared meshes' bound (default 128, two generations); verify: every hit built anyway and compared; counts every 10 s |
| `VCS_HLE_FNV_MEMO=0` | the resident-code checks hash VU code byte by byte every time (default: remembered by XXH3 of the bytes) |
| `VCS_HLE_FAST_CLIP=0`, `VCS_HLE_FAST_CLIP_VERIFY=1` | the clip test transforms every vertex (default: a box inside the view and guard band needs none); verify: the exact test as well |
| `PS2X_HLE_REDRAW=0` | 0x02c0's re-draws / shine passes and the float-image prelit packets on the VU1 |
| `PS2X_HW_PATH2_PACKED=0` | PATH2 draw packets (Im2D, effect strips) through the GS front end vertex by vertex instead of recorded whole |
| `VCS_RSL_ITEMS=0`, `VCS_RSL_ITEMS_VERIFY=1` | world / model draws as packets (no draw items); items built but the original writes the packets, compared with what each item stands for, and each block the walker copies with what an item would copy (NATIVE_RENDERER.md step 4c) |
| `VCS_RSL_PLUGINS=0`, `VCS_RSL_PLUGIN_LOG=1` | the native flush leaves flushes with plug-in callbacks to the original (as before step 5f); log which callbacks the flushes left to the original would call |
| `PS2X_HW_PATH2_CONTINUED=0`, `PS2X_HW_PATH2_LEAD=0`, `PS2X_HW_PATH2_LINES=0` | A+D runs without their own PRIM / A+D packets with state writes before PRIM / Im2D lines through the GS front end (as before 2026-10-26) |
| `PS2X_HLE_IMAGE2=0`, `PS2X_HLE_DUMP_CODE=1` | MAR_A1's second 0x0030 code image on the VU1 (as before 2026-10-26); write the VU1 code memory the first times the world-image check passes / fails (cwd) |
| `VCS_RSL_RAW=0` | recordings refuse blocks with BASE / OFFSET / ITOP / MPG as before step 5e (instead of replaying them through the VIF interpreter) |
| `VCS_RSL_GAPS=0`, `VCS_RSL_RUNS=0`, `VCS_RSL_GAP_LOG=1`, `VCS_RSL_GAP_FNS=,<hex>,` | no gap captures; regions stop at their first kept tag (both as before step 5h); log frame 400's gaps; gaps only at the listed hook points (debug bisection, 0 = the kick) |
| `VCS_RSL_DRAW_CAPTURE=0`, `VCS_RSL_CAPTURE_CALLS=0`, `VCS_RSL_KEPT_LOG=1` | draws left to the original keep their packets; other CALLs end a captured region (both as before step 5f's end); log where each captured region not taken whole stops |
| `VCS_RSL_IM2D=0` | no captured emitters: Im2D (`FUN_002FB690`) and the effect / immediate-geometry writers keep their packets in the chain (NATIVE_RENDERER.md steps 5c, 5d); `VCS_RSL_CAPTURE_MASK=<bits>`: which of them are captured (a bit per entry of `kCaptured` in `src/game/vcs_rsl_world.cpp`, default all) |
| `VCS_RSL_UPLOADS=0` | texture uploads (`FUN_003298D8`'s two REFs) as REFs in the chain instead of reference ops (NATIVE_RENDERER.md step 5b) |
| `VCS_RSL_OPS=0` | the state setters (GS queue senders, texture matrix, `FUN_001CEF18`, `FUN_002F9CE8`, all-CNT flushes) write their packets instead of item ops (NATIVE_RENDERER.md step 5a) |
| `VCS_RSL_RECORDINGS_MB=<n>` | the memory the RSL recordings may hold before the least recently used are dropped (256; 0: no limit, as before 2026-11-10 - GitHub issue 115). `VCS_RSL_WORLD_LOG`'s `memory:` line has what they hold, what was dropped and the game thread's map sizes |
| `VCS_RSL_RASTERS=0` | textures not named by raster (no upload REFs recorded) |
| `VCS_RSL_WORLD=0`, `VCS_RSL_MODELS=0`, `VCS_RSL_WORLD_VERIFY=1`, `VCS_RSL_WORLD_LOG=1` | world blocks / model (and other CALLed) packets through the packet path instead of record / replay at the RSL draw; check every replay of either against the packet path; counts per kind every 10 s (`[rsl-world]`) |
| `VCS_RSL_RASTER_REF=0`, `VCS_RSL_RASTER_REF_VERIFY=1`, `VCS_RSL_RASTER_REF_MB=<n>` | a prefix's raster uploads copied into the arena at every kick, as before 2026-11-27 (default: one shared copy per raster while its pages are unchanged); verify: every reuse compared with guest RAM; the copies' bound (default 64, two generations) |
| `VCS_RSL_NATIVE=0`, `VCS_RSL_NATIVE_VERIFY=1`, `VCS_RSL_NATIVE_LOG=1` | the original RSL state flush instead of the native one; the original runs and the native bytes are compared with it; counts every 10 s (`[rsl-native]`) |
| `PS2X_HLE_PACKED=0`, `PS2X_HW_PACKED_VERIFY=1` | the C++ reproductions' strips / fans through the GS front end; check the packed recording against it per packet |
| `PS2X_HLE_SETUP=0` | VU1 setup programs (matrices, slot routines, block copy) on the VU1 instead of natively |
| `PS2X_VU0_VERIFY=1`, `PS2X_VU0_NATIVE=0` | check / disable native VU0 programs |
| `PS2X_VU1_VERIFY=1`, `PS2X_VU1_COMPILED=0` | check / disable compiled VU1 code |
| `PS2X_HLE=0` | draw the world through the VU1 program instead of natively (src/game/vcs_hle_world.cpp) |
| `PS2X_HLE_VERIFY=1` | compare the C++ world pipeline with the VU1's output (bit-exact expected) |
| `PS2X_HLE_SURVEY=1`, `PS2X_HLE_SURVEY_DUMP=n`, `PS2X_HLE_SURVEY_DUMP_EVERY=n` | VU1 program / layout survey, sample dumps |
| `PS2X_HLE_LIT=0` | draw skinned / lit models through the VU1 program (world stays native) |
| `PS2X_VU1_DECODE_VERIFY=1`, `PS2X_VU1_EXACT=<ranges>`, `PS2X_VU1_MAC_WINDOW=<n>`, `PS2X_VU1_FAST=0` | the VU1 reference path: check the decode cache; ranges run exactly; pairs before a MAC read run exactly (16; 0 = the whole program); the accurate variant of the compiled code |

## Renderer

| Switch | Effect |
|---|---|
| `PS2X_GS=cpu\|hw\|gpu\|null` | GS renderer (vcs.exe: default hw, set by src/main.cpp; the runtime's own default cpu) |
| `PS2X_HW_SCALE=n`, `PS2X_HW_DEBUG=1` | hardware renderer scale / stats |
| `PS2X_HW_CUTOUT_SPLIT=0\|1`, `PS2X_HW_CUTOUT_LOG=1` | the far-fence split (always on) off / on for one run; count the split draws |
| `PS2X_HW_CULL_NOOP=0\|verify`, `PS2X_HW_CULL_MARGIN=<texels>` | The additive cull off (all drawn as before) / what it removed drawn too, a pixel that would have added colour painted magenta; the margin around the lit texels (2; negative: verify's positive control). `[gs-hw] cull:` in the log when a target's alpha turns out used (PerikiyoXD, PR #178; game-internals.md 6j) |
| `PS2X_HW_CUTOUT_REF=<n>` | the far-fence split's alpha (0x60 = 96) for one run |
| `VCS_TEXPACK=0`, `VCS_TEXTURE_DUMP=1`, `VCS_TEXTURE_DIR=<dir>` | Graphics > Texture packs for this run: off; dump new textures; the folder holding `replacements/` and `dumps/` (default `textures/SLUS-21590` next to vcs.exe) - game-internals.md 7b; `texpack` command: indexed / hashed / replaced / loaded counts |
| `VCS_TEXPACK_CACHE_MB=<n>` | decoded pack images kept for textures made again (1024) |
| `PS2X_HW_PACK_ANISO=<n>` | anisotropic filtering of pack images at most n (4) |
| `PS2X_HW_PACK_REGION=0` | pack images (the hardware sampler) clamp the whole image, as before 2026-11-23: REGION_CLAMP ignored, the HUD's text picks up lines of the neighbouring glyphs |
| `PS2X_HW_AF_TILE=0` | the hardware sampler (anisotropic filtering, pack images) repeats across a texture's edge, as before 2026-11-26: a dark line down the middle of peds' faces from a few metres (since 2026-11-27 the coordinate is read inside the copy through a clamping sampler) |
| `PS2X_HW_CENTROID=0` | perspective-textured draws take their texture coordinate at the pixel centre, as before 2026-11-27: with MSAA dark dots down the middle of peds' faces (the coordinate extrapolated past the triangle's edge, NATIVE_RENDERER.md) |
| `PS2X_GS_BATCH=<n>` | GS stage records published every n (default 32; 1: each as sent, as before 2026-11-23) |
| `PS2X_GS_HOLD=<n>` | the GS stage holds the GS state lock across n records (default 32; 0 / 1: per record, as before 2026-11-23) |
| `PS2X_CLUT_CHUNKS=0` | the CLUT hash over all 32 chunks every time (default: only the chunks a load wrote) |
| `PS2X_HW_MAX_MESHES=<n>` | the native mesh cache's count bound (at least 1000; default 64000, 12000 before 2026-11-26; its bytes stay at 192 MB) |
| `PS2X_HW_MESH_EVICT_DIV=<n>` | the mesh cache lets go of the oldest 1/n at a time (2..256; default 16, 4 before 2026-11-26); `PS2X_HW_NATIVE_MERGE_LOG=1` counts the evictions |
| `PS2X_HW_TEX_MAKERS=<n>` | texture helper threads (1..16; default a quarter of the logical processors, 2..6; 2 before 2026-11-26) |
| `PS2X_HW_CLUT_REUSE=0`, `PS2X_HW_CLUT_REUSE_VERIFY=1` | every TEX0 write with CLD 0 reaches the CLUT code, and a CLUT load the same as the last one (same queued upload, registers) loads and hashes again, as before 2026-11-27; verify: a reuse loads all the same and compares the CLUT |
| `PS2X_HW_UPLOAD_NOOP=0`, `PS2X_HW_UPLOAD_NOOP_VERIFY=1` | a texture upload whose bytes its blocks already hold is queued anyway, as before 2026-11-27; verify: every skipped one compared with what the blocks hold |
| `PS2X_HW_UPLOAD_INPLACE=0`, `PS2X_HW_UPLOAD_INPLACE_VERIFY=1` | an upload over the same layout as the queued one it makes obsolete is queued as a new one, as before 2026-11-27; verify: the in-place result compared with the normal path's (the replacement not made) |
| `PS2X_HW_LAYOUT_CACHE=0` | an upload's block list worked out each time (default: kept per layout) |
| `PS2X_GS_IMAGE_REF=0`, `PS2X_GS_IMAGE_REF_MB=<n>`, `PS2X_GS_IMAGE_REF_MIN=<bytes>`, `PS2X_GS_IMAGE_REF_VERIFY=1` | IMAGE data copied into the GS stage's ring and hashed there, as before 2026-11-27; the buffers' bound (default 128, two generations); smaller images copied (default 2048); verify: every buffer found by hash or by source compared with the data |
| `PS2X_GS_IMAGE_SRC_CACHE=0` | IMAGE data from an immutable source (an RSL recording's DIRECT, a raster copy) hashed every time like the rest |
| `PS2X_HW_FLAT_MAPS=0` | the HW renderer's mesh LRU and last-upload-per-base table as unordered_maps (as before 2026-11-23) |
| `PS2X_GS_RECT_VERIFY=1` | every 64th rect upload also written pixel by pixel and compared |
| `PS2X_HW_LAZY_INDEX=0` | lazy uploads to write found by rescanning the queue (the old way) |
| `PS2X_GS_THREAD=0\|1` | the render worker's GS stage (GS front end + frame building on a second thread; default on with the worker and the HW renderer) |
| `PS2X_HW_PIXEL_CENTRE=0` | draws without the GS pixel-centre offset (softer copies, as before 2026-10-23) |
| `PS2X_HW_RT_FULL=0` | render targets read once per PS2 texel everywhere (higher internal resolutions lost in the copies) |
| `PS2X_HW_POSTFX=0` or letters `btc` | effects drawn as recorded / only these native: b bloom, t trails, c frame copy + motion blur |
| `PS2X_HW_BLUR_STRENGTH=<k>` | the motion blur's strength above 30 fps or 1x, times the game's (default 0.75; 1 = the PS2's everywhere) |
| `PS2X_HW_SCALE=0` | native frame: the picture's targets at the window's size (menu: Internal resolution > Match window) |
| `PS2X_HW_MENU_SWITCH=0` | widescreen: the pause menu goes 4:3 only after 32 frames without 3D (as before 2026-10-27) |
| `PS2X_HW_WIDE_SCALE=0` | integer scales in widescreen: the picture 640 x scale wide, stretched (as before 2026-10-27) |
| `PS2X_HW_MSAA=2/4/8` | MSAA for the picture's targets (menu: Anti-aliasing) |
| `PS2X_HW_ANISO=2..16`, `PS2X_HW_ANISO_LOG=1` | anisotropic filtering of the game's textures (menu: Texture filtering); count the draws per sampling path |
| `PS2X_HW_GATHER=0` / `verify` | bilinear game textures through four loads with the wrap per tap (before 2026-10-30) / both paths, a pixel whose texels differ drawn magenta |
| `PS2X_HW_RT_REUSE=0` | render targets re-created as before 2026-10-30: a new texture at every drop and growth, FBP 420 scaled by each draw's width |
| `PS2X_HW_FRAME=WxH` | the native frame's size whatever the window (tests) |
| `PS2X_HW_PACK_GPU_MB=<MB>` | GPU memory kept for texture pack images after the game's texture goes (35 % of the card's memory, 512 - 4096; 1536 when the backend doesn't say; 0: every texture made again uploads its image again; PERFORMANCE.md 33) |
| `PS2X_HW_BLOCK_TEXTURES=0` | Texture packs' block-compressed DDS decoded to RGBA as before 2026-11-19 instead of going to the GPU as stored (the reference; game-internals.md 7b) |
| `VCS_TEXPACK_VERIFY=1` | Every pack DDS also decoded and its texels checked against the alpha bounds that chose RGBA or as stored (`[texpack] verify` lines; texpack_check --real) |
| `VCS_TEXPACK_MAX=<px>` | Texture pack images larger than this many pixels a side are shrunk to their first mip level that fits (memory; no effect on hitches, PERFORMANCE.md 33) |
| `PS2X_HW_SKY_COPY=0` | the frame's copy onto its sky shifted by a PS2 pixel at any resolution (game-internals.md 6ac) |
| `PS2X_HW_MIP_COVERAGE=0` | mip chains as plain averages: cut-out textures' alpha not histogram-matched to the base (far palms see-through again; game-internals.md 7b) |
| `PS2X_HW_REFLECTION_SCALE=0` | the reflection map stays 1x with "Match window" |
| `PS2X_HW_DECODE_FROM_UPLOAD=0`, `PS2X_HW_DECODE_VERIFY=1` | textures decoded from emulated VRAM (writing the queued uploads there first) instead of the queued upload's data; both, compared (`[gs-hw] textures from upload`) |
| `PS2X_HW_CLUT_FROM_UPLOAD=0`, `PS2X_HW_CLUT_VERIFY=1` | CLUT loads read emulated VRAM (writing the queued uploads there first) instead of the queued upload's data; both, compared (`[gs-hw] clut from upload`) |
| `PS2X_HW_OUTPUT=WxH` | the renderer's output size whatever the window (full-screen sizes in test runs; with `PS2X_CAPTURE_SIZE`) |
| `PS2X_HW_HUD_OVER=0` | 2D the classifier does not name, drawn after the HUD in the same frame, makes the HUD layer stale again (the HUD missing or half drawn for a frame, as before 2026-11-19; NATIVE_RENDERER.md "HUD layer") |
| `PS2X_HW_DECODE_FAST=0` | textures decoded from their upload through the GS swizzle per texel even when the upload has the texture's own layout |
| `PS2X_HW_PALETTE_TABLE=0` | paletted textures decoded with the CLUT lookup per texel instead of a 256-entry table (PERFORMANCE.md 21) |
| `PS2X_HW_CPU_MIPS=0` | anisotropic filtering's mip chains by a render-target texture and `GenerateMips` on the main thread, as before 2026-11-02 |
| `PS2X_HW_EARLY_TEXTURES=0` / `=1` | new textures made on the main thread at their `TexCreate` instead of by the helper threads (the default with D3D11) / by the helper threads with Vulkan too (off there by default; PERFORMANCE.md 25) |
| `PS2X_HW_LAZY_UPLOADS=0`, `PS2X_HW_UPSTATS=1` | write texture uploads immediately / upload stats |
| `PS2X_HW_PIXEL_Z=0\|1\|2` | the native draws' depth per pixel: 2 (default) vertices unrounded and the depth cut to a whole Z unit per pixel; 1 vertices rounded as the VU1 does, cut per pixel (stripes on decals); 0 the interpolated depth as it is (decals bitten in triangles; game-internals.md 6w). With this and the facing bias both 0 the native draws export no depth |
| `PS2X_HW_FACING_BIAS=<Z units>` | the side of a triangle facing away from the camera this much farther in the native draws (4; 0 = the GS's depth as it is: the bridge sign's back and face fighting again; game-internals.md 6v) |
| `PS2X_D3D_DEBUG=1` | D3D11 debug layer (needs Windows' Graphics Tools feature) |
| `VCS_RHI=d3d11\|d3d12\|vulkan\|null` | the renderer for one run (Graphics > Graphics API when the build has two; D3D12 on Windows: NATIVE_RENDERER.md; docs/LINUX.md) |
| `PS2X_PIPELINE_CACHE=0` | D3D12: no pipeline cache (`<data>/cache/d3d12_pipelines.bin`, the shader warm-up): every pipeline compiled when first made |
| `PS2X_RHI_DEBUG=1` | the API's validation layer: D3D11 / D3D12 debug layer (D3D12: the first 500) / Vulkan's Khronos validation; their messages in the log (`[rhi] d3d11` once per kind, `[rhi] vulkan`) |
| `PS2X_HW_NATIVE_MERGE=0`, `PS2X_HW_NATIVE_MERGE_LOG=1` | One native draw per VU1 batch, as before the join (its reference) / the join's counts every 600 frames: draws in and out, groups drawn whole and in parts, meshes made and cached (PERFORMANCE.md 35) |
| `PS2X_RHI_WARP=1` | D3D11 on WARP, Windows' software rasteriser: a third implementation for a picture that differs between GPU vendors (a few frames a second) |
| `PS2X_RHI_GPU_TIME=1` | Vulkan: GPU time of the passes and the whole frame (`PS2X_GPU_TIMING=1`: per draw, breaking passes) |
| `PS2X_RHI_STATIC_DEPTH=1` | Vulkan: depth test / write / compare in each pipeline, as before 2026-11-02 (now dynamic state, pipelines differing only there shared: PERFORMANCE.md 27) |
| `PS2X_RHI_FULL_COPY=1` | Vulkan: a dynamic vertex / index buffer's whole capacity copied into the frame's ring, as before 2026-11-02 (now the bytes last written) |
| `PS2X_RHI_REDUNDANT=1` | Vulkan: viewport, scissor, blend constants and vertex / index buffers recorded at every draw that set them, as before 2026-11-02 (now only when they change) |
| `PS2X_HW_CB_DEDUPE=0`, `PS2X_HW_CB_LOG=1` | the GS draw / native constants written at every draw, as before 2026-11-02 (now only when they change); writes and skips every 5 s |
| `PS2X_HW_SHADER_DEPTH=1` / `=0` | the GS pixel shader writes the depth (the default with D3D11 until 2026-11-04) / uses the rasterised depth, early depth rejection on (the default; PERFORMANCE.md 26, DECISIONS.md 2026-11-04) |
| `PS2X_RHI_FULL_BARRIERS=1` | Vulkan: whole-pipeline barriers, as before the layout-based ones |
| `PS2X_HW_SPECIALISE=0` | the GS pixel shader's full version for every draw (not one per texture read; PERFORMANCE.md 18) |
| `PS2X_HW_QUEUE=<n>`, `PS2X_HW_BATCH_MAX=<n>` | frames the game may queue ahead / frames rendered per host frame (0: all); defaults 1 / 1 with frame-rate independent timing, 3 / all with the original (PERFORMANCE.md 17) |
| `VCS_VK_DEVICE=<n or name>` | Vulkan: which GPU |
| `VCS_GPU=<id>` | Graphics > Graphics card for one run: the card with that id - the number after each name in the log's `[rhi] graphics cards` line (made from the card's PCI ids, the same every start and under D3D11 and Vulkan). An id no card has is ignored (the saved card, else the fastest) |
| `PS2X_HW_PATCH_TARGETS=1` | an upload over a render target patches it instead of dropping it (unfinished: the bloom buffers) |
| `PS2X_SSAA`, `PS2X_SSAA_ORDERED`, `PS2X_SSAA_TEXTURES`, `PS2X_HIRES`, `PS2X_HIRES4`, `PS2X_FILTER`, `PS2X_SHARPEN`, `PS2X_PRESENT`, `PS2X_GPU`, `PS2X_GPU_LOG`, `PS2X_GPU_NOSHOW`, `PS2X_GPU_RING_MB`, `PS2X_GPU_SYNC`, `PS2X_GPU_TRACE`, `PS2X_HOSTPROF` | `PS2X_GS=gpu` (paraLLEl-GS) only; never run it on the dev machine (AGENTS.md, rule 4) |
| `VCS_METAL_EAGER_PIPELINES=1` | Metal: pipelines for the usual pass formats made at once, not at the first draw |

## Runtime, streaming and memory

| Switch | Effect |
|---|---|
| `PS2X_MC_BACKUP=0` | no automatic card backup (`<data>/backups/auto-*.zip`) before the game deletes or overwrites a card file |
| `PS2X_MC_BACKUP_SYNC=1` | the card backup's zip written on the game thread, as before 2026-11-26 (default: the bytes taken there, the zip written on a thread of its own) |
| `VCS_NATIVE_STREAM=0`, `VCS_STREAM_LOG=1` | disc streaming through the IOP (the reference); native read stats every 5 s |
| `PS2X_VIF_UNPACK_FAST=0\|1\|verify` | VIF1 UNPACK: the general loop only / the older unmasked CL == WL fast path / the typed path (the default since 2026-11-23) checked against the general loop (`[vif1-unpack-verify] N checked, M differ`) |
| `PS2X_VIF_UNPACK_SIMD=0` | the VIF1 UNPACK typed path for every mode (default: the SSE blend path for MODE 0 / 3) |
| `PS2X_SCHED_FAST=0` | the EE scheduler's checkpoint takes the event lock and reads the clock every time, as before 2026-11-26 |
| `VCS_EE_CHARGE_SHIFT=<n>` | frame-rate independent timing charges guest work 1/2^n of its estimated EE cycles (default 2; 0 = as original timing) |
| `VCS_CSR_FENCE=1` | the flip's GS CSR read (0x370714) waits for the render worker as other CSR reads do |
| `PS2X_RENDER_THREAD=0\|1` | render submission on the game thread / on its own thread (default with `PS2X_GS=hw`) |
| `PS2X_FAST_DISPATCH=0` | guest calls / loop checkpoints always through the scheduler (no inline fast path) |
| `VCS_MODS=1` / `VCS_TEST_MODS=1` | a test run loads the mods in `modloader/` (`VCS_MODS` fixes the switch; `VCS_TEST_MODS` leaves the switches to the `setting` command); `VCS_MODLOADER_DIR=<dir>` another folder, the only one a test run writes to (docs/MODS.md) |
| `VCS_MOD_FILES=0` | the mods' game files (IMG entries, GXT, SCM, converted .dff / .txd) not served; their textures still are |
| `PS2X_WRITE_WATCH=0`, `PS2X_WRITE_WATCH_LOG=1` | guest RAM without the OS's write watch (no block can then be told unchanged); pages written per fold and the fold's cost, every 5 s |
| `VCS_NATIVE_INFLATE=0`, `VCS_NATIVE_INFLATE_VERIFY=1`, `VCS_NATIVE_INFLATE_LOG=1` | zlib's inflate_fast recompiled as before; native decode compared with the original's output; counts, time and slowest call every 10 s |
| `VCS_INFLATE_CACHE=0`, `VCS_INFLATE_CACHE_VERIFY=1`, `VCS_INFLATE_CACHE_MB=<n>`, `VCS_INFLATE_CACHE_FILE=<path>` | every zlib call decoded, as before 2026-11-27 (default: a call made before played back, kept across sessions in `<data>/cache/inflate_cache.bin`); verify: each playback decoded anyway and compared; the bound (default 256); another file |
| `VCS_NATIVE_MODEL_INDEX=0` | MAIN.SCM's model-id search (`FUN_00255188`) recompiled as before |
| `VCS_NATIVE_INFLATE_FAST=0`, `VCS_NATIVE_INFLATE_FAST_VERIFY=1` | the native inflate's byte-wise bit reader (before 2026-11-02); both readers on every call, output and state compared (PERFORMANCE.md 24) |
| `VCS_NATIVE_PARAMS=0`, `VCS_NATIVE_PARAMS_VERIFY=1` | the script VM's CollectParameters (FUN_00254B90) recompiled as before; the original runs and its words 1.. are compared with the native decode (PERFORMANCE.md 23) |
| `PS2X_SLOW_VBLANK_MS=n` | stall the EE n ms per VBlank (simulate a slow PC) |
| `PS2X_HOST_SPIKES=<ms>` | main-loop frames whose work went over it, by phase (events, begin, frames, ui, window, present) with the main thread's CPU time; Vulkan: the frame's waits, draws with their CPU time in `prepareDraw` / `vkCmdDraw`, pipeline binds, descriptor pushes, passes, uploads, and the fence wait after it (PERFORMANCE.md 26) |
| `PS2X_HOST_PACED=0`, `PS2X_FRAME_LEAD=0`, `PS2X_FRAME_LEAD_MARGIN_US=<us>` | frame-rate independent timing: the game's own deadline instead of the host's frames; no frame lead; the lead's margin (1500) - PERFORMANCE.md 19 |
| `PS2X_WRITE_WATCH=1` (Linux) / `=0` (Windows) | the guest RAM write watch on Linux (opt-in there) / off on Windows - PERFORMANCE.md 20 |
| `VCS_NATIVE_IDENTITY=0` | the game's identity-matrix routine (0x3F9E50) recompiled instead of native |
| `PS2X_DMA_MAX_TAGS=<n>` | tags a DMA chain may have (1,048,576; only stops a corrupt one) |

## Timing

| Switch | Effect |
|---|---|
| `VCS_TIMING=0\|1`, `VCS_FPS=30\|60\|120\|144\|-1\|0` | game timing original / frame-rate independent (independent always since 2026-12-09, no setting; 0 the PS2's pacing for a run, what the test tools pin); frame rate cap (-1 display refresh, 0 unlimited) |
| `VCS_TIMESTEP=N` | independent timing: exactly 1/N s per game frame, unpaced (frame-dependence tests) |
| `VCS_MIN_STEP=x` | independent timing's step floor (default 50/240: the 240 fps ceiling; lower makes an unlimited cap unlimited) |
| `VCS_SCRIPT_TIMESTEP=0` | mission meters that count per frame stay on the frame rate (game-internals.md 11f; the reference) |
| `VCS_PHYSICS_TIMESTEP=0` | the push of a body under a wheel, the rolling resistance, a bike's brake wobble, rotor blades against walls, the water cannon's reach and a ped's push on a vehicle stay per frame (game-internals.md 4; the reference) |
| `VCS_MUSIC_TIMESTEP=0` | radio stations off the air advance a frame's worth per frame, as on the PS2 (game-internals.md 9; the reference) |
| `VCS_PARTICLE_TIMING=0` | particles fade, grow and spawn once a frame (before 2026-11-14: smoke 1/4.8 as long at 144 fps, fires thin) |
| `VCS_REDUCE_POSTFX=1` | Graphics > Effects > Lighter effects above 30 fps for one run: the motion blur, particles and effects once a frame as before 2026-11-13 / 14 (live in the menu) |
| `VCS_EFFECTS_TIMING=0` | lightning, sun glare, clouds, camera shake, the video overlay, the photo flash, the HUD bar flash, peds fading, streaks, rubbish, steam after rain, rain streaks starting, explosions (bursts, length, flicker), the banknote spray, the radio station's name, the breath / value-change flashes and the cutscene's fade-out step once a frame (before 2026-11-14 / 2026-11-24) |
| `VCS_FPS=60` | 60 fps: the game's limiter waits one VBlank a frame instead of two (menu: Frame rate) |
| `VCS_AIM_TIMING=0` | free aim's waits (the retry, the camera's blend, the hand-back to the follow camera) a frame each instead of PS2 frames (cut short above 30 fps, as before 2026-11-24; gothamor#180) |

## Sound and movies

| Switch | Effect |
|---|---|
| `VCS_SKIP_MOVIES=0\|1` | play / skip the intro movies (Display > Skip intro movies); test tools default to 1 |
| `VCS_MOVIE_LOG=1` | movie playback: sound pushed / queued / played vs the pictures, every second |
| `VCS_NATIVE_SOUND=0` | sound through the emulated IOP's CDSTREAM / LIBSD (the reference) |
| `VCS_SKID_LOG=1` | the skid-sound function's inputs for the player's vehicle (type, drive type, speed, wheel states, surface) |
| `PS2X_SPU2_VOICE_LOG=1` | SPU2 key-ons (address, pitch, ADSR, volume) and every sounding voice's address / envelope / output peak each 0.1 s |
| `PS2X_IOP=0\|1` | emulated IOP off / on (default: off when streaming and sound are native) |
| `PS2X_SPU2_TRACE=<file>` | every SPU2 register write and DMA to `<file>.<n>` per SPU2 instance (0 = the emulated IOP's) |
| `PS2X_RPC_RECORD=<file>`, `PS2X_RPC_RECORD_SIDS=<hex,...>` | record RPC calls with their IOP time (tools/soundcheck.py) |
| `VCS_SOUND_REPLAY=<record>`, `VCS_SOUND_REPLAY_OUT=<wav>` | replay recorded sound calls into the native driver, write its output, exit |
| `VCS_GAME_VOLUME=0` | Audio > Music / Sound effects leave the game's own levels alone (no setter hooks, no sync; the reference) |
| `PS2X_TRACE_RPC=n` | first n SIF RPC events |
| `PS2X_TRACE_SPU2=1` | SPU2 key-ons, DMA bytes, IRQs, peak level per 5 s; per core: wet input, reverb output, ESA/EEA, EVOL, PMON / NON use |
| `PS2X_SPU2_REVERB=0` | mute the SPU2 reverb (A/B listening) |
| `PS2X_AUDIO=0`, `PS2X_AUDIO_DUMP=f.wav`, `PS2X_AUDIO_STATS=1` | no audio output / record the SPU2 mix / underrun and fill stats |
| `PS2X_IOP_REALTIME=0` | IOP time purely from EE cycles (audio slows with the game) |
| `PS2X_VAG_DECODE=1` | the upstream VAG-to-PCM decode of sound files read through fio (for an unused playback path) as before |
| `VCS_MUSIC_LOG=1` | the native music driver's commands (stream open / stop / preload ...) with the state it found |
| `VCS_MUSIC_STOP_WAIT=1` | a playing music stream's stop waits for the next refill IRQ, as on the IOP (the level swap stood up to 448 ms for it; game-internals.md 9a) |

## Game fixes and hooks

`=0`: as the original game, or as before the fix.

| Switch | Effect |
|---|---|
| `VCS_RUMBLE_MAX_MS=<ms>` | a vibration the game has not renewed for this long stops (default 1500; 0: never, as before 2026-11-26) |
| `VCS_CARCAM=0` | the hook on the camera behind a vehicle not installed: the mouse moves the right stick there, as before 2026-11-03; Car camera return does nothing |
| `VCS_FOOTCAM=0` | the hook on the on-foot follow camera not installed: the camera swings after a moving player while the mouse turns it, as before 2026-11-16; On-foot camera hold does nothing |
| `VCS_RELOAD_ANIM=0` | the Reload key reloads with no animation (no hook on scePadRead), as before 2026-11-17 |
| `VCS_WALK_FIX=0` | Walk (hold) scales the stick as floats, as before 2026-11-16: a diagonal walk (W + D) stands still |
| `VCS_FOOT_WALL=0` | on foot the mouse's turn does not ask the camera's update for the pull-in at walls: the camera stands at a wall's edge while its heading turns on, as before 2026-11-11 |
| `VCS_FREEAIM=0` | free aim's hooks not installed (CGame::Process, CCamera::Process, the weapons' line test): the game's aiming untouched, the setting does nothing |
| `VCS_INPUT_MAP=0` | the runtime's fixed built-in key / gamepad mapping instead of the player's bindings (`ps2_pad.cpp`; the reference) |
| `VCS_SCRIPT_FIXES=0` | the mission script fixes off: the wait for an audio line never ends when its slot is freed, Purple Haze's truck is not parked early (game-internals.md 11h; the reference: sticks on "Loading..." at 60 fps) |
| `VCS_TEST_SAVE=s[:slot]` | save to slot 1 (or 1..8) through the game's code s seconds after boot (mid-script: prefer `tools/saves.py`) |
| `VCS_HOUR_PIECES=0` | the cells' pieces by the hour (lit windows, neon) chosen when the cell is read, as the game does (a tower lit or dark by when its cell was read); default 1: every one read, drawn by the clock (game-internals.md 6y) |
| `VCS_ALPHA_LIST=<nodes>` | the sorted alpha list's pool (palms, trees, everything drawn with alpha): 2000 (the second list 300); 0 = the game's 200 / 30, where at 300 % near palms go missing by the camera's heading (game-internals.md 6x). `worlddetail`'s `alpha=` shows pool / peak / refused |
| `VCS_SCAN_FAN=0` | the world scan's 300 m-depth triangle as the game has it: entities (palms, props) beyond ~300 m shown by where they sit in the view and by the pitch, not by distance (game-internals.md 6u) |
| `VCS_EMPIRE_LIGHTS=0` | gang business lights only at the site the player stands at, the game's way (always on otherwise); `empirelights` on the control channel: on, wanted, ours, made, deleted, requests, scripts (game-internals.md 12j) |
| `VCS_FOOTCAM_PEDS=1` | the on-foot camera's pull-in tests people again with the keyboard / mouse (a ped between Vic and the camera pulls it in, as before 2026-12-07); `footcampeds` on the control channel: tests that left people out - game-internals.md 12b |
| `VCS_CLOUDS_FIXED=0` | the clouds turned by the camera's heading again ( CClouds::Update's camera-heading term, as the game; game-internals.md 4) |
| `VCS_L1_SPLIT=0` | Tab (Pick up weapon) puts the camera behind Vic again, as before 2026-12-09; `r3sites`: l1split, l1rows, l1hidden - game-internals.md 12k |
| `VCS_SECTOR_TWICE=0` | lit sectors partly in view (or under FOV 60) drawn once, as the game does: their neon / lit windows dim as the sector's box crosses the view's edge (game-internals.md 6aa) |
| `VCS_HUD_RW=0` | no HUD context at the RenderWare level (the 16:9 weapon icon goes back to the screen edge; no native HUD, no anchoring) |
| `VCS_VERT_CULL=0` | entities culled by the game's top / bottom camera planes (v = 0.7 x h, about an eighth inside the picture: objects at the top and bottom edges come and go with the camera's pitch, as before 2026-11-26) |
| `VCS_WIDE_CULL=0` | widescreen: entities culled by the game's 4:3 camera planes (models vanish at the screen edges, as before 2026-10-27) |
| `VCS_HUD_SKY=0` | the sky's full-screen fill may be taken for a fade by the HUD layer, as before 2026-11-19 (the dark sky in a cutscene's fade-in; tools/cutscene_check.py's control) |
| `VCS_HUD_SKY=all` | every HUD primitive gives up the positions it shares with the sky's fill, as from 2026-11-19 to 2026-11-23 (a money digit thrown to its 4:3 place for a frame; `hud_check.py --money --control`) |
| `VCS_WIDESCREEN=1` / `=game` | the game's own (PS2, anamorphic Vert-) widescreen preference forced on / left to the game and its saves (normally kept off); both show its pause-menu row again |
| `VCS_SCOPE_FILL=0` | widescreen: the scope / camera mask's side bars squeezed into the middle 4:3 as before 2026-11-06 (the world shows beside the scope) |
| `VCS_HAZE_FILL=0` | widescreen: the tunnel vision's quarters grouped with the HUD and kept at 4:3 in the middle as before 2026-11-10 (Purple Haze's haze leaves the sides clear) |
| `VCS_HIDE_WIDESCREEN=0` | the pause menu's Display page keeps the game's Widescreen row (the preference still kept off) |
| `VCS_HUD_NATIVE=0` | the HUD drawn into the PS2 frame buffer instead of the native layer at the window's size |
| `VCS_MENU_NATIVE=0` | menus drawn into the PS2 frame buffer instead of the native layer |
| `VCS_MENU_MOUSE=0` | the game's pause menu without the mouse (Enter / Escape as Cross / Triangle stay; game/vcs_frontend.h) |
| `VCS_PROMPT_STYLE=0\|1` | Button prompts' icons: 0 Kenney's, 1 the classic ones drawn here |
| `VCS_PROMPTS_HOOKS=0` | none of the button prompts' hooks (the setting then does nothing; game/vcs_prompts.h) |
| `VCS_WORLD_DETAIL_HOOKS=0` | density and draw distance write nothing (the settings then do nothing; game/vcs_world_detail.h) |
| `VCS_WORLD_KEEP=0` | density without the pool reserve and cars in view not kept (the first version, to compare); the log still names each car that vanishes in view (`[world] car vanished in view`) |
| `VCS_FAR_CLIP=<metres>` | a test: the far plane and so the fog end at this distance instead of 2000, outdoors (2000 < m <= 20000; game-internals.md 6o) |
| `VCS_DRIVER_LEAN=0` | manual drive-by in a car: the driver's own window clips with the torso turned, not the passenger's lean-out; `leanstate` shows the pose, `leanstate <0..1>` fixes its clip's time (-1: the aim again); `VCS_DRIVER_MUZZLE=1` adds where the gun points at each shot - game-internals.md 12c |
| `VCS_DRIVER_IK=0` | manual drive-by, where Vic does not lean out (Patriot, Domestobot, Coach, Rhino, Forklift, or `VCS_DRIVER_LEAN=0`): no torso turn toward the aim (the side hold stays; game-internals.md 12c) |
| `VCS_FLATBED_LOAD=0` | the Flatbed's timber without collision, as the original (`src/game/vcs_vehicle_load.cpp`, `tools/vehicle_load_check.py`; game-internals.md 12l) |
| `VCS_DRIVEBY_HOOKS=0` | the NPC drive-by's fire rate left alone: a shot every frame, as the original game (the setting then does nothing; game/vcs_driveby.h) |
| `VCS_PED_DRAW_FOLLOW=0` | Peds drawn only to the game's cut (70 m x LODDistMultiplier) even when the Pedestrian distance is above the Draw distance (game-internals.md 12g) |
| `VCS_CAR_AIM_PITCH=0` | aiming from a car (the game's drive-by free aim) down to the game's 5 degrees below level instead of 35 (Jive Drive's wheels; gothamor#177, game-internals.md 12c) |
| `VCS_BMX_CAM=0` | the BMX's follow camera as the game has it: the car row, at the frame's height (gothamor#166, game-internals.md 12b) |
| `VCS_HUD_AFTER_FADE=0` | CHud::DrawAfterFade (0x31CA80) does not open the HUD context: a mission title snaps to its 4:3 place on fade-out and cutscene-entry frames, as before 2026-11-24 (game-internals.md 6f) |
| `VCS_SIREN_TIMING=0`, `VCS_SIREN_LOG=1` | CPad 0's horn history per frame, as the game has it (above 30 fps a horn tap no longer switches the siren; gothamor#209); log each press, hold and release (game-internals.md 4) |
| `VCS_HD_SHOW_HIDDEN_EXTRA=1` | Detailed city: an extra cell's records hidden by their 0x8000 flag shown as before 2026-11-24 (Fort Baxter's low-detail ground over the streets after a reload; game-internals.md 6t) |
| `VCS_HD_DRAW_SYNC=0` | Detailed city: no switch check before the draw (cells a script's switch made stale this frame drawn until the next update), as before 2026-11-24 (game-internals.md 6t) |
| `VCS_HD_SWEEP_BOUNDS=0` | Detailed city: the geometry table walked to kMaxGid instead of its own length (g_info + 0x12C), as before 2026-11-24 (the DIA_C3 heap corruption at 60 fps; gothamor#207) |
| `VCS_REMOTE_DRIVE=0` | an RC vehicle driven with the on-foot keys, as before 2026-11-24 (W walks instead of driving it; gothamor#207) |
| `VCS_HD_CLOCK_DROP=1` | Detailed city: every cell dropped at once when the clock changes its pieces (about every game hour; nearby buildings at low detail for ~2 s), as before 2026-11-24 (game-internals.md 6t) |
| `VCS_STREAK_LOS=0\|1`, `VCS_STREAK_LOG=1` | 0: the headlights' streaks tested for sight every 2 s and with peds left out, as the game has it (they cross walls and Vic); 1: every PS2 frame with peds, objects and dummies left out (before 2026-12-10; the default 2 counts them too); log the streak coronas in sight every 5 s (game-internals.md 6g, "Headlight streaks over the player") |
| `VCS_FIGHT_MELEE=0` | fighting (the Fighting section's keys) with the fists only: with a melee weapon locked on, the on-foot keys press Cross / Square / Triangle as before 2026-11-24 (Sprint's Shift swings the machete; CONTROLS.md, Fighting) |
| `VCS_FIGHT_BUTTONS=0` | while fighting, an on-foot key with a fighting button (Sprint's Cross, Jump's Square, Enter vehicle's Triangle) still presses it - Shift heavy-attacks once the heavy attack has another key (CONTROLS.md, Fighting) |
| `VCS_R3_SPLIT=0` | Activity's key (R3) looks behind again and Look behind's key (R3) reaches the mission scripts' button checks (CONTROLS.md; game-internals.md 12a "R3") |
| `VCS_CAR_SPAWN_GATES=game` | The car spawner's clear20A / not_toward checks as the game has them at a raised Car distance or Traffic density (default: relaxed; game-internals.md 12d) |
| `VCS_HEADSHOT_HOOKS=0` | CPed::InflictDamage left alone: headshots as in the original game (the setting then does nothing) |
| `VCS_FOG_ALL=0` | the entities drawn last without fog, as in the game (game-internals.md 6r) |
| `VCS_THIN_WIRES=0` | wires thinner than a pixel not widened (game-internals.md 6ac) |
| `VCS_LOADING_ARTWORKS=0` | the start-up's artworks as the game names them, under a second each |
| `VCS_LODLIGHTS_FILE=<path>` | The light table to read (default `project2dfx/lodl.c` next to vcs.exe, fetched by the build) |
| `VCS_LODLIGHTS_FARCLIP=m`, `VCS_LODLIGHTS_RADIUS=x`, `VCS_LODLIGHTS_INTENSITY=x` | The lights' range (1000 m), size factor (1.25; the mod's 1.5 until 2026-11-25) and strength (0.9; was 1) |
| `VCS_LODLIGHTS_ORIGIN=cell\|old` | Distant lights' render origin: `0x6FE980` at the chain's kick, or TheCamera + 0x1170 at the game frame with z 0 (before 2026-11-25: lights in the wrong places); default the cell centre fitted to TheCamera (game-internals.md 7c) |
| `VCS_LODLIGHTS_DEPTH=0` | Distant lights at the first world packet's depth layer (the farthest; before 2026-11-25) instead of the buildings' |
| `VCS_LODLIGHTS_PULL=m` | Distant lights' depth taken up to m metres nearer the camera (off; for trying) |
| `VCS_LOADING_NATIVE=0` | loading screens drawn into the PS2 frame buffer instead of the native layer |
| `VCS_D3D11_STATE_CACHE=0` | D3D11: every state call reaches the driver, as before the state cache (its reference; PERFORMANCE.md 34) |
| **F2** (or gamepad Back + Start) | settings menu (docs/SETTINGS_MENU_WIDESCREEN.md); its values live in vcs.ini next to vcs.exe |
| `display.window=0\|1` in vcs.ini, `VCS_FULLSCREEN=0\|1` for one run, Alt+Enter | windowed / full screen (borderless) |
| **F8** (`controls.screenshot_key`), `VCS_SCREENSHOT_DIR=<dir>` | screenshot of the window as shown (its resolution, menus / overlays included) to `screenshots/` next to vcs.exe, or that folder (docs/CONTROLS.md) |
| `VCS_TEST_VISIBLE=1` (test tools), `VCS_KEEP_SETTINGS=1` | a test run with its window shown (the Mac's): still pinned to the tests' timing, and vcs.ini is never rewritten - `toolchain.test_window` sets `VCS_KEEP_SETTINGS`, which keeps settings changed in the run for that run only, as a hidden run does (before 2026-11-14 shown test runs wrote controls_check's values into the player's vcs.ini) |
| `display.aspect=43\|1610\|169\|219\|329\|0` in vcs.ini, `VCS_ASPECT=...` for one run | aspect ratio (Hor+ widescreen; 0 = match the window) |
| `display.hud=0\|1` | widescreen HUD: keep 4:3 in the middle / stretch |
| `window.*` in vcs.ini | where the window was last (monitor, position, size, maximized); written by the game, delete the lines to reset (docs/SETTINGS_MENU_WIDESCREEN.md) |
| `display.scale=<1..8>` (old `scale=` still read) | internal render resolution, as `PS2X_HW_SCALE` (the environment wins) |
| `VCS_FREECAM=0` | the free camera's hooks not installed |
| `VCS_NATIVE_TILDES=0` | the game's own fonts without the tilde letters added (game/vcs_prompts.cpp) |
| `VCS_SUBTITLE_SUBPIXEL=0` | Oswald subtitles placed on whole PS2 pixels |
| `VCS_HD_SAME_ID_DUPES=1`, `VCS_HD_KEEPDUPES=1` | Detailed city: a sector id's records in other buckets taken as duplicates, as before 2026-11-23; no record taken as a duplicate at all (game-internals.md 6t) |

## Logs, traces, dumps and profiling

| Switch | Effect |
|---|---|
| `PS2X_HW_SKIP_KEYS=<hex>,...` | diagnostics: skip the draws of those texture keys (what is behind them) |
| `VCS_TRACE_CALLERS=0xADDR,...` | up to 8 game functions hooked to count their callers ($ra) and first argument; the rig's `callers [reset]` prints them (src/debug/call_trace.cpp) |
| `VCS_AIM_LOG=1` | free aim per frame: camera, IK flags / torso, the raise animation's time (`[aim-log]`) |
| `VCS_FPS_LOG=1` | VBlanks and flips per second (was `VCS_FPS=1`; `VCS_FPS` is the frame rate cap) |
| `VCS_TIMING_LOG=1` | independent timing: fps, host wait, EE clock vs real time, WaitVBlank callers every 2 s |
| `PS2X_HW_HUD_TEXWATCH=1` | `[hud-tex]` lines: the shown HUD layer's textures (key, `p` pack image / `g` the game's / `!` none, `r` region-clamped), logged when they change |
| `VCS_EFFECTS_LOG=1` | every 30 s of real time: frames and PS2 frames a second, lightning bursts (count, length), cloud turn / spin a second, and each effect's steps / rolls that took effect a second (with `VCS_EFFECTS_TIMING=0`: the per-frame counts) |
| `VCS_PARTICLE_LOG=1` | every 10 s of game clock: AddParticle calls / passed per second by return address (`*` = throttled), and particles died per second and their mean lifetime by type |
| `VCS_TURN_LOG=<model>` | every ApplyTurnForce on vehicles of that model (212 = PCJ-600): caller, its change to the yaw / pitch rate (sum by caller to find a per-frame push); and every ApplyMoveForce (`[move]`): caller, the speed change in m/s, the caller's $s1 / $s2 (ApplyCollision's B / A) |
| `VCS_WHEEL_LOG=1` | each bike wheel's ProcessWheel inputs per frame: brake, grip, the contact's forward / sideways speed, wheel state |
| `VCS_COLL_LOG=1` | each ApplyCollisionAlt (FUN_0034D670) of the player's vehicle: the other entity, contact point, normal, speeds |
| `VCS_SCRIPT_TIMESTEP_LOG=1`, `VCS_SCRIPT_TIMESTEP_CHECK=1` | per scaled instruction every 2 s game time: runs, the game's amount vs applied; log each listed instruction found in a newly loaded mission |
| `VCS_PROFILE=s` | sampling profiler (guest functions + host symbols) |
| `VCS_PROFILE_LINES=name` | with `VCS_PROFILE`: source lines of the host functions whose name contains `name` |
| `VCS_PROFILE_RAW=<file>` | with `VCS_PROFILE` (Linux): the samples dladdr cannot name, appended as `module offset count` lines per report - for `llvm-symbolizer --obj=<module>` (anonymous namespaces, static libraries: gs_hw, the RHI; PERFORMANCE.md 27) |
| `PS2X_RENDER_THREAD_LOG=1`, `PS2X_RENDER_THREAD_AHEAD=n` | worker items / fences every 5 s; frames the game may run ahead (1) |
| `VCS_PROFILE_THREAD=RenderWorker` | `VCS_PROFILE` samples the render worker instead of the game thread |
| `VCS_WATCHDOG=s` | EE + IOP thread states |
| `VCS_WATCH=lo,hi[,val[,mask]]` | guest write watchpoint (rig `watch lo,hi[,val[,mask]]` arms it mid-run) |
| `VCS_WATCH_STACK=1`, `VCS_WATCH_STRIDE=stride,offset` | watch hits also list s2-s7 and the code addresses on the guest stack (callers); only writes to one field of every pool entry (e.g. `d20,1c8`: the peds' flags) |
| `VCS_TRACE_FILES=1` | game file API / inflate / GTAG relocation trace |
| `PS2X_LOG_MPG=1`, `PS2X_DUMP_MPG_DIR=d` | VU1 microcode uploads |
| `VCS_GS_STATS=s` | GS state histogram |
| `VCS_TRACE_IMMEDIATE=1` | callers of the Im2D / Im3D draw entries with their first arguments, counted every 5 s (which game code draws a primitive) |
| `VCS_TRACE_DELAY=1`, `VCS_TRACE_SOUND=1` | DelayThread calls; EE sound driver commands |
| `PS2X_TRACE_SPU=1`, `PS2X_TRACE_IOP_DMA=1` | IOP SPU2/DMA/interrupt tracing |
| `VCS_TRACE_SECTORS=1`, `VCS_TRACE_CELL=1` | world sector draw / current hex cell vs camera |
| `VCS_SECTOR_DIFF=1` | analysis: logs the world sector records whose draw changed since the frame before (`[sectordiff] shown / gone`, keyed by id and gid; game-internals.md 6u) |
| `VCS_SECTOR_PROBE=<file>` | analysis: the file's command, re-read every 200 ms - `list` logs the sector entries drawn (model index, position), a number skips that model index, `a-b` a range, commas several (game-internals.md 6o: which piece of the world a model is) |
| `VCS_RAIN_SPLASH_LOG=1` | the rain splashes on cars: each car at the gate (speed, rain, step) and each splash added (`src/game/vcs_rain_splash.cpp`) |
| `VCS_SECTOR_PATH=<gid,...>` | analysis: the sector draw's path for those model indices - pass 0 / 1 draws, callers, second draws from 0x241168 with the first's size and return (game-internals.md 6aa); `VCS_SECTOR_PATH_SKIP2=1` drops the second draw for them |
| `VCS_TRANSLUCENT_LOG=1` | analysis: the translucent list (FUN_0023E548) every 2 s, id / gid @ distance (game-internals.md 6aa) |
| `VCS_DUMP_RAM=s,s,...` | write EE RAM to ram_<s>.bin at those seconds |
| `PS2X_DMA_HIST=1` | VIF1 payload per MB of RAM every 5 s |
| `VCS_TRACE_PACKETS=1` | peak use of the game's DMA packet buffer |
| `VCS_SCAN_SECTOR_LOG=1` | the world scan's walker: every 2 s each row it visits with its first and last column (`[scan-sector] r<row>:<from>-<to>`; game-internals.md 6u) |
| `VCS_ALPHA_LOG=1` | every 2 s the entities that reached the sorted alpha list, as entity / model / distance (`[alpha-log]`; 6x) |
| `VCS_SCAN_REQUEST_LOG=1` | every 2 s the models the world scan found not loaded and asked the streaming for, with counts (`[scan-request]`) |
| F3 / F4, `PS2X_PERF_LOG=f.csv` | perf overlay / CSV recording (see CONTROLS.md); `python tools/perf_report.py f.csv`; since 2026-11-02 also `tex_create_us` (main thread making / releasing textures), `tex_kb`, `tex_decode_us` (the GS stage's decodes) and `host_max_ms` (the longest host frame within the game frame) |
| `VCS_TRACE_VISIBLE=1` | CCamera::IsSphereVisible: visible ratio every 5 s, samples with the camera-space point and the planes |
| `PS2X_HW_BLUR_HISTORY=0` | the motion blur reads the last picture at any frame rate (before 2026-11-13: no light trails above 30 fps), not the one a PS2 frame (33 ms) back |
| `PS2X_GPU_TIMING=1` | GPU time per frame by marker (D3D11 timestamp queries; a marker per draw, named by kind, target and texture), every 5 s |
| `PS2X_RHI_LOG_CREATES=1` | each texture of 256x256 or more as it is created (a target re-created every frame shows as a stream) |
| `PS2X_HW_DUMP_ALLVERTS=1` | the F12 draw log prints every vertex of every draw |
| `VCS_PROMPTS_DUMP=<file.png>` | each glyph atlas made, written over grey (to look at the glyphs) |
| `VCS_LODLIGHTS_LOG=1\|2` | Every 5 s: lights in range / drawn a frame, the cost, the camera and its matrices, how the origin was found (which kick's `0x6FE980` the cell matches, frames left out, TheCamera's distance from the drawn camera); 2: the cameras and depth layers of each world chain |
| `VCS_HD_PROBE=x,y,r`, `VCS_HD_TWINS=1`, `VCS_HD_DUPES=1`, `VCS_HD_OSC=1`, `VCS_HD_LATE=1` | Detailed city analysis: what each list build does with every record near a point; low-detail twins kept; detailed sectors drawn twice; sectors flipping state; detail first drawn close (willzmkv's, game-internals.md 6t) |
| `VCS_HD_DRAWCHECK=1`, `VCS_HD_PKTDEBUG=1`, `VCS_HD_DRAWMODE=n`, `VCS_HD_NODRAW=1`, `VCS_HD_FADE=<s>` | Detailed city packet checks (each drawn sector's packets walked; CALL targets checked against the free ring), draw-mode bisection, the extra sectors not drawn, the fade's length (0 by default since 2026-11-24: none; 1 as before) |
| `VCS_AIM_LOG=1` | a line per frame while aiming or firing (`[aim-log]`: fire, clip, state, target) and the player's SetFinishCallback calls - for timing the first shot |
| `PS2X_HW_MIP_COVERAGE_LOG=1` | each mip chain's alpha shares (clear / solid / covered) and per level the half-transparent share before and after |
| `PS2X_TRACE_PATH2_TAGS=1` | PATH2 (VIF DIRECT) packets by the shape of their first GIFtag, and the register sequence of A+D packets that draw, every 5 s (`[path2]`) |
| `VCS_RSL_SLOW_LOG=1` | kicks whose item resolve takes > 3 ms (items, references, bytes) and chains the render worker takes > 15 ms on |
| `PS2X_HW_FRONT_DRAW_LOG=<n>` | the first n draws the GS front end makes from GS primitives (PATH1 aside), with the GIF packet each came from |
| `PS2X_HW_PACKED_LOG=<n>` | the first n PATH2 packets the GS front end takes instead of the packed path (`submitPackedKick`), by their GIF tags; A+D packets only when they carry a vertex (NATIVE_RENDERER.md 5e) |
| `VCS_RSL_CENSUS=2` | the census names each tag left in the chain after the last hook point before it (hooked function and its caller) |
| `VCS_RSL_CENSUS=1` | every 5 s: what the VIF1 chain still carries outside marked blocks and items - top-level tags by DMA id, first VIFcode and data region, per chain (NATIVE_RENDERER.md step 5) |
| `VCS_RSL_SKIP=0`, `VCS_RSL_SKIP_VERIFY=1`, `VCS_RSL_SKIP_KINDS=<mask>` | copy every marked block; decide skips but copy anyway and check each against the recording it would have replayed; which kinds may be skipped (bit 0 world, 1 model, 2 model-b, 3 other call; default all) |
| `VCS_RSL_MEASURE=1` | with `VCS_RSL_WORLD_LOG`: per chain the bytes copied, the marked blocks and the distinct ones |
| `PS2X_HW_RT_LOG=1` | the render targets with their names (gsHwSetTargetRole), sizes and scales, every 5 s |
| `PS2X_HW_DUMP_STEPS=1` with F12 | the target after every full-screen draw or render-target read, as `hw_stepN_fbpF.ppm` (the reflection map: the first `_fbp420` file - the end-of-frame dump of FBP 420 is the bloom) |
| `VCS_TRACE_IM2D_DELAY=s`, `VCS_TRACE_IM2D_STACK=1` | start the Im2D trace after s seconds (default 30); print the guest stack's return addresses per call |
| `VCS_TRACE_HUDKEY=n` | log n 2D primitives the HUD classifier did not find (positions) |
| `VCS_TRACE_HUDFLICKER=1` | log every frame kick where the top-right HUD (clock, bars, weapon, money: elements above y 150 and right of x 470) changes its anchors or goes: `[hud-flicker] kick N: top right right,|gone (P prims; CHud::Draw D since the last change; this kick: C CHud::Draw, I Im2D, H HUD prims; game frame F)`. 2026-11-19: 3.5 min walking and driving at 16:9 with the user's HUD settings showed no change after loading (only around teleports) |
| `VCS_TRACE_HUDANCHOR=n` | log n frames of HUD elements (box, part: 1 radar / 2 centred text, anchor) and each text line's justify and rect, from `VCS_TRACE_IM2D_DELAY` on (`tools/hud_check.py`) |
| `PS2X_HW_DUMP_TEX=<key hex>` | write that decoded texture (colour + alpha PPM, keys from the F12 draw log) - analysis only, never commit |
| `PS2X_HW_HUD_LOG=1` | the renderer's HUD layers (per frame buffer, stale or not) and the output size, every 2 s |
| `PS2X_HW_HUD_WATCH=1` | `[hud-watch]` lines: a HUD layer made stale or restarted within its own frame (the draw that did it: bbox, texture, rgba) and each shown layer whose draw count changed |
| `PS2X_HW_HUD_WATCH=2` | as 1, and every HUD layer a scene draw makes stale: the layer's frame, the frame and kind of the draw (upload, clear, native, post, draw / target read) |
| `VCS_TRACE_HUDKEY_NEAR=1` | with `VCS_TRACE_HUDKEY=<n>`: only small 2D misses with a HUD vertex within 6 px (`[hud-key] near miss`) |
| `VCS_TRACE_IM2D=n`, `VCS_TRACE_IM2D_MARKERS=1..5` | log n Im2D calls (caller, primitive, vertices) / the 2D pass's calls, from 30 s on |
| `PS2X_HLE_STATS=1` | native draw counters; 0x0030 stage tables still on the VU1 every 10 s (+ one code / data sample each) |
| `VCS_TRACE_RSL=1` | which functions build the frame's packets: calls and bytes per frame per function, every 5 s (`[rsl]`; game-internals.md 6i) |
| `VCS_RSL_SHADOW=1` | RSL shadow draw list: each draw call checked against its tag in the frame's chain, 3D tags outside draws listed, each draw program's VU state checked against the draw's RSL state (`[rsl-shadow]`, `state (1b)`; not with `VCS_TRACE_RSL`) |
| `VCS_RSL_SHADOW_DUMP=n`, `VCS_RSL_SHADOW_FIND=1` | with `VCS_RSL_SHADOW`: n samples of draw state + VU memory (`rsl_shadow_NNN.bin`); where in guest RAM mismatching VU rows are |
| `PS2X_CHAIN_CENSUS=1` | the VIF1 chain by tag location / id / data source: tags and quadwords per chain, every 5 s (`[chain]`) |
| `VCS_PROFILE_GUEST_FILE=<path>` | with `VCS_PROFILE`: every guest function's samples per report window, appended (for sums by subsystem) |
| `VCS_PROFILE_SPIKES=<ms>` | with `VCS_PROFILE`: a frame longer than <ms> gets its own report (`[spike] t=... ms frame`: its samples by guest function / host symbol, with call chains when `VCS_PROFILE_CALLERS` matches); `VCS_PROFILE_THREAD` may list several threads (`GameThread,RenderWorker,GsStage`) |
| `PS2X_WAIT_LOG=<ms>` | the EE scheduler logs waits longer than <ms> (pacing the EE clock to a deadline, or idle) with every guest thread's state, wait reason and pc / ra |
| `PS2X_HW_LOG_PIPELINES=1` | each GS draw pipeline as it is made, with the time it took |
| `PS2X_WAIT_LOG_MAX=<n>` | with `PS2X_WAIT_LOG`: log up to n waits (300) |
| `PS2X_FRAME_STATS=0` | the brightness probe off even with the control channel (its GPU read-back each host frame hides GPU-side hitches; tools/cruise.py) |
| `VCS_PROFILE_CALLERS=name[,name]` | with `VCS_PROFILE`: for samples in host functions whose name contains one of these, the unwound call chain up to the first guest function (`called from <sampled function> < <caller> ...`; an unwind fault ends the chain, not the process) |
| `PS2X_HLE_DUMP_IMAGES=1` | write the code and data of the first 0x02c0 shine packet of each code image (`shine_<hash>_*.bin`) |
| `PS2X_HW_DRAW_SOURCES=1`, rig `gsdraws [reset]` | draws still made from GS primitives by kind and source, per frame (logged every 5 s / on request); totals always in the perf line (`gs_draws` ...) |
| `PS2X_CLIP_DUMP=dir[,n]` | with `PS2X_HLE_VERIFY=1`: write n clipped packets (VU memory + the VU's kicks) for offline checks |
| `PS2X_TRACE_VU0=1`, `PS2X_TRACE_VU1=1`, `PS2X_VU1_STAT=1` | VU program statistics |
| `VCS_COUNT_CALLS=addr,...` | calls per 5 s of guest functions |
| `VCS_RWATCH=lo,hi` | which code reads a guest range |
| `PS2X_HW_DUMP=<frame>` | dump HW render targets + display as PPM |
| `PS2X_HW_DUMP_KEY=1` | F12 does the same for the next frame with draws (the draw log on stderr). Off by default since 2026-11-10: F12 is the screenshot / record key of Steam, Bandicam and others (GitHub issue 89) |
| `PS2X_RHI_STATS=1` | Vulkan: draws, descriptor writes, passes, suspended passes, barriers, uploads, CPU waits per frame, and input to GPU done (avg / p50 / p95) every 5 s; gs_hw: the input delay by stage |
| `PS2X_RHI_LOG_MEMORY=1` | Vulkan: every device memory allocation / free VMA makes, with its size and time |
| `PS2X_HLE_STATS=1` | stage tables the native handler passes over |
| `PS2X_FRAME_STATS=1` | brightness probe without the control channel (black / dip frames in the perf line and log) |
| `VCS_TRACE_TELEPORT=1` | log every ped teleport (FUN_0020b3d8) with its caller |
| `VCS_TRACE_PED_REMOVE=1` | log every ped flagged for removal (FlagToDestroy, FUN_00210780) and deleted (FUN_00198408): handle, position, model, created-by, flags, last script, callers |
| `VCS_HD_DRAWDIFF=1`, `VCS_HD_FREE_DELAY=<frames>`, `VCS_HD_GLOW=1`, `VCS_HD_GLOWID=<n>` | Detailed city analysis: the sector ids drawn each frame compared with the frame before; frames before freed memory is reused; the low-detail city's night lights alone (experimental) and where they are drawn from |
| `PS2X_HW_LOG_DROPS=1` | each render target dropped, with why |
| `PS2X_HW_SKIP=<mask>` | diagnostics: 1 no draws that read a render target, 2 no untextured full-screen draws, 4 nothing but native draws |
| `PS2X_HW_DUMP_BATCHES=<n>` | a dump (F12, `drawdump`) lists n batches in a row |
| `PS2X_FRAME_DUMP_DIR=<dir>` | with the brightness probe: the pictures of a black run or a dip, and what was drawn |
| `PS2X_DUMP_CHAIN=<n>`, `PS2X_CHAIN_LOG_REFUSED=<n>` | every tag of the n-th VIF1 chain; the first n marks the chain walker refused |
| `PS2X_TRACE_VIF=1`, `PS2X_TRACE_DMA_RANGE=lo,hi` | the first VIF / DMA kicks; chain tags and payloads inside a guest range |
| `PS2X_TRACE_PAD=1`, `PS2X_TRACE_PRMODE=1` | each change of what the game reads from the pad; PRMODECONT changes |
| `PS2X_LOG_MPG_SOURCES=1` | each VU1 microcode upload's source, for game/vcs/vu1_uploads.txt |
| `PS2X_VU0_DUMP=<start hex>`, `PS2X_VU1_DUMP=<...>` | a VU program's code and data memory written to a file |
| `VCS_TRACE_BOXCLIP=1`, `VCS_TRACE_DMASEND=1`, `VCS_EXPERIMENT_NOCLIP=1` | the sector box clip's inputs; sceDmaSend's callers; every sector box "fully inside" (timing only) |
| `VCS_WATCH_MAX=<n>` | watchpoint hits logged (50) |
| `VCS_CRASH_FIRST_CHANCE=1` | first-chance exceptions logged too |

## Commands

| Switch | Effect |
|---|---|
| `python tools/rig.py burst DIR N` | the next N presented frames as DIR/burst_NNNN.png + DIR/burst.txt (shape, the renderer's batch) |
| `memstate`, `hdworld`, `hdpairs`, `hdcompare`, `skipextra`, `keeplod` (gamectl / rig commands) | The heaps above 32 MB: streaming / main / sector packet heap (base, size, in use), the cap's skipped calls; the detailed city's state, its pairs, a comparison with the game's list, sector ids left out / low-detail kept (game-internals.md 6t) |
| `python tools/cruise.py run OUT [ENV=VAL ...]` | the stutter rig: the car along a fixed route at 144 km/h, the per-frame CSV and a hitch report (PERFORMANCE.md 21) |
| control command `drawdump` | the same as F12's dump without the key (F12 is also the fork's quick save, which a test run must not take): `rig.Game.cmd("drawdump")` |
| `python tools/run.py N name --hidden` + `python tools/gamectl.py ...` | hidden test run driven over the control channel |
| `python tools/gamectl.py gameinfo` | the F3 game-state panel's lines: player (position, heading, state, health), vehicle, camera, clock / area / pauses, pools, scripts |
| `python tools/scenes.py capture OUT` / `compare REF NEW` | reference scenes (screenshots + perf) from an empty card; diff two captures |
| `python tools/rig.py start --save DIR`, `python tools/rig.py <command>` | automation rig: start from a card copy; peek / poke / findvec / dump / scm / scripts / player / pause |
| `python tools/tour.py [OUT] [--step 250] [--every K]` | world tour over the map (classes, map.png, screenshots, perf) |
| `python tools/missions.py [OUT] [--only 45,46]`, `python tools/drive.py [OUT]` | mission smoke test; drive loop |
| `python tools/regress.py [OUT] [--quick] [--set-baseline]` | regression suite against build/regress/baseline |
| `python tools/vudis.py code.bin --start 0x30 --to-ebit` | VU microcode disassembler |
| `python tools/sendkey.py Return`, `python tools/screenshot.py f.png` | key press / screenshot (control channel if open, else the window) |
| `python tools/eedis.py <elf> <addr or name>` | EE disassembly with function names |
| `python tools/minidbg.py <exe> <iso>` | catch fail-fast crashes with a stack |
