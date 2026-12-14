// How far small effects, and the airliners (vcs_planes.cpp), are seen (World > Draw distance > Effects distance; docs/game-internals.md 12n).
#pragma once

#include <cstdint>

struct R5900Context;
class PS2Runtime;

namespace vcs::effect_distance
{
    // The rain's splashes on cars (15 m in the game), the wet road's reflections of lights (55 m) and the litter on the ground -
    // newspapers, palm leaves - (23 m). "Far" takes them to 50, 160 and 60 m, the litter as dense as before.
    void registerSettings();
    bool far(); // the setting (any thread)
    void installHooks(PS2Runtime &runtime);

    int32_t litterPick(const uint8_t *rdram, int32_t random); // the sheet the wind tries this time (0..255)
    constexpr int32_t kNoSheet = 255;
    bool rainSplashPasses(const uint8_t *rdram, const R5900Context *ctx); // a splash on a car: thinned out with the distance
}
