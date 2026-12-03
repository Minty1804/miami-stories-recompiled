// [Minty1804 fork] A longer loading screen (Game > Start-up > Loading screen: extra seconds; docs/game-internals.md
// "Frames outside gameplay"). After the idea of the IV Longer Loading Screen mod for GTA IV (nexusmods.com/gta4/mods/1394;
// no code taken - an ASI that holds CLoadingScreen::Hide for AddSeconds, SkipKey ends it): when a load ends,
// the loading screen stays up a chosen number of seconds more; Enter, Space, Escape, or Cross / Start on a gamepad end it.
#pragma once

class PS2Runtime;

namespace vcs::loadinghold
{
    // Game > Start-up: Loading screen: extra seconds.
    void registerSettings();
    // At start-up (applyVcs, after installHudHooks: the hook on LoadingScreen chains onto the HUD's).
    void install(PS2Runtime &runtime);
}
