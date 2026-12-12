// [Minty1804 fork] Cables, stays and railings that stay whole at a distance (docs/game-internals.md 6ac).
#pragma once

#include <cstdint>

namespace vcs::thin_wires
{
    // A world packet's vertices (GSNativeDraw::VcsWorld: 32 bytes, the last 4 free; a strip of drawCount): the ones of
    // thin strips and tubes get their place across the wire in those last bytes, the others 0. gs_draw.hlsl vs_world
    // keeps such a wire at least a pixel wide. metresPerUnit: the packet's scale.
    void mark(uint8_t *vertices, uint32_t count, uint32_t drawCount, uint64_t key, float metresPerUnit);
}
