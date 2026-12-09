// Graphics > Texture packs: high-resolution replacement textures in PCSX2's format, and dumping the game's textures for
// making them (docs/game-internals.md 7b, docs/DECISIONS.md 2026-11-18).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class PS2Runtime;
struct GSHwTextureInfo;

namespace vcs::texpack
{
    // [Minty1804 fork] A folder of PCSX2-named images (anywhere under it), from the mod loader (src/mods/modloader.h):
    // `priority` 1-100 (Mod Loader's; the game folder's own pack is 50), the higher wins a texture two sources have.
    struct Source
    {
        std::filesystem::path dir;
        int priority = 50;
        std::string name;
        bool mod = true; // its dumps/ folders are skipped
    };
    // Main thread: the mods' sources from now on (the game folder's pack stays, when Texture packs is on); the renderer
    // makes every texture again at its next frame. Before install(): kept for it.
    void setModSources(std::vector<Source> sources);
    // Whether Graphics > Texture packs is on (the mods' textures follow it too).
    bool enabled();
    // Graphics > Texture packs: Texture packs (on / off); Advanced > Diagnostics: Dump textures.
    void registerSettings();
    // The pack folder (<game folder>/textures/SLUS-21590/replacements, as PCSX2 lays it out; VCS_TEXTURE_DIR=<dir> for
    // the folder holding replacements/ and dumps/) indexed and handed to the renderer; the `texpack` command.
    void install(PS2Runtime &runtime, const std::filesystem::path &gameFolder);
    // [Minty1804 fork] The pack's image for a texture given as PCSX2 hashes it (info's psm / tw / th / data / clut; the
    // weapon / radio wheel's icons, which the game never draws as they are): its top level as RGBA8, alpha on the GS's
    // scale (0x80 opaque), read and decoded here - any thread, no cache. False: none, or Texture packs is off.
    bool replacementRgba(const GSHwTextureInfo &info, uint32_t &width, uint32_t &height, std::vector<uint32_t> &rgba);
}
