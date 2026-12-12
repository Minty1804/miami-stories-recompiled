// See vcs_traffic_models.h. Read from the MIPS (game-internals.md 12m):
// - CStreaming (*0x489FF8) +0x18 the vehicle models loaded, +0x1C the most wanted (12), +0x20 the list (20 ids, -1 free),
//   +0x70 the list's cursor. FUN_003C8CD8(streaming, model) lists a model whose file has come; with 12 it removes an unused
//   one first. FUN_003C8618(streaming, model) is RemoveModel: it takes a model off the list and off its class.
// - The traffic classes (13): 0x74D4F0 how many models of a class are loaded, 0x74DA40 which (25 a class, -1 after the
//   last), 0x74D528 their frequencies added up; 0x749130 how often a class was asked for since its last read.
// - FUN_003C90E8 reads the next zone car when 0x48A014, counted down a frame at a time from 350, is below 0.
// - FUN_00432A38(class) picks the model of a car about to be built, by frequency.
#include "game/vcs_traffic_models.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_control.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

namespace vcs
{
    namespace
    {
        constexpr uint32_t kListVehicle = 0x003C8CD8u, kRemoveModel = 0x003C8618u, kStreamZoneCars = 0x003C90E8u,
                           kPickLoaded = 0x00432A38u;
        constexpr uint32_t kListCount = 0x18u, kListWanted = 0x1Cu, kList = 0x20u, kListSize = 20u;
        constexpr uint32_t kClassCount = 0x0074D4F0u, kClassModels = 0x0074DA40u, kClassFrequency = 0x0074D528u,
                           kClassAsked = 0x00749130u;
        constexpr uint32_t kClasses = 13u, kClassRow = 100u, kClassRoom = 24u; // 25 with the -1 that ends a row
        constexpr uint32_t kZoneCarTimer = 0x0048A014u, kTimeMs = 0x004CD104u;
        constexpr uint32_t kModelInfos = 0x00486518u, kModelCount = 0x004CD10Cu;
        constexpr uint32_t kInfoType = 0x10u, kTypeVehicle = 6u, kInfoFrequency = 0x272u, kInfoClass = 0x275u;
        constexpr uint32_t kStreamingHeap = 0x0051F420u;
        constexpr uint32_t kVehiclePool = 0x00487A98u, kVehicleSize = 0x8C0u, kModelIndex = 0x56u;

        constexpr uint32_t kHeapBig = 8u * 1024u * 1024u, kHeapReserve = 3u * 1024u * 1024u;
        constexpr uint32_t kReadEveryMs = 1500u;

        PS2Runtime::RecompiledFunction g_listVehicle = nullptr, g_removeModel = nullptr, g_streamZoneCars = nullptr,
                                       g_pickLoaded = nullptr;
        std::atomic<uint32_t> g_kept{0}; // models kept past the game's 12
        uint32_t g_readAt = 0;
        std::atomic<const uint8_t *> g_ram{nullptr}; // for the command

        template <typename T = uint32_t> T rd(const uint8_t *ram, uint32_t at)
        {
            T v;
            std::memcpy(&v, ram + (at & PS2_RAM_MASK), sizeof v);
            return v;
        }
        template <typename T> void wr(uint8_t *ram, uint32_t at, T v) { std::memcpy(ram + (at & PS2_RAM_MASK), &v, sizeof v); }

        bool bigHeap(const uint8_t *ram) { return rd(ram, kStreamingHeap) >= kHeapBig; }
        bool roomToKeep(const uint8_t *ram)
        {
            const uint32_t size = rd(ram, kStreamingHeap), used = rd(ram, kStreamingHeap + 0x14u);
            return size >= kHeapBig && used + kHeapReserve < size;
        }

        uint32_t vehicleInfo(const uint8_t *ram, uint32_t model) // 0: not a vehicle
        {
            if (model >= rd(ram, kModelCount))
                return 0;
            const uint32_t info = rd(ram, rd(ram, kModelInfos) + model * 4u);
            return info && rd<uint8_t>(ram, info + kInfoType) == kTypeVehicle ? info : 0;
        }

