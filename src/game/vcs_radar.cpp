// [Minty1804 fork] Game > Map and saving: "Radar range" and "Radar zoom-out" (docs/game-internals.md 12h).
//
// The HUD radar's map is FUN_00110EB0 (a0 = CRadar, *0x48F548). Every frame it sets the range - the world distance
// from the centre to the radar's edge - at CRadar +0x1AC8: the script's own range (+0x1ACC, SET_RADAR_ZOOM through
// FUN_00111128) when that is above 0; else 96 on foot, and in a vehicle 96 below a speed of 0.3, 256 above 0.9 and a
// line between them; 256 in a mode at 0x6F44D0 +0x848. Then, always after those writes, it calls FUN_002AF118 (the jal
// at 0x1110B0, ra 0x1110B8) before the map's tiles (FUN_001178F8). Everything that draws on the radar reads +0x1AC8
// afterwards: the map's tiles (FUN_001178F8: a 2x2 block of 500 m tiles - beyond ~250 m the hook below draws the rest),
// the blips (FUN_00113418, FUN_00114C98 world -> radar; those past the edge stay on it), the GPS route (vcs_gps.cpp).
//
// So the hook on FUN_002AF118, called from there, multiplies the range the game just picked by ours, and runs the
// original. The game's speed zoom stays (it is multiplied too). Left alone: a script's range (a mission's own zoom)
// and the pause map (+0x1AD9 = 1, range 1000 from FUN_00111130). The factor eases to its target in ~0.15 s, so the
// zoom-out key slides out and back in rather than jumping.
//
// VCS_RADAR_HOOKS=0 hooks nothing; VCS_RADAR_TILES=0 leaves the map at the game's 2x2 tiles (the edge of a far range
// empty). `radar` -> ok hooked=.. range=..% out=..% secs=.. factor=.. game=<the game's range> set=<ours> zooming=0/1
// calls=.. tiles=0/1 extra_tiles=<drawn since the start> chains=<frames with some> built=<tiles built, of 64>;
// `radar out` = the key.
#include "game/vcs_radar.h"

#include "game/vcs_memory.h"

#include "platform/platform.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_control.h"
#include "runtime/ps2_host_std.h"
#include "settings/settings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

namespace vcs::radar
{
    namespace
    {
        constexpr uint32_t kAfterRange = 0x002AF118u; // called by the radar's map once the range is set
        constexpr uint32_t kFromRadarMap = 0x001110B8u; // its return address there (FUN_00110EB0's jal at 0x1110B0)
        constexpr uint32_t kRange = 0x1AC8u, kScriptRange = 0x1ACCu, kPauseMap = 0x1AD9u; // CRadar +
        constexpr float kEaseSeconds = 0.15f;

        std::atomic<int> g_range{100}, g_out{300}, g_seconds{5};
        std::atomic<int64_t> g_zoomUntil{0}; // host steady-clock ns; 0 = not zoomed out
        bool g_installed = false;
        PS2Runtime::RecompiledFunction g_orig = nullptr;

        // game thread only
        float g_factor = 1.0f;
        int64_t g_lastNs = 0;
        std::atomic<float> g_lastGame{0.0f}, g_lastSet{0.0f}, g_lastFactor{1.0f};
        std::atomic<uint64_t> g_calls{0};

        int64_t nowNs()
        {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(ps2x::hostNow().time_since_epoch()).count();
        }

        uint32_t rd32(const uint8_t *ram, uint32_t a)
        {
            uint32_t v;
            std::memcpy(&v, ram + (a & PS2_RAM_MASK), 4);
            return v;
        }

        float rdf(const uint8_t *ram, uint32_t a)
        {
            float v;
            std::memcpy(&v, ram + (a & PS2_RAM_MASK), 4);
            return v;
        }

        void toggleZoom()
        {
            const int64_t now = nowNs();
            if (g_zoomUntil.load(std::memory_order_relaxed) > now)
                g_zoomUntil.store(0, std::memory_order_relaxed); // pressed again: back in
            else
                g_zoomUntil.store(now + int64_t(g_seconds.load(std::memory_order_relaxed)) * 1000000000ll,
                                  std::memory_order_relaxed);
        }

