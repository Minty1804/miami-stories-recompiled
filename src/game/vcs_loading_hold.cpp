// [Minty1804 fork] A longer loading screen (game/vcs_loading_hold.h; docs/game-internals.md "Frames outside gameplay").
//
// The game's loading screens: FUN_0021E170 is GTA's LoadingScreen(str1, str2, splash, ...) - its own frame (the splash,
// the texts, the progress bar), drawn only when the frame's time has come (FUN_0021CD20 returns 0 otherwise) and only
// while *0x51E4B0 is 0 (in play it returns at once). Every load draws it step by step: the boot from the main loop
// FUN_0021ED88 (0x21EDCC on), a new or loaded game from the reinitialisation the main loop runs when 0x48A654 /
// 0x489F24 asks for it (FUN_003BA478 ...), and the per-frame function FUN_0021E950 draws one when a load is asked for
// (0x21EACC) and returns, so the main loop leaves for the load before calling it again. So the first FUN_0021E950
// after a LoadingScreen that drew is the load's end: the game's first frame.
//
// At start-up the loading screen is up for well under a second ("Loading the Game", its artworks loadsc10, loadsc1,
// loadsc2 named as it goes), and its last call is the main loop's "Starting Game" (0x21EDD4). Then, with a save on the
// card, FUN_003BA478 shows the memory card's messages over black ("Loading data. Do not remove...", "Loading...",
// "Load Successful."; the TXD "splash1" - the "Welcome to Vice City" postcard - loaded into the splash slot at 0x3BA530,
// drawn by none of them) and loads the save, drawing nothing for a few seconds. Holding only at the game's first frame
// showed the card's messages, then the artworks once everything had loaded - and, LoadingScreen being called again with
// "Starting Game"'s arguments (no splash name), the postcard the card's screens had left in the slot (2026-12-09, the
// player's report).
//
// Every artwork is up for 3 s (2026-12-12, the player's wish): a start-up names three within the ~0.7 s its load takes
// here (the disc took many times that on the PS2), so they only flashed past. They go into a list (g_show) and come on in
// turn, the next one when the shown one has had its 3 s - in a LoadingScreen call, as long as the load makes them; nothing
// waits for it. The save's load that follows draws nothing for seconds, so with a hold the turns go on in the window: at
// "Starting Game" the next artworks (the list's, then the ones the game would come to next) are drawn behind the held
// picture, kSlides in all, one after another by LoadingScreen itself, each added to it (ps2AddHeldPicture; ~0.1 s each),
// and the runtime shows them in turn. VCS_LOADING_ARTWORKS=0: the game's own, no turns in the load.
//
// The hold: at "Starting Game" the window keeps the loading screen on it (ps2HoldPicture: the runtime shows a copy of
// the picture on screen while the game goes on behind it - the card's messages and the save's load stay unseen) and the
// theme starts. From the game's first frame on, for the chosen seconds, FUN_0021E950 is replaced by LoadingScreen with
// the last artwork named (not the slot's postcard), as a guest tail call (DECISIONS.md, hooks) returning to the main
// loop, which calls FUN_0021E950 again: the same loading screen as the one held goes on, its picture replacing the copy
// once two of its frames have ended (FUN_0021DAD8(0)), and the game does not run (no time passes in it). The turns of
// 3 s go on: the rest of the list, then the artworks the game would show at the next loads (the name as FUN_0021DEB0
// makes it, passed as the splash argument: LoadingScreen loads it itself); the hold ends with the last one's 3 s:
// the game's first frame takes ~1.7 s to come (that artwork still on screen), so the game goes on 2 s before, and its
// first frame, if ready sooner, waits for the time at its FUN_0021DAD8(1). The host waits out the
// rest of a 60th of a second between calls (LoadingScreen draws only when its frame's time has come). A key pressed
// after the hold began - Enter, Space, Escape, or Cross / Start on a gamepad - ends it, as the IV mod's SkipKey. 0
// seconds: the game's own way (the default; nothing held). Load Game from the menu draws no LoadingScreen (*0x51E4B0
// set, "Loading..." over black): nothing changes there. The game plays no music on its loading screens: the hold plays
// its theme (THEME.VB) on the game's music stream through the native driver, faded in and out, closed before the
// game's first frame.
#include "game/vcs_loading_hold.h"

