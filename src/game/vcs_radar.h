// [Minty1804 fork] Game > Map and saving: the radar shows more of the city ("Radar range"), and a key (Keyboard >
// Shortcuts, M) zooms it further out for a few seconds, as the later games' minimap (docs/game-internals.md 12h).
#pragma once

class PS2Runtime;

namespace vcs::radar
{
    // Game > Map and saving: "Radar range" (100% = the original), "Radar zoom-out" (its range and seconds);
    // Keyboard > Shortcuts: "Radar zoom-out" (M).
    void registerSettings();
    // The hook that scales the range the game picks each frame; the `radar` command. VCS_RADAR_HOOKS=0: none.
    void install(PS2Runtime &runtime);
    // Host frame (the UI hook): the zoom-out key; `menus` = a menu of ours has the input (the key does nothing).
    void onHostFrame(bool menus);
}
