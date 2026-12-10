// See vcs_rain_splash.h.
//
// The gate sits inside CAutomobile::PreRender, where no hook can go; the two calls round it can:
//   0x14399C jal FUN_0040D490 (returns to 0x1439A4)  -> then |f28| < 20.0, CWeather::Rain 0x4CD144 > 0.02, the
//                                                       collision model's triangles, the splashes (AddParticle at
//                                                       0x143D8C, returning to 0x143D94)
//   0x143DAC jal FUN_00140B28 (returns to 0x143DB4)  <- every path out of the block (and the skips before it) ends here
// So: before FUN_0040D490 from 0x1439A4, f28 (the car's forward speed in km/h, a callee-saved register PreRender keeps
// for later) is kept and set to 0 when it is 20 or more; before FUN_00140B28 from 0x143DB4 it is put back - f28 is read
// again at 0x143DEC and 0x143EA4 (the next effects). Nothing in the block between reads f28. Both hooks act before the
// original (DECISIONS.md: hooks on recompiled functions).
//
// The splashes are spawned at a point of the body with a zero speed (the vector at sp+0xE0, zeroed per splash at
// 0x143D4C); left so, at speed they would hang in the air behind the car. AddParticle's speed is in the same units as
// the vehicle's move speed (+0x140: world units per 1/50 s step; CParticle::Update moves a particle by speed x step), so
// the car's speed is written into that vector (rainSplashBeforeAdd).
#include "game/vcs_rain_splash.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vcs
{
    namespace
    {
        constexpr uint32_t kBeforeGate = 0x0040D490u, kBeforeGateRa = 0x001439A4u;
        constexpr uint32_t kAfterBlock = 0x00140B28u, kAfterBlockRa = 0x00143DB4u;
        constexpr uint32_t kSplashRa = 0x00143D94u;
        constexpr uint32_t kMoveSpeed = 0x140u; // CPhysical::m_vecMoveSpeed
        constexpr float kGate = 20.0f;          // the game's: 0x41A00000 at 0x1439B0

        bool g_on = true;
        PS2Runtime::RecompiledFunction g_origBeforeGate = nullptr, g_origAfterBlock = nullptr;
        // the game thread only; keyed on the vehicle (s2) so a restore without a save (or another car's) does nothing
        uint32_t g_savedFor = 0;
        float g_savedF28 = 0.0f;

        PS2_GUEST_CC void beforeGate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            static const bool log = std::getenv("VCS_RAIN_SPLASH_LOG") != nullptr;
            if (log && GPR_U32(ctx, 31) == kBeforeGateRa)
            {
                float rain;
                std::memcpy(&rain, rdram + 0x4CD144u, 4);
                const uint32_t car = GPR_U32(ctx, 18) & PS2_RAM_MASK;
                float v[7];
                std::memcpy(v, rdram + car + 0x30u, 12);
                std::memcpy(v + 3, rdram + car + kMoveSpeed, 12);
                std::memcpy(v + 6, rdram + 0x4CD110u, 4);
                uint32_t frame;
                std::memcpy(&frame, rdram + 0x4CD124u, 4);
                std::fprintf(stderr, "[rain-splash] car %x kmh %.1f rain %.2f f %u pos %.3f %.3f %.3f spd %.4f %.4f %.4f step %.3f\n",
                             GPR_U32(ctx, 18), ctx->f[28], rain, frame, v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
            }
            if (g_on && GPR_U32(ctx, 31) == kBeforeGateRa)
            {
                g_savedFor = GPR_U32(ctx, 18);
                g_savedF28 = ctx->f[28];
                if (!(std::fabs(ctx->f[28]) < kGate))
                    ctx->f[28] = 0.0f;
            }
            g_origBeforeGate(rdram, ctx, runtime);
        }

        PS2_GUEST_CC void afterBlock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_savedFor && GPR_U32(ctx, 31) == kAfterBlockRa)
            {
                if (GPR_U32(ctx, 18) == g_savedFor)
                    ctx->f[28] = g_savedF28;
                g_savedFor = 0;
            }
            g_origAfterBlock(rdram, ctx, runtime);
        }
    }

    void rainSplashBeforeAdd(uint8_t *rdram, R5900Context *ctx)
    {
        static const bool log = std::getenv("VCS_RAIN_SPLASH_LOG") != nullptr;
        if (log && GPR_U32(ctx, 31) == kSplashRa)
            std::fprintf(stderr, "[rain-splash] add car %x a3 %x\n", GPR_U32(ctx, 18), GPR_U32(ctx, 7));
        if (!g_on || GPR_U32(ctx, 31) != kSplashRa)
            return;
        const uint32_t car = GPR_U32(ctx, 18) & PS2_RAM_MASK, speed = GPR_U32(ctx, 6) & PS2_RAM_MASK;
        if (!car || !speed || car + kMoveSpeed + 12u > PS2_RAM_MASK || speed + 12u > PS2_RAM_MASK)
            return;
        std::memcpy(rdram + speed, rdram + car + kMoveSpeed, 12);
    }

    void installRainSplashHooks(PS2Runtime &runtime)
    {
        const char *e = std::getenv("VCS_RAIN_MOVING_CARS");
        g_on = !(e && e[0] == '0');
        if (!g_on)
        {
            std::fprintf(stderr, "[rain-splash] off (VCS_RAIN_MOVING_CARS=0): rain splashes on cars below 20 km/h only\n");
            return;
        }
        g_origBeforeGate = runtime.lookupFunction(kBeforeGate);
        g_origAfterBlock = runtime.lookupFunction(kAfterBlock);
        if (!g_origBeforeGate || !g_origAfterBlock)
        {
            g_on = false;
            std::fprintf(stderr, "[rain-splash] 0x%x / 0x%x not found: rain splashes on cars below 20 km/h only\n", kBeforeGate,
                         kAfterBlock);
            return;
        }
        runtime.replaceFunction(kBeforeGate, &beforeGate);
        runtime.replaceFunction(kAfterBlock, &afterBlock);
    }
}
