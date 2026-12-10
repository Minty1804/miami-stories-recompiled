// World: traffic / pedestrian density and draw distance (docs/game-internals.md 6o, 12d).
//
// Density. Mission scripts set the game's density multipliers all the time (0 to clear the streets, 10 for the
// credits; CarDensityMultiplier 0x48A968, PedDensityMultiplier 0x487FF8), and saves keep them, so those stay the
// scripts'. The spawners multiply them by a constant of their own, read nowhere else: cars FUN_00430290 by 0.7 at
// 0x48A680, peds FUN_002B17A8 by 0.4 at 0x48A67C. Scaling those constants scales every script's density the same way
// (0 stays 0). A spawn also happens only where a random 0..15 is at most the road's (or path's) class in the table
// 0x487498 = {0, 4, 7, 15}; each spawner gets that chance times the setting (class 0 - next to no traffic - as it is),
// written before the car spawner FUN_00430290 and the ped spawner FUN_002B17A8 run, the only code that reads it.
//
// The pools (40 vehicles, 70 peds) are where more traffic would go wrong: every 8th frame, with fewer than 8 slots free,
// the game deletes the car (FUN_00433188) or ped (FUN_002B0C00) closest to the camera - in view or not. So each
// spawner's cap (cars: random + the other car counters below 0x48A9A8, 16; peds: below 0x488004 / 0x488008, 25 / 30)
// is set right before it runs: above the original only while 16 slots stay free in each pool (and 2 more peds for a
// car's driver) - the 8 that trigger the deletion and 8 for the missions' own CREATE_CHAR / CREATE_CAR.
//
// Cars in view stay: the game removes a car beyond 160 m x GenerationDistMultiplier even on screen (PossiblyRemoveVehicle
// FUN_00433378; 60 m when it thinks the car is off screen - a 4:3 test). With more traffic or a longer draw distance
// that is where cars vanished in front of the player, so the removal is skipped for a car inside the view and within
// the distance cars are drawn at (160 m x GenerationDistMultiplier x the draw distance). It is removed once out of view.
//
// Draw distance. CCamera::Process multiplies LODDistMultiplier (TheCamera+0x7DC: 70 / FOV, more when high up, at most
// 2) by 0x4887F8 - 1.0 in the executable, never written, the PS2 build's counterpart of VC's ms_lodDistScale - after
// it copied the value into GenerationDistMultiplier, so spawn distances do not change. Every model's LOD distances and
// the entity visibility test scale with it.
//
// 100% on all three writes the game's own values and every hook passes through: the original game.
// VCS_WORLD_DETAIL_HOOKS=0 writes nothing and hooks nothing; VCS_WORLD_KEEP=0 drops the pool reserve and keeps no car
// in view (the caps as scaled: how it was before 2026-11-07's fix, to compare). Either way a car that disappears
// within 100 m in view is counted and logged ([world] car vanished in view).
#include "game/vcs_world_detail.h"

#include "game/vcs_display.h"
#include "game/vcs_hle_world.h"
#include "game/vcs_memory.h"
#include "game/vcs_vu_clipper.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_control.h"
#include "settings/settings.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <map>
#include <cstring>
#include <string>

namespace vcs::world
{
    namespace
    {
        constexpr uint32_t kCarFactor = 0x0048A680u; // float 0.7 (FUN_00430290)
        constexpr uint32_t kPedFactor = 0x0048A67Cu; // float 0.4 (FUN_002B17A8)
        constexpr uint32_t kCarCap = 0x0048A9A8u;    // int 16: random cars + the other car counters
        constexpr uint32_t kCarCounters = 0x0048A96Cu; // NumRandomCars, +4, +8, +0xC, (+0x10 not counted), +0x14, +0x18
        constexpr uint32_t kPedCapOut = 0x00488004u; // int 25: peds outdoors (CGame::currArea 0)
        constexpr uint32_t kPedCapIn = 0x00488008u;  // int 30: peds elsewhere
        constexpr uint32_t kPedCount = 0x004CD550u;  // the ped count the spawner compares (set just before it runs)
        constexpr uint32_t kLodScale = 0x004887F8u;  // float 1.0: LODDistMultiplier's last factor
        constexpr uint32_t kSpawnChance = 0x00487498u; // u8[4] {0, 4, 7, 15}: spawn when rand & 15 <= [road class]
        constexpr uint32_t kCarSpawner = 0x00430290u;
        constexpr uint32_t kPedSpawner = 0x002B17A8u;
        constexpr uint32_t kPossiblyRemoveVehicle = 0x00433378u; // (vehicle a0)
        constexpr uint32_t kCamera = 0x006F44D0u;  // TheCamera: right +0, forward +0x10, up +0x20, position +0x30
        constexpr uint32_t kGenerationDist = kCamera + 0x7D0u; // GenerationDistMultiplier
        constexpr uint32_t kFov = 0x00487484u;     // degrees
        constexpr uint32_t kPedPool = 0x00487A94u;
        constexpr uint32_t kVehiclePool = 0x00487A98u;
        constexpr uint32_t kPackets = 0x00520F90u; // +0x14 half in use, +0x18 cursor up, +0x1C data down, halves from +0x20
        constexpr uint32_t kPacketHalf = 0xE6670u;
        // CPopulation's distance factor (FUN_002B44C8, no arguments, f0): 1 on foot, 1 + |player vehicle velocity xy|
        // - 0.1 clamped to [1, 1.5] in a vehicle (its +0x140 / +0x144). Every population distance is multiplied by it:
        // the ped spawn rings FUN_002AFE80 passes FUN_002B17A8 (on screen 35..60 m, off screen 10..20 m, the first two x
        // GenerationDistMultiplier) and the removal in FUN_002B0200 (65 m x GenerationDistMultiplier, 51 m with a ped
        // flag, 20 m off screen after a while) - so scaling it moves spawning and removal together (game-internals 12d).
        constexpr uint32_t kPopDistFactor = 0x002B44C8u;
        constexpr uint32_t kPlayers = 0x004E4910u, kPlayerIndex = 0x004CD128u, kPlayerSize = 0x190u;
        constexpr uint32_t kPedVehicle = 0x480u;

        constexpr int kMaxPercent = 300;
        constexpr int kCarCapMax = 28;       // FUN_00430148 stops at 30 random cars on its own
        constexpr int kPedCapMax = 45;
        constexpr int kVehicleReserve = 16;  // free slots kept: the game deletes the closest car below 8
        constexpr int kVehicleReserveWanted = 10; // with police after the player (Traffic while wanted): still above 8
        constexpr int kPedReserve = 16;      // the same for peds (FUN_002B0C00)
        constexpr int kDriverSlots = 2;      // a random car's driver (and a passenger) come from the ped pool
        constexpr float kCarRadius = 6.0f;   // the in-view test's margin

        bool g_enabled = false;
        bool g_keep = true; // VCS_WORLD_KEEP=0: no pool reserve, no keeping cars in view
        std::atomic<int> g_traffic{100}, g_peds{100}, g_draw{100}, g_pedDistance{100}, g_carDistance{100};
        constexpr int kPedDistanceMax = 200;
        constexpr int kCarDistanceMax = 200;
        // Car distance: GenerationDistMultiplier (TheCamera+0x7D0, which CCamera::Process 0x378DD8 rewrites every frame
        // at 0x37B068) scaled from the first car spawner call of a frame (FUN_00430148 from CGame::Process 0x3BAC88:
        // the spawn spot 110 m x it ahead) through RemoveDistantCars (0x3BAC98: 160 m x it in view) to
        // RemoveCarsIfThePoolGetsFull (FUN_00433188, 0x3BACA0), whose hook puts the camera's value back - so the next
        // frame's ped step (0x3BAB44, before the camera) sees the game's own.
        constexpr uint32_t kRemoveCarsIfPoolFull = 0x00433188u;
        PS2Runtime::RecompiledFunction g_origRemoveCarsIfPoolFull = nullptr;
        float g_genBase = 0.0f, g_genWritten = -1.0f; // game thread
        bool g_genScaled = false;
        PS2Runtime::RecompiledFunction g_origPopDistFactor = nullptr;

        struct Original
        {
            bool read = false;
            bool valid = false;
            float carFactor = 0, pedFactor = 0, lodScale = 0;
            int carCap = 0, pedCapOut = 0, pedCapIn = 0;
            uint32_t spawnChance = 0; // the four class bytes
        } g_orig;

        // game thread: the spawn-chance table for each spawner (0 until the first frame read the original)
        uint32_t g_carChance = 0, g_pedChance = 0;
        PS2Runtime::RecompiledFunction g_origCarSpawner = nullptr, g_origPedSpawner = nullptr, g_origRemoveVehicle = nullptr;

        // published for the command
        std::atomic<int> g_stCarCap{0}, g_stPedCapOut{0}, g_stPedCapIn{0}, g_stPedFree{-1}, g_stVehicleFree{-1},
            g_stPedsUsed{-1}, g_stVehiclesUsed{-1}, g_stPlayerInView{-1};
        std::atomic<float> g_stLod{1.0f}, g_stPedMean{0.0f}, g_stPedFar{0.0f};
        std::atomic<int> g_stPedCount{0}, g_stCarCount{0};
        std::atomic<float> g_stCarMean{0.0f}, g_stCarFar{0.0f};
        std::atomic<uint64_t> g_stSpawnSum{0}, g_stSpawnCount{0}; // cars made: their distance from the camera
        std::atomic<uint32_t> g_stPacketUsed{0}, g_stPacketPeak{0}, g_stCarChance{0}, g_stPedChance{0};
        std::atomic<uint32_t> g_stMinVehicleFree{999}, g_stMinPedFree{999}; // since the last query
        std::atomic<uint64_t> g_stKeptInView{0}, g_stVanished{0};
        // the vanish detector: per vehicle pool slot, its flag byte (generation) last frame when it was near and in view
        int g_nearInView[256];
        float g_nearDist[256];
        // CWorld::Remove (FUN_0018FA50, entity a0): who removed each vehicle slot last (its return address), for the log
        uint32_t g_removedBy[256];
        PS2Runtime::RecompiledFunction g_origWorldRemove = nullptr;

        // VCS_FAR_CLIP: the far plane (and so the fog end) at this distance instead of 2000 (outdoors only)
        float g_farClip = 0.0f;
        // [Minty1804 fork] World "Far view from interiors" (the user's report, 2026-11-19: from the
        // safehouse window the city showed while aiming and vanished when not). Indoors (currArea not 0 / 4) the
        // follow-ped camera FUN_0029DAB0 sets the far plane to 1000 (jals at 0x29DB7C and 0x29F8B8, near 0.3 before
        // each); every other camera mode - aiming (mode 11) among them - keeps the 2000 FUN_0021E950 sets. The far
        // plane cuts the world (0x4CD12C, IsSphereVisible) and ends the fog, so through a window the follow camera
        // showed the bridge and not the towers behind it, which the aiming camera showed - at 100% draw distance too,
        // more of them with a longer one. On: the follow camera keeps 2000 indoors as well (the near plane stays 0.3).
        // Always on since 2026-11-20 (the user's wish: no setting any more); VCS_INTERIOR_FAR_VIEW=0 is the way back.
        std::atomic<int> g_interiorFarView{1};
        PS2Runtime::RecompiledFunction g_origSetFar = nullptr, g_origProjection = nullptr;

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
        void wr32(uint8_t *ram, uint32_t a, uint32_t v)
        {
            if (rd32(ram, a) != v)
                std::memcpy(ram + (a & PS2_RAM_MASK), &v, 4);
        }
        void wrf(uint8_t *ram, uint32_t a, float f)
        {
            uint32_t v;
            std::memcpy(&v, &f, 4);
            wr32(ram, a, v);
        }

        PS2_GUEST_CC void worldRemove(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (const uint32_t pool = rd32(rdram, kVehiclePool) & PS2_RAM_MASK)
            {
                const uint32_t entries = rd32(rdram, pool) & PS2_RAM_MASK, e = GPR_U32(ctx, 4) & PS2_RAM_MASK;
                const uint32_t size = rd32(rdram, pool + 8);
                if (size <= 256 && e >= entries && e < entries + size * 0x8C0u && (e - entries) % 0x8C0u == 0)
                    g_removedBy[(e - entries) / 0x8C0u] = GPR_U32(ctx, 31);
            }
            g_origWorldRemove(rdram, ctx, runtime);
        }

        // free entries of a CPool (+0 entries, +4 flag bytes - bit 0x80 free -, +8 size); -1 before it exists
        int poolFree(const uint8_t *ram, uint32_t poolPtr, int *used = nullptr)
        {
            if (used)
                *used = -1;
            const uint32_t pool = rd32(ram, poolPtr);
            if (!pool)
                return -1;
            const uint32_t flags = rd32(ram, pool + 4);
            const int size = static_cast<int>(rd32(ram, pool + 8));
            if (!flags || size <= 0 || size > 4096)
                return -1;
            int spare = 0;
            const uint8_t *f = ram + (flags & PS2_RAM_MASK);
            for (int i = 0; i < size; ++i)
                spare += (f[i] & 0x80) ? 1 : 0;
            if (used)
                *used = size - spare;
            return spare;
        }

