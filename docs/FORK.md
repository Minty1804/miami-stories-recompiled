# Every feature and change, in detail

This fork's name is **Miami Stories Recompiled** (since 2026-12-09: the README's title, the game's and the launcher's
windows, the release files; the folders, `vcs.exe`, `vcs.ini` and the save folder `VCSRecomp` kept their names).

Every change since the port this grew from ([gothamor/gta-vcs-recomp](https://github.com/gothamor/gta-vcs-recomp),
*upstream* in the tables): what it was like there, what it is here, where the setting is (page > section > setting in the F2 menu) and its default. The
README has the short list; who made what is in its Credits and in [FORK_IMPORTS.md](FORK_IMPORTS.md). How each change
works: [game-internals.md](game-internals.md) and [DECISIONS.md](DECISIONS.md).

The project goes its own way since 2026-12-14: what upstream does next is looked at and taken when it is useful, not
followed (DECISIONS.md).

## The settings menu (F2)

| Change | Upstream | This fork |
|---|---|---|
| **Its look** | A light window | Black and Rockstar orange, laid out like a launcher's settings (the Rockstar Games Launcher and zro's [Ignition](https://github.com/zro-zro-zro-zro/Ignition) as references: colours and arrangement only): a black sidebar with the pages in groups - *Video* (Display, Graphics, World Detail), *Game* (Gameplay, Audio), *Controls* (Keyboard & Mouse, Gamepad), *Extras* (Mods, Advanced) -, the page's title and what it holds, each section a card of rows; switches, segmented choices (the chosen one filled orange), sliders, key fields with *Primary* / *Secondary* over them, the presets as a grid of tiles; the selected setting's help in a fixed panel and the keys as key caps (the gamepad's when one is connected). F5's trainer and the weapon wheel in the same colours (2026-12-09) |
| **Its order** | - | *Presets* first on Display; *When in the background* under *Display > Screen*; *Weapon and radio switching* and *Wheel slows the game* under *Game > Weapon wheel* (the wheel's key stays in *Keyboard > Shortcuts*). The pages' names in the menu are its own (Game is *Gameplay*, World *World Detail*, Keyboard *Keyboard & Mouse*); vcs.ini and the tools keep the registry's |

## Graphics

| | Upstream | This fork |
|---|---|---|
| **Texture packs** | Not supported | HD packs made for PCSX2 work as they are (below). *Graphics > Texture packs*, on by default |
| **Fog** | The game's fog as it is | *Graphics > Fog*: **Fog distance** 10-175% (175% by default: the city further, the world's edge still hidden; 100% is the original) and **Haze distance** 0-300% (100%) |
| **Exposure** | The game's brightness as it is | *Graphics > Image quality > Exposure*, 50-200% (100%, the original): shadows open up, white stays white, the HUD keeps its colours |
| **Sky at dusk** | The sky's gradient shows colour bands | Broken up by a fine dither (always on) |
| **Trails** | The blurred trails / colour pass at the PS2's resolution | *Graphics > Effects > Sharp trails*: drawn at full resolution, without the blur (off by default) |
| **Car reflections** | Car paint reflects a 128x128 copy of the picture | Paint reads that copy at the game's resolution, every pixel of it filtered - finer, steadier reflections on curved panels above 1x (always on since 2026-12-09, no setting; `VCS_REFLECTIONS_HD=0` for a run; [game-internals 6g](game-internals.md)) |
| **Graphics API** | Direct3D 11 (Vulkan on Linux) | *Graphics > Graphics API*: **D3D12** too, less processor time per draw; its compiled pipelines kept between runs, so a place seen before has no compile hitch (D3D11 by default) |
| **Presets** | Authentic, Balanced | *Display > Presets*: **For this PC**, **Low**, **Medium**, **High**, **Ultra**, from your card, processor and memory; a new install starts with For this PC's pick (your own settings are never changed) |

**Texture packs.** Put the pack's `SLUS-21590` folder into a `textures` folder next to the game, so the images end up
in `build\textures\SLUS-21590\replacements\` (sub-folders are fine): PCSX2's own layout and names, so packs need no
conversion. PNG and DDS (BC1 / BC3 / BC7) work; DDS goes to the graphics card compressed where nothing is lost (a
third of the memory). Images load in the background: a texture looks original for a moment, then switches. Tested with
a 6,279-file BC7 pack: 99% of the city's textures replaced, no change in frame rate. *Advanced > Diagnostics > Dump
textures* writes every texture the game draws to `textures\SLUS-21590\dumps\`, for making a pack. Not supported yet:
PCSX2's region (`-r<w>x<h>-`) and mip-level (`-mip<n>`) file names (skipped and counted in the log).

## World and draw distance

| | Upstream | This fork |
|---|---|---|
| **Detailed city distance** | Past the nearest cells the city is its low-detail model | *World > Draw distance*: the detailed buildings of neighbouring cells instead, in memory beyond the PS2's 32 MB (Original by default) |
| **Pedestrian distance** | People appear 35-60 m away | *World > Draw distance*, up to 200% (100% by default); people are drawn as far as they live: the game's 70 m draw cut for peds grows with this setting when it is above the draw distance (`VCS_PED_DRAW_FOLLOW=0`: the cut follows the draw distance only) |
| **Car distance** | Traffic about 110 m ahead, parked cars 160 m | *World > Draw distance*, up to twice as far, parked cars too (100% by default) |
| **Empire businesses at a distance** | A business (yours or a gang's) is a flat low-detail block until 200 m away (x and y) and gone past 400 m, whatever the draw distance; its parked cars appear only within 110 m | The building follows *Draw distance* (600 m / 1200 m at 300%), its cars *Car distance* (220 m at 200%); 100% is the original ([game-internals 12i](game-internals.md)) |
| **Cars' detail at a distance** | Low-detail model at 70 m, gone at 100 m, whatever the draw distance | Grows with the draw distance (140 m / 200 m at 200%; always on) |
| **Far palms** | With a texture pack or anisotropic filtering, far fronds look see-through | As solid as up close (always on) |
| **Far palms fading out** | Far palms fade with distance: at long draw distances rows look like ghosts | Far palms stay solid until the fog has nearly covered them (always on since 2026-12-09, no setting; `VCS_SOLID_FAR_PALMS=0` for a run) |
| **The Flatbed's timber** | The truck's load of planks has no collision: one walks through it | Solid for people on foot (always on; `VCS_FLATBED_LOAD=0` for a run) |
| **Far fences** | A chain-link fence far away turns into a band of sky | Shows what is behind it (always on) |
| **Far view from interiors** | Inside, the camera sees half as far: towers through a window show only while aiming | The city stays in view (always on) |
| **Distant lights** | Street lights vanish past their short corona distance | *World > Details*: Project2DFX's far lights glow over the city at night, ~4,400 of them, hidden behind buildings (off by default; the build downloads the light table, MIT); softer than the mod's since 2026-12-02: smaller growth with distance, a haze, and crowds of lights dimmed so a far row or block never turns into one blob |
| **Gang business lights** | At night only the gangs' Empire business you stand within 70 m of has its lights on: the others stay dark until you walk up | Every gang business in view (the building's detail distance) gets its lights, made as the game makes them (always on; `VCS_EMPIRE_LIGHTS=0` = the game's way; [game-internals 12j](game-internals.md)) |
| **Character shadows** | Always on | *World > Details > Disable character shadows* (off by default: the shadows as the game has them) |
| **Thrown weapon trails** | A grenade or molotov in flight leaves a streak | *World > Details > Disable thrown weapon trails* on: no streak behind them (off by default: the game's streak) |
| **Far limit** | The city ends at a flat wall 2 km ahead: far towers lose and regain parts as the camera turns | A round far limit, the same distance every way, with the fog by distance (always on since 2026-12-09, no setting; `VCS_ROUND_FAR=0` for a run) |
| **Vehicle shadow distance** | The shadow under cars and bikes shows only within 18 m of the camera | *World > Details*, up to 500% (90 m; 100% by default) |
| **People out of view** | Anyone more than 20 m away is removed as soon as they are off screen: look back and the street has other people or nobody | They go only at the in-view distance, 51-65 m (always on since 2026-12-09, no setting; `VCS_KEEP_PEDS_OUT_OF_VIEW=0` for a run) |
| **Cars out of view** | Traffic more than 22 m away is removed soon after it is off screen, any car beyond 60 m | Only at the in-view 160 m (x Car distance); wrecks still cleared (always on since 2026-12-09, no setting; `VCS_KEEP_CARS_OUT_OF_VIEW=0` for a run) |
| **Traffic while wanted** | Every police car takes a traffic car's place: with a few patrol cars after you the streets empty | *World > Traffic and people > Traffic while wanted*: police cars no longer count against the traffic limit; while they are out the vehicle pool keeps a smaller reserve (10 free slots instead of 16) to make room for them (off by default) |
| **Plane trails** | The decorative planes leave white contrails across the sky | *World > Details > Disable plane trails* on: no contrails (off by default: the game's contrails) |
| **Buildings out of the fog** | Some far buildings, drawn last, stand clear before the fogged skyline | Fogged as the rest (always on; `VCS_FOG_ALL=0` for a run; [game-internals 6r](game-internals.md)) |
| **Cables and masts from afar** | Ships' cables break into crawling dashes, and above the PS2's resolution things before the sky have a double beside them | Whole lines, one of each (always on; `VCS_THIN_WIRES=0`, `PS2X_HW_SKY_COPY=0`; [game-internals 6ac](game-internals.md)) |
| **Clouds** | With wind, the clouds turn one way or the other depending on where the camera looks | The camera's direction no longer turns them (always on since 2026-12-10, no setting; `VCS_CLOUDS_FIXED=0` for a run) ([game-internals 4](game-internals.md)) |
| **Headlight streaks** | The streaks through car lights cross walls | Tested for sight against buildings, vehicles, people and, since 2026-12-10, objects (walls, fences, sheds placed as objects): always on, `VCS_STREAK_LOS=0` = the game's |
| **Water** | A clear sea that shows the empty sea floor | *World > Details > Water*: Deep - less see-through and a little darker, as in GTA San Andreas, still following the hour and the weather (Original by default) - [game-internals 6ab](game-internals.md) |
| **Streaming memory** | The PS2's streaming buffer | *World > Memory*: 12 / 20 / 30 MB instead of the PS2's 5.4 MB: more different cars in traffic, fewer models read again (PS2 by default) |

## Controls

| | Upstream | This fork |
|---|---|---|
| **Keyboard scheme** | A key per PS2 button (Shift for Cross, Q for L1...) | The PC games' scheme: an action per key by situation (W walks on foot and accelerates in a car, Shift sprints / honks), Vice City's default keys, every key rebindable |
| **Controls menu** | Keys and buttons set by PS2 button | By action, as in San Andreas, for keyboard and gamepad: *On foot*, *Fighting*, *Vehicle*, *Aircraft* (helicopters and planes have their own: climb, turn, bank), *All situations*, *Mouse*, *Menus and pause*, *Shortcuts* |
| **Button prompts** | Always the PS2's buttons | *Game > Button prompts*: the glyphs of the device you use, and the key of the action that works there (shops: W / A / S / D, Space buys) (Original by default); **Icon style**: Kenney's Input Prompts or the classic drawn ones |
| **Reload key** | None: the gun reloads when the clip runs out | **R** reloads with the game's animation, in a vehicle too (at once, even during a drive-by). Gamepad: no button by default |
| **Getting out of a car** | Exit while rolling only brakes; with the gas held you never get out | One press of F: the car brakes to a stop first. *Keyboard > Vehicle > Tap to exit a vehicle* (off: as on the PS2) |
| **Walk on a diagonal** | *Walk* + two direction keys left Vic standing | He walks diagonally (always on) |
| **On-foot camera** | Swings back behind Vic against your mouse as soon as he moves | *Keyboard > Mouse*: stays where the mouse put it for Off / 1-5 s / Always (2 s by default; only after a mouse turn) |
| **Camera and people behind Vic** | With the mouse, someone walking between Vic and the camera pulled it in to them and let it go, a zoom in and out | With the keyboard and mouse the camera is no longer pulled in by people (walls, cars and objects still pull it in); a person it passes through is hidden as in the game (always on; `VCS_FOOTCAM_PEDS=1` = as before; [game-internals 12b](game-internals.md)) |

## Combat

| | Upstream | This fork |
|---|---|---|
| **Shooting while driving** | The PS2's drive-by: SMGs only, to the side you look | *Game > Combat > Drive-by aiming*: Manual (the default, with free aim) - hold the right mouse button (fixed) to aim a pistol or SMG from the driver's seat of a car, a motorcycle, the BMX, the quad or the jet ski (in a car Vic leans out of the window with the game's own passenger animations, the gun on the aim all the way round; on the others he holds the gun out toward the aim), with the circle of free aim on foot, Look left / right off there; Original - the PS2's, with its look keys shown under the choice. The wheel switches guns (or the radio: *Keyboard > Mouse > Mouse wheel in a vehicle*) |
| **Headshots** | Most guns need several shots to the head | *Game > Combat > Headshots always kill* (on by default); other hits as before |
| **Aim speed** | Vic raises the gun about 0.2 s after the button | *Game > Combat*: Fast (2/3 of the time, the default) or Faster (half); the game's own speed is no choice since 2026-12-09 (`VCS_AIM_SPEED=1` for a run) |
| **Aiming circle** | The game's large circle | *Game > Combat*: Original, Small (a dot the guns hit), Spread (the shotgun's real spread) (Original by default) |
| **Keep aiming when hit** | A hit while the gun reloads (a shotgun: after every shot) plays the reload and takes the gun down for ~1 s | The gun stays up and the shots go on; a clip run dry still reloads with its animation (always on since 2026-12-09, no setting; `VCS_KEEP_AIM=0` for a run; [game-internals 12c](game-internals.md)) |
| **Free aim up close** | A man right next to you swung the gun instead of being shot; pellets left from the gun, not the circle | Every gun fires up close; pellets spread around the circle (always on) |
| **Free aim straight up** | The SMG, assault rifle, AK and M249 aimed steeply up fired ahead, where the barrel pointed | The shot goes through the circle with every gun (always on; [game-internals 12c](game-internals.md)) |
| **First shot of the Mac 10 / Micro SMG** | About half a second after you press fire | At once (always on) |
| **Aim after a jump or sprint** | Up to a second late | The frame the landing or sprint ends (always on) |

## Cutscenes, map and saving

| | Upstream | This fork |
|---|---|---|
| **Cutscenes in widescreen** | People the scene keeps off screen stand waiting at the edges; the sky dark grey while a scene fades in | *Display > Cutscenes > Cutscene framing*: the PS2's framing by default (PS2 / Wide); the sky fades in with the scene (always on) |
| **GPS route** | Only the blip to follow | *Game > Map and saving*: a line along the roads to the mission's target, and a red one to your own target on the pause map, on the radar and the map; avoids water, picks the right level where roads cross over (Off / In a vehicle / Always; off by default) - [docs/mods/GPS_ROUTE.md](mods/GPS_ROUTE.md) |
| **Subtitles** | The game's letters | *Game > Subtitles*: **Oswald** for the subtitles, mission text and help boxes - sharp at any resolution, with size, outline, shadow, a box behind each line and white text as options (Original by default) |
| **Radar range and zoom-out** | The radar shows ~100 m on foot, up to ~250 m in a fast car | *Game > Map and saving*: Radar range 100 - 300 % (100 % the original, the default); **M** (*Keyboard > Shortcuts*) zooms it out for a few seconds (Radar zoom-out 150 - 600 %, 1 - 20 s; press again to come back), as in the later games; the map's tiles drawn as far as the radar reaches - game-internals.md 12h |
| **Effects distance** | Rain splashes on cars are seen to 15 m, car lights on the wet road to 55 m, litter on the ground to 23 m, the airliners to 300 m | *World > Draw distance > Effects distance*: Far (the default: 50, 160 and 60 m, the litter as dense; the airliners 2000 m, their lights at night as far) or Original ([game-internals 12n, 12p](game-internals.md)) |
| **Airliners** | Three on one path | *World > Traffic and people > Airliners*: Original, Twice as often (the default) or Three times, from the next game loaded ([game-internals 12p](game-internals.md)) |
| **Different cars** | 12 vehicle models loaded at most, police included: the same 6-9 in the traffic | With Streaming memory above the PS2's, about twice as many at once, those not on the street first (always on; `VCS_TRAFFIC_MODELS=0` for a run; [game-internals 12m](game-internals.md)) |
| **Rain on moving cars** | Rain splashes on a car only below 20 km/h | At any speed, each splash moving with the car (always on, no setting; `VCS_RAIN_MOVING_CARS=0` for a run; [game-internals 4](game-internals.md)) |
| **Longer loading screen** | The start-up loading screen goes as soon as the game has loaded | *Game > Start-up > Loading screen: extra seconds*: it stays on screen from the start-up load to the game - the memory card's messages and the save's load go on behind it - and 3 - 60 s more, a new artwork every 3 s in the game's own order, with the game's theme (AUDIO\MUSIC\THEME.VB) playing at the music volume - the game has no loading music; Enter, Space, Escape, Cross or Start ends it. Load Game from the menu has no artwork in the game ("Loading..." over black) and is not held (Off by default; the idea of the GTA IV mod IV Longer Loading Screen). The artworks no longer flash past: each is up for 3 s, while the save loads too (with Off, one artwork until the game is in; `VCS_LOADING_ARTWORKS=0` = the game's) |
| **Quick save** | Saving only at a safehouse | *Game > Map and saving*: **F12** (*Keyboard > Shortcuts*) opens the game's Save menu anywhere outside a mission; loading puts you back there, in your car or next to it, with your wanted level; optionally the menu comes up after each mission passed (off by default) - [docs/mods/QUICKSAVE.md](mods/QUICKSAVE.md) |
| **Weapon / radio wheel** | Weapons and stations one step at a time | *Keyboard > Shortcuts > Weapon / radio wheel* (Tab by default; a quick press of Tab is still Pick up weapon): hold it for a wheel as in GTA V - on foot your ten weapon slots with their ammo, in a vehicle the nine stations and Radio Off by the game's own names; point with the mouse, let go to take one. The weapons show their HUD icons, the stations the pause menu's logos (from the start: inflated from the game's own compressed copy, 2026-12-09) - the texture pack's when one has them, else the game's enlarged to 256 x 256 (bicubic) so they stay sharp; the picture loses its colour while it is open, as in GTA V. The game runs at a quarter speed while it is open (*Wheel slows the game*, on). *Game > Weapon wheel > Weapon and radio switching*: Wheel (the default: the keys and the mouse wheel no longer switch weapons or stations) or Original (no wheel, the game's keys). A quick press of Tab no longer puts the camera behind Vic (*Camera behind Vic*, its own key, unbound). Keyboard and mouse only (the idea of LSDCXX's Weapon Wheel for PC Vice City; [game-internals 12k](game-internals.md)) |

## Performance and fixes (always on)

- Less work per frame in the D3D11 renderer: state sent to the driver only when it changes, half the draw calls
  (neighbouring draws joined, exact where a draw takes two passes), additive pixels that add nothing skipped (the
  helicopter's and hovercraft's dust and glow).
- Runtime speed-ups (VIF1 unpacking, the GS stage's queue and lock, palette hashing, upload bookkeeping) and a GS crash
  fix from the LCS port.
- The HUD: 2D drawn after the HUD no longer drops it (the flicker in the rain), HUD glyphs keep their corners, no money
  digit thrown to the side for a frame.
- Texture packs: no stutter when an HD image comes back into view (each keeps its GPU texture, in a cache sized by the
  card's memory).
- The detailed city: Downtown's construction building keeps its blue glass.
- No dark line down the middle of people's faces (anisotropic filtering, texture packs, MSAA): neither the filter nor
  the pixels on a triangle's edge read past the edge of the head texture any more.
- Objects near the top and bottom of the picture (a dish on a roof, a lamp's head) no longer come and go as the camera
  tilts: the game's own vertical culling ended about an eighth inside the picture.
- Parked cars no longer go light above 30 fps: running into an empty car shoved it along at nearly the player's speed
  at 144 fps (a ped's push came once a frame); it is now pushed as hard per second as at 30 (`VCS_PHYSICS_TIMESTEP=0`
  switches it back with the game's other per-frame vehicle physics).
- Traffic at a raised Car distance: the car spawner no longer builds cars only to throw them away (86 - 88 % of them
  in Little Havana at 200 %).
- From NicoWayne95's LCS Recomp v0.3.0: the pad's vibration stops when the window loses the focus, when the game quits
  and when the game stops renewing it (it could run on for good); the native mesh cache lets go of 1/16 at a time
  instead of a quarter (fewer buffers released in one frame driving into a new area); texture helper threads follow
  the processor (2 - 6); the EE scheduler's checkpoint takes no lock when nothing is due; the card backup before a save
  is written off the game thread. Each has a switch back ([SWITCHES.md](SWITCHES.md)).
- Also from NicoWayne95's LCS Recomp v0.3.0 (2026-11-27), the larger ones, re-done on our code: texture pixels go to
  the GS stage by reference instead of three copies, found again without hashing when they come from a recording or a
  shared raster copy, and the items' raster uploads are no longer copied at every kick (~2 MB a frame on the game
  thread); a CLUT load the same as the last one, an upload the GS already holds and an upload over the same layout
  cost no bookkeeping; vehicles' and props' rigid meshes are built once and shared, with a faster key, a remembered
  code check and a box clip test; car paint's reflection pass is native (both passes through one vertex program, so
  no stripes); zlib calls made before are played back, also in the next session (`<data>/cache/inflate_cache.bin`:
  ~40 - 50 ms off a launch's ~80 ms of inflate, and areas streamed again in a session). Each has a switch back and a verify mode ([SWITCHES.md](SWITCHES.md); FORK_IMPORTS rows 62 - 66).

## Mods

| | Upstream | This fork |
|---|---|---|
| **Mod loader** | None | `modloader/` next to the game, one folder per mod, PC GTA's Mod Loader `modloader.ini` (priorities, ignores); *Mods* in F2: Load mods, a switch and a priority per mod, applied while the game runs (on by default; with no mods it does nothing) |
| **What a mod can hold** | - | PCSX2-named textures (as a texture pack); VCS's own files by name (`admiral.mdl`, `ENGLISH.GXT`, `MAIN.SCM`), any size; PC Vice City cars (`.dff` + `.txd`) and VC / SA weapons, converted while the game loads - [MODS.md](MODS.md) |
| **Cutscene characters** | Gameplay models: mitten hands, plain faces | `python tools/csped.py build` makes a mod from your disc: Vic's 14 outfits and 22 story characters (`--skip 'plr*'`: all but Vic) drawn in gameplay with their cutscene meshes (faces, fingers) on the gameplay bones; switched in *Mods* like any other - [MODS.md](MODS.md) |