        PS2_GUEST_CC void afterRange(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (GPR_U32(ctx, 31) == kFromRadarMap)
            {
                const uint32_t radar = GPR_U32(ctx, 16) & PS2_RAM_MASK; // s0 = the CRadar in FUN_00110EB0
                const int64_t now = nowNs();
                const float dt = g_lastNs ? std::clamp(float(now - g_lastNs) * 1e-9f, 0.0f, 0.1f) : 0.0f;
                g_lastNs = now;
                float target = float(g_range.load(std::memory_order_relaxed)) * 0.01f;
                if (g_zoomUntil.load(std::memory_order_relaxed) > now)
                    target = std::max(target, float(g_out.load(std::memory_order_relaxed)) * 0.01f);
                g_factor += (target - g_factor) * (1.0f - std::exp(-dt / kEaseSeconds));
                if (std::fabs(target - g_factor) < 0.002f)
                    g_factor = target;
                const float game = rdf(rdram, radar + kRange);
                g_lastGame.store(game, std::memory_order_relaxed);
                g_lastFactor.store(g_factor, std::memory_order_relaxed);
                g_calls.fetch_add(1, std::memory_order_relaxed);
                if (rdf(rdram, radar + kScriptRange) <= 0.0f && rdram[radar + kPauseMap] == 0 && game > 0.0f &&
                    g_factor != 1.0f)
                {
                    const float set = game * g_factor;
                    std::memcpy(rdram + radar + kRange, &set, 4);
                    g_lastSet.store(set, std::memory_order_relaxed);
                }
                else
                    g_lastSet.store(game, std::memory_order_relaxed);
            }
            g_orig(rdram, ctx, runtime);
        }

        // ---- more tiles. FUN_001178F8 draws exactly 2x2 of the map's 64 tiles (8 x 8, 500 m each):
        // FUN_001171A8(radar, column, row) four times, for the block the radar's corners fall in - enough for the game's
        // ranges (up to 256), not for ours. A tile's picture is a texture dictionary in one of 4 slot buffers
        // (0x4D3E80 + slot * 0x2200, slot = (column & 1) + 2 * (row & 1); the dictionary at +0x20, the slot's tile at
        // radar +0x1B1C + slot): FUN_0021FA38 inflates the tile (radar +0x1B18 = its table of compressed tiles, by
        // row * 8 + column) into the buffer and FUN_00324A50 relocates it there. A draw sends the texture from RAM when the
        // frame's display list goes out, so a slot cannot hold a second tile in the same frame (tried: the extra tiles
        // came out as copies of others in their slot).
        // So the extra tiles get buffers of their own (vcs::memory::kRadarTilesBase), built once by the game's two calls,
        // and are drawn by FUN_001171A8 with the slot's tile set to theirs (so it does not load) and its dictionary
        // (FUN_0019B2E8(dictionary): the first texture, read three times in FUN_001171A8) taken from theirs.
        // After the four, FUN_001178F8 resets the scissor (FUN_00175408(0, 0, 640, 448), ra 0x117DA4) with s5 = the
        // radar, s3 / s2 = the block's first column / row: the hook there chains the work as guest tail calls (pc = the
        // game's function, ra = 0x175408: back through the hook), then the reset itself.
        constexpr uint32_t kDrawTile = 0x001171A8u, kDrawTileEnd = 0x00117640u;
        constexpr uint32_t kScissor = 0x00175408u;
        constexpr uint32_t kAfterTilesRa = 0x00117DA4u;
        constexpr uint32_t kInflate = 0x0021FA38u, kRelocate = 0x00324A50u, kFirstTexture = 0x0019B2E8u;
        constexpr uint32_t kTileBytes = 0x2200u;
        constexpr uint32_t kSlotTiles = 0x1B1Cu, kTileTable = 0x1B18u; // CRadar +
        constexpr uint32_t kRadarCentre = 0x004D3E68u;
        constexpr uint32_t kTag = vcs::memory::kRadarTilesBase + 64u * kTileBytes; // {"tex", 0}, FUN_00324A50's a0
        static_assert(64u * kTileBytes + 16u <= vcs::memory::kRadarTilesSize, "the radar's tiles do not fit");

