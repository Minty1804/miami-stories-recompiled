// See vcs_effect_distance.h. The game's distances are constants in its code; game/vcs/overrides.toml patches them into
// loads from kReflection .. kFadeScale below, and the litter's array from 32 sheets to 255 at kSheets.
// - Splashes: the particle type's own reach, squared, +0x18 of its record (0x84 bytes each from *0x70F318, 38 = RAIN_SPLASHUP;
//   AddParticle FUN_001E9078 compares it with the distance to the camera).
// - Reflections: CCoronas::RenderReflections FUN_0027CFB8, whole up to half of min(0.75 x the corona's range, 55), none at it.
// - Litter: CRubbish::Update FUN_0036AFD0 lays a free sheet a frame on a ring 23 to 24 m round the camera and lifts those
//   beyond 24 m; Render FUN_0036B7E0 draws to 23 m, fading from 20.
#include "game/vcs_effect_distance.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "settings/settings.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

namespace vcs::effect_distance
{
    namespace
    {
        constexpr uint32_t kReflection = 0x00060600u, kLayAt = 0x00060604u, kLiftBeyond2 = 0x00060608u, kDrawTo = 0x0006060Cu,
                           kFadeFrom = 0x00060610u, kFadeScale = 0x00060614u;
        constexpr uint32_t kSheets = 0x00070000u, kSheetSize = 0x48u, kState = 0x1Cu; // 0 free, 1 lying, 2 blowing
        constexpr int kSheetCount = 255, kOriginalSheets = 32;
        constexpr uint32_t kParticleTypes = 0x0070F318u, kParticleTypeSize = 0x84u, kReach2 = 0x18u, kRainSplash = 38u;
        constexpr uint32_t kCamera = 0x006F4500u;
        constexpr uint32_t kLitterUpdate = 0x0036AFD0u;
        constexpr uint32_t kGroundZ = 0x001967F8u, kLayRa = 0x0036B16Cu; // the ground under a sheet being laid (0x36B164)

        struct Reach
        {
            float splash, reflection, litter, litterFade;
        };
        constexpr Reach kOriginal{15.0f, 55.0f, 23.0f, 3.0f}, kFar{50.0f, 160.0f, 59.0f, 14.0f};

        std::atomic<int> g_far{1};
        PS2Runtime::RecompiledFunction g_groundZ = nullptr, g_litterUpdate = nullptr;
        bool g_filling = false; // laying over the whole circle (after a start or a teleport), not on its rim

        template <typename T = uint32_t> T rd(const uint8_t *ram, uint32_t at)
        {
            T v;
            std::memcpy(&v, ram + (at & PS2_RAM_MASK), sizeof v);
            return v;
        }
        void wr(uint8_t *ram, uint32_t at, float v) { std::memcpy(ram + (at & PS2_RAM_MASK), &v, sizeof v); }


        float random01()
        {
            static std::minstd_rand rng(std::random_device{}());
            return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
        }

        int sheetsInState(const uint8_t *ram, uint8_t state)
        {
            int n = 0;
            for (int i = 0; i < kSheetCount; ++i)
                n += ram[kSheets + static_cast<uint32_t>(i) * kSheetSize + kState] == state;
            return n;
        }

        // Before the search for the ground under a new sheet (s2, its x and y stored already): another place for it
        PS2_GUEST_CC void groundZ(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (GPR_U32(ctx, 31) == kLayRa)
            {
                const int free = sheetsInState(rdram, 0);
                if (!far())
                {
                    if (kSheetCount - free >= kOriginalSheets)
                        ctx->f[14] = -1000.0f; // no ground there: not laid
                }
                else
                {
                    g_filling = g_filling ? free > 32 : free >= 200;
                    if (g_filling)
                    {
                        const float r = kFar.litter * std::sqrt(random01()), a = 6.2831853f * random01();
                        ctx->f[12] = rd<float>(rdram, kCamera) + r * std::cos(a);
                        ctx->f[13] = rd<float>(rdram, kCamera + 4u) + r * std::sin(a);
                        wr(rdram, GPR_U32(ctx, 18), ctx->f[12]);
                        wr(rdram, GPR_U32(ctx, 18) + 4u, ctx->f[13]);
                    }
                }
            }
            g_groundZ(rdram, ctx, runtime);
        }

