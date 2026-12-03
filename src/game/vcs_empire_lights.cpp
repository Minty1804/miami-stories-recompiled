// [Minty1804 fork] Gang businesses' lights (game/vcs_empire_lights.h; docs/game-internals.md 12j has how this was found).
//
// THE GAME'S WAY. The Empire sites' night lights are an object of their own on top of the site's building: one model
// per business type and size (models 7354..7377, the table in kLightModels). Only the main script makes them: its
// `zonemo` loop (MAIN.SCM 0x1CD97) takes the sites one by one and, when the player is within a 70 x 70 m box of a site
// that is not his (G263[site] != G844), CALLs the lights subroutine 0x14A54(site, 1). That subroutine keeps the lights
// off from 06:00 to 20:59, while G413[site] is 5 or 1 and while G353[site] + 1 > G383[site] (0x139F6); else, if the
// site is not the one it lit last (G2504), it deletes that object (G2503) and makes the new one: GET_EMPIRE_COORDS,
// GET_EMPIRE_HEADING, CREATE_OBJECT_NO_OFFSET model x y z -> G2503, SET_OBJECT_HEADING, COMMAND_0559 (0x14D22). So at
// most one site is lit, the one the player is at: driving down a street the gangs' businesses lit up 70 m away.
//
// HERE. Every site the game would light that way - at night, the same state and size tests, not the player's - whose
// detailed building is drawn (the camera within the Empire site's detail range in x and in y: 200 m x Draw distance,
// vcs_world_detail.cpp's kEmpireSlots) gets its lights object too, made by a short script of ours on the game's VM
// (vcs::rig::startCodeScript) with the same commands. The game's own object (G2503, its site G2504) is left alone and
// never doubled: ours at that site goes. Nothing is remembered between frames: our objects are found in the object
// pool by model and place each time (a lights model at a site's position that is not G2503), so a save load (which
// rebuilds the world and keeps only the script globals, game-internals.md 11d) or a mission's cleanup needs nothing.
// A model is requested first (REQUEST_MODEL) and the object made once it is in; then MARK_MODEL_AS_NO_LONGER_NEEDED,
// so the streaming can let it go when the object is gone.
#include "game/vcs_empire_lights.h"