        void noteMin(std::atomic<uint32_t> &m, int v)
        {
            if (v >= 0 && static_cast<uint32_t>(v) < m.load(std::memory_order_relaxed))
                m.store(static_cast<uint32_t>(v), std::memory_order_relaxed);
        }

        int scaledCap(int original, int percent, int limit)
        {
            if (percent <= 100)
                return original;
            return std::clamp(static_cast<int>(std::lround(original * percent / 100.0)), original, std::max(original, limit));
        }

        // a cap above the original only as far as the pools keep their reserve: never below the original (the game's
        // own behaviour), never more spawns than leave `room` slots free
        int poolCap(int original, int scaled, int count, int room)
        {
            if (scaled <= original || !g_keep)
                return scaled;
            return std::max(original, std::min(scaled, count + std::max(room, 0)));
        }

        // the peds in the pool (0xD20 bytes each, vcs_driveby.cpp) other than the player: count, mean and farthest 2D
        // distance from the camera - for the command (tests of the ped distance)
        // (cars: the vehicle pool, 0x8C0 bytes each, the player's own car left out)
        void pedDistances(const uint8_t *ram, int &count, float &mean, float &farthest, bool cars = false)
        {
            count = 0;
            mean = farthest = 0.0f;
            const uint32_t pool = rd32(ram, cars ? kVehiclePool : kPedPool) & PS2_RAM_MASK;
            if (!pool)
                return;
            const uint32_t entries = rd32(ram, pool) & PS2_RAM_MASK, flags = rd32(ram, pool + 4) & PS2_RAM_MASK;
            const int size = std::min(static_cast<int>(rd32(ram, pool + 8)), 256);
            uint32_t player = rd32(ram, kPlayers) & PS2_RAM_MASK;
            if (cars)
                player = player ? rd32(ram, player + kPedVehicle) & PS2_RAM_MASK : 0u;
            const float cx = rdf(ram, kCamera + 0x30), cy = rdf(ram, kCamera + 0x34);
            for (int i = 0; i < size && entries && flags; ++i)
            {
                const uint32_t ped = entries + static_cast<uint32_t>(i) * (cars ? 0x8C0u : 0xD20u);
                if ((ram[flags + i] & 0x80) || ped == player)
                    continue;
                const float d = std::hypot(rdf(ram, ped + 0x30) - cx, rdf(ram, ped + 0x34) - cy);
                ++count;
                mean += d;
                farthest = std::max(farthest, d);
            }
            if (count)
                mean /= static_cast<float>(count);
        }

        // [Minty1804 fork] Traffic while wanted (the user's report, 2026-11-27: with a few patrol cars after the player
        // no more traffic came). FUN_00430290 makes a car only while NumRandomCars + the five other counters (police
        // 0x48A970 among them, kCarCounters) are below the cap 0x48A9A8 (16; 0x430420), and it makes the police cars
        // itself: with the player's wanted level (ped +0x920) at 2 or more and fewer police cars than the wanted
        // level's maximum (ped +0x91A; 0x430464 - 0x430478) a spot gets a police car. So the police took the traffic's
        // places one by one. On: the cap grows by the police cars there are (cars only: the zone's random-car limit,
        // 0x4303D4, is the game's), the pool reserve still the bound.
        constexpr uint32_t kLawCars = 0x0048A970u; // NumLawEnforcerCars
        std::atomic<int> g_wantedTraffic{0}, g_stLawCars{0};

        int carCount(const uint8_t *ram)
        {
            int sum = 0;
            for (uint32_t off : {0x00u, 0x04u, 0x08u, 0x0Cu, 0x14u, 0x18u})
                sum += static_cast<int>(rd32(ram, kCarCounters + off));
            return sum;
        }

        void writeCarCap(uint8_t *ram)
        {
            const int traffic = std::clamp(g_traffic.load(std::memory_order_relaxed), 100, kMaxPercent);
            const int vehicleFree = poolFree(ram, kVehiclePool), pedFree = poolFree(ram, kPedPool);
            const int room = std::min(vehicleFree - kVehicleReserve, pedFree - kPedReserve - kDriverSlots);
            int cap = poolCap(g_orig.carCap, scaledCap(g_orig.carCap, traffic, kCarCapMax), carCount(ram), room);
            // [Minty1804 fork] Traffic while wanted: the police cars (kLawCars) do not take the traffic's places - as far
            // as the pools keep their reserve. The vehicle pool (40) is what binds: at 300% traffic ~26 cars are in it,
            // so with the full reserve (16) there was no room left and the police still took the traffic's places (the
            // user's report again, 2026-12-09). While the police are after the player the reserve is 10 - still above
            // the 8 below which the game deletes the closest car - which makes room for the patrol cars (up to 4 at 6
            // stars, measured).
            if (g_wantedTraffic.load(std::memory_order_relaxed))
            {
                const int law = std::clamp(static_cast<int>(rd32(ram, kLawCars)), 0, 40);
                const int roomWanted = std::min(vehicleFree - kVehicleReserveWanted, pedFree - kPedReserve - kDriverSlots);
                if (law > 0)
                    cap = std::max(cap, std::min(cap + law, carCount(ram) + std::max(roomWanted, 0)));
                g_stLawCars.store(law, std::memory_order_relaxed);
            }
            wr32(ram, kCarCap, static_cast<uint32_t>(cap));
            g_stCarCap.store(cap, std::memory_order_relaxed);
            noteMin(g_stMinVehicleFree, vehicleFree);
            noteMin(g_stMinPedFree, pedFree);
        }

        void writePedCaps(uint8_t *ram)
        {
            const int peds = std::clamp(g_peds.load(std::memory_order_relaxed), 100, kMaxPercent);
            const int pedFree = poolFree(ram, kPedPool);
            const int count = static_cast<int>(rd32(ram, kPedCount));
            const int room = pedFree - kPedReserve;
            const int out = poolCap(g_orig.pedCapOut, scaledCap(g_orig.pedCapOut, peds, kPedCapMax), count, room);
            const int in = poolCap(g_orig.pedCapIn, scaledCap(g_orig.pedCapIn, peds, kPedCapMax), count, room);
            wr32(ram, kPedCapOut, static_cast<uint32_t>(out));
            wr32(ram, kPedCapIn, static_cast<uint32_t>(in));
            g_stPedCapOut.store(out, std::memory_order_relaxed);
            g_stPedCapIn.store(in, std::memory_order_relaxed);
            noteMin(g_stMinPedFree, pedFree);
        }

        // inside the camera's view (a little wider than the picture), whatever is in front: TheCamera's matrix and the
        // FOV global, widened by the Hor+ factor (the view's height stays 4:3's)
        bool inView(const uint8_t *ram, const float *p, float radius)
        {
            const float d[3] = {p[0] - rdf(ram, kCamera + 0x30), p[1] - rdf(ram, kCamera + 0x34), p[2] - rdf(ram, kCamera + 0x38)};
            auto dot = [&](uint32_t row) {
                return d[0] * rdf(ram, kCamera + row) + d[1] * rdf(ram, kCamera + row + 4) + d[2] * rdf(ram, kCamera + row + 8);
            };
            const float y = dot(0x10);
            if (y < -radius)
                return false;
            const float fov = rdf(ram, kFov);
            const float t = std::tan(std::clamp(fov, 10.0f, 170.0f) * 3.14159265f / 360.0f) * 1.15f;
            const float tanH = t * std::max(1.0f, vcs::aspectWidening()), tanV = t * 0.75f;
            return std::fabs(dot(0x00)) <= std::max(y, 0.0f) * tanH + radius &&
                   std::fabs(dot(0x20)) <= std::max(y, 0.0f) * tanV + radius;
        }

        bool active() { return g_orig.valid && (g_traffic.load(std::memory_order_relaxed) > 100 || g_peds.load(std::memory_order_relaxed) > 100 || g_draw.load(std::memory_order_relaxed) > 100); }

        void readOriginals(const uint8_t *ram)
        {
            g_orig.read = true;
            g_orig.carFactor = rdf(ram, kCarFactor);
            g_orig.pedFactor = rdf(ram, kPedFactor);
            g_orig.lodScale = rdf(ram, kLodScale);
            g_orig.carCap = static_cast<int>(rd32(ram, kCarCap));
            g_orig.pedCapOut = static_cast<int>(rd32(ram, kPedCapOut));
            g_orig.pedCapIn = static_cast<int>(rd32(ram, kPedCapIn));
            g_orig.spawnChance = rd32(ram, kSpawnChance);
            // the executable's values (docs/game-internals.md 12d); anything else: another build, leave it alone
            g_orig.valid = g_orig.carFactor == 0.7f && g_orig.pedFactor == 0.4f && g_orig.lodScale == 1.0f &&
                           g_orig.carCap == 16 && g_orig.pedCapOut == 25 && g_orig.pedCapIn == 30 &&
                           g_orig.spawnChance == 0x0F070400u;
            if (!g_orig.valid)
                std::fprintf(stderr,
                             "[world] unexpected spawner / LOD values (car %g cap %d, ped %g caps %d/%d, lod %g): density "
                             "and draw distance left alone\n",
                             g_orig.carFactor, g_orig.carCap, g_orig.pedFactor, g_orig.pedCapOut, g_orig.pedCapIn,
                             g_orig.lodScale);
        }

        // the spawn-chance table at `percent`: each class's chance ((value + 1) / 16) times it, class 0 as it is
        uint32_t scaledChance(uint32_t original, int percent)
        {
            if (percent <= 100)
                return original;
            uint32_t out = original & 0xFFu;
            for (int c = 1; c < 4; ++c)
            {
                const int v = static_cast<int>((original >> (c * 8)) & 0xFFu);
                const int scaled = std::clamp(static_cast<int>(std::lround((v + 1) * percent / 100.0)) - 1, v, 15);
                out |= static_cast<uint32_t>(scaled) << (c * 8);
            }
            return out;
        }

