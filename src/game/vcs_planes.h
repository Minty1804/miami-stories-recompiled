// The airliners over the city (World > Draw distance > Airliners distance, World > Traffic and people > Airliners;
// docs/game-internals.md 12o).
#pragma once

class PS2Runtime;

namespace vcs::planes
{
    // Three airliners fly one closed route (524 s a lap) and lose their model beyond 300 m. Here: 6 or 9 of them, evenly
    // spaced on the same route, with their model out to the far plane (2000 m).
    void registerSettings();
    void installHooks(PS2Runtime &runtime); // always needed: game/vcs/overrides.toml patches the planes' code to read what these write
}
