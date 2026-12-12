// The Flatbed's load of timber made solid for people on foot (docs/game-internals.md 12l).
#pragma once

class PS2Runtime;

namespace vcs
{
    // The load is an optional part of the model (extra1) the collision model knows nothing of: one could walk through
    // the planks. FUN_002B8ED0 (two bodies' collision models) gets a collision model with the load in it when a ped meets
    // a Flatbed that carries it. VCS_FLATBED_LOAD=0: the game's.
    void installVehicleLoadHooks(PS2Runtime &runtime);
}