        uint32_t models(const uint8_t *ram, uint32_t cls)
        {
            uint32_t n = 0;
            while (n < kClassRoom && rd<int32_t>(ram, kClassModels + cls * kClassRow + n * 4u) >= 0)
                ++n;
            return std::min(n, rd(ram, kClassCount + cls * 4u));
        }

        // FUN_00432E90, once a model
        void addToClass(uint8_t *ram, uint32_t model, uint32_t info)
        {
            const int cls = rd<int8_t>(ram, info + kInfoClass);
            if (cls < 0 || cls >= static_cast<int>(kClasses))
                return;
            const uint32_t n = models(ram, cls), row = cls * kClassRow;
            for (uint32_t i = 0; i < n; ++i)
                if (rd(ram, kClassModels + row + i * 4u) == model)
                    return;
            if (n >= kClassRoom)
                return;
            const int32_t before = n ? rd<int32_t>(ram, kClassFrequency + row + (n - 1u) * 4u) : 0;
            wr<uint32_t>(ram, kClassModels + row + n * 4u, model);
            wr<int32_t>(ram, kClassFrequency + row + n * 4u, before + rd<int16_t>(ram, info + kInfoFrequency));
            wr<uint32_t>(ram, kClassCount + cls * 4u, n + 1u);
        }

        // FUN_00432F08
        void removeFromClass(uint8_t *ram, uint32_t model, uint32_t info)
        {
            const int cls = rd<int8_t>(ram, info + kInfoClass);
            if (cls < 0 || cls >= static_cast<int>(kClasses))
                return;
            const uint32_t n = models(ram, cls), row = cls * kClassRow;
            uint32_t i = 0;
            while (i < n && rd(ram, kClassModels + row + i * 4u) != model)
                ++i;
            if (i == n)
                return;
            const int32_t before = i ? rd<int32_t>(ram, kClassFrequency + row + (i - 1u) * 4u) : 0;
            const int32_t own = rd<int32_t>(ram, kClassFrequency + row + i * 4u) - before;
            for (; i + 1u < n; ++i)
            {
                wr(ram, kClassModels + row + i * 4u, rd(ram, kClassModels + row + (i + 1u) * 4u));
                wr<int32_t>(ram, kClassFrequency + row + i * 4u, rd<int32_t>(ram, kClassFrequency + row + (i + 1u) * 4u) - own);
            }
            wr<int32_t>(ram, kClassModels + row + i * 4u, -1);
            wr<uint32_t>(ram, kClassCount + cls * 4u, n - 1u);
        }

        bool listed(const uint8_t *ram, uint32_t streaming, uint32_t model)
        {
            for (uint32_t i = 0; i < kListSize; ++i)
                if (rd(ram, streaming + kList + i * 4u) == model)
                    return true;
            return false;
        }

        // a model has come, the list is full: kept beside the list instead of one of the twelve going
        PS2_GUEST_CC void listVehicle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t streaming = GPR_U32(ctx, 4), model = GPR_U32(ctx, 5);
            const uint32_t info = vehicleInfo(rdram, model);
            if (info && rd<int32_t>(rdram, streaming + kListCount) >= rd<int32_t>(rdram, streaming + kListWanted) && roomToKeep(rdram))
            {
                addToClass(rdram, model, info);
                g_kept.fetch_add(1, std::memory_order_relaxed);
                SET_GPR_U32(ctx, 2, 1u);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            g_listVehicle(rdram, ctx, runtime);
        }

        // RemoveModel takes a model off its class only when it is on the list: ours first
        PS2_GUEST_CC void removeModel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t streaming = GPR_U32(ctx, 4), model = GPR_U32(ctx, 5);
            if (const uint32_t info = vehicleInfo(rdram, model); info && !listed(rdram, streaming, model))
                removeFromClass(rdram, model, info);
            g_removeModel(rdram, ctx, runtime);
        }

        // once a frame: the next zone car after 1.5 s of game time, not 350 frames
        PS2_GUEST_CC void streamZoneCars(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            g_ram.store(rdram, std::memory_order_relaxed);
            if (roomToKeep(rdram))
            {
                const uint32_t now = rd(rdram, kTimeMs);
                const int32_t left = rd<int32_t>(rdram, kZoneCarTimer);
                static int32_t last = -1;
                if (left > last) // just read one
                    g_readAt = now;
                if (left >= 0 && now - g_readAt >= kReadEveryMs)
                    wr<int32_t>(rdram, kZoneCarTimer, -1);
                last = rd<int32_t>(rdram, kZoneCarTimer);
            }
            g_streamZoneCars(rdram, ctx, runtime);
        }

