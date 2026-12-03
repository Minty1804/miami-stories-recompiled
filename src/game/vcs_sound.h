// VCS sound without the IOP (docs/NATIVE_PORT_ROADMAP.md milestone 6 step 2; docs/game-internals.md 9).
#pragma once

#include <cstdint>

class PS2Runtime;

namespace vcs
{
    // Serves CDSTREAM.IRX's two sound RPC servers on the host - 0x65686579 (sound effects: banks, the per-frame voice
    // block) and 0x65686578 (streamed music / radio / cutscene audio) - through a native libsd and its own SPU2 core,
    // and makes that SPU2 the audio output. False with VCS_NATIVE_SOUND=0, which keeps the emulated IOP's (the
    // reference).
    bool installSoundHooks(PS2Runtime &runtime);

    // [Minty1804 fork] One of the game's music files played by the host while the game runs no music of its own (the
    // longer loading screen, game/vcs_loading_hold.h), on the stream the game's music uses. Native sound only (none
    // with VCS_NATIVE_SOUND=0).
    namespace hostmusic
    {
        // The stream index of AUDIO\MUSIC\<name> (e.g. "THEME.VB"), -1 if none (or no native sound).
        int find(const char *name);
        // Opens and starts it at volume 0; false while a stream of the game's is open.
        bool play(int file);
        // Left << 16 | right, SPU2 voice volumes (0..0x3FFF), as the game's 0x00C00.
        void volume(uint32_t leftRight);
        // Stops it at once and gives the game its volume back; returns the stream's state (0: closed).
        int stop();
    }
}