        PS2Runtime::RecompiledFunction g_origScissor = nullptr, g_origFirstTexture = nullptr;
        enum class Op : uint8_t { Inflate, Relocate, Draw };
        struct Step
        {
            Op op;
            int8_t column, row, tile;
        };
        Step g_steps[200];
        int g_stepCount = 0, g_next = 0;
        bool g_chain = false;
        uint32_t g_chainRadar = 0, g_drawingTxd = 0;
        uint8_t g_savedSlots[4];
        uint8_t g_built[64] = {}; // 0 not yet, 1 being built, 2 ready
        std::atomic<bool> g_tilesOn{true};
        std::atomic<uint64_t> g_extraTiles{0}, g_chains{0}, g_builtCount{0};

        uint32_t tileBuffer(int tile)
        {
            return vcs::memory::kRadarTilesBase + uint32_t(tile) * kTileBytes;
        }

        // the next step as a guest tail call back to kScissor; false when there is none
        bool nextStep(uint8_t *rdram, R5900Context *ctx)
        {
            if (g_next >= g_stepCount)
                return false;
            const Step s = g_steps[g_next++];
            const uint32_t radar = g_chainRadar;
            switch (s.op)
            {
            case Op::Inflate: {
                const uint32_t table = rd32(rdram, radar + kTileTable) & PS2_RAM_MASK;
                SET_GPR_U32(ctx, 4, tileBuffer(s.tile));
                SET_GPR_U32(ctx, 5, rd32(rdram, table + uint32_t(s.tile) * 4u));
                SET_GPR_U32(ctx, 6, kTileBytes);
                SET_GPR_U32(ctx, 7, 0);
                ctx->pc = kInflate;
                break;
            }
            case Op::Relocate: {
                const uint32_t tag[2] = {0x00746578u, 0u};
                std::memcpy(rdram + kTag, tag, sizeof(tag));
                SET_GPR_U32(ctx, 4, kTag);
                SET_GPR_U32(ctx, 5, tileBuffer(s.tile));
                SET_GPR_U32(ctx, 6, 0);
                g_built[s.tile] = 2;
                g_builtCount.fetch_add(1, std::memory_order_relaxed);
                ctx->pc = kRelocate;
                break;
            }
            case Op::Draw: {
                const uint32_t slot = uint32_t(s.column & 1) + 2u * uint32_t(s.row & 1);
                rdram[radar + kSlotTiles + slot] = uint8_t(s.tile); // "already loaded": no load into the slot
                g_drawingTxd = tileBuffer(s.tile) + 0x20u;
                SET_GPR_U32(ctx, 4, radar);
                SET_GPR_U32(ctx, 5, uint32_t(int32_t(s.column)));
                SET_GPR_U32(ctx, 6, uint32_t(int32_t(s.row)));
                ctx->pc = kDrawTile;
                g_extraTiles.fetch_add(1, std::memory_order_relaxed);
                break;
            }
            }
            SET_GPR_U32(ctx, 31, kScissor);
            return true;
        }