        // the game's pick by frequency, each model's share divided by how many of it are about already
        PS2_GUEST_CC void pickLoaded(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t cls = GPR_U32(ctx, 4), n = cls < kClasses ? models(rdram, cls) : 0;
            if (n < 2 || !bigHeap(rdram))
            {
                g_pickLoaded(rdram, ctx, runtime);
                return;
            }
            wr<uint32_t>(rdram, kClassAsked + cls * 4u, rd(rdram, kClassAsked + cls * 4u) + 1u);
            const uint32_t row = cls * kClassRow;
            uint32_t about[kClassRoom] = {}, ids[kClassRoom];
            for (uint32_t i = 0; i < n; ++i)
                ids[i] = rd(rdram, kClassModels + row + i * 4u);
            if (const uint32_t pool = rd(rdram, kVehiclePool))
            {
                const uint32_t entries = rd(rdram, pool), flags = rd(rdram, pool + 4u), size = std::min(rd(rdram, pool + 8u), 256u);
                for (uint32_t v = 0; v < size; ++v)
                    if (!(rd<uint8_t>(rdram, flags + v) & 0x80u))
                        for (uint32_t i = 0; i < n; ++i)
                            about[i] += rd<uint16_t>(rdram, entries + v * kVehicleSize + kModelIndex) == ids[i];
            }
            double weight[kClassRoom], sum = 0.0;
            int32_t before = 0;
            for (uint32_t i = 0; i < n; ++i)
            {
                const int32_t to = rd<int32_t>(rdram, kClassFrequency + row + i * 4u);
                weight[i] = std::max(to - before, 1) / (1.0 + 3.0 * about[i]);
                before = to;
                sum += weight[i];
            }
            static std::minstd_rand rng(std::random_device{}());
            double at = std::uniform_real_distribution<double>(0.0, sum)(rng);
            uint32_t pick = 0;
            while (pick + 1u < n && (at -= weight[pick]) > 0.0)
                ++pick;
            SET_GPR_U32(ctx, 2, ids[pick]);
            ctx->pc = GPR_U32(ctx, 31);
        }
    }

    void installTrafficModelHooks(PS2Runtime &runtime)
    {
        // trafficmodels -> ok kept=<models kept past the twelve so far> loaded=<n> <the ids, by class>
        ps2control::addCommand("trafficmodels", [](const std::string &, ps2control::Reply reply) {
            const uint8_t *ram = g_ram.load(std::memory_order_relaxed);
            std::string ids;
            uint32_t n = 0;
            for (uint32_t cls = 0; ram && cls < kClasses; ++cls)
                for (uint32_t i = 0; i < models(ram, cls); ++i, ++n)
                    ids += " " + std::to_string(rd(ram, kClassModels + cls * kClassRow + i * 4u));
            reply("ok kept=" + std::to_string(g_kept.load(std::memory_order_relaxed)) + " loaded=" + std::to_string(n) + ids);
        });
        if (const char *e = std::getenv("VCS_TRAFFIC_MODELS"); e && e[0] == '0')
            return;
        g_listVehicle = runtime.lookupFunction(kListVehicle);
        g_removeModel = runtime.lookupFunction(kRemoveModel);
        g_streamZoneCars = runtime.lookupFunction(kStreamZoneCars);
        g_pickLoaded = runtime.lookupFunction(kPickLoaded);
        if (!g_listVehicle || !g_removeModel || !g_streamZoneCars || !g_pickLoaded)
        {
            std::fprintf(stderr, "[traffic-models] functions not found: the game's twelve models\n");
            return;
        }
        runtime.replaceFunction(kListVehicle, &listVehicle);
        runtime.replaceFunction(kRemoveModel, &removeModel);
        runtime.replaceFunction(kStreamZoneCars, &streamZoneCars);
        runtime.replaceFunction(kPickLoaded, &pickLoaded);
    }
}
