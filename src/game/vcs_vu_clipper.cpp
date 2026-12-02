// VCS world pipeline, clipper path (VU1 program 0x0030: clip test 0x0c38, fog 0x11f8, 0x13d8, prelit colour 0x2700,
// kick 0x15b0 -> 0x1638 per-triangle clipper with 0x1b10 / 0x1f68 and the emitters 0x23c0 / 0x2520 / 0x2608),
// reproduced from the disassembly (build/analysis/vu1_code_full.txt; docs/game-internals.md 6h). Checked against the
// VU1's XGKICKs with PS2X_HLE_VERIFY=1.
#include "vcs_vu_clipper.h"
#include "vcs_vu_math.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace vcsclip
{
    namespace
    {
        using namespace vcsvu;

        std::atomic<bool> g_roundFar{false};

        // a vertex in the clipper's buffers (66+1 / 111+1, four qwords): ST + clip w, colour (float), clip position +
        // fog, clip flags (plain in bits 0-5, guard band in 6-11)
        struct ClipVertex
        {
            Vec4 st, col, pos;
            uint32_t flags;
        };

        uint32_t flagsOf(const Vec4 &pos, const Vec4 &guard, float w)
        {
            Vec4 g;
            for (int k = 0; k < 4; ++k)
                g.v[k] = pos.v[k] * guard.v[k];
            return (clipFlags(g, w) << 6) | clipFlags(pos, w);
        }

        Vec4 lerp(const Vec4 &a, float fa, const Vec4 &b, float fb) // ACC = a * fa; ACC + b * fb
        {
            Vec4 r;
            for (int k = 0; k < 4; ++k)
            {
                const float acc = a.v[k] * fa;
                r.v[k] = acc + b.v[k] * fb;
            }
            return r;
        }

        // 0x1b10 / 0x1f68: Sutherland-Hodgman against one plane (a x + b y + c w + d, outside = the plane's flag bit),
        // in[0..n] with in[n] = in[0]. Returns the output count; andFlags / orFlags over the output vertices.
        uint32_t clipPlane(const ClipVertex *in, uint32_t n, ClipVertex *out, const Vec4 &plane, uint32_t bit, const Vec4 &guard,
                           uint32_t &andFlags, uint32_t &orFlags, bool clampQ = false)
        {
            const auto dist = [&](const ClipVertex &v) {
                float acc = plane.v[0] * v.pos.v[0];
                acc = acc + plane.v[1] * v.pos.v[1];
                acc = acc + plane.v[2] * v.st.v[3];
                return acc + plane.v[3] * 1.0f;
            };
            uint32_t count = 0;
            andFlags = 4095u;
            orFlags = 0u;
            const auto push = [&](const ClipVertex &v) {
                out[count++] = v;
                andFlags &= v.flags;
                orFlags |= v.flags;
            };
            const auto intersect = [&](const ClipVertex &a, const ClipVertex &b, float q) { // a * (1 - q) + b * q
                // [Minty1804 fork] polygons cut by the round far limit (clipRound): their cut points lie on the sphere's
                // tangent plane, which straight ahead is the flat far plane (qword 63) itself. Such a point is in or out
                // by its flags, while its distance to the plane is a rounding either way; an edge between two of them
                // gives q = (~0) / (~0), anything, and the new vertex lands far outside the polygon - a long spike to
                // the top of the screen, at some camera poses only (seen 2026-12-02, game-internals.md 6z). The new
                // point is kept on the edge. The VU's own polygons (clampQ false) are left as the VU computes them.
                if (clampQ && !(q >= 0.0f && q <= 1.0f))
                {
                    static std::atomic<int> logged{0};
                    if (logged.fetch_add(1, std::memory_order_relaxed) < 8)
                        std::fprintf(stderr, "[world] round cut: plane bit %u, edge factor %g kept on the edge\n", bit, q);
                    q = q > 1.0f ? 1.0f : 0.0f; // NaN: 0
                }
                const float fa = -q + 1.0f;
                ClipVertex v;
                v.st = lerp(a.st, fa, b.st, q);
                v.col = lerp(a.col, fa, b.col, q);
                v.pos = lerp(a.pos, fa, b.pos, q);
                v.flags = flagsOf(v.pos, guard, v.st.v[3]);
                return v;
            };
            const ClipVertex *prev = &in[0];
            float dPrev = dist(*prev);
            for (uint32_t j = 1; j <= n; ++j)
            {
                const ClipVertex &cur = in[j];
                const float dCur = dist(cur);
                const bool prevIn = (prev->flags & bit) == 0u, curIn = (cur.flags & bit) == 0u;
                if (prevIn)
                {
                    push(*prev);
                    if (!curIn)
                        push(intersect(*prev, cur, dPrev / (dPrev - dCur)));
                }
                else if (curIn)
                    push(intersect(cur, *prev, dCur / (dCur - dPrev)));
                prev = &cur;
                dPrev = dCur;
            }
            return count;
        }

        // 0x23c0 / 0x2520 / 0x2608: tag (fan PRIM) + per vertex STQ, RGBA, XYZF2
        struct Emitter
        {
            Vec4 m[4];      // viewport matrix 12-15
            uint32_t tag[4]; // 49 with the upper lane in y
            float bias;      // I = 0.001 for FTOI0 of interpolated colours

            void begin(std::vector<uint8_t> &p, uint32_t n) const
            {
                p.resize(16u + n * 48u);
                uint32_t t[4] = {0x8000u | n, tag[1], tag[2], tag[3]};
                std::memcpy(p.data(), t, 16);
            }

            // position / STQ of a vertex: g = M * (pos.xyz, st.w); XYZF = FTOI4(g.xyz / w, fog); STQ = st.xyz / w
            void put(uint8_t *q, const Vec4 &st, const Vec4 &pos, const int32_t rgba[4]) const
            {
                const float qv = 1.0f / st.v[3];
                const Vec4 g = transform(m, pos, st.v[3]);
                const float stq[4] = {st.v[0] * qv, st.v[1] * qv, st.v[2] * qv, st.v[3]};
                const int32_t xyzf[4] = {ftoi(g.v[0] * qv, 16.0f), ftoi(g.v[1] * qv, 16.0f), ftoi(g.v[2] * qv, 16.0f),
                                         ftoi(pos.v[3], 16.0f)};
                std::memcpy(q, stq, 16);
                std::memcpy(q + 16, rgba, 16);
                std::memcpy(q + 32, xyzf, 16);
            }

            void polygon(std::vector<std::vector<uint8_t>> &packets, const ClipVertex *v, uint32_t n, bool divideColour) const
            {
                std::vector<uint8_t> &p = packets.emplace_back();
                begin(p, n);
                for (uint32_t i = 0; i < n; ++i)
                {
                    Vec4 c = v[i].col;
                    if (divideColour) // 0x2608: colours were multiplied by w before clipping
                    {
                        const float qv = 1.0f / v[i].st.v[3];
                        for (float &x : c.v)
                            x = x * qv;
                    }
                    int32_t rgba[4];
                    for (int k = 0; k < 4; ++k)
                        rgba[k] = ftoi(c.v[k] + bias, 1.0f);
                    put(p.data() + 16u + i * 48u, v[i].st, v[i].pos, rgba);
                }
            }
        };
    }

    void setRoundFar(bool on) { g_roundFar.store(on, std::memory_order_relaxed); }
    bool roundFar() { return g_roundFar.load(std::memory_order_relaxed); }

    bool roundFarFromVu(const uint8_t *vu, RoundFar &r)
    {
        if (!roundFar())
            return false;
        // 16-19 map the level's frame to clip space: x = view x / tanH, y = view y / tanV, w = view z (the view's rows
        // unit vectors), so the lengths of the x / y / w coefficient rows give the tangents
        Vec4 m[3];
        for (int i = 0; i < 3; ++i)
            m[i] = loadF(vu, 16 + i);
        const auto len = [&](int c) {
            return std::sqrt(m[0].v[c] * m[0].v[c] + m[1].v[c] * m[1].v[c] + m[2].v[c] * m[2].v[c]);
        };
        const float lx = len(0), ly = len(1), lw = len(3);
        const Vec4 farPlane = loadF(vu, 63); // (0, 0, 1, -far): outside where w > far
        if (!(lx > 1e-6f) || !(ly > 1e-6f) || !(lw > 1e-6f) || farPlane.v[2] != 1.0f)
            return false;
        r.tanH = lw / lx;
        r.tanV = lw / ly;
        r.radius = -farPlane.v[3];
        if (!(r.tanH > 0.01f && r.tanH < 20.0f && r.tanV > 0.01f && r.tanV < 20.0f && r.radius > 1.0f))
            return false;
        static std::atomic<int> logged{0};
        if (logged.fetch_add(1, std::memory_order_relaxed) == 0)
            std::fprintf(stderr, "[world] round far limit: tan %.4f x %.4f, radius %.0f\n", r.tanH, r.tanV, r.radius);
        return true;
    }

    void clipTriangles(const uint8_t *vu, const ClipVertex *in, const IVec4 *rgbaIn, uint32_t count,
                       std::vector<std::vector<uint8_t>> &packets, uint32_t tagQword, const RoundFar *round = nullptr);

    bool clipWorld(const uint8_t *vu, uint32_t top, std::vector<std::vector<uint8_t>> &packets, bool defaultColour)
    {
        const IVec4 i47 = loadI(vu, 47), i48 = loadI(vu, 48), i52 = loadI(vu, 52);
        if (i52.v[1] & 1)
            return false; // backface pass (0x1440) not reproduced
        top &= 0x3FFu;
        const uint32_t mask = static_cast<uint32_t>(i48.v[2]);
        const uint32_t posBase = static_cast<uint32_t>(i47.v[0]) + (top & mask);
        const uint32_t uvBase = static_cast<uint32_t>(i47.v[2]) + (top & mask);
        const uint32_t colBase = static_cast<uint32_t>(i47.v[3]) + (top & mask);
        const uint32_t count = static_cast<uint32_t>(loadI(vu, posBase - 1u).v[2]);
        if (count < 3u || count > 256u)
            return false;

        // clip test 0x0c38: clip-space position, ST (not divided), flags; fog 0x11f8; colour 0x2700
        Vec4 cm[4];
        foldMatrix(vu, 24, cm);
        const Vec4 guard = loadF(vu, 65);
        const float inv255 = bitsToFloat(0x3B808081u);
        Vec4 uvm[3] = {loadF(vu, 44), loadF(vu, 45), loadF(vu, 46)};
        for (auto &r : uvm)
            for (int k = 0; k < 4; ++k)
                r.v[k] = r.v[k] * inv255;
        const bool fog = (i52.v[1] & 2) != 0;
        const Vec4 fogp = loadF(vu, 53), cs = loadF(vu, 0x9C), co = loadF(vu, 0x9D), cmax = loadF(vu, 0x9E);
        RoundFar round;
        const bool roundOn = roundFarFromVu(vu, round);
        static thread_local std::vector<ClipVertex> in;
        static thread_local std::vector<IVec4> rgbaIn;
        in.resize(count);
        rgbaIn.resize(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            ClipVertex &v = in[i];
            const Vec4 p = transform(cm, itof(loadI(vu, posBase + i)));
            const Vec4 uv = itof(loadI(vu, uvBase + i));
            for (int k = 0; k < 3; ++k)
            {
                float acc = uvm[0].v[k] * uv.v[0];
                acc = acc + uvm[1].v[k] * uv.v[1];
                v.st.v[k] = acc + uvm[2].v[k] * uv.v[2];
            }
            v.st.v[3] = p.v[3];
            v.pos = p;
            v.flags = flagsOf(p, guard, p.v[3]);
            if (fog)
            {
                // [Minty1804 fork] the round far limit: the fog by the distance to the camera, not the depth
                const float w = roundOn ? std::sqrt(p.v[0] * round.tanH * p.v[0] * round.tanH +
                                                    p.v[1] * round.tanV * p.v[1] * round.tanV + p.v[3] * p.v[3])
                                        : p.v[3];
                const float acc = fogp.v[3] * w;
                v.pos.v[3] = std::max(std::min(acc + 1.0f * fogp.v[2], 255.0f), 0.0f);
            }
            if (defaultColour)
                rgbaIn[i] = loadI(vu, 51);
            else
            {
                const Vec4 col = itof(loadI(vu, colBase + i));
                for (int k = 0; k < 4; ++k)
                {
                    const float r = co.v[k] + cs.v[k] * col.v[k];
                    rgbaIn[i].v[k] = ftoi(std::min(r, cmax.v[k]), 1.0f);
                }
            }
            v.col = itof(rgbaIn[i]);
        }

        clipTriangles(vu, in.data(), rgbaIn.data(), count, packets, 49u, roundOn ? &round : nullptr);
        return true;
    }

    // [Minty1804 fork] The round far limit for one triangle (setRoundFar): where a vertex lies beyond the far distance,
    // the triangle is clipped at the sphere's tangent plane in the direction of its centre - within a few metres of the
    // sphere for a triangle seen under a few degrees, and never inside it (the plane only cuts what is farther than the
    // far distance). Attributes are interpolated as the clipper's near plane does (in 3D, colours not yet times w).
    // Returns the vertex count (0: all beyond) with out[n] = out[0]; cut = false when no vertex was beyond (out = the
    // triangle as it was).
    uint32_t clipRound(const ClipVertex *v, const RoundFar &round, const Vec4 &guard, ClipVertex *out, bool &cut)
    {
        float view[3][3];
        bool beyond = false;
        for (int i = 0; i < 3; ++i)
        {
            view[i][0] = v[i].pos.v[0] * round.tanH;
            view[i][1] = v[i].pos.v[1] * round.tanV;
            view[i][2] = v[i].st.v[3];
            const float len = std::sqrt(view[i][0] * view[i][0] + view[i][1] * view[i][1] + view[i][2] * view[i][2]);
            beyond = beyond || len > round.radius;
        }
        cut = beyond;
        if (!beyond)
        {
            for (int i = 0; i < 3; ++i)
                out[i] = v[i];
            out[3] = v[0];
            return 3;
        }
        float n[3];
        for (int k = 0; k < 3; ++k)
            n[k] = view[0][k] + view[1][k] + view[2][k];
        const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (!(nl > 1e-6f))
            return 0;
        float d[4];
        for (int i = 0; i < 3; ++i)
            d[i] = (view[i][0] * n[0] + view[i][1] * n[1] + view[i][2] * n[2]) / nl - round.radius;
        d[3] = d[0];
        uint32_t count = 0;
        for (int i = 0; i < 3; ++i)
        {
            const ClipVertex &a = v[i], &b = v[(i + 1) % 3];
            const bool aIn = d[i] <= 0.0f, bIn = d[i + 1] <= 0.0f;
            if (aIn)
                out[count++] = a;
            if (aIn != bIn)
            {
                const float q = d[i] / (d[i] - d[i + 1]); // a * (1 - q) + b * q
                ClipVertex c;
                c.st = lerp(a.st, 1.0f - q, b.st, q);
                c.col = lerp(a.col, 1.0f - q, b.col, q);
                c.pos = lerp(a.pos, 1.0f - q, b.pos, q);
                c.flags = flagsOf(c.pos, guard, c.st.v[3]);
                out[count++] = c;
            }
        }
        // Vertices that coincide (within a part in ten thousand of their depth) are merged, the last with the first too.
        // The strips' joins are triangles with two identical vertices (zero area): cut, they become a polygon whose two
        // cut points come out a rounding apart (each from its own edge, the same line). The clipper's planes decide in /
        // out by the flags but place a point by the distances, so a plane between two such points divides 0 by 0 - a NaN
        // vertex the GS takes as (0, 0): a long fog-coloured band across the sky, at some camera angles only (seen
        // 2026-12-02, game-internals.md 6z). Merged, such a polygon has fewer than 3 vertices and draws nothing, as the
        // zero-area triangle it came from.
        const auto same = [](const ClipVertex &a, const ClipVertex &b) {
            const float eps = 1e-4f * (std::fabs(a.st.v[3]) + std::fabs(b.st.v[3])) + 1e-3f;
            return std::fabs(a.pos.v[0] - b.pos.v[0]) <= eps && std::fabs(a.pos.v[1] - b.pos.v[1]) <= eps &&
                   std::fabs(a.pos.v[2] - b.pos.v[2]) <= eps && std::fabs(a.st.v[3] - b.st.v[3]) <= eps;
        };
        uint32_t kept = 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            for (const float x : {out[i].pos.v[0], out[i].pos.v[1], out[i].pos.v[2], out[i].st.v[3]})
                if (!std::isfinite(x))
                    return 0;
            if (kept == 0u || !same(out[kept - 1u], out[i]))
                out[kept++] = out[i];
        }
        while (kept > 1u && same(out[kept - 1u], out[0]))
            --kept;
        if (kept < 3u)
            return 0;
        out[kept] = out[0];
        return kept;
    }

    // 0x1638's loop over the six planes for one polygon (cur[n] = cur[0]): clipped at each plane it is outside of,
    // emitted when nothing is left outside the guard band
    void clipLoop(const Emitter &e, std::vector<std::vector<uint8_t>> &packets, const uint8_t *vu, const Vec4 &guard,
                  ClipVertex *cur, ClipVertex *next, uint32_t n, uint32_t orFlags, bool roundCut = false)
    {
        static const struct
        {
            uint32_t qword, bit, remaining;
        } kPlanes[] = {{64, 32, 1984}, {63, 16, 960}, {62, 8, 448}, {61, 4, 192}, {60, 2, 64}, {59, 1, 0}};
        uint32_t andFlags = 0;
        for (uint32_t p = 0; p < 6u; ++p)
        {
            if (p == 1u) // 0x1918: after the near plane, colours times w (divided again when emitted, 0x2608)
                for (uint32_t i = 0; i <= n; ++i)
                    for (float &x : cur[i].col.v)
                        x = x * cur[i].st.v[3];
            if ((orFlags & kPlanes[p].bit) == 0u)
                continue;
            n = clipPlane(cur, n, next, loadF(vu, kPlanes[p].qword), kPlanes[p].bit, guard, andFlags, orFlags, roundCut);
            std::swap(cur, next);
            if (andFlags != 0u)
                return; // rejected
            if ((orFlags & kPlanes[p].remaining) == 0u)
            {
                e.polygon(packets, cur, n, p != 0u);
                return;
            }
            cur[n] = cur[0];
        }
    }

    // kick 0x1638 onwards: per triangle of the strip, from the vertices the clip test / fog / colour stages left
    void clipTriangles(const uint8_t *vu, const ClipVertex *in, const IVec4 *rgbaIn, uint32_t count,
                       std::vector<std::vector<uint8_t>> &packets, uint32_t tagQword, const RoundFar *round)
    {
        const Vec4 guard = loadF(vu, 65);
        Emitter e;
        for (int r = 0; r < 4; ++r)
            e.m[r] = loadF(vu, 12 + r);
        const IVec4 t = loadI(vu, tagQword); // vf01, the tag the kick routine loaded (0x1650 / 0x1660 build from it)
        e.tag[0] = static_cast<uint32_t>(t.v[0]);
        e.tag[1] = static_cast<uint32_t>(t.v[3]);
        e.tag[2] = static_cast<uint32_t>(t.v[2]);
        e.tag[3] = static_cast<uint32_t>(t.v[3]);
        e.bias = bitsToFloat(0x3A83126Fu);
        ClipVertex bufA[16], bufB[16];
        for (uint32_t t = 0; t + 2u < count; ++t)
        {
            const ClipVertex *v = &in[t];
            const uint32_t f0 = v[0].flags, f1 = v[1].flags, f2 = v[2].flags;
            if (f0 & f1 & f2 & 63u)
                continue;
            if (round)
            {
                bool cut = false;
                const uint32_t n = clipRound(v, *round, guard, bufA, cut);
                if (n == 0u)
                    continue;
                if (cut)
                {
                    // cut by the sphere: the polygon goes through the planes as the clipper's own polygons do
                    uint32_t orFlags = 0u, andFlags = 4095u;
                    for (uint32_t i = 0; i < n; ++i)
                    {
                        orFlags |= bufA[i].flags;
                        andFlags &= bufA[i].flags;
                    }
                    if (andFlags & 63u)
                        continue;
                    if ((orFlags & 0xFC0u) == 0u)
                        e.polygon(packets, bufA, n, false);
                    else
                        clipLoop(e, packets, vu, guard, bufA, bufB, n, orFlags, true);
                    continue;
                }
            }
            if (((f0 | f1 | f2) & 0xFC0u) == 0u)
            {
                std::vector<uint8_t> &p = packets.emplace_back(); // 0x23c0: inside the guard band, colours as computed
                e.begin(p, 3);
                for (uint32_t i = 0; i < 3; ++i)
                    e.put(p.data() + 16u + i * 48u, v[i].st, v[i].pos, rgbaIn[t + i].v);
                continue;
            }
            bufA[0] = v[0];
            bufA[1] = v[1];
            bufA[2] = v[2];
            bufA[3] = v[0];
            clipLoop(e, packets, vu, guard, bufA, bufB, 3, f0 | f1 | f2);
        }
    }

    bool clipFromOutput(const uint8_t *vu, uint32_t top, std::vector<std::vector<uint8_t>> &packets, uint32_t tagQword)
    {
        const IVec4 i47 = loadI(vu, 47), i48 = loadI(vu, 48);
        top &= 0x3FFu;
        const uint32_t posBase = static_cast<uint32_t>(i47.v[0]) + (top & static_cast<uint32_t>(i48.v[2]));
        const uint32_t outBase = static_cast<uint32_t>(i48.v[3]) + top + 1u;
        const uint32_t count = static_cast<uint32_t>(loadI(vu, posBase - 1u).v[2]);
        if (count < 3u || count > 256u)
            return false;
        static thread_local std::vector<ClipVertex> in;
        static thread_local std::vector<IVec4> rgbaIn;
        in.resize(count);
        rgbaIn.resize(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            ClipVertex &v = in[i];
            v.st = loadF(vu, outBase + i * 3u);
            rgbaIn[i] = loadI(vu, outBase + i * 3u + 1u);
            v.col = itof(rgbaIn[i]);
            v.pos = loadF(vu, outBase + i * 3u + 2u);
            v.flags = static_cast<uint32_t>(loadI(vu, posBase + i).v[3]);
        }
        clipTriangles(vu, in.data(), rgbaIn.data(), count, packets, tagQword);
        return true;
    }
}
