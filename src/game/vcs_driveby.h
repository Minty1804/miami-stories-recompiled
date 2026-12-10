// Game > Combat: the fire rate of people shooting from vehicles (docs/game-internals.md 12c).
#pragma once

class PS2Runtime;

namespace vcs::driveby
{
    // Game > Combat: "Drive-by fire rate" - As on the PS2 (default) / The gun's own rate.
    void registerSettings();
    // The hook on CWeapon::Fire for the NPC drive-by's two calls; the `driveby` command. VCS_DRIVEBY_HOOKS=0: none (the
    // original game: a shot every frame, faster with the frame rate).
    void install(PS2Runtime &runtime);

    // [Minty1804 fork] Game > Combat: "Drive-by aiming" - Original (Look left / Look right, the game's lean-out to that
    // side) or Manual (the right mouse button aims a pistol or SMG from the driver's seat where the mouse points; needs
    // Keyboard > Mouse > Free aim). The setting's value, whatever free aim says (vcs_input.cpp decides with it).
    bool manualChosen();
}