#include "debug/rig.h"
#include "ps2_runtime.h"
#include "runtime/ps2_control.h"
#include "settings/settings.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace vcs::empirelights
{
    namespace
    {
        constexpr uint32_t kScriptSpacePtr = 0x0048741Cu; // ScriptSpace: global n at ScriptSpace + 4n
        constexpr uint32_t kClockHours = 0x004CD148u;     // CClock: hours, minutes (bytes)
        constexpr uint32_t kTimerMs = 0x004CD104u;        // CTimer: the game's ms clock (stands still while paused)
        constexpr uint32_t kCameraPos = 0x006F44D0u + 0x30u;
        constexpr uint32_t kObjectPool = 0x00487AA4u;     // CPool: +0 entries (0x220 each), +4 flag bytes, +8 size
        constexpr uint32_t kObjectSize = 0x220u;
        constexpr uint32_t kStreaming = 0x00489FF8u;      // *: +0xC8 the model infos, 0x18 each, +0xC 1 = loaded
        constexpr uint32_t kEmpireRange = 0x0007FF5Cu;    // float: the sites' detail range (vcs_world_detail.cpp)
        constexpr int kSites = 30;
        // the script globals the lights subroutine reads (arrays of 30, one per site)
        constexpr int gOwner = 263, gType = 323, gSize = 353, gSizeCap = 383, gState = 413, gX = 1583, gY = 1613;
        constexpr int gPlayerGang = 844, gGameObject = 2503, gGameSite = 2504;
        // 0x14B06..0x14D10: the lights model by business type (G323, 1..6) and size (G353, 1..3); -1 none
        constexpr int kLightModels[6][3] = {{7355, 7356, 7357}, {7360, 7361, 7362}, {7376, 7354, 7377},
                                            {7363, 7364, 7368}, {-1, 7359, 7358},   {7367, 7365, 7366}};
        constexpr int kEvery = 10;      // frames between checks
        constexpr size_t kCodeMax = 176; // a code script's room (vcs::rig::startCodeScript)

        std::atomic<int> g_enabled{1};
        uint32_t g_script = 0;   // our last script, until it has terminated
        uint32_t g_lastTimer = 0;
        uint64_t g_frame = 0;
        bool g_requested[24] = {}; // models 7354 + i we asked the streaming for
        std::atomic<int> g_ours{0}, g_wanted{0};
        std::atomic<uint64_t> g_made{0}, g_deleted{0}, g_requests{0}, g_scripts{0};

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
        int32_t global(const uint8_t *ram, int n) { return static_cast<int32_t>(rd32(ram, rd32(ram, kScriptSpacePtr) + 4u * n)); }
        float globalF(const uint8_t *ram, int n) { return rdf(ram, rd32(ram, kScriptSpacePtr) + 4u * n); }

        int lightModel(const uint8_t *ram, int site)
        {
            const int type = global(ram, gType + site), size = global(ram, gSize + site);
            return (type >= 1 && type <= 6 && size >= 1 && size <= 3) ? kLightModels[type - 1][size - 1] : -1;
        }
        bool isLightModel(int model) { return model >= 7354 && model <= 7377; }

        bool modelLoaded(const uint8_t *ram, int model)
        {
            const uint32_t streaming = rd32(ram, kStreaming);
            const uint32_t infos = streaming ? rd32(ram, streaming + 0xC8u) : 0;
            return infos && ram[(infos + static_cast<uint32_t>(model) * 0x18u + 0xCu) & PS2_RAM_MASK] == 1;
        }

        // the lights subroutine's tests (0x14A54, 0x139F6), for the sites zonemo hands it (not the player's)
        bool gameWouldLight(const uint8_t *ram, int site, int hour)
        {
            if (hour > 5 && hour < 21)
                return false;
            if (global(ram, gOwner + site) == global(ram, gPlayerGang))
                return false;
            const int state = global(ram, gState + site);
            if (state == 5 || state == 1)
                return false;
            if (global(ram, gSize + site) + 1 > global(ram, gSizeCap + site))
                return false;
            return lightModel(ram, site) >= 0;
        }

        // script bytecode (game-internals.md 11c)
        struct Code
        {
            std::vector<uint8_t> b;
            void op(uint16_t o) { b.push_back(o & 0xFF), b.push_back(o >> 8); }
            void i(int32_t v)
            {
                if (v >= -128 && v < 128)
                    b.push_back(7), b.push_back(static_cast<uint8_t>(v));
                else if (v >= -32768 && v < 32768)
                    b.push_back(8), b.push_back(v & 0xFF), b.push_back((v >> 8) & 0xFF);
                else
                {
                    b.push_back(6);
                    for (int k = 0; k < 4; ++k)
                        b.push_back((v >> (8 * k)) & 0xFF);
                }
            }
            void local(int n) { b.push_back(static_cast<uint8_t>(0x0D + n)); }
        };
        constexpr uint16_t TERMINATE = 0x0023, DELETE_OBJECT = 0x0093, SET_OBJECT_HEADING = 0x00D3, REQUEST_MODEL = 0x0160,
                           MARK_MODEL_AS_NO_LONGER_NEEDED = 0x0162, CREATE_OBJECT_NO_OFFSET = 0x01AA,
                           GET_EMPIRE_COORDS = 0x0465, GET_EMPIRE_HEADING = 0x046C, COMMAND_0559 = 0x0559;
        constexpr size_t kMakeBytes = 40; // the longest step below, with room for the TERMINATE

        void check(uint8_t *ram)
        {
            const uint32_t space = rd32(ram, kScriptSpacePtr);
            const uint32_t pool = rd32(ram, kObjectPool);
            if (!space || !pool)
                return;
            const bool on = g_enabled.load(std::memory_order_relaxed) != 0;
            const int hour = ram[kClockHours];
            const float cx = rdf(ram, kCameraPos), cy = rdf(ram, kCameraPos + 4);
            float range = rdf(ram, kEmpireRange);
            if (!(range >= 1.0f && range < 10000.0f))
                range = 200.0f;
            const int gameObject = global(ram, gGameObject), gameSite = global(ram, gGameSite);

            // the sites to light, and their positions
            bool want[kSites] = {};
            float sx[kSites], sy[kSites];
            int wanted = 0;
            for (int s = 0; s < kSites; ++s)
            {
                sx[s] = globalF(ram, gX + s), sy[s] = globalF(ram, gY + s);
                want[s] = on && gameWouldLight(ram, s, hour) && std::fabs(sx[s] - cx) < range && std::fabs(sy[s] - cy) < range &&
                          !(s == gameSite && gameObject > 0);
                wanted += want[s] ? 1 : 0;
            }

            // ours: a lights model, made by a script, at a site's position, not the game's G2503
            const uint32_t entries = rd32(ram, pool), flags = rd32(ram, pool + 4);
            const int size = std::clamp(static_cast<int>(rd32(ram, pool + 8)), 0, 1024);
            int have[kSites];
            std::fill(std::begin(have), std::end(have), -1);
            std::vector<int32_t> extra; // a second one at a site (never made so, but then it goes)
            int ours = 0;
            for (int i = 0; i < size; ++i)
            {
                const uint8_t f = ram[(flags + i) & PS2_RAM_MASK];
                if (f & 0x80)
                    continue;
                const uint32_t e = entries + static_cast<uint32_t>(i) * kObjectSize;
                uint16_t model;
                std::memcpy(&model, ram + ((e + 0x58u) & PS2_RAM_MASK), 2);
                if (!isLightModel(model) || ram[(e + 0x1DCu) & PS2_RAM_MASK] != 2)
                    continue;
                const int32_t handle = (i << 8) | f;
                if (handle == gameObject)
                    continue;
                const float x = rdf(ram, e + 0x30), y = rdf(ram, e + 0x34);
                for (int s = 0; s < kSites; ++s)
                    if (std::fabs(x - sx[s]) < 1.0f && std::fabs(y - sy[s]) < 1.0f)
                    {
                        ++ours;
                        if (have[s] < 0)
                            have[s] = handle;
                        else
                            extra.push_back(handle);
                        break;
                    }
            }
            g_ours.store(ours, std::memory_order_relaxed);
            g_wanted.store(wanted, std::memory_order_relaxed);

            Code c;
            auto room = [&](size_t n) { return c.b.size() + n + 2 <= kCodeMax; };
            for (int32_t h : extra)
                if (room(8))
                    c.op(DELETE_OBJECT), c.i(h), g_deleted.fetch_add(1, std::memory_order_relaxed);
            for (int s = 0; s < kSites; ++s)
                if (have[s] >= 0 && !want[s] && room(8))
                    c.op(DELETE_OBJECT), c.i(have[s]), g_deleted.fetch_add(1, std::memory_order_relaxed);
            bool needed[24] = {};
            for (int s = 0; s < kSites; ++s)
            {
                if (!want[s] || have[s] >= 0)
                    continue;
                const int model = lightModel(ram, s);
                needed[model - 7354] = true;
                if (!modelLoaded(ram, model))
                {
                    if (!g_requested[model - 7354] && room(6))
                    {
                        c.op(REQUEST_MODEL), c.i(model);
                        g_requested[model - 7354] = true;
                        g_requests.fetch_add(1, std::memory_order_relaxed);
                    }
                    continue;
                }
                if (!room(kMakeBytes))
                    break;
                // as the game at 0x14D22: L1..L3 the place, L4 the heading, L0 the object
                c.op(GET_EMPIRE_COORDS), c.i(s), c.local(1), c.local(2), c.local(3);
                c.op(GET_EMPIRE_HEADING), c.i(s), c.local(4);
                c.op(CREATE_OBJECT_NO_OFFSET), c.i(model), c.local(1), c.local(2), c.local(3), c.local(0);
                c.op(SET_OBJECT_HEADING), c.local(0), c.local(4);
                c.op(COMMAND_0559), c.local(0);
                g_made.fetch_add(1, std::memory_order_relaxed);
            }
            // requests no longer needed (made, or out of range before the model came in) are given back
            for (int m = 0; m < 24; ++m)
                if (g_requested[m] && !needed[m] && room(6))
                {
                    c.op(MARK_MODEL_AS_NO_LONGER_NEEDED), c.i(7354 + m);
                    g_requested[m] = false;
                }
            if (c.b.empty())
                return;
            c.op(TERMINATE);
            g_script = vcs::rig::startCodeScript(ram, c.b.data(), c.b.size(), "emplite");
            g_scripts.fetch_add(1, std::memory_order_relaxed);
        }
    }

    void registerSettings()
    {
        settings::Spec s;
        s.key = "enhance.empire_lights";
        s.page = "World";
        s.section = "Details";
        s.label = "Gang business lights";
        s.help = "At night, the gangs' Empire businesses light up wherever they are in view. The original game lights only "
                 "the one you are standing within about 70 m of.";
        s.type = settings::Type::Toggle;
        s.defaultValue = 1;
        s.env = "VCS_EMPIRE_LIGHTS";
        s.onChange = [](int v) { g_enabled.store(v, std::memory_order_relaxed); };
        settings::add(s);

        // empirelights -> ok on=<setting> wanted=<sites to light now> ours=<our lights objects> made= deleted= requests=
        // scripts= (so far)
        ps2control::addCommand("empirelights", [](const std::string &, ps2control::Reply reply) {
            char text[256];
            std::snprintf(text, sizeof(text), "ok on=%d wanted=%d ours=%d made=%llu deleted=%llu requests=%llu scripts=%llu",
                          g_enabled.load(), g_wanted.load(), g_ours.load(), (unsigned long long)g_made.load(),
                          (unsigned long long)g_deleted.load(), (unsigned long long)g_requests.load(),
                          (unsigned long long)g_scripts.load());
            reply(text);
        });
    }

    void onGameFrame(uint8_t *rdram)
    {
        // only while the game runs (its clock moves: not paused, not loading) and our last script has ended
        const uint32_t timer = rd32(rdram, kTimerMs);
        const bool running = timer != g_lastTimer;
        g_lastTimer = timer;
        if (!running || ++g_frame % kEvery != 0)
            return;
        if (g_script && vcs::rig::scriptActive(rdram, g_script))
            return;
        g_script = 0;
        check(rdram);
    }
}