        void planTiles(uint8_t *rdram, R5900Context *ctx)
        {
            g_stepCount = g_next = 0;
            const uint32_t radar = GPR_U32(ctx, 21) & PS2_RAM_MASK;
            const float range = rdf(rdram, radar + kRange);
            if (!g_tilesOn.load(std::memory_order_relaxed) || !(range > 240.0f) || !rd32(rdram, radar + kTileTable))
                return;
            const int c0 = int(GPR_U32(ctx, 19)), r0 = int(GPR_U32(ctx, 18)); // the game's 2x2
            const float cx = rdf(rdram, kRadarCentre), cy = rdf(rdram, kRadarCentre + 4);
            const int cMin = std::max(-2, int(std::floor((cx - range) * 0.002f + 4.0f)));
            const int cMax = std::min(9, int(std::floor((cx + range) * 0.002f + 4.0f)));
            const int rMin = std::max(-2, int(std::floor(4.0f - (cy + range) * 0.002f)));
            const int rMax = std::min(9, int(std::floor(4.0f - (cy - range) * 0.002f)));
            for (int r = rMin; r <= rMax; ++r)
                for (int c = cMin; c <= cMax; ++c)
                {
                    if (c >= c0 && c <= c0 + 1 && r >= r0 && r <= r0 + 1)
                        continue;
                    // FUN_001171A8 draws tile 0 outside the map
                    const int tile = (c >= 0 && c < 8 && r >= 0 && r < 8) ? r * 8 + c : 0;
                    if (g_stepCount + 3 > int(std::size(g_steps)))
                        break;
                    if (!g_built[tile])
                    {
                        g_built[tile] = 1;
                        g_steps[g_stepCount++] = {Op::Inflate, 0, 0, int8_t(tile)};
                        g_steps[g_stepCount++] = {Op::Relocate, 0, 0, int8_t(tile)};
                    }
                    g_steps[g_stepCount++] = {Op::Draw, int8_t(c), int8_t(r), int8_t(tile)};
                }
            g_chainRadar = radar;
        }

        PS2_GUEST_CC void scissor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ra = GPR_U32(ctx, 31);
            if (g_chain && ra == kScissor)
            {
                g_drawingTxd = 0;
                if (nextStep(rdram, ctx))
                    return;
                // all done: the slots' own tiles back, then the reset with the game's arguments, back to FUN_001178F8
                g_chain = false;
                std::memcpy(rdram + g_chainRadar + kSlotTiles, g_savedSlots, 4);
                SET_GPR_U32(ctx, 4, 0);
                SET_GPR_U32(ctx, 5, 0);
                SET_GPR_U32(ctx, 6, 640);
                SET_GPR_U32(ctx, 7, 448);
                SET_GPR_U32(ctx, 31, kAfterTilesRa);
                ctx->pc = kScissor;
            }
            else if (ra == kAfterTilesRa)
            {
                planTiles(rdram, ctx);
                if (g_stepCount)
                {
                    g_chain = true;
                    std::memcpy(g_savedSlots, rdram + g_chainRadar + kSlotTiles, 4);
                    g_chains.fetch_add(1, std::memory_order_relaxed);
                    nextStep(rdram, ctx);
                    return;
                }
            }
            g_origScissor(rdram, ctx, runtime);
        }

