// [Minty1804 fork] Rain splashing on moving cars too (the player's wish, 2026-12-09; docs/game-internals.md 4, "Rain on
// the body"). CAutomobile::PreRender (FUN_00141FE8) splashes RAIN_SPLASHUP (38) on the body's collision triangles in the
// rain only while the car moves slower than 20 km/h (|forward speed| < 20 at 0x1439AC; f28 = move speed . forward x
// 180): at any speed here, and each splash moves on with the car (the game gives them no speed: at a standstill that
// was the same). Always on, no setting; VCS_RAIN_MOVING_CARS=0 gives one run the game's gate back.
#pragma once

#include <cstdint>

class PS2Runtime;
struct R5900Context;

namespace vcs
{
    void installRainSplashHooks(PS2Runtime &runtime);
    // From AddParticle's hook (vcs_particle_timing.cpp), before the original: a splash from the body site at return
    // address 0x143D94 gets the car's speed.
    void rainSplashBeforeAdd(uint8_t *rdram, R5900Context *ctx);
}
