// See vcs_thin_wires.h. A ship's rigging is strips 8 to 10 cm wide. 80 m away that is less than a pixel, and a triangle that
// covers no pixel's centre is not drawn there: the cables came out as dots and dashes that crawled with the camera (on the PS2
// too, and more so at 640x448). What makes a wire here is its shape: short edges across it, joining its vertices into cross
// sections, and long ones along it, in a whole connected piece - a wall or a road has neither the width nor only such edges.
#include "game/vcs_thin_wires.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace vcs::thin_wires
{
    namespace
    {
        constexpr float kLongEdge = 6.0f;      // an edge along the wire, in edges across it
        constexpr float kStripRadius = 0.15f;  // metres from the middle to the edge: a strip (two vertices across)
        constexpr float kTubeRadius = 0.30f;   // the same of a tube: masts, posts
        constexpr size_t kRemembered = 65536;  // packets, per thread

        using Point = std::array<float, 3>;

        float distance(const Point &a, const Point &b)
        {
            const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
            return std::sqrt(x * x + y * y + z * z);
        }

        struct Groups
        {
            std::vector<int> parent;
            void reset(size_t n)
            {
                parent.resize(n);
                for (size_t i = 0; i < n; ++i)
                    parent[i] = static_cast<int>(i);
            }
            int of(int i)
            {
                while (parent[static_cast<size_t>(i)] != i)
                    i = parent[static_cast<size_t>(i)] = parent[static_cast<size_t>(parent[static_cast<size_t>(i)])];
                return i;
            }
            void join(int a, int b) { parent[static_cast<size_t>(of(a))] = of(b); }
        };

        Point cross(const Point &a, const Point &b)
        {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        float dot(const Point &a, const Point &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
        Point unit(const Point &a)
        {
            const float l = std::sqrt(dot(a, a));
            return l > 0.0f ? Point{a[0] / l, a[1] / l, a[2] / l} : Point{0.0f, 0.0f, 1.0f};
        }

        // The wire's direction (octahedral, 8 + 8 bits) and the vertex's place across it: the distance (10 bits, 64 to a
        // doubling, from a quarter unit; 0: not a wire's) and the turn round the wire (6 bits). gs_draw.hlsl widenWire
        // unpacks it - the same axes and steps there.
        uint32_t pack(const Point &along, const Point &offset)
        {
            const float length = std::sqrt(dot(offset, offset));
            if (length <= 0.0f)
                return 0u;
            const Point d = unit(along);
            const float n = std::fabs(d[0]) + std::fabs(d[1]) + std::fabs(d[2]);
            float x = d[0] / n, y = d[1] / n;
            if (d[2] < 0.0f)
            {
                const float fx = (1.0f - std::fabs(y)) * (x >= 0.0f ? 1.0f : -1.0f), fy = (1.0f - std::fabs(x)) * (y >= 0.0f ? 1.0f : -1.0f);
                x = fx, y = fy;
            }
            const auto code = [](float v) { return static_cast<uint32_t>(std::clamp(std::lround((v * 0.5f + 0.5f) * 255.0f), 0l, 255l)); };
            const uint32_t cx = code(x), cy = code(y);
            // the direction as the shader will have it
            const float ux = static_cast<float>(cx) / 255.0f * 2.0f - 1.0f, uy = static_cast<float>(cy) / 255.0f * 2.0f - 1.0f;
            Point a{ux, uy, 1.0f - std::fabs(ux) - std::fabs(uy)};
            const float t = std::max(-a[2], 0.0f);
            a[0] += a[0] >= 0.0f ? -t : t;
            a[1] += a[1] >= 0.0f ? -t : t;
            a = unit(a);
            const Point u = unit(cross(a, std::fabs(a[2]) < 0.7f ? Point{0.0f, 0.0f, 1.0f} : Point{1.0f, 0.0f, 0.0f})), v = cross(a, u);
            const float turn = std::atan2(dot(offset, v), dot(offset, u)) / 6.2831853f;
            const uint32_t angle = static_cast<uint32_t>(std::lround(turn * 64.0f) + 64) & 63u;
            const uint32_t size = static_cast<uint32_t>(std::clamp(std::lround(std::log2(length * 4.0f) * 64.0f) + 1l, 1l, 1023l));
            return cx | (cy << 8) | (angle << 16) | (size << 22);
        }

        struct Ring
        {
            Point middle{};
            Point along{}; // the wire's direction there, not a unit one
            float radius = 0.0f;
            int vertices = 0;
        };

        bool find(const uint8_t *vertices, uint32_t drawCount, float metresPerUnit, std::vector<uint32_t> &out)
        {
            // vertices at one place are one point
            std::vector<Point> points;
            std::vector<int> at(drawCount);
            for (uint32_t i = 0; i < drawCount; ++i)
            {
                Point p;
                std::memcpy(p.data(), vertices + size_t(i) * 32u, 12);
                const auto same = std::find(points.begin(), points.end(), p);
                at[i] = static_cast<int>(same - points.begin());
                if (same == points.end())
                    points.push_back(p);
            }
            const size_t n = points.size();
            Groups pieces, rings;
            pieces.reset(n);
            rings.reset(n);
            std::vector<std::array<int, 3>> triangles;
            for (uint32_t i = 0; i + 2u < drawCount; ++i)
            {
                const std::array<int, 3> t{at[i], at[i + 1u], at[i + 2u]};
                if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2])
                    continue;
                triangles.push_back(t);
                pieces.join(t[0], t[1]);
                pieces.join(t[1], t[2]);
                struct Edge
                {
                    float length;
                    int a, b;
                } e[3];
                for (int k = 0; k < 3; ++k)
                {
                    const int a = t[static_cast<size_t>(k)], b = t[static_cast<size_t>((k + 1) % 3)];
                    e[k] = {distance(points[static_cast<size_t>(a)], points[static_cast<size_t>(b)]), a, b};
                }
                std::sort(e, e + 3, [](const Edge &a, const Edge &b) { return a.length < b.length; });
                if (e[1].length >= kLongEdge * e[0].length)
                    rings.join(e[0].a, e[0].b);
            }
            std::vector<Ring> ring(n);
            for (size_t i = 0; i < n; ++i)
            {
                Ring &r = ring[static_cast<size_t>(rings.of(static_cast<int>(i)))];
                for (size_t k = 0; k < 3u; ++k)
                    r.middle[k] += points[i][k];
                ++r.vertices;
            }
            for (Ring &r : ring)
                for (float &v : r.middle)
                    v /= static_cast<float>(std::max(r.vertices, 1));
            for (size_t i = 0; i < n; ++i)
            {
                Ring &r = ring[static_cast<size_t>(rings.of(static_cast<int>(i)))];
                r.radius = std::max(r.radius, distance(points[i], r.middle));
            }
            // a piece is a wire when every triangle of it joins two thin cross sections far apart, or lies in one
            std::vector<uint8_t> broken(n, 0), runs(n, 0);
            for (const auto &t : triangles)
            {
                const size_t piece = static_cast<size_t>(pieces.of(t[0]));
                const int r[3] = {rings.of(t[0]), rings.of(t[1]), rings.of(t[2])};
                if (r[0] == r[1] && r[1] == r[2])
                    continue;
                if (r[0] != r[1] && r[1] != r[2] && r[0] != r[2])
                {
                    broken[piece] = 1;
                    continue;
                }
                Ring &a = ring[static_cast<size_t>(r[0])], &b = ring[static_cast<size_t>(r[0] == r[1] ? r[2] : r[1])];
                const float widest = std::max(a.radius, b.radius);
                const float limit = std::max(a.vertices, b.vertices) > 2 ? kTubeRadius : kStripRadius;
                if (distance(a.middle, b.middle) < 0.5f * kLongEdge * widest || widest * metresPerUnit > limit)
                    broken[piece] = 1;
                runs[piece] = 1;
                const Point way = unit({b.middle[0] - a.middle[0], b.middle[1] - a.middle[1], b.middle[2] - a.middle[2]});
                for (Ring *at : {&a, &b})
                {
                    const float sign = dot(at->along, way) < 0.0f ? -1.0f : 1.0f;
                    for (size_t k = 0; k < 3u; ++k)
                        at->along[k] += sign * way[k];
                }
            }
            bool any = false;
            out.assign(drawCount, 0u);
            for (uint32_t i = 0; i < drawCount; ++i)
            {
                const size_t piece = static_cast<size_t>(pieces.of(at[i]));
                if (broken[piece] || !runs[piece])
                    continue;
                const Point &p = points[static_cast<size_t>(at[i])];
                const Ring &r = ring[static_cast<size_t>(rings.of(at[i]))];
                out[i] = pack(r.along, {p[0] - r.middle[0], p[1] - r.middle[1], p[2] - r.middle[2]});
                any = any || out[i] != 0u;
            }
            return any;
        }
    }

    void mark(uint8_t *vertices, uint32_t count, uint32_t drawCount, uint64_t key, float metresPerUnit)
    {
        static const bool on = [] { const char *e = std::getenv("VCS_THIN_WIRES"); return !(e && e[0] == '0'); }();
        if (!on || count < 3u)
            return;
        // packets outside the world replay's recordings come here every frame
        static thread_local std::unordered_map<uint64_t, std::vector<uint32_t>> known;
        auto it = known.find(key);
        if (it == known.end())
        {
            if (known.size() >= kRemembered)
                known.clear();
            std::vector<uint32_t> found;
            if (!find(vertices, std::min(count, drawCount), metresPerUnit, found))
                found = {};
            found.shrink_to_fit();
            it = known.emplace(key, std::move(found)).first;
        }
        for (size_t i = 0; i < it->second.size(); ++i)
            std::memcpy(vertices + i * 32u + 28u, &it->second[i], 4);
    }
}
