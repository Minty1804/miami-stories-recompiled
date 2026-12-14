# The settings menu and widescreen

Two parts that grew together: the settings (a registry, `vcs.ini`, the F2 menu) and everything that makes the picture
fit another shape than 4:3. What the settings do for the player is in [FORK.md](FORK.md) (what is ours), below
("The port's own settings") and, for the controls, in [CONTROLS.md](CONTROLS.md).

## The registry

`src/settings/settings.{h,cpp}`. A setting is declared once with `settings::add(Spec)`; the menu draws whatever is
registered, so a new setting needs no menu code. Values are ints.

- **Types**: Toggle, Choice, Integer, Key, Action (a button; `confirm` asks for a second click). `Apply::Live` or
  `Apply::Restart` (internal resolution, MSAA, texture filtering, graphics API, graphics card).
- **vcs.ini** (next to `vcs.exe`) keeps unknown lines and comments; only values that differ from the default are
  added; written to a temporary file and renamed. `alias` reads an older key (`aliasInverted`: one that meant the
  opposite). Keys don't follow the menu: a setting can change page, label or section without touching a player's file.
- **Environment overrides** (`env`): win for one run, shown greyed out with the variable's name, never written back.
  Hidden test runs never rewrite vcs.ini (`settings::keepFile`).
- **`locked`**: another setting decides this one for now (the cutscene bars at 4:3). The row is greyed out and shows
  `lockedValue`; the saved value stays and applies again later. **`shown`**: the row is there only when it matters.
- **Keys**: `group` (exclusive keys: a control's binding takes the key from another control; a menu key is never
  taken), `optional` (may be unbound), `partner` (the second slot in the same row), `mirror` (the same binding shown in
  a second place).
- `settings::state` / `setState` keep text in vcs.ini without a menu entry: the window's place (`window.*`, relative to
  its monitor, so it survives a change of monitors).
- The control channel's `settings` lists every setting (key, page, section, label, type, default, value, hidden);
  `setting <key> [value]` reads or changes one.

## The pages

The order is a list of its own, `settings::setLayout` in `src/main.cpp`; pages and sections missing from it follow in
registration order.

| Page (shown as) | Sections |
|---|---|
| Display | Presets, Screen, Cutscenes, Frame rate |
| Graphics | Image quality, Effects, Fog, Texture packs, Renderer |
| World (World Detail) | Draw distance, Traffic and people, Details, Memory |
| Game (Gameplay) | Combat, Weapon wheel, Map and saving, Button prompts, Subtitles, Start-up |
| Audio | Volume, Output |
| Keyboard (Keyboard & Mouse) | On foot, Fighting, Vehicle, Aircraft, All situations, Mouse, Menus and pause, Shortcuts |
| Gamepad | On foot, Fighting, Vehicle, Aircraft, All situations, Sticks and triggers, Vibration |
| Mods | Mod loader, Installed mods, Folder |
| Advanced | Diagnostics, Reset |

- **Presets** (Display, first): Authentic (PS2), Balanced, For this PC, Low, Medium, High, Ultra. They set the picture
  and frame-rate settings only; window mode, controls and sound stay.
- **Audio**: the master and movie volumes are ours (squared to a gain, so the steps sound even); music and effects are
  the game's own levels (its pause menu's sliders), changed from either side (game-internals.md 9c).
- **Full screen** (Display > Screen > Window mode, the default; Alt+Enter): borderless at the desktop's resolution on
  the window's monitor, no mode change. The window's place stays the windowed one. The cursor hides after 2 s.

## The port's own settings

The ones FORK.md doesn't have, since they came with the port:

| Setting | Values (the default in bold) |
|---|---|
| Display > Screen | *Window mode*, *Aspect ratio* (**4:3** to 32:9, Match window), *HUD* (**4:3 in the middle**, stretched, at the edges), *When in the background* (**keep running**, mute, pause) |
| Display > Frame rate | *Frame rate cap* (**60**; 30 is the original, at most 240), *Vertical sync* (**off**: each frame at once, never torn; on; off with tearing, for G-Sync / FreeSync), *Show frame rate* (**off**) |
| Graphics > Image quality | *Internal resolution* (**1x** - 8x, Match window), *Anti-aliasing (MSAA)* (**off**, 2x - 8x), *Texture filtering* (**the original**, anisotropic 2x - 16x) |
| Graphics > Effects | *Lighter effects above 30 fps* (**off**): trails, smoke, rain, lightning and shake once a frame, as the port first drew them, instead of as long and as dense as on the PS2 |
| World > Traffic and people | *Traffic density*, *Pedestrian density* (**100 %**, up to 300 %) - game-internals.md 6o / 12d |
| World > Draw distance | *Draw distance* (**100 %**, up to 300 %) |
| Game > Combat | *Drive-by fire rate*: **as on the PS2** (30 shots a second) or the gun's own - game-internals.md 12c |
| Game > Start-up | *Skip intro movies* (**off**) |
| Audio | *Master volume* (**100 %**), *Music volume* (**63 %**), *Sound effects volume* (**88 %**), *Movie volume* (**100 %**), *Speakers* (**stereo**, mono, swapped) |
| Advanced | *Performance overlay* (F3), *Reset all settings* (a second click confirms) |

## Menu v2

How the menu (`src/ui/settings_menu.cpp`, Dear ImGui drawn in the runtime's debug-UI callback) behaves. F2 or Back +
Start opens and closes it; the game runs on behind it and gets no input until every key and button is let go
(`ps2control::setGameInputBlocked`).

- **Nothing changes size with the selection or the page.** The window's size comes from the viewport only and the
  help area always has the same height. A window that fitted its contents moved the rows under a still mouse, which
  changed the hovered row, which changed the size again; clicks were lost between the two layouts.
- **The help is sticky**: the row last hovered (only when the mouse moves) or navigated to.
- **The whole row is the hit area**; a click anywhere on a toggle's row flips it.
- A key capture waits until every key and button is let go, then takes a key, mouse button or wheel notch; Dear ImGui
  gets no mouse until the bound button is released. Escape or a click elsewhere cancels.
- The F3 overlay is drawn under the windows.

## The menu's look

The user asked for the menu to look and feel like an official one: the Rockstar Games Launcher (black and Rockstar
orange) crossed with zro's Ignition launcher. `src/ui/settings_menu.cpp` keeps all its behaviour (key capture, the
two-click confirm, locked rows, the mod row, keyboard / gamepad navigation, Q / E, fixed heights) and draws:

- **The frame**: the game dimmed behind (62% black), a rounded window of up to 1080 x 650 (times the menu scale),
  a black sidebar beside a near-black body.
- **The sidebar**: the fork's mark (its initials on an orange tile), *MIAMI STORIES / RECOMPILED*, the pages under
  tracked capital group names - VIDEO (Display, Graphics, World Detail), GAME (Gameplay, Audio), CONTROLS (Keyboard &
  Mouse, Gamepad), EXTRAS (Mods, Advanced) - with icons; the page shown is filled with
  an orange bar on its left. The items shrink to fit a low window instead of scrolling. *Reset page to defaults* at its
  foot.
- **The body**: the page's title and a line on what it holds (`kPages` in the menu: the names it shows; the
  registry's names are unchanged), then each section as a heading in tracked capitals (a "(detail)" in its name shown
  as a caption beside it) over a card of rows - label left, control right, hairlines between, the hovered row lighter,
  the selected one with an orange bar. On Keyboard & Mouse, PRIMARY and SECONDARY name the two key columns.
- **Controls**: switches (orange when on), choices of up to four that fit as a segmented control (the chosen segment
  orange; one focusable item, Left / Right step, a click picks the segment under the mouse) and a < Value > field
  otherwise, sliders with a thin orange fill and a white knob, keys as fields (orange while waiting for a key), buttons
  as outlined fields (red while waiting for the second click). A section made only of buttons (the presets) is a grid
  of tiles. A setting that applies at the next start has an orange dot after its label.