        // [Minty1804 fork] Traffic at a raised Car distance (after willzmkv's (dejot) bca7997, FORK_IMPORTS row 42). The car
        // spawner (FUN_00430290) builds a car on a path node, then throws it away unless two checks pass, both through
        // CWorld::FindObjectsInRange (0x195380, a leaf; the count of what it found at 0x1F0($sp), nothing else written):
        // - "clear20A" (the call returning to 0x43206C, only while the player is on foot or stands still: 0x24C($sp)):
        //   nothing within the car's bound radius + 20 m - against the cars queued at the next junction 19-23 m on in the
        //   same lane it threw most cars away. The 10 m check and the bound-radius one (clear20B) still keep cars apart;
        //   while driving the game skips it too. Dropped with Car distance or Traffic density above 100 %.
        // - "not_toward" (0x4320F4, after the call returning to 0x4320C4): the car must drive towards the player (the dot
        //   of its direction 0x80/0x84($sp) and the way to the player 0x90/0x94($sp) negative). With the node list moved
        //   ahead by Car distance, most spots past the game's 160 m lie on one-way avenues heading away: willzmkv measured
        //   97-99 % of the cars built there thrown away. Between 160 m and 80 % of the raised distance (not at the removal
        //   edge, where a car would go at once) the direction counts as towards.
        // Both decided here at the call's start, before the original runs (AGENTS.md rule 2) - theirs flipped not_toward
        // after the call returned, if it had found nothing. The same: 0x80 - 0x94 are written before the call and read
        // only after it, and a spot the call finds anything at is thrown away before 0x80 is read (0x4320C8).
        // VCS_CAR_SPAWN_GATES=game keeps both checks as the game has them.
        constexpr uint32_t kFindObjectsInRange = 0x00195380u;
        constexpr uint32_t kClear20AReturn = 0x0043206Cu;
        constexpr uint32_t kClearSpotReturn = 0x004320C4u;
        constexpr uint32_t kClear10Return = 0x00430BA0u; // clear10: 10 m round the spot, before the car is built
        PS2Runtime::RecompiledFunction g_origFindObjectsInRange = nullptr;
        std::atomic<uint64_t> g_stClear20A{0}, g_stTowards{0}; // checks relaxed (worlddetail clear20a= towards=)
        // the spawner's funnel, whatever VCS_CAR_SPAWN_GATES says (worlddetail spawncalls= spots= built= survived=):
        // its calls, spots it checked (clear10), cars it built (the clear20A check) and those past clear20A (the
        // spot check before not_toward); carspawns= is what it kept
        std::atomic<uint64_t> g_stSpawnCalls{0}, g_stSpots{0}, g_stBuilt{0}, g_stSurvived{0};
        bool spawnGatesGame()
        {
            static const bool game = [] {
                const char *e = std::getenv("VCS_CAR_SPAWN_GATES");
                return e && std::strcmp(e, "game") == 0;
            }();
            return game;
        }
        PS2_GUEST_CC void findObjectsInRange(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ra = GPR_U32(ctx, 31);
            if (ra == kClear10Return)
                g_stSpots.fetch_add(1, std::memory_order_relaxed);
            else if (ra == kClear20AReturn)
                g_stBuilt.fetch_add(1, std::memory_order_relaxed);
            else if (ra == kClearSpotReturn)
                g_stSurvived.fetch_add(1, std::memory_order_relaxed);
            if ((ra == kClear20AReturn || ra == kClearSpotReturn) && g_orig.valid && !spawnGatesGame())
            {
                const int carDistance = std::clamp(g_carDistance.load(std::memory_order_relaxed), 100, kCarDistanceMax);
                if (ra == kClear20AReturn && (carDistance > 100 || g_traffic.load(std::memory_order_relaxed) > 100))
                {
                    ctx->f[12] = std::max(0.0f, ctx->f[12] - 20.0f); // the range: bound radius + 20 (0x432060)
                    g_stClear20A.fetch_add(1, std::memory_order_relaxed);
                }
                else if (ra == kClearSpotReturn && carDistance > 100 && g_genScaled)
                {
                    const uint32_t sp = GPR_U32(ctx, 29);
                    const float vx = rdf(rdram, sp + 0x80u), vy = rdf(rdram, sp + 0x84u);
                    const float dx = rdf(rdram, sp + 0x90u), dy = rdf(rdram, sp + 0x94u);
                    const float dot = vx * dx + vy * dy;
                    const float dist = std::hypot(dx, dy);
                    const float base = g_genBase > 0.0f ? g_genBase : 1.0f;
                    if (dot >= 0.0f && dist > 160.0f * base && dist <= 160.0f * base * (carDistance / 100.0f) * 0.8f)
                    {
                        // towards: the direction turned round (or the way itself when the car stands across it)
                        wrf(rdram, sp + 0x80u, dot > 0.0f ? -vx : -dx);
                        wrf(rdram, sp + 0x84u, dot > 0.0f ? -vy : -dy);
                        g_stTowards.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            }
            g_origFindObjectsInRange(rdram, ctx, runtime);
        }

        // [Minty1804 fork] People and cars out of view (the user's wish, 2026-11-27: look away for a second and everyone
        // around was gone, or new ones were there). Both removals ask CEntity::IsVisible (FUN_003C4318: the entity's
        // bound sphere against the camera) and use a much shorter distance when the answer is no:
        // - peds (FUN_002B0200, the call returning to 0x2B08E8): beyond 20 m x the population factor, 4 s after the ped
        //   was last within it (+0x4EC), and not on screen -> removed. So a ped you looked at 25 m away went the moment
        //   the camera turned. In view the limits are 65 / 51 m x GenerationDistMultiplier x the factor.
        // - cars (PossiblyRemoveVehicle FUN_00433378): the call returning to 0x43346C picks the limit, 60 m when not on
        //   screen instead of 160 m x GenerationDistMultiplier; the one returning to 0x433648 removes a random car
        //   (status 2, or 3 with autopilot mission 0 / 4) beyond 22 m when not on screen, 5 s after its +0x1FC. Wrecks
        //   (status 5, 60 s, 0x4337C0) are left to the game.
        // On: IsVisible answers yes for these three callers only (decided before it runs, AGENTS.md rule 2), so the
        // in-view limits apply all round; the spawners' caps (and the pool reserve, poolCap) still bound how many there
        // are. Every other caller gets the game's test.
        constexpr uint32_t kIsVisible = 0x003C4318u;
        constexpr uint32_t kPedOffscreenRet = 0x002B08E8u;
        constexpr uint32_t kCarLimitRet = 0x0043346Cu;
        constexpr uint32_t kCarNearRet = 0x00433648u;
        std::atomic<int> g_keepPedsOutOfView{0}, g_keepCarsOutOfView{0};
        std::atomic<uint64_t> g_stPedsKeptOut{0}, g_stCarsKeptOut{0}; // the answers turned to yes (worlddetail)
        PS2Runtime::RecompiledFunction g_origIsVisible = nullptr;
        PS2_GUEST_CC void isVisible(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ra = GPR_U32(ctx, 31);
            const bool ped = ra == kPedOffscreenRet && g_keepPedsOutOfView.load(std::memory_order_relaxed);
            const bool car = (ra == kCarLimitRet || ra == kCarNearRet) && g_keepCarsOutOfView.load(std::memory_order_relaxed);
            if (ped || car)
            {
                (ped ? g_stPedsKeptOut : g_stCarsKeptOut).fetch_add(1, std::memory_order_relaxed);
                SET_GPR_U64(ctx, 2, 1);
                ctx->pc = ra;
                return;
            }
            g_origIsVisible(rdram, ctx, runtime);
        }

        // the car spawner (FUN_00430290, six calls a frame): its chance table and its cap from the pools as they are now
        PS2_GUEST_CC void carSpawner(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            g_stSpawnCalls.fetch_add(1, std::memory_order_relaxed);
            if (g_carChance)
            {
                wr32(rdram, kSpawnChance, g_carChance);
                writeCarCap(rdram);
            }
            const int carDistance = std::clamp(g_carDistance.load(std::memory_order_relaxed), 100, kCarDistanceMax);
            if (carDistance > 100 && g_orig.valid)
            {
                const float now = rdf(rdram, kGenerationDist);
                if (!g_genScaled || now != g_genWritten) // the camera wrote a new one: scale that (once a frame)
                    g_genBase = now;
                g_genWritten = g_genBase * (carDistance / 100.0f);
                wrf(rdram, kGenerationDist, g_genWritten);
                g_genScaled = true;
            }
            g_origCarSpawner(rdram, ctx, runtime);
        }

        // [Minty1804 fork] The parked cars (after willzmkv's (dejot) 0c41004). CCarGenerators::Process (FUN_0040A9E0)
        // spawns a generator's car when the player comes within 160 m (25600.0 squared, an immediate at 0x40AB10) and
        // handles a queued one within 170 m (28900.0 at 0x40ACA8) - whatever Car distance says, so with the city drawn
        // far parked cars (a hospital's ambulance, the cars at a Pay 'n' Spray) appeared 160 m ahead, in view. The two
        // are patched (game/vcs/overrides.toml) to read guest RAM kCarGenSlots / + 4, written here before every call:
        // the game's values times Car distance squared - the game's own at 100 %, and the removal (PossiblyRemoveVehicle,
        // 160 m x GenerationDistMultiplier, which Car distance scales the same way) never takes such a car away again.
        // Installed whatever VCS_WORLD_DETAIL_HOOKS says: the patched code reads the slots, so they are always written.
        constexpr uint32_t kCarGenerators = 0x0040A9E0u;
        constexpr uint32_t kCarGenSlots = 0x0007FF4Cu; // (below the runtime's stacks at 0x80000; next to 0x7FF00's)
        PS2Runtime::RecompiledFunction g_origCarGenerators = nullptr;
        PS2_GUEST_CC void carGenerators(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const float k = g_enabled ? std::clamp(g_carDistance.load(std::memory_order_relaxed), 100, kCarDistanceMax) / 100.0f
                                      : 1.0f;
            wrf(rdram, kCarGenSlots, 25600.0f * (k * k));
            wrf(rdram, kCarGenSlots + 4u, 28900.0f * (k * k));
            g_origCarGenerators(rdram, ctx, runtime);
        }

        // [Minty1804 fork] Vehicle shadows (the user's wish, 2026-11-27: the shadow under a car showed only within 18 m).
        // CShadows::StoreShadowForVehicle (FUN_0038A118) stores a car's or bike's shadow while the camera is within 18 m
        // (x/y) and fades it over the last quarter; its 324.0 (18 squared) and 18.0 are patched (game/vcs/overrides.toml)
        // to read guest RAM kVehShadowSlots / + 4, written here before every call: the game's values times Vehicle
        // shadow distance (squared for the first) - the game's own at 100 %. Helis and planes (types 2..4) keep their
        // 144 m. Installed whatever VCS_WORLD_DETAIL_HOOKS says: the patched code reads the slots, so they are always
        // written.
        constexpr uint32_t kStoreShadowForVehicle = 0x0038A118u;
        constexpr uint32_t kVehShadowSlots = 0x0007FF54u; // (after kCarGenSlots' two words)
        constexpr int kVehShadowMax = 500;
        std::atomic<int> g_vehShadowDistance{100};
        std::atomic<uint64_t> g_vehShadowCalls{0};
        PS2Runtime::RecompiledFunction g_origStoreShadowForVehicle = nullptr;
        PS2_GUEST_CC void storeShadowForVehicle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const float k = std::clamp(g_vehShadowDistance.load(std::memory_order_relaxed), 100, kVehShadowMax) / 100.0f;
            wrf(rdram, kVehShadowSlots, 324.0f * (k * k));
            wrf(rdram, kVehShadowSlots + 4u, 18.0f * k);
            g_vehShadowCalls.fetch_add(1, std::memory_order_relaxed);
            g_origStoreShadowForVehicle(rdram, ctx, runtime);
        }

        // [Minty1804 fork] The Empire sites' buildings (the player's report, 2026-11-27: a business showed as a flat block
        // until 150 m away whatever the draw distance). Each site's building is an entity of its own (the pool at
        // 0x487AA8; game-internals.md 12i) whose model the sites' update picks per frame: FUN_002E4D38(site) - the
        // detailed model while the camera is within 200 m in x and in y (`lui $at, 0x4348; mtc1 $at, $f1` at 0x2E4E4C),
        // the low-detail one up to 400 m (160000.0 squared at 0x2E4DC8), none further. Both are patched
        // (game/vcs/overrides.toml) to read guest RAM kEmpireSlots / + 4, written here before every call: the game's
        // values times Draw distance (the radius squared) - the game's own at 100 %. Installed whatever
        // VCS_WORLD_DETAIL_HOOKS says: the patched code reads the slots, so they are always written.
        constexpr uint32_t kEmpireSiteModel = 0x002E4D38u;
        constexpr uint32_t kEmpireSlots = 0x0007FF5Cu; // (after kVehShadowSlots' two words)
        std::atomic<uint64_t> g_empireCalls{0};
        PS2Runtime::RecompiledFunction g_origEmpireSiteModel = nullptr;
        PS2_GUEST_CC void empireSiteModel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const float k = g_enabled ? std::clamp(g_draw.load(std::memory_order_relaxed), 100, kMaxPercent) / 100.0f : 1.0f;
            wrf(rdram, kEmpireSlots, 200.0f * k);
            wrf(rdram, kEmpireSlots + 4u, 160000.0f * (k * k));
            g_empireCalls.fetch_add(1, std::memory_order_relaxed);
            g_origEmpireSiteModel(rdram, ctx, runtime);
        }

        // [Minty1804 fork] The cars the scripts' car generators park (the Empire sites' cars, the same report: they showed
        // only close by). FUN_003DA070(generator), VC's CCarGenerator::CheckIfWithinRangeOfAnyPlayers, called by
        // CTheCarGenerators::Process (FUN_003DA278, from CGame::Process at 0x3BAB88 - before the car spawner, so it sees
        // the game's GenerationDistMultiplier G, never ours): a generator's car is made within 110 x G of the player
        // (`lui $at, 0x42DC; mtc1 $at, $f1` at 0x3DA19C; G is 1 on foot at street level), a boat's also within 165 x G
        // in view (0x3DA124). Patched to read guest RAM kScriptCarGenSlots / + 4, written here before every call: the
        // game's values times Car distance, as the traffic's spawn spot and the removal (160 m x G) move - the game's own
        // at 100 %. The car is removed as any parked car (PossiblyRemoveVehicle), which Car distance already scales.
        constexpr uint32_t kScriptCarGenRange = 0x003DA070u;
        constexpr uint32_t kScriptCarGenSlots = 0x0007FF64u; // (after kEmpireSlots' two words)
        std::atomic<uint64_t> g_scriptCarGenCalls{0};
        PS2Runtime::RecompiledFunction g_origScriptCarGenRange = nullptr;
        PS2_GUEST_CC void scriptCarGenRange(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const float k = g_enabled ? std::clamp(g_carDistance.load(std::memory_order_relaxed), 100, kCarDistanceMax) / 100.0f
                                      : 1.0f;
            wrf(rdram, kScriptCarGenSlots, 165.0f * k);
            wrf(rdram, kScriptCarGenSlots + 4u, 110.0f * k);
            g_scriptCarGenCalls.fetch_add(1, std::memory_order_relaxed);
            g_origScriptCarGenRange(rdram, ctx, runtime);
        }

        // RemoveCarsIfThePoolGetsFull (FUN_00433188, right after RemoveDistantCars): the camera's
        // GenerationDistMultiplier back before anything else reads it (see g_carDistance)
        PS2_GUEST_CC void removeCarsIfPoolFull(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_genScaled)
            {
                if (rdf(rdram, kGenerationDist) == g_genWritten)
                    wrf(rdram, kGenerationDist, g_genBase);
                g_genScaled = false;
            }
            g_origRemoveCarsIfPoolFull(rdram, ctx, runtime);
        }

