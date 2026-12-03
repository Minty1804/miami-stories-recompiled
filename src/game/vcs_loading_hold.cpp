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
// The hold: from that first frame on, for the chosen seconds, FUN_0021E950 is replaced by LoadingScreen with the last
// drawn call's arguments, as a guest tail call (DECISIONS.md, hooks) returning to the main loop, which calls
// FUN_0021E950 again: the last loading screen stays up - its splash, texts and full bar - and the game does not run
// (no time passes in it). The host waits out the rest of a 60th of a second between calls (LoadingScreen draws only
// when its frame's time has come). A key pressed after the hold began - Enter, Space, Escape, or Cross / Start on a
// gamepad - ends it, as the IV mod's SkipKey. 0 seconds: the game's own way (the default).
#include "game/vcs_loading_hold.h"

#include "platform/platform.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_control.h"
#include "runtime/ps2_host_std.h"
#include "settings/settings.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

namespace vcs::loadinghold
{
    namespace
    {
        constexpr uint32_t kLoadingScreen = 0x0021E170u; // LoadingScreen(a0, a1, a2, a3)
        constexpr uint32_t kFrame = 0x0021E950u;         // the per-frame function (the main loop's)
        constexpr uint32_t kLoadingOff = 0x0051E4B0u;    // nonzero: LoadingScreen returns at once (in play)

        std::atomic<int> g_seconds{0};
        PS2Runtime::RecompiledFunction g_origLoading = nullptr, g_origFrame = nullptr;
        // game thread
        bool g_sawLoading = false; // a LoadingScreen that would draw since the last game frame
        uint32_t g_args[4] = {};
        bool g_holding = false, g_skipArmed = false;
        std::chrono::steady_clock::time_point g_until, g_lastCall;
        std::atomic<uint64_t> g_holds{0}, g_skips{0};
        std::atomic<int> g_lastHeldMs{0};

        bool skipPressed()
        {
            using namespace platform;
            return keyDown(KEY_ENTER) || keyDown(KEY_SPACE) || keyDown(KEY_ESCAPE) || gamepadButton(GAMEPAD_SOUTH) ||
                   gamepadButton(GAMEPAD_START);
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
            }
            g_origLoading(rdram, ctx, runtime);
        }

        PS2_GUEST_CC void frame(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_sawLoading)
            {
                const int seconds = g_seconds.load(std::memory_order_relaxed);
                const auto now = ps2x::hostNow();
                if (!g_holding && seconds > 0)
                {
                    g_holding = true;
                    g_until = now + std::chrono::seconds(seconds);
                    g_skipArmed = !skipPressed(); // a key still held from before (the menu's Enter) does not end it
                    g_holds.fetch_add(1, std::memory_order_relaxed);
                    std::fprintf(stderr, "[loading] the loading screen held %d s (Enter / Space / Escape / Cross / Start end it)\n",
                                 seconds);
                }
                if (g_holding)
                {
                    const bool pressed = skipPressed();
                    const bool skip = g_skipArmed && pressed;
                    g_skipArmed = g_skipArmed || !pressed;
                    if (now < g_until && !skip && !runtime->isStopRequested() && g_seconds.load(std::memory_order_relaxed) > 0)
                    {
                        // a 60th of a second between loading frames (LoadingScreen draws only when its time has come)
                        const auto next = g_lastCall + std::chrono::microseconds(16667);
                        if (now < next)
                            platform::delayPrecise(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(next - now).count()));
                        g_lastCall = ps2x::hostNow();
                        for (int i = 0; i < 4; ++i)
                            SET_GPR_U32(ctx, 4 + i, g_args[i]);
                        ctx->pc = kLoadingScreen; // a guest tail call: back to the main loop, which calls us again
                        return;
                    }
                    if (skip)
                        g_skips.fetch_add(1, std::memory_order_relaxed);
                    g_lastHeldMs.store(static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                            now - (g_until - std::chrono::seconds(seconds > 0 ? seconds : 0)))
                                                            .count()),
                                       std::memory_order_relaxed);
                    std::fprintf(stderr, "[loading] hold over (%s)\n", skip ? "a key" : "time");
                }
                g_holding = false;
                g_sawLoading = false;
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
        s.help = "Keeps the loading screen up longer when a game has loaded, to look at its picture. Enter, Space, Escape, "
                 "or Cross / Start on a gamepad ends it. Off is the original game. (After IV Longer Loading Screen for "
                 "GTA IV.)";
        s.type = settings::Type::Choice;
        s.choices = {{"Off", 0}, {"3 s", 3}, {"5 s", 5}, {"10 s", 10}, {"15 s", 15}, {"30 s", 30}, {"60 s", 60}};
        s.defaultValue = 0;
        s.env = "VCS_LOADING_HOLD";
        s.onChange = [](int v) { g_seconds.store(v < 0 ? 0 : v, std::memory_order_relaxed); };
        settings::add(s);
    }

    void install(PS2Runtime &runtime)
    {
        if ((g_origLoading = runtime.lookupFunction(kLoadingScreen)) && (g_origFrame = runtime.lookupFunction(kFrame)))
        {
            runtime.replaceFunction(kLoadingScreen, &loadingScreen);
            runtime.replaceFunction(kFrame, &frame);
        }
        else
            std::fprintf(stderr, "[loading] LoadingScreen or the frame function not found: no loading screen hold\n");
        // loadinghold -> ok seconds=<setting> holding=<0|1> holds=<so far> skips=<by a key> last_ms=<the last hold's length>
        ps2control::addCommand("loadinghold", [](const std::string &, ps2control::Reply reply) {
            char text[160];
            std::snprintf(text, sizeof(text), "ok seconds=%d holding=%d holds=%llu skips=%llu last_ms=%d", g_seconds.load(),
                          g_holding ? 1 : 0, (unsigned long long)g_holds.load(), (unsigned long long)g_skips.load(),
                          g_lastHeldMs.load());
            reply(text);
        });
    }
}