- **The foot**: the help panel (its height still the longest help's, three lines at most) with RESTART REQUIRED when
  anything waits for a restart, and the keys as key caps - Esc / F2 Close, Enter Change, Q E Page, or B, A, LB RB with
  a gamepad connected.

F5's trainer and the weapon wheel use the same palette (`ui::palette`, named by use).

## Widescreen

VCS has a widescreen mode of its own, but it is the PS2's anamorphic one: the same horizontal view with the vertical one
cut by 25 % (Vert-), for a TV that stretches the picture. It is kept off (`vcs_display.cpp` hooks its setter, so a
save's value isn't taken either) and its row is hidden in the pause menu (game-internals.md 5a). Ours is **Hor+**.

| What | Where |
|---|---|
| FOV | `0x487484` (float), written by `FUN_002653e0` |
| Aspect ratio | `0x487488` (float), written by `FUN_002653f0` (the cutscene camera `[0x6f4d14]` gets 5/3 or 1.25) |
| The game's widescreen preference | `*(int *)(*(0x48F3D0) + 0x30)`, read through `FUN_002af658` |
| The camera's view window | `FUN_001ab9e0(camera, flag, tan(fov / 2), aspect)` -> `FUN_0018f2d8` |

- **The view**: `FUN_001ab9e0` is wrapped: the horizontal extent grows by r = display aspect / (4:3), the vertical one
  stays. RenderWare takes the frustum and the VU matrices from the view window, so the 3D and the world sectors'
  culling follow. Buildings, people and cars are culled by `CCamera::IsSphereVisible`, whose side planes come from the
  FOV alone: widened too (`VCS_WIDE_CULL=0` = not; game-internals.md 5).
- **The shapes** (`display.aspect`): 4:3, 16:10, 16:9, 21:9, 32:9 or Match window (4:3 to 32:9, followed as the window is
  resized). Everything takes the ratio as a number. Narrower than 4:3 is letterboxed.
- **Resolution**: 1x - 8x draw targets as many times wider as the view (1x at 16:9: 853x448); Match window draws at the
  window's own size (NATIVE_RENDERER.md "Native frame"). `PS2X_HW_WIDE_SCALE=0` = 640 pixels stretched.
- **The HUD** (`display.hud`): 4:3 in the middle, at the screen's edges, or stretched. The game's 2D is told apart by who
  draws it (`src/game/vcs_hud.cpp`, game-internals.md 6f), not by depth: each element is squeezed towards its anchor -
  the radar left, clock / weapon / money right, centred text in the middle - after it was snapped to PS2 pixels
  (NATIVE_RENDERER.md "HUD layer"). 2D outside the HUD's and the menus' code is recognised by being at the far plane
  and not full width.
- **Frames without 3D** (the pause menu, loading screens) stay 4:3, inside the rectangle the game's picture takes
  (`present::fitRect`); intro movies take the whole window.
- **The shape belongs to the picture.** VCS shows its previous frame (FBP 140 copied into FBP 0 at the start of the
  next), so at a switch the picture on screen has the other shape. Each frame buffer keeps the shape of the frame that
  last drew into it, a plain copy carries it along and the window uses the shown buffer's (`RhiExecutor::shapeOf`,
  `decideShape`). Check: `tools/regress.py` step "menushape"; `PS2X_HW_MENU_SWITCH=0` = before.
- **Cutscenes**: *Cutscene black bars* (off skips the game's letterbox, `FUN_002804c8`; locked on at 4:3) and *Cutscene
  framing* (PS2: the 4:3 width, cropped in height, as the scene was framed; Wide: the Hor+ view).
- **The scope, camera and binocular mask** reaches the screen's edges (game-internals.md 6f "Scope mask").
- At 32:9 the view is 124 degrees wide, so near objects at the sides stretch: a flat projection, as in any game.
