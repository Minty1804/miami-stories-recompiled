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
// Every artwork stays at least 3 s (2026-12-12, the player's wish): a start-up names three within the ~0.7 s its load
// takes here (the disc took many times that on the PS2), so they only flashed past. One named before the shown one has
// had its 3 s is not shown: the shown one goes on. Nothing waits for it, so the load takes as long as before, and the
// artworks then change in the hold. VCS_LOADING_ARTWORKS=0: the game's own.
//
// The hold: at "Starting Game" the window keeps the loading screen on it (ps2HoldPicture: the runtime shows a copy of
// the picture on screen while the game goes on behind it - the card's messages and the save's load stay unseen) and the
// theme starts. From the game's first frame on, for the chosen seconds, FUN_0021E950 is replaced by LoadingScreen with
// the last artwork named (not the slot's postcard), as a guest tail call (DECISIONS.md, hooks) returning to the main
// loop, which calls FUN_0021E950 again: the same loading screen as the one held goes on, its picture replacing the copy
// once two of its frames have ended (FUN_0021DAD8(0)), and the game does not run (no time passes in it). Every 5 s
// counted from the start of the held screen its artwork changes to the one the game would show at the next load (the
// name as FUN_0021DEB0 makes it, passed as the splash argument: LoadingScreen loads it itself). The host waits out the
// rest of a 60th of a second between calls (LoadingScreen draws only when its frame's time has come). A key pressed
// after the hold began - Enter, Space, Escape, or Cross / Start on a gamepad - ends it, as the IV mod's SkipKey. 0
// seconds: the game's own way (the default; nothing held). Load Game from the menu draws no LoadingScreen (*0x51E4B0
// set, "Loading..." over black): nothing changes there. The game plays no music on its loading screens: the hold plays
// its theme (THEME.VB) on the game's music stream through the native driver, faded in and out, closed before the
// game's first frame.
#include "game/vcs_loading_hold.h"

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
        constexpr auto kArtEvery = std::chrono::seconds(5);         // a new artwork every 5 s of a held screen
        constexpr auto kArtLeast = std::chrono::seconds(3);         // the least any artwork is shown
        constexpr int kHoldWaitMs = 250;                            // for the main loop to take the picture
        constexpr int kHoldMaxMs = 60000; // the runtime lets it go by itself after a minute (a card prompt behind it)
        constexpr auto kReleaseAfter = std::chrono::milliseconds(100); // the hold's own frames shown before the copy goes

        std::atomic<int> g_seconds{0};
        PS2Runtime::RecompiledFunction g_origLoading = nullptr, g_origFrame = nullptr, g_origFrameEnd = nullptr;
        // game thread
        bool g_sawLoading = false; // a LoadingScreen that would draw since the last game frame
        uint32_t g_args[4] = {};
        char g_lastArt[16] = {};   // the last artwork LoadingScreen was given ("loadsc<n>"), the one on screen
        bool g_holding = false, g_skipArmed = false;
        bool g_pictureHeld = false; // the window shows the held copy (ps2HoldPicture)
        int g_heldFrames = 0;       // the hold's LoadingScreen frames ended
        std::chrono::steady_clock::time_point g_until, g_lastCall, g_nextArt, g_heldAt, g_holdAt;
        std::chrono::steady_clock::time_point g_artSince; // when g_lastArt came on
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
        // there); returns the name's address for LoadingScreen's third argument.
        uint32_t nextArtwork(uint8_t *rdram)
        {
            int32_t slot;
            std::memcpy(&slot, rdram + kArtSlot, 4);
            if (slot < 0 || slot >= kArtSlots)
                slot = static_cast<int32_t>(nextRand() % kArtSlots);
            const int number = rdram[kArtTable + slot * 2 + (nextRand() & 1)];
            slot = slot + 1 == kArtSlots ? 0 : slot + 1;
            std::memcpy(rdram + kArtSlot, &slot, 4);
            char name[16];
            const int n = std::snprintf(name, sizeof(name), "loadsc%d", number);
            std::memcpy(rdram + kArtName, name, static_cast<size_t>(n) + 1);
            std::memcpy(g_lastArt, name, static_cast<size_t>(n) + 1);
            g_artSince = ps2x::hostNow();
            g_artworks.fetch_add(1, std::memory_order_relaxed);
            std::fprintf(stderr, "[loading] artwork %s\n", name);
            return kArtName;
        }

        // The artwork on screen again, for the hold's first frame: LoadingScreen with no name draws whatever the splash
        // slot holds, which after the card's screens is their postcard.
        uint32_t shownArtwork(uint8_t *rdram)
        {
            if (!g_lastArt[0])
                return nextArtwork(rdram);
            std::memcpy(rdram + kArtName, g_lastArt, std::strlen(g_lastArt) + 1);
            return kArtName;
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

        PS2_GUEST_CC void loadingScreen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            uint32_t off;
            std::memcpy(&off, rdram + kLoadingOff, 4);
            if (off == 0 && !g_holding)
            {
                g_sawLoading = true;
                for (int i = 0; i < 4; ++i)
                    g_args[i] = GPR_U32(ctx, 4 + i);
                const uint32_t splash = g_args[2] & 0x01FFFFFFu;
                if (splash != 0 && splash < 0x01FFFFF0u && std::memcmp(rdram + splash, "loadsc", 6) == 0)
                {
                    static const bool least = [] { const char *e = std::getenv("VCS_LOADING_ARTWORKS"); return !(e && e[0] == '0'); }();
                    char named[sizeof(g_lastArt)] = {};
                    std::memcpy(named, rdram + splash, sizeof(named) - 1);
                    const auto now = ps2x::hostNow();
                    if (std::strcmp(named, g_lastArt) != 0)
                    {
                        const bool keep = least && g_lastArt[0] && now - g_artSince < kArtLeast;
                        std::fprintf(stderr, "[loading] the game names %s%s%s\n", named, keep ? ", kept: " : "", keep ? g_lastArt : "");
                        if (keep)
                        {
                            g_args[2] = shownArtwork(rdram);
                            SET_GPR_U32(ctx, 6, g_args[2]);
                        }
                        else
                        {
                            std::memcpy(g_lastArt, named, sizeof(g_lastArt));
                            g_artSince = now;
                        }
                    }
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
                                     g_lastArt[0] ? g_lastArt : "no artwork yet");
                        if (!g_music)
                        {
                            g_ending = false;
                            g_start = g_heldAt;
                            startTheme();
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
            if (g_holding && GPR_U32(ctx, 4) == 0)
                ++g_heldFrames; // one of the hold's LoadingScreen frames is done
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
                    g_until = now + std::chrono::seconds(setting);
                    // the artworks go round from the held screen's start (the card's screens and the save's load behind
                    // it count), the one already shown not before its time
                    g_nextArt = std::max((g_pictureHeld ? g_heldAt : now) + kArtEvery, g_artSince + kArtLeast);
                    g_args[2] = shownArtwork(rdram);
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
                    if (!g_ending && (skip || quit || now >= g_until - (g_music ? kFadeOutTime : std::chrono::milliseconds(0))))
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
                        // a 60th of a second between loading frames (LoadingScreen draws only when its time has come)
                        const auto next = g_lastCall + std::chrono::microseconds(16667);
                        if (now < next)
                            platform::delayPrecise(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(next - now).count()));
                        g_lastCall = ps2x::hostNow();
                        themeVolume(rdram, g_lastCall);
                        // the artworks go round as from load to load (the time left long enough to see the next one)
                        if (!g_ending && g_lastCall >= g_nextArt && g_until - g_lastCall >= kArtLeast)
                        {
                            g_args[2] = nextArtwork(rdram);
                            g_nextArt = g_lastCall + kArtEvery;
                        }
                        for (int i = 0; i < 4; ++i)
                            SET_GPR_U32(ctx, 4 + i, g_args[i]);
                        ctx->pc = kLoadingScreen; // a guest tail call: back to the main loop, which calls us again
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
        s.help = "Keeps the start-up loading screen up longer once the game has loaded, its artworks changing every 5 s and the "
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