        // FUN_0019B2E8(dictionary) -> its first texture: an extra tile's own, while FUN_001171A8 draws one
        PS2_GUEST_CC void firstTexture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ra = GPR_U32(ctx, 31);
            if (g_drawingTxd && ra > kDrawTile && ra < kDrawTileEnd)
                SET_GPR_U32(ctx, 4, g_drawingTxd);
            g_origFirstTexture(rdram, ctx, runtime);
        }
    }

    void registerSettings()
    {
        settings::Spec s;
        s.key = "enhance.radar_range";
        s.page = "Game";
        s.section = "Map and saving";
        s.label = "Radar range";
        s.help = "How much of the city the radar shows: 100% is the original game (about 100 m around you on foot, up "
                 "to 250 m in a fast car); 200% shows twice as far. The radar still zooms out with your speed in a "
                 "vehicle, and a mission that sets its own zoom keeps it.";
        s.type = settings::Type::Integer;
        s.min = 100;
        s.max = 300;
        s.format = "%d%%";
        s.defaultValue = 100;
        s.env = "VCS_RADAR_RANGE";
        s.onChange = [](int v) { g_range.store(v, std::memory_order_relaxed); };
        settings::add(s);

        s = {};
        s.key = "enhance.radar_zoom_out";
        s.page = "Game";
        s.section = "Map and saving";
        s.label = "Radar zoom-out";
        s.help = "How far the radar zooms out for a few seconds when you press its key (Keyboard > Shortcuts > Radar zoom-out, M), "
                 "against the original range: 300% shows three times as far. Press the key again to come back in.";
        s.type = settings::Type::Integer;
        s.min = 150;
        s.max = 600;
        s.format = "%d%%";
        s.defaultValue = 300;
        s.env = "VCS_RADAR_ZOOM_OUT";
        s.onChange = [](int v) { g_out.store(v, std::memory_order_relaxed); };
        settings::add(s);

        s = {};
        s.key = "enhance.radar_zoom_seconds";
        s.page = "Game";
        s.section = "Map and saving";
        s.label = "Radar zoom-out time";
        s.help = "How long the radar stays zoomed out after its key (Keyboard > Shortcuts > Radar zoom-out, M).";
        s.type = settings::Type::Integer;
        s.min = 1;
        s.max = 20;
        s.format = "%d s";
        s.defaultValue = 5;
        s.env = "VCS_RADAR_ZOOM_SECONDS";
        s.onChange = [](int v) { g_seconds.store(v, std::memory_order_relaxed); };
        settings::add(s);

        s = {};
        s.key = "controls.radar_zoom_key";
        s.page = "Keyboard";
        s.section = "Shortcuts";
        s.label = "Radar zoom-out";
        s.help = "Zooms the radar out for a few seconds to see more of the city around you; press it again to come back "
                 "in (how far and how long: Game > Map and saving).";
        s.type = settings::Type::Key;
        s.group = "keys";
        s.optional = true;
        s.defaultValue = platform::KEY_M;
        settings::add(s);
    }

    void onHostFrame(bool menus)
    {
        const int key = settings::value("controls.radar_zoom_key");
        if (!menus && key > 0 && (platform::keyPressed(key) || ps2control::keyPressed(key)))
            toggleZoom();
    }

    void install(PS2Runtime &runtime)
    {
        if (const char *env = std::getenv("VCS_RADAR_HOOKS"); env && env[0] == '0')
            std::fprintf(stderr, "[radar] range left alone (VCS_RADAR_HOOKS=0)\n");
        else if ((g_orig = runtime.lookupFunction(kAfterRange)))
        {
            runtime.replaceFunction(kAfterRange, &afterRange);
            g_installed = true;
            if (const char *t = std::getenv("VCS_RADAR_TILES"); t && t[0] == '0')
                g_tilesOn = false;
            if ((g_origScissor = runtime.lookupFunction(kScissor)) &&
                (g_origFirstTexture = runtime.lookupFunction(kFirstTexture)) && runtime.lookupFunction(kDrawTile) &&
                runtime.lookupFunction(kInflate) && runtime.lookupFunction(kRelocate))
            {
                runtime.replaceFunction(kScissor, &scissor);
                runtime.replaceFunction(kFirstTexture, &firstTexture);
            }
            else
                std::fprintf(stderr, "[radar] the map's tile functions not found: the game's 2x2 tiles only\n");
        }
        else
            std::fprintf(stderr, "[radar] FUN_002AF118 not found: the radar's range as in the original game\n");

        ps2control::addCommand("radar", [](const std::string &args, ps2control::Reply reply) {
            if (args.find("out") != std::string::npos)
            {
                toggleZoom();
                return reply("ok");
            }
            char text[256];
            std::snprintf(text, sizeof(text),
                          "ok hooked=%d range=%d out=%d secs=%d factor=%.3f game=%.1f set=%.1f zooming=%d calls=%llu "
                          "tiles=%d extra_tiles=%llu chains=%llu built=%llu",
                          g_installed ? 1 : 0, g_range.load(), g_out.load(), g_seconds.load(), g_lastFactor.load(),
                          g_lastGame.load(), g_lastSet.load(), g_zoomUntil.load() > nowNs() ? 1 : 0,
                          (unsigned long long)g_calls.load(), g_tilesOn.load() ? 1 : 0, (unsigned long long)g_extraTiles.load(), (unsigned long long)g_chains.load(),
                          (unsigned long long)g_builtCount.load());
            reply(text);
        });
    }
}
