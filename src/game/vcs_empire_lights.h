// [Minty1804 fork] Gang businesses' lights (always on, VCS_EMPIRE_LIGHTS=0 = the game's way; docs/game-internals.md 12j). At night the game lights one
// Empire site at a time - the gang's site the player stands within 70 m of (the main script's `zonemo`, one object in
// G2503) - so the other gangs' businesses stayed dark until the player walked up to them. With this on, every gang site
// whose detailed building is drawn gets its lights, made with the game's own script commands as the game makes them.
#pragma once

#include <cstdint>

namespace vcs::empirelights
{
    // At start-up: VCS_EMPIRE_LIGHTS, the control command.
    void init();
    // Game thread, once a frame (the frame kick): the lights wanted against those there, a script to make the difference.
    void onGameFrame(uint8_t *rdram);
}