        // the ped spawner (FUN_002B17A8; the ped count 0x4CD550 was just recounted by its caller FUN_002AFE80)
        PS2_GUEST_CC void pedSpawner(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_pedChance)
            {
                wr32(rdram, kSpawnChance, g_pedChance);
                writePedCaps(rdram);
            }
            g_origPedSpawner(rdram, ctx, runtime);
        }

        // PossiblyRemoveVehicle (FUN_00433378, vehicle a0; from RemoveDistantCars FUN_00433008, every car every frame):
        // not for a car in view within the distance cars are drawn at - the game removes it once it is out of view
        PS2_GUEST_CC void possiblyRemoveVehicle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t car = GPR_U32(ctx, 4);
            if (car && g_keep && active())
            {
                const float p[3] = {rdf(rdram, car + 0x30), rdf(rdram, car + 0x34), rdf(rdram, car + 0x38)};
                const float dx = p[0] - rdf(rdram, kCamera + 0x30), dy = p[1] - rdf(rdram, kCamera + 0x34);
                const float drawn = 160.0f * rdf(rdram, kGenerationDist) * std::max(1.0f, g_draw.load(std::memory_order_relaxed) / 100.0f);
                if (dx * dx + dy * dy <= drawn * drawn && inView(rdram, p, kCarRadius))
                {
                    g_stKeptInView.fetch_add(1, std::memory_order_relaxed);
                    ctx->pc = GPR_U32(ctx, 31);
                    return;
                }
            }
            g_origRemoveVehicle(rdram, ctx, runtime);
        }

        // FUN_002B44C8 (see kPopDistFactor): at 100% the game's own; above it the same value, worked out here from the
        // player's vehicle (FindPlayerVehicle FUN_0024A2D0: CWorld::Players[index].ped's +0x480 when it is in it; a ped
        // getting in or out has a vehicle standing still, so the speed term is 0 either way), times the setting. All
        // in host code: no guest call, so no unwind can skip the scaling.
        PS2_GUEST_CC void popDistFactor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const int percent = std::clamp(g_pedDistance.load(std::memory_order_relaxed), 100, kPedDistanceMax);
            if (percent == 100 || !g_orig.valid)
            {
                g_origPopDistFactor(rdram, ctx, runtime);
                return;
            }
            float k = 1.0f;
            const uint32_t index = rdram[kPlayerIndex & PS2_RAM_MASK];
            const uint32_t ped = rd32(rdram, kPlayers + index * kPlayerSize) & PS2_RAM_MASK;
            if (const uint32_t vehicle = ped ? rd32(rdram, ped + kPedVehicle) & PS2_RAM_MASK : 0u)
            {
                const float vx = rdf(rdram, vehicle + 0x140), vy = rdf(rdram, vehicle + 0x144);
                k = std::min(std::max(std::sqrt(vx * vx + vy * vy) - 0.1f + 1.0f, 1.0f), 1.5f);
            }
            ctx->f[0] = k * (percent / 100.0f);
            ctx->pc = GPR_U32(ctx, 31);
        }

        // bytes used in the packet buffer's current half (FUN_00476770): the frame being kicked (reported only)
        uint32_t packetUse(const uint8_t *ram)
        {
            const uint32_t half = rd32(ram, kPackets + 0x14);
            if (half > 1)
                return 0;
            const uint32_t start = kPackets + 0x20 + half * kPacketHalf;
            const uint32_t cursor = rd32(ram, kPackets + 0x18) & PS2_RAM_MASK;
            const uint32_t data = rd32(ram, kPackets + 0x1C) & PS2_RAM_MASK;
            const uint32_t end = start + kPacketHalf;
            if (cursor < start - 0x10 || cursor > end || data < start || data > end || cursor > data + 0x10)
                return 0;
            return ((cursor - (start - 0x10)) & ~0xFu) + (end - data);
        }

        // RwCameraSetFarClipPlane (FUN_0018F400: a0 camera, f12 far) from the per-frame camera setup (0x21EBB0)
        PS2_GUEST_CC void setFarClip(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_farClip > 0.0f && GPR_U32(ctx, 31) == 0x0021EBB8u && ctx->f[12] == 2000.0f)
                ctx->f[12] = g_farClip;
            // [Minty1804 fork] the follow-ped camera indoors: 1000 -> the outdoor far (Far view from interiors)
            const uint32_t ra = GPR_U32(ctx, 31);
            if ((ra == 0x0029DB84u || ra == 0x0029F8C0u) && ctx->f[12] == 1000.0f &&
                g_interiorFarView.load(std::memory_order_relaxed))
                ctx->f[12] = g_farClip > 0.0f ? g_farClip : 2000.0f;
            g_origSetFar(rdram, ctx, runtime);
        }

        // the projection / clip planes (FUN_002F57A0: f12 tan, f13 aspect, f14 near, f15 far = the constant 2000) from
        // RwCameraBeginUpdate (0x18F088, $s1 = the camera): the camera's own far when we moved it
        PS2_GUEST_CC void setProjection(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (GPR_U32(ctx, 31) == 0x0018F090u && rdf(rdram, GPR_U32(ctx, 17) + 0x7C) == g_farClip)
                ctx->f[15] = g_farClip;
            g_origProjection(rdram, ctx, runtime);
        }

        // Ped shadows (the user's wish, 2026-11-17: an option to turn off Vic's and the NPCs' shadows). The blob
        // texture "shad_ped" (RwTextureRead at 0x389734, kept at 0x48916C) goes to the shadow store through
        // FUN_0038A000 (StoreShadowToBeRendered: a0 type, a1 texture; CShadows::StoreShadowForPed 0x38AE30 and
        // 0x3C35A8), FUN_003898E8 (StoreStaticShadow, a1 texture; 0x1FA930) and FUN_003899B0 (the projected kind, a2
        // texture; 0x21BC50). All three return nothing the callers read, so a ped's shadow is skipped by returning
        // before the store. Cars, bikes, helis and lamps keep theirs (other textures).
        constexpr uint32_t kPedShadowTex = 0x0048916Cu;
        std::atomic<int> g_pedShadows{1};
        std::atomic<uint64_t> g_pedShadowsSkipped{0};
        // CVisibilityPlugins::SetRenderWareCamera (FUN_0036EBF8, camera a0; once a frame before the world is drawn): the
        // squared distances the vehicles' detail levels switch at - 70 / 90 / 100 m (cars: high detail, low detail, fade)
        // and 60 / 150 m (big vehicles) - scale with GenerationDistMultiplier (TheCamera+0x7D0), not with the
        // LODDistMultiplier the draw distance raises, so cars drawn far away stayed low detail (the player's report,
        // 2026-11-18). At 100% the original runs; above, this reproduction with G x the draw distance (game-internals.md
        // 6o). The rest - the camera globals, the component-cull distance from LODDistMultiplier - as the game.
        // [Minty1804 fork] Peds: VCS's ped models have one mesh and no detail levels; the only distance is this cut -
        // the ped render callback FUN_0036EB70 (registered 19th in FUN_0036D838: function 0x12, the value at a gameplay
        // ped element's +0x24) draws a ped only nearer than sqrt(0x4CD5CC) = 70 m x LODDistMultiplier (0x4CD5D8, the
        // same value, is read nowhere; game-internals.md 6o). LODDistMultiplier carries the draw distance, not the
        // Pedestrian distance, which moves where peds live (FUN_002B44C8): at 200% with the draw distance at 100% they
        // lived to ~130 m and were drawn to ~70 m - an empty ring. So the cut is 70 m x LODDistMultiplier x
        // max(1, pedestrian distance / draw distance): peds drawn as far as they live, whichever of the two is larger.
        // VCS_PED_DRAW_FOLLOW=0: the game's cut (LODDistMultiplier alone).
        bool pedDrawFollows()
        {
            static const bool on = !(std::getenv("VCS_PED_DRAW_FOLLOW") && *std::getenv("VCS_PED_DRAW_FOLLOW") == '0');
            return on;
        }
        PS2Runtime::RecompiledFunction g_origVisCamera = nullptr;
        PS2_GUEST_CC void visibilityCamera(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const int draw = std::clamp(g_draw.load(std::memory_order_relaxed), 100, kMaxPercent);
            const int pedDist = pedDrawFollows() ? std::clamp(g_pedDistance.load(std::memory_order_relaxed), 100, kPedDistanceMax) : 100;
            if ((draw == 100 && pedDist <= draw) || !g_orig.valid)
                return g_origVisCamera(rdram, ctx, runtime);
            const uint32_t cam = GPR_U32(ctx, 4);
            wr32(rdram, 0x00488E08u, cam);
            wr32(rdram, 0x00488E0Cu, rd32(rdram, cam + 4u) + 0x40u); // RwCameraGetFrame(cam) + 0x40
            constexpr uint32_t kCamera = 0x006F44D0u;
            const uint32_t mode = (rd32(rdram, kCamera + 0x50u) & 0xFFu) * 0x270u;
            const int16_t camMode = static_cast<int16_t>(rd32(rdram, kCamera + mode + 0x70u) & 0xFFFFu);
            const float lod = rdf(rdram, kCamera + 0x7DCu);
            const float gen = rdf(rdram, kCamera + 0x7D0u) * (draw / 100.0f);
            wrf(rdram, 0x004CD5C0u, camMode == 1 || camMode == 0x25 ? 1.0e6f : lod * (lod * 400.0f));
            const float pedLod = lod * std::max(1.0f, static_cast<float>(pedDist) / static_cast<float>(draw));
            const float ped = pedLod * (pedLod * 4900.0f);
            wrf(rdram, 0x004CD5D8u, ped);
            wrf(rdram, 0x004CD5CCu, ped);
            wrf(rdram, 0x004CD5BCu, gen * (gen * 4900.0f));  // car: high detail to 70 m
            wrf(rdram, 0x004CD5D0u, gen * (gen * 8100.0f));  // low detail to 90 m
            wrf(rdram, 0x004CD5D4u, gen * (gen * 10000.0f)); // faded out at 100 m
            wrf(rdram, 0x004CD5C4u, gen * (gen * 22500.0f)); // big vehicles: 150 m
            wrf(rdram, 0x004CD5C8u, gen * (gen * 3600.0f));  // and 60 m
            ctx->pc = GPR_U32(ctx, 31);
        }

        // [Minty1804 fork] The world scan's fan (the player's report of 2026-11-24: palms across the water shown only with
        // the camera turned a little aside, or tilted). CRenderer::ScanWorld (FUN_0035E620, VC's) takes the entities to
        // draw - palms, props, the map's objects; the buildings are the sectors' own packets - from the 80 m sectors inside
        // a triangle: the camera and two corners of the view at a depth of 300 m (0x35E8D0 / 0x35E910, the corners'
        // view-space z), scanned by FUN_0035DEA8(polygon a0, points a1, callback a2 = ScanSectorList 0x35FAE8) from
        // 0x35EBC8. Depth, not distance: a thing 350 m away is outside the triangle in the middle of the view and inside
        // it near the edge, so turning toward it hid it; the triangle's corners move with the pitch; and neither the draw
        // distance nor the detailed city reaches it. Here that call scans a fan instead - the camera and an arc over the
        // same angle at the distance of the view's corners times the draw distance - which holds the triangle (nothing it
        // drew goes): what is drawn then depends on the distance (each model's own, scaled by the draw distance), not on
        // where it sits in the view. FUN_0035DEA8 walks any convex polygon (VC's n-gon walker: vertices sharing a sector
        // row skipped, columns clamped to 0..49), and the lists ScanSectorList fills stayed far below their 2000 entries
        // at 300 % (40 at most; game-internals.md 6u). VCS_SCAN_FAN=0: the game's triangle.
        constexpr uint32_t kScanPolygon = 0x0035DEA8u, kScanSectorList = 0x0035FAE8u, kScanLodReturn = 0x0035EBD0u;
        constexpr int kFanSteps = 8; // arc segments: 10 points
        PS2Runtime::RecompiledFunction g_origScanPolygon = nullptr;
        bool g_scanFan = false;
        std::atomic<uint64_t> g_fanScans{0};
        PS2_GUEST_CC void scanPolygon(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_scanFan && GPR_U32(ctx, 31) == kScanLodReturn && GPR_U32(ctx, 6) == kScanSectorList && GPR_U32(ctx, 5) == 3u)
            {
                // the polygon in sector units (80 m; x / 80 + 30, y / 80 + 25): the camera, then the two corners
                const uint32_t poly = GPR_U32(ctx, 4);
                const float cx = rdf(rdram, poly), cy = rdf(rdram, poly + 4u);
                const float ax = rdf(rdram, poly + 8u) - cx, ay = rdf(rdram, poly + 12u) - cy;
                const float bx = rdf(rdram, poly + 16u) - cx, by = rdf(rdram, poly + 20u) - cy;
                const float ra = std::hypot(ax, ay), rb = std::hypot(bx, by);
                const float span = std::atan2(ax * by - ay * bx, ax * bx + ay * by); // A to B, signed (the winding kept)
                const float scale = g_enabled ? std::max(1.0f, std::clamp(g_draw.load(std::memory_order_relaxed), 100, kMaxPercent) / 100.0f) : 1.0f;
                if (ra > 0.01f && rb > 0.01f && std::isfinite(span) && std::fabs(span) > 0.01f && std::fabs(span) < 3.0f)
                {
                    const float step = span / kFanSteps;
                    // The radius: the view's corner at 300 m depth, sqrt(300^2 + w^2 + h^2) / 80, with w the half width
                    // (|A - B| / 2: the corners differ along the camera's right, level unless the camera rolls, so the
                    // pitch leaves it alone) and h the half height (w / aspect, 4:3 the narrowest). The corners as
                    // the game placed them move with the pitch and lie within that distance; max() keeps the triangle
                    // inside if a roll ever gets past it. The chords' points out at r / cos(step / 2), so the polygon
                    // holds the whole arc.
                    const float w = 0.5f * std::hypot(bx - ax, by - ay);
                    constexpr float kDepth = 300.0f / 80.0f;
                    const float corner = std::sqrt(kDepth * kDepth + w * w * (1.0f + 0.75f * 0.75f));
                    const float r = std::max(corner, std::max(ra, rb)) * scale / std::cos(step * 0.5f);
                    const float a0 = std::atan2(ay, ax);
                    // The fan grown by a little more than a sector on every side, then clipped to the sector grid. The
                    // walker takes each row's last column from where the edge crosses the row's lower or upper line,
                    // and next to a slanted edge it can stop a column short of a sector the polygon covers. Seen
                    // (the player's report of 2026-12-02): the camera at (-815, -1055) looking west, palms 130-160 m
                    // away in sector (18, 10), next to the fan's edge from the camera: at 300 % row 10 ended at column
                    // 17 (at 291 % at 18), and the palms were never scanned (game-internals.md 6u). One row's error
                    // is at most one sector across the edge, so 1.25 sectors out covers it; what the extra sectors
                    // hold is still put through each entity's own distance and view tests. Clipping the convex
                    // polygon to the grid keeps it convex and its winding (no row outside 0..49 for the walker,
                    // which clamps only the columns).
                    float px[kFanSteps + 2 + 4], py[kFanSteps + 2 + 4], qx[kFanSteps + 2 + 4], qy[kFanSteps + 2 + 4];
                    int n = 0;
                    px[n] = cx;
                    py[n++] = cy;
                    for (int i = 0; i <= kFanSteps; ++i)
                    {
                        const float a = a0 + step * static_cast<float>(i);
                        px[n] = cx + r * std::cos(a);
                        py[n++] = cy + r * std::sin(a);
                    }
                    {
                        // outward by kGrow: each vertex moves along its two edges' outward normals, v + m (n1 + n2) /
                        // (1 + n1 . n2) - the corner where the two moved edges meet (convex, angles under 180 deg)
                        constexpr float kGrow = 1.25f;
                        float area = 0.0f;
                        for (int i = 0; i < n; ++i)
                            area += px[i] * py[(i + 1) % n] - px[(i + 1) % n] * py[i];
                        const float side = area > 0.0f ? 1.0f : -1.0f; // counter-clockwise: outward = (dy, -dx)
                        const auto normal = [&](int i, int j, float &nx, float &ny) {
                            const float dx = px[j] - px[i], dy = py[j] - py[i], l = std::hypot(dx, dy);
                            nx = l > 1e-6f ? side * dy / l : 0.0f;
                            ny = l > 1e-6f ? -side * dx / l : 0.0f;
                        };
                        for (int i = 0; i < n; ++i)
                        {
                            float n1x, n1y, n2x, n2y;
                            normal((i + n - 1) % n, i, n1x, n1y);
                            normal(i, (i + 1) % n, n2x, n2y);
                            const float k = kGrow / std::max(0.05f, 1.0f + n1x * n2x + n1y * n2y);
                            qx[i] = px[i] + k * (n1x + n2x);
                            qy[i] = py[i] + k * (n1y + n2y);
                        }
                        std::copy(qx, qx + n, px);
                        std::copy(qy, qy + n, py);
                    }
                    constexpr float kLo = 0.0f, kHi = 49.999f;
                    for (int edge = 0; edge < 4 && n >= 3; ++edge)
                    {
                        // inside: x >= lo, x <= hi, y >= lo, y <= hi
                        const auto dist = [&](float x, float y) {
                            switch (edge)
                            {
                            case 0: return x - kLo;
                            case 1: return kHi - x;
                            case 2: return y - kLo;
                            default: return kHi - y;
                            }
                        };
                        int m = 0;
                        for (int i = 0; i < n; ++i)
                        {
                            const int j = (i + 1) % n;
                            const float di = dist(px[i], py[i]), dj = dist(px[j], py[j]);
                            if (di >= 0.0f)
                            {
                                qx[m] = px[i];
                                qy[m++] = py[i];
                            }
                            if ((di >= 0.0f) != (dj >= 0.0f))
                            {
                                const float t = di / (di - dj);
                                float x = px[i] + (px[j] - px[i]) * t, y = py[i] + (py[j] - py[i]) * t;
                                if (edge < 2)
                                    x = edge == 0 ? kLo : kHi; // exactly on the edge, not a rounding outside
                                else
                                    y = edge == 2 ? kLo : kHi;
                                qx[m] = x;
                                qy[m++] = y;
                            }
                        }
                        n = m;
                        std::copy(qx, qx + n, px);
                        std::copy(qy, qy + n, py);
                    }
                    if (n >= 3)
                    {
                        const uint32_t out = vcs::memory::kPortScratchBase;
                        for (int i = 0; i < n; ++i)
                        {
                            wrf(rdram, out + i * 8u, px[i]);
                            wrf(rdram, out + 4u + i * 8u, py[i]);
                        }
                        SET_GPR_U32(ctx, 4, out);
                        SET_GPR_U32(ctx, 5, static_cast<uint32_t>(n));
                        g_fanScans.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            }
            g_origScanPolygon(rdram, ctx, runtime);
        }

        // [Minty1804 fork] The sorted alpha lists' pools (the player's report of 2026-11-25: a row of palms by the road
        // at (-825, -250 .. -150) gone with the camera turned a few degrees). Palms, trees and everything else drawn with
        // alpha are not in ScanSectorList's arrays: SetupEntityVisibility (FUN_0035EFD8) hands them to
        // CVisibilityPlugins::InsertEntityIntoSortedList (FUN_0036EE70), which puts them, sorted by distance, into one
        // of two CLinkLists - 0x6F40D0 (200 nodes) or 0x6F4118 (30; entities with flag bit 45) - made by
        // CLinkList::Init (FUN_0047BF98(list, n): n x 16 bytes from the main heap) in CVisibilityPlugins::Initialise
        // (0x36D898 / 0x36D8AC) and emptied every frame by ClearAll (FUN_0047C140, from FUN_0036EDB0 at the start of
        // ScanWorld). CLinkList::InsertSorted (FUN_0047C2F0) returns 0 when the free list is empty (list + 0x2C equal
        // to its end, list + 0x30): the entity is simply not drawn. The game's triangle stayed under 200; the scan's
        // fan at 300 % reaches far more palms (and Solid far palms keeps them), and the walk goes from the polygon's
        // lowest sector row up, so looking south the far palms came first and the near row, in the camera's own row,
        // found the pool empty. Here the pools are made larger (VCS_ALPHA_LIST=<nodes>, 0 = the game's 200 / 30); the
        // lists are walked, never counted, so nothing else depends on the size (game-internals.md 6x).
        constexpr uint32_t kListInit = 0x0047BF98u, kListInsertSorted = 0x0047C2F0u, kListClearAll = 0x0047C140u;
        constexpr uint32_t kAlphaList = 0x006F40D0u, kAlphaList2 = 0x006F4118u;
        // 2000: the most seen was 268 (7 spots x 8 yaws, high and low, at 300 %; with the game's triangle the list
        // stayed under 105); 32 KB of the main heap. Set from VCS_ALPHA_LIST in install(); 0 = the game's pools
        uint32_t g_alphaNodes = 2000;
        PS2Runtime::RecompiledFunction g_origListInit = nullptr, g_origInsertSorted = nullptr, g_origClearAll = nullptr;
        std::atomic<uint32_t> g_alphaPool[2]{}, g_alphaUsed[2]{}, g_alphaPeak[2]{};
        std::atomic<uint64_t> g_alphaRefused[2]{};
        int alphaIndex(uint32_t list) { return list == kAlphaList ? 0 : list == kAlphaList2 ? 1 : -1; }
        PS2_GUEST_CC void listInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (const int i = alphaIndex(GPR_U32(ctx, 4)); i >= 0)
            {
                // the second list keeps the game's proportion to the first (30 : 200)
                if (g_alphaNodes)
                    SET_GPR_U32(ctx, 5, std::max<uint32_t>(GPR_U32(ctx, 5), i == 0 ? g_alphaNodes : g_alphaNodes * 3u / 20u));
                g_alphaPool[i].store(GPR_U32(ctx, 5), std::memory_order_relaxed);
            }
            g_origListInit(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void insertSorted(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t list = GPR_U32(ctx, 4);
            if (const int i = alphaIndex(list); i >= 0)
            {
                if (rd32(rdram, list + 0x2Cu) == list + 0x30u)
                    g_alphaRefused[i].fetch_add(1, std::memory_order_relaxed);
                else
                    g_alphaUsed[i].fetch_add(1, std::memory_order_relaxed);
            }
            static const bool log = std::getenv("VCS_ALPHA_LOG") != nullptr; // which entities reach the alpha list
            if (log && list == kAlphaList)
            {
                static std::map<uint32_t, std::pair<int, float>> seen;
                static auto last = std::chrono::steady_clock::now();
                const uint32_t item = GPR_U32(ctx, 5), entity = rd32(rdram, item);
                seen[entity] = {static_cast<int16_t>(rd32(rdram, entity + 0x54u) >> 16), rdf(rdram, item + 4u)};
                const auto now = std::chrono::steady_clock::now();
                if (now - last >= std::chrono::seconds(2))
                {
                    last = now;
                    std::fprintf(stderr, "[alpha-log] %zu:", seen.size());
                    for (const auto &[e, v] : seen)
                            std::fprintf(stderr, " %x/%d/%.0f", e, v.first, v.second);
                    std::fprintf(stderr, "\n");
                    seen.clear();
                }
            }
            g_origInsertSorted(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void clearAll(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (const int i = alphaIndex(GPR_U32(ctx, 4)); i >= 0)
            {
                const uint32_t used = g_alphaUsed[i].exchange(0, std::memory_order_relaxed);
                if (used > g_alphaPeak[i].load(std::memory_order_relaxed))
                    g_alphaPeak[i].store(used, std::memory_order_relaxed);
            }
            g_origClearAll(rdram, ctx, runtime);
        }

        PS2Runtime::RecompiledFunction g_origStoreShadow = nullptr, g_origStoreStatic = nullptr, g_origStorePoly = nullptr;

        // [Minty1804 fork] Thrown weapon trails (the player's wish, 2026-12-07: an option to remove them). A grenade or a
        // molotov in flight draws a motion-blur streak behind it: FUN_003C35A8 (an object's effects: its shadow, corona,
        // light, and for those two projectile models a streak, 100/100/100 or 0/100/0) calls CMotionBlurStreaks::
        // RegisterStreak FUN_00169E48 at 0x3C3CD4. Off, that one call returns before registering (RegisterStreak returns
        // nothing): the streak fades from the 4-slot list as an unregistered one does. The melee swing streaks
        // (CSpecialFX::AddWeaponStreak) and the script's (FUN_0011E858) are other call sites and stay.
        constexpr uint32_t kRegisterStreak = 0x00169E48u, kProjectileStreakReturn = 0x003C3CDCu;
        std::atomic<int> g_thrownTrails{1};
        std::atomic<uint64_t> g_thrownTrailsSkipped{0};
        PS2Runtime::RecompiledFunction g_origRegisterStreak = nullptr;
        PS2_GUEST_CC void registerStreak(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_thrownTrails.load(std::memory_order_relaxed) && GPR_U32(ctx, 31) == kProjectileStreakReturn)
            {
                g_thrownTrailsSkipped.fetch_add(1, std::memory_order_relaxed);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            g_origRegisterStreak(rdram, ctx, runtime);
        }

        // [Minty1804 fork] Plane trails (the player's report, 2026-12-09: white lines across the evening sky). The
        // ambient planes' contrails (CPlaneTrails, game-internals.md 6k): FUN_00245A28 sets the render states and draws
        // the six trails at 0x50B5D0 through CPlaneTrail::Render FUN_00245768 (this, visibility). Off, each Render
        // returns at once; the states are set as before, and the trails' points still update (the planes go on).
        constexpr uint32_t kPlaneTrailRender = 0x00245768u;
        std::atomic<int> g_planeTrails{1};
        std::atomic<uint64_t> g_planeTrailsSkipped{0};
        PS2Runtime::RecompiledFunction g_origPlaneTrailRender = nullptr;
        PS2_GUEST_CC void planeTrailRender(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_planeTrails.load(std::memory_order_relaxed))
            {
                g_planeTrailsSkipped.fetch_add(1, std::memory_order_relaxed);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            g_origPlaneTrailRender(rdram, ctx, runtime);
        }

        // [Minty1804 fork] Water (the player's wish, 2026-12-09: less see-through and a little darker, as GTA San
        // Andreas', the empty sea floor showing less). The sea's colour is the timecycle's water RGBA (current values
        // at *0x486838 + 0x3350 / 0x3354 / 0x3358 / 0x335C, floats 0..255; noon ~42, 131, 134, alpha 130; night ~17,
        // 19, 31, 116), read by the water renderer FUN_002705C8 into two vertex colours: the RGB with alpha 255, and
        // the RGB with the alpha - at least 200 (0x270848). Deep: before the renderer runs, the RGB times kWaterShade
        // and the alpha at least kWaterAlpha. The timecycle writes those values again every frame (FUN_001CCF20); the
        // values written here are remembered, so a frame without a new timecycle does not darken them twice.
        constexpr uint32_t kWaterRender = 0x002705C8u;
        constexpr uint32_t kTimeCycle = 0x00486838u, kWaterRgba = 0x3350u;
        std::atomic<int> g_water{0};
        float g_waterShade = 0.70f, g_waterAlpha = 240.0f;
        float g_waterWritten[4] = {-1.0f, -1.0f, -1.0f, -1.0f}, g_waterGame[4] = {}; // game thread
        std::atomic<uint64_t> g_waterFrames{0};
        PS2Runtime::RecompiledFunction g_origWaterRender = nullptr;
        PS2_GUEST_CC void waterRender(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t tc = rd32(rdram, kTimeCycle) & PS2_RAM_MASK;
            if (tc && g_water.load(std::memory_order_relaxed))
            {
                const uint32_t at = tc + kWaterRgba;
                float now[4];
                for (int i = 0; i < 4; ++i)
                    now[i] = rdf(rdram, at + 4u * i);
                if (std::memcmp(now, g_waterWritten, sizeof(now)) != 0) // the timecycle's own: remember them
                    std::memcpy(g_waterGame, now, sizeof(now));
                float out[4];
                for (int i = 0; i < 3; ++i)
                    out[i] = g_waterGame[i] * g_waterShade;
                out[3] = std::max(g_waterGame[3], g_waterAlpha);
                for (int i = 0; i < 4; ++i)
                    wrf(rdram, at + 4u * i, out[i]);
                std::memcpy(g_waterWritten, out, sizeof(out));
                g_waterFrames.fetch_add(1, std::memory_order_relaxed);
            }
            g_origWaterRender(rdram, ctx, runtime);
        }

        bool skipPedShadow(const uint8_t *rdram, R5900Context *ctx, int texReg)
        {
            if (g_pedShadows.load(std::memory_order_relaxed))
                return false;
            const uint32_t tex = rd32(rdram, kPedShadowTex);
            if (!tex || GPR_U32(ctx, texReg) != tex)
                return false;
            g_pedShadowsSkipped.fetch_add(1, std::memory_order_relaxed);
            ctx->pc = GPR_U32(ctx, 31);
            return true;
        }
        // The sectors the game draws twice, drawn twice on every path (always on: a fix of the game's; game-internals.md
        // 6aa; VCS_SECTOR_TWICE=0 = the game's way). FUN_00240ED8 draws a sector wholly in view through its packet cache:
        // FUN_002409C8(level, model, 0) from 0x241058, then the packets copied into a cached block. A sector whose draw
        // returns 1 (the lit pieces: neon rims, lit windows) is never cached, and the game then draws it again from
        // 0x241160 without taking the first draw's packets back - twice a frame, an additive neon twice as bright. A
        // sector partly in view (pass 1, from 0x240FDC) or drawn with the FOV under 60 (from 0x24100C) is drawn once.
        // So a building's neon dimmed wherever its sector crossed the view's edge, a few metres of camera apart. The look
        // kept is the common one (the player's choice, 2026-12-02): after those two calls, a draw that returned 1 is made
        // again with the same arguments. Its return goes through a host function at a free guest address (the draw may
        // yield to the scheduler before it returns), which tail-calls the draw again (back through the hooks on it).
        constexpr uint32_t kSectorDraw = 0x002409C8u;
        constexpr uint32_t kPartlyReturn = 0x00240FE4u; // FUN_00240ED8's pass-1 draw (box partly inside)
        constexpr uint32_t kNarrowReturn = 0x00241014u; // its plain draw while the FOV is under 60
        PS2Runtime::RecompiledFunction g_origSectorDraw = nullptr;
        uint32_t g_sectorTwicePc = 0; // the free guest address the first draw returns to
        struct SectorCall
        {
            uint32_t level, model, pass, ra;
            bool pending; // the first draw is under way (its return comes to g_sectorTwicePc)
            bool again;   // the next draw entered is the repeat: made once
        } g_sectorCall{};
        std::atomic<uint64_t> g_sectorRepeats{0};
        PS2_GUEST_CC void sectorDraw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ra = GPR_U32(ctx, 31);
            if (g_sectorCall.again)
                g_sectorCall.again = false; // the repeat itself: as it is
            else if ((ra == kPartlyReturn || ra == kNarrowReturn) && !g_sectorCall.pending)
            {
                g_sectorCall = {GPR_U32(ctx, 4), GPR_U32(ctx, 5), GPR_U32(ctx, 6), ra, true, false};
                SET_GPR_U32(ctx, 31, g_sectorTwicePc);
            }
            g_origSectorDraw(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void sectorDrawReturned(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            (void)rdram;
            (void)runtime;
            SectorCall &c = g_sectorCall;
            c.pending = false;
            SET_GPR_U32(ctx, 31, c.ra);
            if (GPR_U32(ctx, 2) != 1u)
            {
                ctx->pc = c.ra;
                return;
            }
            g_sectorRepeats.fetch_add(1, std::memory_order_relaxed);
            SET_GPR_U32(ctx, 4, c.level);
            SET_GPR_U32(ctx, 5, c.model);
            SET_GPR_U32(ctx, 6, c.pass);
            c.again = true;
            ctx->pc = kSectorDraw; // a guest tail call: it returns to FUN_00240ED8
        }

        // The store's count (u16 at 0x4CD5F2, emptied once the shadows are drawn) when a shadow comes in: its peak since
        // the last `worlddetail` and how many were refused at 0x30 (StoreShadowToBeRendered drops a shadow when full) -
        // a longer Vehicle shadow distance stores more of them.
        constexpr uint32_t kShadowStoreCount = 0x004CD5F2u;
        constexpr uint32_t kShadowStoreMax = 0x30u;
        std::atomic<uint32_t> g_shadowStorePeak{0};
        std::atomic<uint64_t> g_shadowStoreFull{0};
        PS2_GUEST_CC void storeShadow(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            uint16_t count = 0;
            std::memcpy(&count, rdram + kShadowStoreCount, sizeof(count));
            if (count >= kShadowStoreMax)
                g_shadowStoreFull.fetch_add(1, std::memory_order_relaxed);
            else if (count + 1u > g_shadowStorePeak.load(std::memory_order_relaxed))
                g_shadowStorePeak.store(count + 1u, std::memory_order_relaxed);
            if (!skipPedShadow(rdram, ctx, 5))
                g_origStoreShadow(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void storeStatic(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!skipPedShadow(rdram, ctx, 5))
                g_origStoreStatic(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void storePoly(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!skipPedShadow(rdram, ctx, 6))
                g_origStorePoly(rdram, ctx, runtime);
        }

        settings::Spec percentSpec(const char *key, const char *label, const char *help, const char *env, std::atomic<int> &target)
        {
            settings::Spec s;
            s.key = key;
            s.page = "World"; // (each caller sets its section)
            s.section = "World";
            s.label = label;
            s.help = help;
            s.type = settings::Type::Integer;
            s.min = 100;
            s.max = kMaxPercent;
            s.format = "%d%%";
            s.defaultValue = 100;
            s.env = env;
            s.onChange = [&target](int v) { target.store(v, std::memory_order_relaxed); };
            return s;
        }
    }

    void registerSettings()
    {
        {
            settings::Spec traffic = percentSpec("enhance.traffic", "Traffic density",
                                  "How many cars drive around the city. 100% is the original game; missions that clear "
                                  "the streets still do. Costs some CPU time.",
                                  "VCS_TRAFFIC", g_traffic);
            traffic.page = "World";
            traffic.section = "Traffic and people";
            settings::add(traffic);
        }

        {
            settings::Spec peds = percentSpec("enhance.peds", "Pedestrian density",
                                  "How many people walk the streets. 100% is the original game; missions that clear "
                                  "the streets still do. Costs some CPU time.",
                                  "VCS_PEDS", g_peds);
            peds.page = "World";
            peds.section = "Traffic and people";
            settings::add(peds);
        }

        // [Minty1804 fork] (2026-11-27)
        auto toggle = [](const char *key, const char *label, const char *help, const char *env, std::atomic<int> &target) {
            settings::Spec t;
            t.key = key;
            t.page = "World";
            t.section = "Traffic and people";
            t.label = label;
            t.help = help;
            t.type = settings::Type::Toggle;
            t.defaultValue = 0;
            t.env = env;
            t.onChange = [&target](int v) { target.store(v != 0 ? 1 : 0, std::memory_order_relaxed); };
            settings::add(t);
        };
        // [Minty1804 fork] People and cars out of view stay: always on, no setting (the player's choice, 2026-12-09).
        // In the original game anyone more than 20 m away is removed as soon as they are off screen, traffic more than
        // 22 m away soon after it is, and any car beyond 60 m; here they go only when as far away as those in view.
        // VCS_KEEP_PEDS_OUT_OF_VIEW=0 / VCS_KEEP_CARS_OUT_OF_VIEW=0 give one run the game's way back.
        auto onUnlessZero = [](const char *env) {
            const char *e = std::getenv(env);
            return e && e[0] == '0' ? 0 : 1;
        };
        g_keepPedsOutOfView.store(onUnlessZero("VCS_KEEP_PEDS_OUT_OF_VIEW"), std::memory_order_relaxed);
        g_keepCarsOutOfView.store(onUnlessZero("VCS_KEEP_CARS_OUT_OF_VIEW"), std::memory_order_relaxed);
        toggle("enhance.wanted_traffic", "Traffic while wanted",
               "Traffic keeps coming while the police chase you. In the original game every police car takes the place "
               "of a car in traffic, so with a few patrol cars after you the streets empty. Off is the original game.",
               "VCS_WANTED_TRAFFIC", g_wantedTraffic);

        {
            settings::Spec draw = percentSpec("enhance.draw_distance", "Draw distance",
                                  "How far away people, cars, props and detailed models still show. 100% is the original "
                                  "game. Costs GPU time.",
                                  "VCS_DRAW_DISTANCE", g_draw);
            draw.page = "World";
            draw.section = "Draw distance";
            settings::add(draw);
        }

        settings::Spec s = percentSpec("enhance.ped_distance", "Pedestrian distance",
                                       "How far away people appear and are removed. 100% is the original game (they "
                                       "appear 35-60 m away). They are drawn as far as they appear, whatever the draw "
                                       "distance; the same number of people spreads over a wider area.",
                                       "VCS_PED_DISTANCE", g_pedDistance);
        s.page = "World";
        s.section = "Draw distance";
        s.max = kPedDistanceMax;
        settings::add(s);
        settings::Spec c = percentSpec("enhance.car_distance", "Car distance",
                                       "How far ahead traffic appears and how far away cars are removed. 100% is the "
                                       "original game (cars appear about 110 m ahead). Raise the draw distance with it so "
                                       "they are drawn that far.",
                                       "VCS_CAR_DISTANCE", g_carDistance);
        c.page = "World";
        c.section = "Draw distance";
        c.max = kCarDistanceMax;
        settings::add(c);

        // [Minty1804 fork] (2026-11-27, the player's report; game-internals.md 6z, vcs_vu_clipper.h setRoundFar) The far
        // limit round: the original game stops drawing at a flat wall 2 km ahead of the camera, so buildings near it lose
        // and regain parts as the camera turns; round ends it at the same distance in every direction, the fog following
        // the distance. Always on, no setting (the player's choice, 2026-12-09); VCS_ROUND_FAR=0 the flat wall for a run.
        vcsclip::setRoundFar(onUnlessZero("VCS_ROUND_FAR") != 0);

        // [Minty1804 fork] Solid far palms: far-away palms and trees do not fade out with distance (with a longer draw
        // distance whole rows of them looked like ghosts). Always on, no setting (the player's choice, 2026-12-09);
        // VCS_SOLID_FAR_PALMS=0 gives one run the game's fade.
        vcs::hleworld::setSolidFarFoliage(onUnlessZero("VCS_SOLID_FAR_PALMS") != 0);

        // [Minty1804 fork] Far view from interiors: always on (the user's wish, 2026-11-20); VCS_INTERIOR_FAR_VIEW=0
        // gives the original game's 1000 m indoors back for a run.
        if (const char *e = std::getenv("VCS_INTERIOR_FAR_VIEW"); e && e[0] == '0')
            g_interiorFarView.store(0, std::memory_order_relaxed);

        // [Minty1804 fork] (2026-12-10, the player's wish) "Disable ...": On removes the effect, like the other options
        // that take something of the game's away; Off is the original game. The keys before (enhance.ped_shadows ...,
        // 1 = the effect shown) are read inverted when the new one is absent.
        settings::Spec sh;
        sh.key = "enhance.no_ped_shadows";
        sh.alias = "enhance.ped_shadows";
        sh.aliasInverted = true;
        sh.page = "World";
        sh.section = "Details";
        sh.label = "Disable character shadows";
        sh.help = "On: no round shadow under Vic and everyone else on foot. Off is the original game; cars and lamps "
                  "keep their shadows either way.";
        sh.type = settings::Type::Toggle;
        sh.defaultValue = 0;
        sh.env = "VCS_NO_PED_SHADOWS";
        sh.onChange = [](int v) { g_pedShadows.store(v ? 0 : 1, std::memory_order_relaxed); };
        settings::add(sh);

        settings::Spec tt;
        tt.key = "enhance.no_thrown_trails";
        tt.alias = "enhance.thrown_trails";
        tt.aliasInverted = true;
        tt.page = "World";
        tt.section = "Details";
        tt.label = "Disable thrown weapon trails";
        tt.help = "On: no streak behind a grenade or a molotov in flight. Off is the original game.";
        tt.type = settings::Type::Toggle;
        tt.defaultValue = 0;
        tt.env = "VCS_NO_THROWN_TRAILS";
        tt.onChange = [](int v) { g_thrownTrails.store(v ? 0 : 1, std::memory_order_relaxed); };
        settings::add(tt);

        settings::Spec pt;
        pt.key = "enhance.no_plane_trails";
        pt.alias = "enhance.plane_trails";
        pt.aliasInverted = true;
        pt.page = "World";
        pt.section = "Details";
        pt.label = "Disable plane trails";
        pt.help = "On: no white contrails behind the planes over Vice City. Off is the original game.";
        pt.type = settings::Type::Toggle;
        pt.defaultValue = 0;
        pt.env = "VCS_NO_PLANE_TRAILS";
        pt.onChange = [](int v) { g_planeTrails.store(v ? 0 : 1, std::memory_order_relaxed); };
        settings::add(pt);

        // [Minty1804 fork] (2026-12-09)
        settings::Spec wa;
        wa.key = "enhance.water";
        wa.page = "World";
        wa.section = "Details";
        wa.label = "Water";
        wa.help = "Original: the game's sea, clear enough to see the empty sea floor. Deep: less see-through and a little "
                  "darker, as in GTA San Andreas. It still follows the hour and the weather.";
        wa.type = settings::Type::Choice;
        wa.choices = {{"Original", 0}, {"Deep", 1}};
        wa.defaultValue = 0;
        wa.env = "VCS_WATER";
        wa.onChange = [](int v) { g_water.store(v, std::memory_order_relaxed); };
        settings::add(wa);
        if (const char *e = std::getenv("VCS_WATER_SHADE")) // tuning: the colour's factor (0.70)
            g_waterShade = std::clamp(static_cast<float>(std::atof(e)), 0.1f, 1.0f);
        if (const char *e = std::getenv("VCS_WATER_ALPHA")) // tuning: the least alpha, 0..255 (240)
            g_waterAlpha = std::clamp(static_cast<float>(std::atof(e)), 0.0f, 255.0f);

        // [Minty1804 fork] (2026-11-27)
        settings::Spec vs = percentSpec("enhance.vehicle_shadow_distance", "Vehicle shadow distance",
                                        "How far away the shadow under cars and bikes still shows. 100% is the original "
                                        "game (18 m, fading out from 13.5 m); helicopters and planes keep theirs.",
                                        "VCS_VEHICLE_SHADOW_DISTANCE", g_vehShadowDistance);
        vs.page = "World";
        vs.section = "Details";
        vs.min = 100;
        vs.max = kVehShadowMax;
        settings::add(vs);
    }

    void install(PS2Runtime &runtime)
    {
        const char *env = std::getenv("VCS_WORLD_DETAIL_HOOKS");
        g_enabled = !(env && env[0] == '0');
        if (!g_enabled)
            std::fprintf(stderr, "[world] density and draw distance left alone (VCS_WORLD_DETAIL_HOOKS=0)\n");
        if (const char *keep = std::getenv("VCS_WORLD_KEEP"); keep && keep[0] == '0')
        {
            g_keep = false;
            std::fprintf(stderr, "[world] no pool reserve, no cars kept in view (VCS_WORLD_KEEP=0)\n");
        }
        std::fill(std::begin(g_nearInView), std::end(g_nearInView), -1);
        if ((g_origCarGenerators = runtime.lookupFunction(kCarGenerators)))
            runtime.replaceFunction(kCarGenerators, &carGenerators);
        if ((g_origStoreShadowForVehicle = runtime.lookupFunction(kStoreShadowForVehicle)))
            runtime.replaceFunction(kStoreShadowForVehicle, &storeShadowForVehicle);
        else
            std::fprintf(stderr, "[world] StoreShadowForVehicle not found: vehicle shadows read zero slots\n");
        if ((g_origEmpireSiteModel = runtime.lookupFunction(kEmpireSiteModel)))
            runtime.replaceFunction(kEmpireSiteModel, &empireSiteModel);
        else
            std::fprintf(stderr, "[world] the Empire sites' model chooser not found: their buildings read zero slots\n");
        if ((g_origScriptCarGenRange = runtime.lookupFunction(kScriptCarGenRange)))
            runtime.replaceFunction(kScriptCarGenRange, &scriptCarGenRange);
        else
            std::fprintf(stderr, "[world] the car generators' range check not found: they read zero slots\n");
        if (g_enabled)
        {
            g_origCarSpawner = runtime.lookupFunction(kCarSpawner);
            g_origPedSpawner = runtime.lookupFunction(kPedSpawner);
            g_origRemoveVehicle = runtime.lookupFunction(kPossiblyRemoveVehicle);
            if (g_origCarSpawner && g_origPedSpawner && g_origRemoveVehicle)
            {
                runtime.replaceFunction(kCarSpawner, &carSpawner);
                runtime.replaceFunction(kPedSpawner, &pedSpawner);
                runtime.replaceFunction(kPossiblyRemoveVehicle, &possiblyRemoveVehicle);
                if ((g_origWorldRemove = runtime.lookupFunction(0x0018FA50u)))
                    runtime.replaceFunction(0x0018FA50u, &worldRemove);
                if ((g_origPopDistFactor = runtime.lookupFunction(kPopDistFactor)))
                    runtime.replaceFunction(kPopDistFactor, &popDistFactor);
                if ((g_origRemoveCarsIfPoolFull = runtime.lookupFunction(kRemoveCarsIfPoolFull)))
                    runtime.replaceFunction(kRemoveCarsIfPoolFull, &removeCarsIfPoolFull);
                if ((g_origVisCamera = runtime.lookupFunction(0x0036EBF8u)))
                    runtime.replaceFunction(0x0036EBF8u, &visibilityCamera);
                if ((g_origFindObjectsInRange = runtime.lookupFunction(kFindObjectsInRange)))
                    runtime.replaceFunction(kFindObjectsInRange, &findObjectsInRange); // [Minty1804 fork] row 42
                if ((g_origIsVisible = runtime.lookupFunction(kIsVisible))) // [Minty1804 fork] out of view
                    runtime.replaceFunction(kIsVisible, &isVisible);
                else
                    std::fprintf(stderr, "[world] CEntity::IsVisible not found: people and cars out of view are removed\n");
            }
            else
            {
                std::fprintf(stderr, "[world] the spawners / car removal not found: density and draw distance left alone\n");
                g_enabled = false;
            }
        }

        // the world scan's fan (always on: a fix of the game's, not an option)
        if (const char *fan = std::getenv("VCS_SCAN_FAN"); fan && fan[0] == '0')
            std::fprintf(stderr, "[world] the world scan keeps the game's 300 m triangle (VCS_SCAN_FAN=0)\n");
        else if ((g_origScanPolygon = runtime.lookupFunction(kScanPolygon)))
        {
            runtime.replaceFunction(kScanPolygon, &scanPolygon);
            g_scanFan = true;
        }
        else
            std::fprintf(stderr, "[world] the world scan's polygon walker not found: the game's triangle stays\n");

        // the sectors drawn twice on every path (always on: a fix of the game's)
        if (const char *twice = std::getenv("VCS_SECTOR_TWICE"); twice && twice[0] == '0')
            std::fprintf(stderr, "[world] sectors partly in view drawn once, as the game does (VCS_SECTOR_TWICE=0)\n");
        else if ((g_origSectorDraw = runtime.lookupFunction(kSectorDraw)) && (g_sectorTwicePc = vcs::memory::freeGuestAddress(runtime)) &&
                 runtime.registerFunction(g_sectorTwicePc, &sectorDrawReturned))
            runtime.replaceFunction(kSectorDraw, &sectorDraw);
        else
            std::fprintf(stderr, "[world] the sector draw or a free guest address not found: lit sectors partly in view drawn once\n");

        // the sorted alpha lists' pools (always on: a fix, not an option; VCS_ALPHA_LIST=0 = the game's 200 / 30)
        if (const char *a = std::getenv("VCS_ALPHA_LIST"); a && *a)
            g_alphaNodes = static_cast<uint32_t>(std::clamp(std::atoi(a), 0, 20000));
        if ((g_origListInit = runtime.lookupFunction(kListInit)) && (g_origInsertSorted = runtime.lookupFunction(kListInsertSorted)) &&
            (g_origClearAll = runtime.lookupFunction(kListClearAll)))
        {
            runtime.replaceFunction(kListInit, &listInit);
            runtime.replaceFunction(kListInsertSorted, &insertSorted);
            runtime.replaceFunction(kListClearAll, &clearAll);
            if (!g_alphaNodes)
                std::fprintf(stderr, "[world] the sorted alpha lists keep the game's 200 / 30 nodes (VCS_ALPHA_LIST=0)\n");
        }
        else
            std::fprintf(stderr, "[world] CLinkList not found: the sorted alpha lists keep the game's 200 / 30 nodes\n");

        // the ped shadow hooks pass everything through unless the option is off
        g_origStoreShadow = runtime.lookupFunction(0x0038A000u);
        g_origStoreStatic = runtime.lookupFunction(0x003898E8u);
        g_origStorePoly = runtime.lookupFunction(0x003899B0u);
        if (g_origStoreShadow && g_origStoreStatic && g_origStorePoly)
        {
            runtime.replaceFunction(0x0038A000u, &storeShadow);
            runtime.replaceFunction(0x003898E8u, &storeStatic);
            runtime.replaceFunction(0x003899B0u, &storePoly);
        }
        else
            std::fprintf(stderr, "[world] the shadow store not found: character shadows stay on\n");
        // thrown weapon trails: passes everything through unless the option is off
        if ((g_origRegisterStreak = runtime.lookupFunction(kRegisterStreak)))
            runtime.replaceFunction(kRegisterStreak, &registerStreak);
        else
            std::fprintf(stderr, "[world] RegisterStreak not found: thrown weapon trails stay on\n");
        // water: passes everything through while Water is Original
        if ((g_origWaterRender = runtime.lookupFunction(kWaterRender)))
            runtime.replaceFunction(kWaterRender, &waterRender);
        else
            std::fprintf(stderr, "[world] the water renderer not found: Water stays Original\n");
        // plane trails: passes everything through unless the option is off
        if ((g_origPlaneTrailRender = runtime.lookupFunction(kPlaneTrailRender)))
            runtime.replaceFunction(kPlaneTrailRender, &planeTrailRender);
        else
            std::fprintf(stderr, "[world] CPlaneTrail::Render not found: plane trails stay on\n");

        // RwCameraSetFarClipPlane: the follow camera's indoor far (Far view from interiors) and VCS_FAR_CLIP; passes
        // everything through while both are off
        if (g_enabled && (g_origSetFar = runtime.lookupFunction(0x0018F400u)))
            runtime.replaceFunction(0x0018F400u, &setFarClip);
        else
            std::fprintf(stderr, "[world] the far plane's setter not found: no far view from interiors\n");
        if (const char *far = std::getenv("VCS_FAR_CLIP"); g_enabled && far && *far)
        {
            const float metres = static_cast<float>(std::atof(far));
            g_origProjection = runtime.lookupFunction(0x002F57A0u);
            if (metres > 2000.0f && metres <= 20000.0f && g_origSetFar && g_origProjection)
            {
                g_farClip = metres;
                runtime.replaceFunction(0x002F57A0u, &setProjection);
                std::fprintf(stderr, "[world] far plane and fog end at %.0f instead of 2000 (VCS_FAR_CLIP)\n", metres);
            }
            else
                std::fprintf(stderr, "[world] VCS_FAR_CLIP=%s ignored (2000 < metres <= 20000)\n", far);
        }

        // outofview <peds 0|1> <cars 0|1> -> ok: keeping people / cars out of view switched for this run (no setting
        // since 2026-12-09; tools/outofview_check.py compares the game's way with it)
        ps2control::addCommand("outofview", [](const std::string &args, ps2control::Reply reply) {
            int peds = 1, cars = 1;
            if (std::sscanf(args.c_str(), "%d %d", &peds, &cars) != 2)
            {
                reply("error: outofview <peds 0|1> <cars 0|1>");
                return;
            }
            g_keepPedsOutOfView.store(peds != 0, std::memory_order_relaxed);
            g_keepCarsOutOfView.store(cars != 0, std::memory_order_relaxed);
            reply("ok");
        });
        // worlddetail -> ok enabled valid traffic peds draw carcap pedcap=out/in lod pedfree vehfree pedsused vehused
        //   minpedfree minvehfree (since the last query) kept (cars kept in view, total) playerinview packets peak far
        //   carchance pedchance
        ps2control::addCommand("worlddetail", [](const std::string &, ps2control::Reply reply) {
            char text[2048];
            std::snprintf(text, sizeof(text),
                          "ok enabled=%d valid=%d traffic=%d peds=%d draw=%d carcap=%d pedcap=%d/%d lod=%.3f pedfree=%d "
                          "vehfree=%d pedsused=%d vehused=%d minpedfree=%u minvehfree=%u kept=%llu vanished=%llu playerinview=%d "
                          "packets=%u peak=%u far=%.0f carchance=%08x pedchance=%08x",
                          g_enabled ? 1 : 0, g_orig.valid ? 1 : 0, g_traffic.load(), g_peds.load(), g_draw.load(),
                          g_stCarCap.load(), g_stPedCapOut.load(), g_stPedCapIn.load(), g_stLod.load(), g_stPedFree.load(),
                          g_stVehicleFree.load(), g_stPedsUsed.load(), g_stVehiclesUsed.load(), g_stMinPedFree.exchange(999),
                          g_stMinVehicleFree.exchange(999), (unsigned long long)g_stKeptInView.load(),
                          (unsigned long long)g_stVanished.load(),                          g_stPlayerInView.load(), g_stPacketUsed.load(), g_stPacketPeak.exchange(0),
                          g_farClip > 0 ? g_farClip : 2000.0f, g_stCarChance.load(), g_stPedChance.load());
            const size_t n = std::strlen(text);
            std::snprintf(text + n, sizeof(text) - n,
                          " peddist=%d peds=%d pedmean=%.1f pedfar=%.1f cardist=%d cars=%d carmean=%.1f carfar=%.1f foliage=%llu "
                          "shadows=%d shadowsskipped=%llu carspawns=%llu carspawnmean=%.1f clear20a=%llu towards=%llu "
                          "spawncalls=%llu spots=%llu built=%llu survived=%llu fan=%d fanscans=%llu thrown=%d thrownskipped=%llu",
                          g_pedDistance.load(), g_stPedCount.load(), g_stPedMean.load(), g_stPedFar.load(), g_carDistance.load(),
                          g_stCarCount.load(), g_stCarMean.load(), g_stCarFar.load(),
                          (unsigned long long)vcs::hleworld::solidFarFoliageRaised(), g_pedShadows.load(),
                          (unsigned long long)g_pedShadowsSkipped.load(), (unsigned long long)g_stSpawnCount.load(),
                          g_stSpawnCount.load() ? double(g_stSpawnSum.load()) / double(g_stSpawnCount.load()) : 0.0,
                          (unsigned long long)g_stClear20A.load(), (unsigned long long)g_stTowards.load(),
                          (unsigned long long)g_stSpawnCalls.load(), (unsigned long long)g_stSpots.load(),
                          (unsigned long long)g_stBuilt.load(), (unsigned long long)g_stSurvived.load(), g_scanFan ? 1 : 0,
                          (unsigned long long)g_fanScans.load(), g_thrownTrails.load(),
                          (unsigned long long)g_thrownTrailsSkipped.load());
            // alpha=<pool>/<peak since the last query>/<refused so far>,<the same for the second list>
            const size_t m = std::strlen(text);
            std::snprintf(text + m, sizeof(text) - m, " alpha=%u/%u/%llu,%u/%u/%llu", g_alphaPool[0].load(),
                          g_alphaPeak[0].exchange(0), (unsigned long long)g_alphaRefused[0].load(), g_alphaPool[1].load(),
                          g_alphaPeak[1].exchange(0), (unsigned long long)g_alphaRefused[1].load());
            // vehshadow=<setting %>/<StoreShadowForVehicle calls so far> shadowstore=<peak since the last query>/<refused
            // so far>
            const size_t k = std::strlen(text);
            std::snprintf(text + k, sizeof(text) - k, " vehshadow=%d/%llu shadowstore=%u/%llu", g_vehShadowDistance.load(),
                          (unsigned long long)g_vehShadowCalls.load(),
                          g_shadowStorePeak.exchange(0), (unsigned long long)g_shadowStoreFull.load());
            // empire=<the Empire sites' model chooser calls so far> cargenrange=<the car generators' range checks so far>
            const size_t e = std::strlen(text);
            std::snprintf(text + e, sizeof(text) - e, " empire=%llu cargenrange=%llu",
                          (unsigned long long)g_empireCalls.load(), (unsigned long long)g_scriptCarGenCalls.load());
            // sectortwice=<the lit sectors partly in view drawn a second time so far>
            const size_t st = std::strlen(text);
            std::snprintf(text + st, sizeof(text) - st, " sectortwice=%llu water=%d/%llu", (unsigned long long)g_sectorRepeats.load(),
                          g_water.load(), (unsigned long long)g_waterFrames.load());
            // keepout=<people>/<cars> setting, keptout=<people>/<cars> IsVisible answers turned to yes so far,
            // wanted=<setting>/<police cars at the last cap>
            const size_t w = std::strlen(text);
            std::snprintf(text + w, sizeof(text) - w, " keepout=%d/%d keptout=%llu/%llu wanted=%d/%d",
                          g_keepPedsOutOfView.load(), g_keepCarsOutOfView.load(),
                          (unsigned long long)g_stPedsKeptOut.load(), (unsigned long long)g_stCarsKeptOut.load(),
                          g_wantedTraffic.load(), g_stLawCars.load());
            reply(text);
        });
    }

    void onGameFrame(uint8_t *rdram)
    {
        if (!g_enabled)
            return;
        if (!g_orig.read)
            readOriginals(rdram);
        if (!g_orig.valid)
            return;

        // ---- density: factors and chance tables; the caps here for FUN_0043BE00 (and the command), the spawners set
        // theirs again right before they run
        const int traffic = std::clamp(g_traffic.load(std::memory_order_relaxed), 100, kMaxPercent);
        const int peds = std::clamp(g_peds.load(std::memory_order_relaxed), 100, kMaxPercent);
        wrf(rdram, kCarFactor, traffic == 100 ? g_orig.carFactor : g_orig.carFactor * (traffic / 100.0f));
        wrf(rdram, kPedFactor, peds == 100 ? g_orig.pedFactor : g_orig.pedFactor * (peds / 100.0f));
        g_carChance = scaledChance(g_orig.spawnChance, traffic);
        g_pedChance = scaledChance(g_orig.spawnChance, peds);
        writeCarCap(rdram);
        writePedCaps(rdram);

        // ---- draw distance
        const int draw = std::clamp(g_draw.load(std::memory_order_relaxed), 100, kMaxPercent);
        const float lod = draw == 100 ? g_orig.lodScale : draw / 100.0f;
        wrf(rdram, kLodScale, lod);

        // ---- state for the command
        int pedsUsed = -1, vehiclesUsed = -1;
        g_stPedFree.store(poolFree(rdram, kPedPool, &pedsUsed), std::memory_order_relaxed);
        g_stVehicleFree.store(poolFree(rdram, kVehiclePool, &vehiclesUsed), std::memory_order_relaxed);
        g_stPedsUsed.store(pedsUsed, std::memory_order_relaxed);
        g_stVehiclesUsed.store(vehiclesUsed, std::memory_order_relaxed);
        g_stCarChance.store(g_carChance, std::memory_order_relaxed);
        g_stPedChance.store(g_pedChance, std::memory_order_relaxed);
        g_stLod.store(lod, std::memory_order_relaxed);
        {
            int count;
            float mean, farthest;
            pedDistances(rdram, count, mean, farthest);
            g_stPedCount.store(count, std::memory_order_relaxed);
            g_stPedMean.store(mean, std::memory_order_relaxed);
            g_stPedFar.store(farthest, std::memory_order_relaxed);
            pedDistances(rdram, count, mean, farthest, true);
            g_stCarCount.store(count, std::memory_order_relaxed);
            g_stCarMean.store(mean, std::memory_order_relaxed);
            g_stCarFar.store(farthest, std::memory_order_relaxed);
        }
        if (const uint32_t player = rd32(rdram, 0x004E4910u) & PS2_RAM_MASK)
        {
            const float p[3] = {rdf(rdram, player + 0x30), rdf(rdram, player + 0x34), rdf(rdram, player + 0x38)};
            g_stPlayerInView.store(inView(rdram, p, 0.5f) ? 1 : 0, std::memory_order_relaxed);
        }
        // ---- the vanish detector: a car in view last frame, within the distance cars are drawn at, whose slot is free
        // or reused now (not across a camera cut or teleport: the camera moving more than 30 m in a frame)
        if (const uint32_t pool = rd32(rdram, kVehiclePool) & PS2_RAM_MASK)
        {
            static float lastCam[2] = {0, 0};
            const float cam[2] = {rdf(rdram, kCamera + 0x30), rdf(rdram, kCamera + 0x34)};
            const bool cut = std::hypot(cam[0] - lastCam[0], cam[1] - lastCam[1]) > 30.0f;
            lastCam[0] = cam[0];
            lastCam[1] = cam[1];
            const float drawn = 160.0f * rdf(rdram, kGenerationDist) * std::max(1.0f, draw / 100.0f);
            const uint32_t entries = rd32(rdram, pool) & PS2_RAM_MASK, flags = rd32(rdram, pool + 4) & PS2_RAM_MASK;
            const int size = std::min(static_cast<int>(rd32(rdram, pool + 8)), 256);
            for (int i = 0; i < size && entries && flags; ++i)
            {
                const int flag = rdram[flags + i];
                if (g_nearInView[i] >= 0 && g_nearInView[i] != flag && !cut)
                {
                    g_stVanished.fetch_add(1, std::memory_order_relaxed);
                    std::fprintf(stderr,
                                 "[world] car vanished in view (slot %d, %.0f m, removed from 0x%x; traffic %d%%, draw %d%%, "
                                 "vehicles free %d)\n",
                                 i, g_nearDist[i], g_removedBy[i], traffic, draw, poolFree(rdram, kVehiclePool));
                }
                g_nearInView[i] = -1;
                static int lastFlag[256];
                static bool lastFlagInit = false;
                if (!lastFlagInit)
                {
                    std::fill(std::begin(lastFlag), std::end(lastFlag), -2);
                    lastFlagInit = true;
                }
                const int before = lastFlag[i];
                lastFlag[i] = flag;
                if (flag & 0x80)
                    continue;
                const uint32_t car = entries + static_cast<uint32_t>(i) * 0x8C0u;
                const float p[3] = {rdf(rdram, car + 0x30), rdf(rdram, car + 0x34), rdf(rdram, car + 0x38)};
                const float dist = std::hypot(p[0] - cam[0], p[1] - cam[1]);
                if (before != -2 && before != flag && !cut) // a car made this frame: how far away (the command's spawn=)
                {
                    g_stSpawnSum.fetch_add(static_cast<uint64_t>(dist), std::memory_order_relaxed);
                    g_stSpawnCount.fetch_add(1, std::memory_order_relaxed);
                }
                if (dist < drawn && inView(rdram, p, 1.0f))
                {
                    g_nearInView[i] = flag;
                    g_nearDist[i] = dist;
                }
            }
        }
        const uint32_t used = packetUse(rdram);
        g_stPacketUsed.store(used, std::memory_order_relaxed);
        if (used > g_stPacketPeak.load(std::memory_order_relaxed))
            g_stPacketPeak.store(used, std::memory_order_relaxed);
    }
}
