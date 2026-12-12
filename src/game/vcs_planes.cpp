// See vcs_planes.h. Read from the MIPS (game-internals.md 12o). The path object *0x486F64 has room for three planes at +0
// (pointers), +0x1C (places), +0x28 (places before) and +0x34 (speeds), its timetable right behind. The port keeps its
// own copy at kPath with room for twelve; game/vcs/overrides.toml points the code that reads the tables at them:
// - FUN_0022D098 makes the planes, one more while kMore + 4 x i is not 0;
// - FUN_0022D1F8 places them from the clock every frame: replaced here;
// - FUN_0022D418 (ProcessControl) moves one; beyond kNear2 (squared, horizontal) it takes the plane's model away;
// - FUN_0022CF80 (Render) draws one: from the world scan's lists, or from FUN_0022CFF0, which draws those not in them;
// - FUN_001BDB00 / 1BDE40 / 1BDF68 are their sound;
// - FUN_0022C968 (PreRender) registers a plane's lights: two in front, seen by whoever it flies towards, and a blinking
//   one - called by FUN_0035C4B8 for what the world scan found, which a far plane often is not in.
// Seen from far they also need the game's own fog (2000 m), whatever Fog distance is set to: the sky behind has none.
#include "game/vcs_planes.h"

#include "game/vcs_fog.h"
#include "game/vcs_memory.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "settings/settings.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace vcs::planes
{
    namespace
    {
        constexpr uint32_t kSetPath = 0x0022D088u, kCreate = 0x0022D098u, kUpdate = 0x0022D1F8u, kRender = 0x0022CF80u,
                           kPreRender = 0x0022C968u, kPreRenderList = 0x0035C4B8u;
        constexpr uint32_t kPathPtr = 0x00486F64u, kStandStill = 0x0048A678u, kTimeMs = 0x004CD104u;
        constexpr uint32_t kCoronaArray = 0x00512560u, kCoronaSize = 0x90u, kCoronaId = 0x20u, kCoronas = 56u; // CCoronas
        constexpr int kLightsKept = 10;
        constexpr uint32_t kNear2 = 0x00060618u, kFrontReach = 0x0006061Cu, kBlinkSize = 0x00060620u, kBlinkReach = 0x00060624u;
        constexpr uint32_t kPath = 0x00060700u;
        constexpr uint32_t kHeader = 0x100u, kPlanes = 0x100u, kPlaces = 0x140u, kBefore = 0x180u, kSpeeds = 0x1C0u,
                           kMore = 0x200u, kPathSize = 0x240u;
        constexpr uint32_t kLapTime = 0x18u, kLines = 0x48u, kLineSize = 0x14u, kLineCount = 6u; // the last one ends the lap
        constexpr int kOriginal = 3, kMost = 9, kOriginalReach = 300;
        constexpr uint32_t kLapMs = 0x80000u;
        constexpr uint32_t kVehiclePool = 0x00487A98u, kVehicleSize = 0x8C0u, kVtable = 0x5Cu, kPlaneVtable = 0x004901C8u,
                           kIndex = 0x3B0u, kFarAway = 0x3B2u, kModel = 0x50u, kPosition = 0x30u;
        constexpr uint32_t kCamera = 0x006F4500u, kHour = 0x004CD148u;
        constexpr uint32_t kFogZ = 0x00742B28u, kFogW = 0x00742B2Cu, kStateDirty = 0x004882A0u; // FUN_002F6008
        constexpr uint32_t kLists[2][2] = {{0x00742B80u, 0x004CD598u}, {0x00744AC0u, 0x004CD59Cu}}; // the scan's: entities, count

        std::atomic<int> g_wanted{kOriginal}, g_distance{kOriginalReach};
        PS2Runtime::RecompiledFunction g_setPath = nullptr, g_create = nullptr, g_render = nullptr, g_preRender = nullptr,
                                       g_preRenderList = nullptr;
        uint32_t g_drawnPc = 0, g_lightsPc = 0; // free guest addresses: where the game's code returns to the hooks below
        uint32_t g_drawRa = 0, g_fogZ = 0, g_fogW = 0; // while a plane is drawn: where to, the fog to put back
        uint32_t g_listRa = 0;                         // while the far planes' lights are registered: where to,
        int g_nextLights = 0;                          // and the plane after this one

        template <typename T = uint32_t> T rd(const uint8_t *ram, uint32_t at)
        {
            T v;
            std::memcpy(&v, ram + (at & PS2_RAM_MASK), sizeof v);
            return v;
        }
        template <typename T> void wr(uint8_t *ram, uint32_t at, T v) { std::memcpy(ram + (at & PS2_RAM_MASK), &v, sizeof v); }

        bool far() { return g_distance.load(std::memory_order_relaxed) > kOriginalReach; }

        // the planes the game has: their pointers, filled one after another by FUN_0022D098
        int count(const uint8_t *ram)
        {
            int n = 0;
            while (n < kMost && rd(ram, kPath + kPlanes + static_cast<uint32_t>(n) * 4u))
                ++n;
            return n;
        }

        // the path's file has come (a0): the port's copy of its head is the path from now on (its points stay where they are)
        PS2_GUEST_CC void setPath(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t path = GPR_U32(ctx, 4);
            if (path && path != kPath)
            {
                std::memset(rdram + kPath, 0, kPathSize);
                std::memcpy(rdram + kPath, rdram + (path & PS2_RAM_MASK), kHeader);
                SET_GPR_U32(ctx, 4, kPath);
            }
            g_setPath(rdram, ctx, runtime);
        }

        // still in the vehicle pool, as the planes FUN_0022D098 made
        bool alive(const uint8_t *ram, int n)
        {
            const uint32_t pool = rd(ram, kVehiclePool);
            if (!pool)
                return false;
            const uint32_t first = rd(ram, pool), flags = rd(ram, pool + 4u), size = rd(ram, pool + 8u);
            for (int i = 0; i < n; ++i)
            {
                const uint32_t plane = rd(ram, kPath + kPlanes + static_cast<uint32_t>(i) * 4u), slot = (plane - first) / kVehicleSize;
                if (plane < first || slot >= size || (plane - first) % kVehicleSize || (rd<uint8_t>(ram, flags + slot) & 0x80u) ||
                    rd(ram, plane + kVtable) != kPlaneVtable || rd<int16_t>(ram, plane + kIndex) != i)
                    return false;
            }
            return n > 0;
        }

        // Called when the game starts, when its world is set up (the vehicle pool emptied before) and again at the end of
        // a load: that last time the PS2 makes a second set over the first, which keeps its slots in the pool and is
        // never drawn. Not here: the slots are what traffic has (40 vehicles in all).
        PS2_GUEST_CC void create(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const int wanted = std::clamp(g_wanted.load(std::memory_order_relaxed), kOriginal, kMost), had = count(rdram);
            const bool keep = rd(rdram, kPathPtr) != kPath || (had == wanted && alive(rdram, had));
            std::fprintf(stderr, "[planes] %d airliners %s\n", wanted, keep ? "kept" : "made");
            if (keep)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            for (int i = 0; i < 12; ++i)
                wr<uint32_t>(rdram, kPath + kMore + static_cast<uint32_t>(i) * 4u, i + 1 < wanted);
            g_create(rdram, ctx, runtime);
        }

        // once a frame: each plane's place and speed from the clock
        PS2_GUEST_CC void update(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
        {
            const float metres = static_cast<float>(g_distance.load(std::memory_order_relaxed));
            wr(rdram, kNear2, metres * metres);
            wr(rdram, kFrontReach, far() ? metres : 240.0f);
            wr(rdram, kBlinkReach, far() ? metres : 120.0f);
            wr(rdram, kBlinkSize, 1.0f);
            const uint32_t path = rd(rdram, kPathPtr);
            if (!rd(rdram, kStandStill) && path == kPath)
            {
                const int n = count(rdram);
                const float lap = rd<float>(rdram, path + kLapTime);
                for (int i = 0; i < n; ++i)
                {
                    const uint32_t at = static_cast<uint32_t>(i) * 4u;
                    const uint32_t clock = (rd(rdram, kTimeMs) + at / 4u * (kLapMs / static_cast<uint32_t>(n))) & (kLapMs - 1u);
                    const float time = static_cast<float>(clock) / static_cast<float>(kLapMs) * lap;
                    uint32_t line = path + kLines; // type, time, place, speed, acceleration
                    for (uint32_t k = 1; k < kLineCount && rd<float>(rdram, line + kLineSize + 4u) < time; ++k)
                        line += kLineSize;
                    const uint8_t type = rd<uint8_t>(rdram, line);
                    const float t = time - rd<float>(rdram, line + 4u), place = rd<float>(rdram, line + 8u);
                    const float v = type ? rd<float>(rdram, line + 12u) : 0.0f, a = type == 2 ? rd<float>(rdram, line + 16u) : 0.0f;
                    wr(rdram, path + kBefore + at, rd<float>(rdram, path + kPlaces + at));
                    wr(rdram, path + kPlaces + at, place + v * t + a * t * t);
                    wr(rdram, path + kSpeeds + at, (v + 2.0f * a * t) * (1000.0f / static_cast<float>(kLapMs)) * lap);
                }
            }
            ctx->pc = GPR_U32(ctx, 31);
        }

        // A plane drawn under the game's own fog - in the air; one on the runway stays in the fog the ground is in. $ra leads
        // to drawn, which puts the camera's fog back.
        PS2_GUEST_CC void drawn(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
        {
            wr(rdram, kFogZ, g_fogZ);
            wr(rdram, kFogW, g_fogW);
            wr(rdram, kStateDirty, rd(rdram, kStateDirty) | 8u);
            SET_GPR_U32(ctx, 31, g_drawRa);
            ctx->pc = g_drawRa;
        }

        PS2_GUEST_CC void render(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            float start, end;
            const float height = rd<float>(rdram, GPR_U32(ctx, 4) + kPosition + 8u), clear = std::clamp((height - 40.0f) / 110.0f, 0.0f, 1.0f);
            if (far() && clear > 0.0f && fog::gameRange(start, end))
            {
                g_fogZ = rd(rdram, kFogZ);
                g_fogW = rd(rdram, kFogW);
                const float z = rd<float>(rdram, kFogZ), w = rd<float>(rdram, kFogW);
                wr(rdram, kFogZ, z + (255.0f * (start / (end - start) + 1.0f) - z) * clear);
                wr(rdram, kFogW, w + (-255.0f / (end - start) - w) * clear);
                wr(rdram, kStateDirty, rd(rdram, kStateDirty) | 8u);
                g_drawRa = GPR_U32(ctx, 31);
                SET_GPR_U32(ctx, 31, g_drawnPc);
            }
            g_render(rdram, ctx, runtime);
        }

        bool scanned(const uint8_t *ram, uint32_t entity)
        {
            for (const auto &list : kLists)
                for (uint32_t i = 0, n = std::min(rd(ram, list[1]), 2000u); i < n; ++i)
                    if (rd(ram, list[0] + i * 4u) == entity)
                        return true;
            return false;
        }

        float distance2(uint8_t *rdram, uint32_t plane)
        {
            const float dx = rd<float>(rdram, plane + kPosition) - rd<float>(rdram, kCamera),
                        dy = rd<float>(rdram, plane + kPosition + 4u) - rd<float>(rdram, kCamera + 4u);
            return dx * dx + dy * dy;
        }

        // The game has room for 56 lights, the street's among them (up to 35 in use where it is busiest): the planes
        // beyond the game's own distance have what is left, the nearest first, kLightsKept never touched.
        bool roomForLights(uint8_t *rdram, uint32_t plane, float d2)
        {
            int others = 0, nearer = 0;
            const int n = count(rdram);
            for (uint32_t k = 0; k < kCoronas; ++k)
            {
                const uint32_t id = rd(rdram, kCoronaArray + k * kCoronaSize + kCoronaId);
                bool mine = id == 0;
                for (int i = 0; i < n && !mine; ++i)
                    mine = id - rd(rdram, kPath + kPlanes + static_cast<uint32_t>(i) * 4u) < 16u;
                others += !mine;
            }
            for (int i = 0; i < n; ++i)
            {
                const uint32_t other = rd(rdram, kPath + kPlanes + static_cast<uint32_t>(i) * 4u);
                nearer += other != plane && distance2(rdram, other) < d2;
            }
            return others + nearer * 2 < static_cast<int>(kCoronas) - kLightsKept; // one or three lights a plane
        }

        // At night the blinking light grows with the distance, or it would be less than a pixel.
        PS2_GUEST_CC void preRender(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t plane = GPR_U32(ctx, 4);
            const uint8_t hour = rd<uint8_t>(rdram, kHour);
            const float d2 = distance2(rdram, plane);
            if (d2 > kOriginalReach * kOriginalReach && !roomForLights(rdram, plane, d2))
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            const bool dark = far() && (hour >= 20 || hour < 7);
            wr(rdram, kBlinkSize, dark ? std::clamp(std::sqrt(d2) / 130.0f, 1.0f, 9.0f) : 1.0f);
            g_preRender(rdram, ctx, runtime);
        }

        // the next far plane's lights, by FUN_0022C968 ($ra leads back here), or on with the entities found
        PS2_GUEST_CC void nextLights(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
        {
            for (const int n = count(rdram); g_nextLights < n;)
            {
                const uint32_t plane = rd(rdram, kPath + kPlanes + static_cast<uint32_t>(g_nextLights++) * 4u);
                if (!rd(rdram, plane + kModel) || rd<int16_t>(rdram, plane + kFarAway) || scanned(rdram, plane))
                    continue;
                SET_GPR_U32(ctx, 4, plane);
                SET_GPR_U32(ctx, 31, g_lightsPc);
                ctx->pc = kPreRender;
                return;
            }
            g_nextLights = kMost; // done: preRenderList lets the game's own through
            SET_GPR_U32(ctx, 31, g_listRa);
            ctx->pc = kPreRenderList;
        }

        // Before the entities found register their lights: the far planes'
        PS2_GUEST_CC void preRenderList(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_nextLights == kMost)
                g_nextLights = 0;
            else if (far() && rd(rdram, kPathPtr) == kPath && !rd(rdram, kStandStill))
            {
                g_listRa = GPR_U32(ctx, 31);
                g_nextLights = 0;
                ctx->pc = g_lightsPc;
                return;
            }
            g_preRenderList(rdram, ctx, runtime);
        }
    }

    void registerSettings()
    {
        settings::Spec s;
        s.key = "world.airliners_distance";
        s.page = "World";
        s.section = "Draw distance";
        s.label = "Airliners distance";
        s.help = "How far off the big airliners flying over the city are seen. Original: they appear and vanish 300 metres away. "
                 "Far: 2 kilometres, through the fog of the city below.";
        s.type = settings::Type::Choice;
        s.choices = {{"Original", kOriginalReach}, {"Far", 2000}};
        s.defaultValue = 2000; // [Minty1804 fork] the player's wish (2026-12-12, DECISIONS.md)
        s.env = "VCS_AIRLINERS_DISTANCE";
        s.onChange = [](int v) { g_distance.store(v, std::memory_order_relaxed); };
        settings::add(s);

        settings::Spec n;
        n.key = "world.airliners";
        n.page = "World";
        n.section = "Traffic and people";
        n.label = "Airliners";
        n.help = "How often the big airliners fly over. Original: three on their route, one every 3 minutes past the same spot. "
                 "Twice: six. Three times: nine, one a minute. A change counts from the next game loaded.";
        n.type = settings::Type::Choice;
        n.choices = {{"Original", kOriginal}, {"Twice as often", 6}, {"Three times", kMost}};
        n.defaultValue = 6; // [Minty1804 fork] the player's wish (2026-12-12, DECISIONS.md)
        n.env = "VCS_AIRLINERS";
        n.onChange = [](int v) { g_wanted.store(v, std::memory_order_relaxed); };
        settings::add(n);
    }

    void installHooks(PS2Runtime &runtime)
    {
        g_setPath = runtime.lookupFunction(kSetPath);
        g_create = runtime.lookupFunction(kCreate);
        if (!g_setPath || !g_create || !runtime.lookupFunction(kUpdate))
        {
            std::fprintf(stderr, "[planes] 0x%x / 0x%x / 0x%x not found: no airliners\n", kSetPath, kCreate, kUpdate);
            return;
        }
        runtime.replaceFunction(kSetPath, &setPath);
        runtime.replaceFunction(kCreate, &create);
        runtime.replaceFunction(kUpdate, &update);
        g_render = runtime.lookupFunction(kRender);
        g_preRender = runtime.lookupFunction(kPreRender);
        g_preRenderList = runtime.lookupFunction(kPreRenderList);
        g_drawnPc = memory::freeGuestAddress(runtime);
        if (!g_render || !g_preRender || !g_preRenderList || !g_drawnPc || !runtime.registerFunction(g_drawnPc, &drawn) ||
            !(g_lightsPc = memory::freeGuestAddress(runtime)) || !runtime.registerFunction(g_lightsPc, &nextLights))
        {
            std::fprintf(stderr, "[planes] 0x%x / 0x%x / 0x%x not found: far airliners in the fog, without lights\n", kRender, kPreRender,
                         kPreRenderList);
            return;
        }
        runtime.replaceFunction(kRender, &render);
        runtime.replaceFunction(kPreRender, &preRender);
        runtime.replaceFunction(kPreRenderList, &preRenderList);
    }
}