#include "game/vcs_memory.h"
#include "game/vcs_sound.h"

#include "platform/platform.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_control.h"
#include "runtime/ps2_host_std.h"
#include "runtime/ps2_present.h"
#include "settings/settings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace vcs::loadinghold
{
    namespace
    {
        constexpr uint32_t kLoadingScreen = 0x0021E170u; // LoadingScreen(a0, a1, a2, a3)
        constexpr uint32_t kFrame = 0x0021E950u;         // the per-frame function (the main loop's)
        constexpr uint32_t kFrameEnd = 0x0021DAD8u;      // ends a frame; a0 = 0 from LoadingScreen, 1 elsewhere
        constexpr uint32_t kStartingGame = 0x0021EDD4u;  // the main loop's LoadingScreen("Starting Game"): the load's end
        constexpr uint32_t kLoadingOff = 0x0051E4B0u;    // nonzero: LoadingScreen returns at once (in play)
        // The artworks: FUN_0021DEB0 names the next one - "loadsc%d" (0x4AC668) into 0x4FF7D8 with the number from the
        // table at 0x486E40 (0..11, two per slot), slot *0x486E4C (-1: not yet, then rand() % 6) and rand() % 2 within
        // it, the slot moving on by one (6 -> 0); LoadingScreen's third argument, a name, loads that TXD as the splash
        // (FUN_0021DBF0: unloads the last, reads the new one from the disc, unless it is the one shown).
        constexpr uint32_t kArtName = 0x004FF7D8u;
        constexpr uint32_t kArtTable = 0x00486E40u;
        constexpr uint32_t kArtSlot = 0x00486E4Cu;
        constexpr int kArtSlots = 6;
        constexpr auto kArtEvery = std::chrono::seconds(3);         // how long every artwork is shown
        constexpr size_t kSlides = 5;                               // artworks in turn while the save loads (15 s, then round again)
        constexpr int kSlideFrames = 3;                             // LoadingScreen frames until a new artwork is on its way to the window
        constexpr int kHoldWaitMs = 250;                            // for the main loop to take the picture
        constexpr int kHoldMaxMs = 60000; // the runtime lets it go by itself after a minute (a card prompt behind it)
        constexpr auto kFirstFrame = std::chrono::milliseconds(2000); // the game goes on this much before the end (below)
        constexpr auto kReleaseAfter = std::chrono::milliseconds(100); // the hold's own frames shown before the copy goes

        std::atomic<int> g_seconds{0};
        PS2Runtime::RecompiledFunction g_origLoading = nullptr, g_origFrame = nullptr, g_origFrameEnd = nullptr;
        // game thread
        bool g_sawLoading = false; // a LoadingScreen that would draw since the last game frame
        uint32_t g_args[4] = {};
        std::vector<std::string> g_show; // this load's artworks in their order ("loadsc<n>"), and the one on screen
        size_t g_at = 0;
        bool g_started = false; // the first one is on
        bool g_holding = false, g_skipArmed = false;
        bool g_pictureHeld = false; // the window shows the held copy (ps2HoldPicture)
        int g_heldFrames = 0;       // the hold's LoadingScreen frames ended
        std::chrono::steady_clock::time_point g_until, g_lastCall, g_nextArt, g_heldAt, g_holdAt;
        bool g_firstFrame = false; // the hold is over by its time and the game's first frame not yet shown: it waits for g_until
        std::chrono::steady_clock::time_point g_artSince; // when it came on
        // drawing the artworks to be shown in turn (from "Starting Game"): LoadingScreen returns to g_slidePc, a free address
        uint32_t g_slidePc = 0, g_slideRa = 0, g_slideArgs[4] = {};
        bool g_sliding = false;
        int g_slideFrames = 0;
        size_t g_slide = 0; // in g_show
        std::chrono::steady_clock::time_point g_slideSince;
        uint32_t g_rand = 0x2545F491u;
        std::atomic<uint64_t> g_holds{0}, g_skips{0}, g_artworks{0}, g_pictures{0};

        uint32_t nextRand()
        {
            g_rand ^= g_rand << 13;
            g_rand ^= g_rand >> 17;
            g_rand ^= g_rand << 5;
            return g_rand;
        }

        // The game's next artwork, named as FUN_0021DEB0 names it (its slot moves on too, so the next load goes on from
        // there), onto the end of the list; one of the list's last few is passed over.
        void listNextArtwork(uint8_t *rdram)
        {
            std::string name;
            for (int tries = 0; tries < 24; ++tries)
            {
                int32_t slot;
                std::memcpy(&slot, rdram + kArtSlot, 4);
                if (slot < 0 || slot >= kArtSlots)
                    slot = static_cast<int32_t>(nextRand() % kArtSlots);
                name = "loadsc" + std::to_string(rdram[kArtTable + slot * 2 + (nextRand() & 1)]);
                slot = slot + 1 == kArtSlots ? 0 : slot + 1;
                std::memcpy(rdram + kArtSlot, &slot, 4);
                const auto from = g_show.end() - static_cast<std::ptrdiff_t>(std::min<size_t>(g_show.size(), 8));
                if (std::find(from, g_show.end(), name) == g_show.end())
                    break;
            }
            g_show.push_back(name);
        }

        // An artwork of the list as LoadingScreen's third argument. (With no name it draws whatever the splash slot holds,
        // which after the card's screens is their postcard.)
        uint32_t artwork(uint8_t *rdram, size_t at)
        {
            while (g_show.size() <= at)
                listNextArtwork(rdram);
            std::memcpy(rdram + kArtName, g_show[at].c_str(), g_show[at].size() + 1);
            return kArtName;
        }

        uint32_t turnTo(uint8_t *rdram, size_t at, std::chrono::steady_clock::time_point since)
        {
            const uint32_t name = artwork(rdram, at);
            g_at = at;
            g_artSince = since;
            g_started = true;
            g_artworks.fetch_add(1, std::memory_order_relaxed);
            std::fprintf(stderr, "[loading] artwork %s\n", g_show[at].c_str());
            return name;
        }
        std::atomic<int> g_lastHeldMs{0};

        bool skipPressed()
        {
            // the keyboard as the game's controls see it (ps2control: the window's keys, and the control channel's for
            // tests; a hidden test run ignores the physical ones)
            using namespace platform;
            return ps2control::keyDown(KEY_ENTER) || ps2control::keyDown(KEY_SPACE) || ps2control::keyDown(KEY_ESCAPE) ||
                   gamepadButton(GAMEPAD_SOUTH) || gamepadButton(GAMEPAD_START);
        }

        // The theme (AUDIO\MUSIC\THEME.VB) under the held screen: the game plays no music on its loading screens, so the
        // host plays it on the game's music stream (vcs::hostmusic), faded in and out, at the player's music level.
        constexpr uint32_t kMusicLevel = 0x004CDA0Du; // cSampleManager +5: the music level, 0..127 (game-internals 9c)
        constexpr float kThemeVolume = 0x2400;        // SPU2 voice volume at the full music level
        constexpr auto kFadeIn = std::chrono::milliseconds(1500);
        constexpr auto kFadeOutTime = std::chrono::milliseconds(1500), kFadeOutKey = std::chrono::milliseconds(400);
        bool g_music = false, g_ending = false, g_endByKey = false;
        std::chrono::steady_clock::time_point g_start, g_fadeFrom;
        std::chrono::nanoseconds g_fadeLen{0};
        std::atomic<uint64_t> g_themes{0};

        float seconds(std::chrono::nanoseconds d) { return static_cast<float>(d.count()) * 1e-9f; }

        void startTheme()
        {
            static const int file = hostmusic::find("THEME.VB");
            g_music = file >= 0 && hostmusic::play(file);
            if (g_music)
                g_themes.fetch_add(1, std::memory_order_relaxed);
            std::fprintf(stderr, "[loading] the theme %s\n",
                         g_music ? "plays" : file < 0 ? "not played (no native sound)" : "not played (a stream is open)");
        }

        void themeVolume(uint8_t *rdram, std::chrono::steady_clock::time_point now)
        {
            if (!g_music)
                return;
            float f = std::min(seconds(now - g_start) / seconds(kFadeIn), 1.0f);
            if (g_ending)
                f *= g_fadeLen.count() > 0 ? std::max(1.0f - seconds(now - g_fadeFrom) / seconds(g_fadeLen), 0.0f) : 0.0f;
            const float level = static_cast<float>(std::min<int>(rdram[kMusicLevel], 127)) / 127.0f;
            const uint32_t v = static_cast<uint32_t>(kThemeVolume * level * f * f); // squared: an even-sounding fade
            hostmusic::volume(v << 16 | v);
        }

        void releasePicture(const char *why)
        {
            if (!g_pictureHeld)
                return;
            ps2ReleasePicture();
            g_pictureHeld = false;
            std::fprintf(stderr, "[loading] the held picture released (%s)\n", why);
        }

        void waitFrame() // a 60th of a second between loading frames (LoadingScreen draws only when its time has come)
        {
            const auto now = ps2x::hostNow(), next = g_lastCall + std::chrono::microseconds(16667);
            if (now < next)
                platform::delayPrecise(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(next - now).count()));
            g_lastCall = ps2x::hostNow();
        }

        void callLoadingScreen(R5900Context *ctx, const uint32_t (&args)[4], uint32_t ra)
        {
            for (int i = 0; i < 4; ++i)
                SET_GPR_U32(ctx, 4 + i, args[i]);
            SET_GPR_U32(ctx, 31, ra);
            ctx->pc = kLoadingScreen; // a guest tail call
        }

        void drawSlide(uint8_t *rdram, R5900Context *ctx, size_t at)
        {
            g_slide = at;
            g_slideFrames = 0;
            g_slideSince = ps2x::hostNow();
            uint32_t args[4] = {g_slideArgs[0], g_slideArgs[1], artwork(rdram, at), g_slideArgs[3]};
            callLoadingScreen(ctx, args, g_slidePc);
        }

        // LoadingScreen has drawn a frame of the next artwork behind the held picture
        PS2_GUEST_CC void slideDrawn(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const auto now = ps2x::hostNow();
            bool more = !runtime->isStopRequested() && now - g_slideSince < std::chrono::seconds(1);
            if (more && (g_slideFrames < kSlideFrames || now - g_slideSince < kReleaseAfter))
            {
                waitFrame();
                themeVolume(rdram, g_lastCall);
                uint32_t args[4] = {g_slideArgs[0], g_slideArgs[1], artwork(rdram, g_slide), g_slideArgs[3]};
                callLoadingScreen(ctx, args, g_slidePc);
                return;
            }
            more = more && ps2AddHeldPicture(kHoldWaitMs);
            if (more && g_slide + 1 < g_at + kSlides)
            {
                drawSlide(rdram, ctx, g_slide + 1);
                return;
            }
            const auto left = g_artSince + kArtEvery - ps2x::hostNow();
            ps2TurnHeldPictures(std::max(0, static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(left).count())),
                                static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(kArtEvery).count()));
            std::fprintf(stderr, "[loading] %zu artworks in turn while the save loads\n", g_slide - g_at + (more ? 1 : 0));
            g_sliding = false;
            callLoadingScreen(ctx, g_slideArgs, g_slideRa); // "Starting Game" itself
        }

        PS2_GUEST_CC void loadingScreen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            uint32_t off;
            std::memcpy(&off, rdram + kLoadingOff, 4);
            if (off == 0 && !g_holding && !g_sliding)
            {
                static const bool turns = [] { const char *e = std::getenv("VCS_LOADING_ARTWORKS"); return !(e && e[0] == '0'); }();
                if (!g_sawLoading) // a new load
                {
                    g_sawLoading = true;
                    g_show.clear();
                    g_at = 0;
                    g_started = false;
                }
                for (int i = 0; i < 4; ++i)
                    g_args[i] = GPR_U32(ctx, 4 + i);
                const uint32_t splash = g_args[2] & 0x01FFFFFFu;
                const bool named = splash != 0 && splash < 0x01FFFFF0u && std::memcmp(rdram + splash, "loadsc", 6) == 0;
                if (named)
                {
                    char name[16] = {};
                    std::memcpy(name, rdram + splash, sizeof(name) - 1);
                    if (std::find(g_show.begin(), g_show.end(), name) == g_show.end())
                    {
                        g_show.emplace_back(name);
                        std::fprintf(stderr, "[loading] the game names %s\n", name);
                        if (!turns)
                        {
                            g_at = g_show.size() - 1;
                            g_artSince = ps2x::hostNow();
                        }
                    }
                }
                if (const auto now = ps2x::hostNow(); turns && !g_show.empty() && !g_pictureHeld)
                {
                    if (!g_started)
                        g_args[2] = turnTo(rdram, 0, now);
                    else if (g_at + 1 < g_show.size() && now - g_artSince >= kArtEvery)
                        g_args[2] = turnTo(rdram, g_at + 1, now);
                    else if (named)
                        g_args[2] = artwork(rdram, g_at);
                    SET_GPR_U32(ctx, 6, g_args[2]);
                }
                // the load's end: its screen held while the card's messages and the save's load go on behind it
                if (GPR_U32(ctx, 31) == kStartingGame && !g_pictureHeld && g_seconds.load(std::memory_order_relaxed) > 0)
                {
                    if (ps2HoldPicture(kHoldWaitMs, kHoldMaxMs))
                    {
                        g_pictureHeld = true;
                        g_heldAt = ps2x::hostNow();
                        g_pictures.fetch_add(1, std::memory_order_relaxed);
                        std::fprintf(stderr, "[loading] the loading screen held on screen (%s) until the game has loaded\n",
                                     g_at < g_show.size() ? g_show[g_at].c_str() : "no artwork yet");
                        if (!g_music)
                        {
                            g_ending = false;
                            g_start = g_heldAt;
                            startTheme();
                        }
                        if (turns && g_slidePc && g_at < g_show.size())
                        {
                            g_rand ^= static_cast<uint32_t>(g_heldAt.time_since_epoch().count());
                            g_sliding = true;
                            g_slideRa = GPR_U32(ctx, 31);
                            for (int i = 0; i < 4; ++i)
                                g_slideArgs[i] = g_args[i];
                            drawSlide(rdram, ctx, g_at + 1);
                        }
                    }
                    else
                        std::fprintf(stderr, "[loading] the loading screen could not be held on screen\n");
                }
            }
            g_origLoading(rdram, ctx, runtime);
        }

        PS2_GUEST_CC void frameEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (GPR_U32(ctx, 4) == 0) // a LoadingScreen frame is done
            {
                g_heldFrames += g_holding;
                g_slideFrames += g_sliding;
            }
            // the game's first frame, ready: shown when the last artwork has had its time (a key: at once)
            if (g_firstFrame && GPR_U32(ctx, 4) == 1)
            {
                g_firstFrame = false;
                while (ps2x::hostNow() < g_until && !skipPressed() && !runtime->isStopRequested())
                    platform::delayPrecise(5'000'000);
            }
            g_origFrameEnd(rdram, ctx, runtime);
        }

        PS2_GUEST_CC void frame(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_sawLoading)
            {
                const int setting = g_seconds.load(std::memory_order_relaxed);
                const auto now = ps2x::hostNow();
                if (!g_holding && setting > 0)
                {
                    g_holding = true;
                    g_ending = g_endByKey = false;
                    g_holdAt = now;
                    g_heldFrames = 0;
                    // on with the artwork the window shows: the load's, or the one whose turn it is of those held
                    int shownMs = -1;
                    const int turn = g_pictureHeld ? ps2StayOnHeldPicture(shownMs) : 0;
                    if (!g_started || shownMs >= 0)
                        g_args[2] = turnTo(rdram, g_at + static_cast<size_t>(turn), now - std::chrono::milliseconds(std::max(shownMs, 0)));
                    else
                        g_args[2] = artwork(rdram, g_at);
                    g_nextArt = g_artSince + kArtEvery;
                    g_until = g_nextArt; // the chosen time, and on to the end of the artwork then shown
                    while (g_until < now + std::chrono::seconds(setting))
                        g_until += kArtEvery;
                    g_rand ^= static_cast<uint32_t>(now.time_since_epoch().count());
                    g_skipArmed = !skipPressed(); // a key still held from before (the menu's Enter) does not end it
                    g_holds.fetch_add(1, std::memory_order_relaxed);
                    std::fprintf(stderr, "[loading] the loading screen held %d s more (Enter / Space / Escape / Cross / Start end it)\n",
                                 setting);
                    if (!g_music)
                    {
                        g_start = now;
                        startTheme();
                    }
                }
                if (g_holding)
                {
                    // the copy goes once the hold's own frames are on screen: its first loads the artwork again, and a
                    // frame ended reaches the screen at the next VBlank
                    if (g_pictureHeld && g_heldFrames >= 2 && now - g_holdAt >= kReleaseAfter)
                        releasePicture("the hold's frames are on screen");
                    else if (g_pictureHeld && now - g_holdAt >= std::chrono::seconds(3))
                        releasePicture("no frame of the hold's after 3 s");
                    // the end: the time (its fade-out within it), a key (a short fade-out), the setting turned off or
                    // the runtime stopping (at once)
                    const bool pressed = skipPressed();
                    const bool skip = g_skipArmed && pressed;
                    g_skipArmed = g_skipArmed || !pressed;
                    const bool quit = runtime->isStopRequested() || g_seconds.load(std::memory_order_relaxed) <= 0;
                    if (!g_ending && (skip || quit || now >= g_until - kFirstFrame - (g_music ? kFadeOutTime : std::chrono::milliseconds(0))))
                    {
                        g_ending = true;
                        g_endByKey = skip;
                        g_fadeFrom = now;
                        g_fadeLen = !g_music || quit ? std::chrono::nanoseconds(0)
                                    : skip           ? std::chrono::nanoseconds(kFadeOutKey)
                                                     : std::chrono::nanoseconds(kFadeOutTime);
                        if (skip)
                            g_skips.fetch_add(1, std::memory_order_relaxed);
                    }
                    // (the copy held, the hold's own frames not yet shown: on until they are, even past the end)
                    if (!quit && (!g_ending || now < g_fadeFrom + g_fadeLen || g_pictureHeld))
                    {
                        waitFrame();
                        themeVolume(rdram, g_lastCall);
                        if (!g_endByKey && g_lastCall >= g_nextArt && g_nextArt < g_until)
                        {
                            g_args[2] = turnTo(rdram, g_at + 1, g_lastCall);
                            g_nextArt += kArtEvery;
                        }
                        callLoadingScreen(ctx, g_args, GPR_U32(ctx, 31)); // back to the main loop, which calls us again
                        return;
                    }
                    releasePicture("the hold is over");
                    if (g_music)
                    {
                        // closed before the game's first frame, so the game's own music opens its stream as it would
                        const int state = hostmusic::stop();
                        g_music = false;
                        if (state != 0)
                            std::fprintf(stderr, "[loading] the theme's stream not closed (state 0x%x)\n", state);
                    }
                    g_lastHeldMs.store(static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now - g_holdAt).count()),
                                       std::memory_order_relaxed);
                    g_firstFrame = !quit && !g_endByKey;
                    std::fprintf(stderr, "[loading] hold over (%s)\n", g_endByKey ? "a key" : quit ? "stopped" : "time");
                }
                g_holding = false;
                g_sawLoading = false;
            }
            if (g_pictureHeld) // turned off while the game loaded: its own frames from here
                releasePicture("the setting is off");
            if (g_music && !g_holding)
            {
                hostmusic::stop();
                g_music = false;
            }
            g_origFrame(rdram, ctx, runtime);
        }
    }

    void registerSettings()
    {
        settings::Spec s;
        s.key = "game.loading_hold";
        s.page = "Game";
        s.section = "Start-up";
        s.label = "Loading screen: extra seconds";
        s.help = "Keeps the start-up loading screen up longer once the game has loaded, a new artwork every 3 s and the "
                 "game's theme playing; the memory card's messages stay behind it. "
                 "Enter, Space, Escape, or Cross / Start on a gamepad ends it. Off is the original game. (After IV Longer "
                 "Loading Screen for GTA IV.)";
        s.type = settings::Type::Choice;
        s.choices = {{"Off", 0}, {"3 s", 3}, {"5 s", 5}, {"10 s", 10}, {"15 s", 15}, {"30 s", 30}, {"60 s", 60}};
        s.defaultValue = 0;
        s.env = "VCS_LOADING_HOLD";
        s.onChange = [](int v) { g_seconds.store(v < 0 ? 0 : v, std::memory_order_relaxed); };
        settings::add(s);
    }

    void install(PS2Runtime &runtime)
    {
        if ((g_origLoading = runtime.lookupFunction(kLoadingScreen)) && (g_origFrame = runtime.lookupFunction(kFrame)) &&
            (g_origFrameEnd = runtime.lookupFunction(kFrameEnd)))
        {
            runtime.replaceFunction(kLoadingScreen, &loadingScreen);
            runtime.replaceFunction(kFrame, &frame);
            runtime.replaceFunction(kFrameEnd, &frameEnd);
            if (!(g_slidePc = memory::freeGuestAddress(runtime)) || !runtime.registerFunction(g_slidePc, &slideDrawn))
            {
                g_slidePc = 0;
                std::fprintf(stderr, "[loading] no free guest address: one artwork while the save loads\n");
            }
        }
        else
            std::fprintf(stderr, "[loading] LoadingScreen, the frame function or its end not found: no loading screen hold\n");
        // loadinghold -> ok seconds=<setting> holding=<0|1> holds=<so far> skips=<by a key> last_ms=<the last hold's length> artworks=<changed> themes=<played> pictures=<held> held=<0|1>
        ps2control::addCommand("loadinghold", [](const std::string &, ps2control::Reply reply) {
            char text[200];
            std::snprintf(text, sizeof(text), "ok seconds=%d holding=%d holds=%llu skips=%llu last_ms=%d artworks=%llu themes=%llu pictures=%llu held=%d",
                          g_seconds.load(), g_holding ? 1 : 0, (unsigned long long)g_holds.load(), (unsigned long long)g_skips.load(),
                          g_lastHeldMs.load(), (unsigned long long)g_artworks.load(), (unsigned long long)g_themes.load(),
                          (unsigned long long)g_pictures.load(), ps2PictureHeld() ? 1 : 0);
            reply(text);
        });
    }
}
