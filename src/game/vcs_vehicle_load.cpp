// See vcs_vehicle_load.h.
//
// FUN_002B8ED0(a0 body A's matrix, a1 its collision model, a2 body B's matrix, a3 its collision model, t0 / t1 / t2 the
// points found), the matrix being the entity itself. Only B's triangles are used (A's spheres against them), and a ped
// looks for what it touches as A.
//
// A collision model (read from its copy routine FUN_00288540): +0x00 the bounding sphere, +0x10 / +0x20 the box, u16
// +0x30 (with +0x40), u16 +0x32 triangles, u8 +0x34 spheres (+0x38), +0x35 lines (+0x3C), +0x36 boxes (+0x44), +0x48
// vertices (3 x s16, 1/128 m), +0x4C triangles (three byte offsets into the vertices, 6 each, and a u16 surface).
#include "game/vcs_vehicle_load.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vcs
{
    namespace
    {
        constexpr uint32_t kCollideBodies = 0x002B8ED0u;
        constexpr uint32_t kModelInfos = 0x00486518u, kModelColModel = 0x14u;
        constexpr uint32_t kEntityType = 0x48u, kTypeMask = 0xEu, kTypePed = 6u, kModelIndex = 0x56u;
        constexpr uint32_t kVehicleExtras = 0x22Cu; // s8 x 2: the optional parts the vehicle was made with, -1 none
        constexpr uint32_t kFlatbed = 220u;
        constexpr uint32_t kTriangles = 0x32u, kVertexData = 0x48u, kTriangleData = 0x4Cu;

        // our collision model in the EE kernel's area, unused here (vcs_aim.cpp has 0x60000 - 0x601FF)
        constexpr uint32_t kCol = 0x00060200u, kVertices = 0x00060260u, kTris = 0x00060400u;
        constexpr uint32_t kMaxTriangles = 64u, kMaxVertices = 64u;

        // the load, measured on extra1: the side boards, the planks, the planks on top (metres, the vehicle's space)
        struct Block
        {
            float x, back, front, bottom, top;
        };
        constexpr Block kLoad[] = {
            {1.48f, -4.70f, 0.45f, 0.09f, 0.92f},
            {1.30f, -4.45f, 0.41f, 0.92f, 1.22f},
            {0.65f, -4.20f, 0.41f, 1.22f, 1.80f},
        };
        constexpr uint32_t kBlocks = sizeof kLoad / sizeof *kLoad;

        PS2Runtime::RecompiledFunction g_orig = nullptr;
        uint32_t g_builtFrom[2] = {}; // the game's vertices and triangles ours were made from
        bool g_bad = false;

        template <typename T> T rd(const uint8_t *ram, uint32_t at)
        {
            T v;
            std::memcpy(&v, ram + (at & PS2_RAM_MASK), sizeof v);
            return v;
        }
        template <typename T> void wr(uint8_t *ram, uint32_t at, T v) { std::memcpy(ram + (at & PS2_RAM_MASK), &v, sizeof v); }

        bool build(uint8_t *ram, uint32_t col)
        {
            const uint32_t verts = rd<uint32_t>(ram, col + kVertexData), tris = rd<uint32_t>(ram, col + kTriangleData);
            const uint32_t n = rd<uint16_t>(ram, col + kTriangles);
            if (verts == g_builtFrom[0] && tris == g_builtFrom[1])
                return !g_bad;
            g_builtFrom[0] = verts;
            g_builtFrom[1] = tris;
            g_bad = true;
            uint32_t count = 0; // the vertices in use
            for (uint32_t i = 0; i < n; ++i)
                for (uint32_t k = 0; k < 3; ++k)
                    count = std::max(count, rd<uint16_t>(ram, tris + i * 8u + k * 2u) / 6u + 1u);
            if (!verts || !tris || !n || n + kBlocks * 10u > kMaxTriangles || count + kBlocks * 8u > kMaxVertices)
            {
                std::fprintf(stderr, "[vehicle-load] the Flatbed's collision is not the game's (%u triangles): left alone\n", n);
                return false;
            }
            std::memcpy(ram + kCol, ram + (col & PS2_RAM_MASK), 0x60u);
            std::memcpy(ram + kVertices, ram + (verts & PS2_RAM_MASK), count * 6u);
            std::memcpy(ram + kTris, ram + (tris & PS2_RAM_MASK), n * 8u);
            const uint16_t surface = rd<uint16_t>(ram, tris + (n - 1u) * 8u + 6u); // the bed's
            uint32_t v = count, t = n;
            float top = 0.0f;
            for (const Block &b : kLoad)
            {
                // 0-3 below, 4-7 above: back left, back right, front right, front left
                for (int i = 0; i < 8; ++i)
                {
                    const float p[3] = {(i & 3) == 0 || (i & 3) == 3 ? -b.x : b.x, (i & 3) < 2 ? b.back : b.front, i < 4 ? b.bottom : b.top};
                    for (int c = 0; c < 3; ++c)
                        wr<int16_t>(ram, kVertices + (v + i) * 6u + c * 2u, static_cast<int16_t>(std::lround(p[c] * 128.0f)));
                }
                constexpr uint8_t kFaces[5][4] = {{0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}, {4, 5, 6, 7}}; // outwards
                for (const auto &f : kFaces)
                    for (int half = 0; half < 2; ++half, ++t)
                    {
                        const uint8_t corner[3] = {f[0], f[1 + half], f[2 + half]};
                        for (int c = 0; c < 3; ++c)
                            wr<uint16_t>(ram, kTris + t * 8u + c * 2u, static_cast<uint16_t>((v + corner[c]) * 6u));
                        wr<uint16_t>(ram, kTris + t * 8u + 6u, surface);
                    }
                v += 8;
                top = std::max(top, b.top);
            }
            wr<uint16_t>(ram, kCol + kTriangles, static_cast<uint16_t>(t));
            wr<uint32_t>(ram, kCol + kVertexData, kVertices);
            wr<uint32_t>(ram, kCol + kTriangleData, kTris);
            wr<float>(ram, kCol + 0x28u, std::max(rd<float>(ram, col + 0x28u), top)); // the box's top
            g_bad = false;
            return true;
        }

        PS2_GUEST_CC void collideBodies(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t a = GPR_U32(ctx, 4), b = GPR_U32(ctx, 6), col = GPR_U32(ctx, 7);
            if (rd<uint16_t>(rdram, b + kModelIndex) == kFlatbed && (rd<uint32_t>(rdram, a + kEntityType) & kTypeMask) == kTypePed &&
                rd<int8_t>(rdram, b + kVehicleExtras) == 0)
            {
                const uint32_t info = rd<uint32_t>(rdram, rd<uint32_t>(rdram, kModelInfos) + kFlatbed * 4u);
                if (info && col && rd<uint32_t>(rdram, info + kModelColModel) == col && build(rdram, col))
                    SET_GPR_U32(ctx, 7, kCol);
            }
            g_orig(rdram, ctx, runtime);
        }
    }

    void installVehicleLoadHooks(PS2Runtime &runtime)
    {
        if (const char *e = std::getenv("VCS_FLATBED_LOAD"); e && e[0] == '0')
            return;
        if ((g_orig = runtime.lookupFunction(kCollideBodies)))
            runtime.replaceFunction(kCollideBodies, &collideBodies);
        else
            std::fprintf(stderr, "[vehicle-load] 0x%x not found: the Flatbed's load stays hollow\n", kCollideBodies);
    }
}