        // once a frame, before the litter's update: the distances the patched code reads
        PS2_GUEST_CC void litterUpdate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const Reach &r = far() ? kFar : kOriginal;
            wr(rdram, kReflection, r.reflection);
            wr(rdram, kLayAt, r.litter);
            wr(rdram, kLiftBeyond2, (r.litter + 1.0f) * (r.litter + 1.0f));
            wr(rdram, kDrawTo, r.litter);
            wr(rdram, kFadeFrom, r.litter - r.litterFade);
            wr(rdram, kFadeScale, 1.0f / r.litterFade);
            if (const uint32_t types = rd(rdram, kParticleTypes))
                wr(rdram, types + kRainSplash * kParticleTypeSize + kReach2, r.splash * r.splash);
            g_litterUpdate(rdram, ctx, runtime);
        }
    }

    int32_t litterPick(const uint8_t *rdram, int32_t random)
    {
        // the game's odds, sheets ready of 32, with those as near as the game's are
        int ready[kSheetCount], n = 0;
        const float x = rd<float>(rdram, kCamera), y = rd<float>(rdram, kCamera + 4u);
        for (int i = 0; i < kSheetCount; ++i)
        {
            const uint32_t s = kSheets + static_cast<uint32_t>(i) * kSheetSize;
            if (rdram[s + kState] == 1 && std::hypot(rd<float>(rdram, s) - x, rd<float>(rdram, s + 4u) - y) < 24.0f)
                ready[n++] = i;
        }
        const int wanted = random & (kOriginalSheets - 1);
        return wanted < n ? ready[n > kOriginalSheets ? (random >> 5) % n : wanted] : kNoSheet;
    }

    bool rainSplashPasses(const uint8_t *rdram, const R5900Context *ctx)
    {
        const uint32_t at = GPR_U32(ctx, 5);
        const float dx = rd<float>(rdram, at) - rd<float>(rdram, kCamera), dy = rd<float>(rdram, at + 4u) - rd<float>(rdram, kCamera + 4u),
                    dz = rd<float>(rdram, at + 8u) - rd<float>(rdram, kCamera + 8u);
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        return d <= kOriginal.splash || random01() * d < kOriginal.splash;
    }

    bool far() { return g_far.load(std::memory_order_relaxed) != 0; }

    void registerSettings()
    {
        settings::Spec s;
        s.key = "world.effects_distance";
        s.page = "World";
        s.section = "Draw distance";
        s.label = "Effects distance";
        s.help = "How far off these are seen: rain splashing on cars, car lights and lamps mirrored on a wet road, newspapers and "
                 "palm leaves on the ground, and the big airliners over the city. Original: 15, 55, 23 and 300 metres. Far: 50, "
                 "160, 60 and 2000, the airliners clear of the city's fog.";
        s.type = settings::Type::Choice;
        s.choices = {{"Original", 0}, {"Far", 1}};
        s.defaultValue = 1; // [Minty1804 fork] the player's wish (2026-12-11, DECISIONS.md)
        s.env = "VCS_EFFECTS_DISTANCE";
        s.onChange = [](int v) { g_far.store(v, std::memory_order_relaxed); };
        settings::add(s);
    }

    void installHooks(PS2Runtime &runtime)
    {
        g_groundZ = runtime.lookupFunction(kGroundZ);
        g_litterUpdate = runtime.lookupFunction(kLitterUpdate);
        if (!g_groundZ || !g_litterUpdate) // the patched code would read zeros
        {
            std::fprintf(stderr, "[effect-distance] 0x%x / 0x%x not found: no litter, no reflections on the road\n", kGroundZ, kLitterUpdate);
            return;
        }
        runtime.replaceFunction(kGroundZ, &groundZ);
        runtime.replaceFunction(kLitterUpdate, &litterUpdate);
    }
}
