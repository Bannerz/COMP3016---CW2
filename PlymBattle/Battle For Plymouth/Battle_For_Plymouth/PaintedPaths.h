#pragma once

#include <algorithm>
#include <cmath>
#include <random>
#include <utility>
#include <vector>
#include <assimp/vector3.h>
#include <assimp/vector3.inl>

// A small search on the world-aligned road mask around one NPC's home.
class PaintedPaths {
    struct Cell { int x, z; };

    int width = 0, height = 0;
    float minX = 0.0f, minZ = 0.0f, stepX = 1.0f, stepZ = 1.0f;
    std::vector<bool> painted;

    Cell cell(const aiVector3D& p) const
    {
        return {static_cast<int>(std::floor((p.x - minX) / stepX)),
            static_cast<int>(std::floor((p.z - minZ) / stepZ))};
    }

    aiVector3D centre(Cell c) const
    {
        return {minX + (c.x + 0.5f) * stepX, 0.0f, minZ + (c.z + 0.5f) * stepZ};
    }

    bool path(Cell c) const
    {
        return c.x >= 0 && c.x < width && c.z >= 0 && c.z < height &&
            painted[static_cast<std::size_t>(c.z) * width + c.x];
    }

    static float distance(const aiVector3D& a, const aiVector3D& b)
    {
        return std::hypot(a.x - b.x, a.z - b.z);
    }

    bool coversCells(Cell from, Cell to) const
    {
        const int nx = std::abs(to.x - from.x), nz = std::abs(to.z - from.z);
        const int dx = to.x > from.x ? 1 : -1, dz = to.z > from.z ? 1 : -1;
        int x = 0, z = 0;
        while (x < nx || z < nz) {
            const int crossX = (2 * x + 1) * nz, crossZ = (2 * z + 1) * nx;
            if (crossX == crossZ && (!path({from.x + dx, from.z}) || !path({from.x, from.z + dz})))
                return false;
            if (crossX <= crossZ) { from.x += dx; ++x; }
            if (crossZ <= crossX) { from.z += dz; ++z; }
            if (!path(from)) return false;
        }
        return true;
    }

    template<class Ground>
    bool clearSegment(const aiVector3D& a, const aiVector3D& b, const Ground& ground, bool followPaint) const
    {
        if (followPaint && !coversCells(cell(a), cell(b))) return false;
        const int count = std::max(1, static_cast<int>(std::ceil(distance(a, b) / 0.23f)));
        float lastHeight = a.y;
        for (int i = 1; i <= count; ++i) {
            auto point = a + (b - a) * (static_cast<float>(i) / count);
            if ((followPaint && !path(cell(point))) ||
                !ground(point) || std::abs(point.y - lastHeight) > 0.31f) return false;
            lastHeight = point.y;
        }
        return true;
    }

public:
    void setMask(int columns, int rows, float x, float z, float spanX, float spanZ,
        std::vector<bool> mask)
    {
        width = columns;
        height = rows;
        minX = x;
        minZ = z;
        if (width <= 0 || height <= 0 || spanX <= 0.0f || spanZ <= 0.0f ||
            mask.size() != static_cast<std::size_t>(width) * height) {
            painted.clear();
            return;
        }
        stepX = spanX / width;
        stepZ = spanZ / height;
        painted = std::move(mask);
    }

    template<class Ground>
    bool plan(const aiVector3D& position, const aiVector3D& home, std::mt19937& rng,
        const Ground& ground, std::vector<aiVector3D>& route) const
    {
        route.clear();
        if (painted.empty()) return false;
        constexpr float joinRange = 7.0f;
        struct Entry { Cell at; float distance; };
        std::vector<Entry> entries;
        const int reachX = static_cast<int>(std::ceil(joinRange / stepX));
        const int reachZ = static_cast<int>(std::ceil(joinRange / stepZ));
        const auto origin = cell(position);
        const bool alreadyOnPath = path(origin);
        for (int z = origin.z - reachZ; z <= origin.z + reachZ; ++z) {
            for (int x = origin.x - reachX; x <= origin.x + reachX; ++x) {
                if (!path({x, z})) continue;
                const float offset = distance(position, centre({x, z}));
                if (offset < joinRange) entries.push_back({{x,z}, offset});
            }
        }
        std::sort(entries.begin(), entries.end(),
            [](const Entry& a, const Entry& b) { return a.distance < b.distance; });

        const auto base = cell(home);
        const float radius = 18.0f;
        const int windowX = static_cast<int>(std::ceil(radius / stepX));
        const int windowZ = static_cast<int>(std::ceil(radius / stepZ));
        const int columns = 2 * windowX + 1, rows = 2 * windowZ + 1;
        const int left = base.x - windowX, top = base.z - windowZ;
        const auto index = [&](Cell c) { return (c.z - top) * columns + c.x - left; };
        const auto unpack = [&](int i) { return Cell{left + i % columns, top + i / columns}; };
        enum { Unvisited = -2, Blocked = -3 };
        struct Step { int parent; float height, length; };
        std::vector<Step> steps(static_cast<std::size_t>(columns) * rows, {Unvisited, 0.0f, 0.0f});
        std::vector<int> queue, goals;
        // A short doorway spur can be disconnected. Also try nearby road entries
        // that the character can actually reach from the current position.
        for (const auto& entry : entries) {
            const auto c = entry.at;
            if (c.x < left || c.x >= left + columns || c.z < top || c.z >= top + rows) continue;
            auto point = centre(c);
            if (std::any_of(queue.begin(), queue.end(), [&](int i) {
                return distance(point, centre(unpack(i))) < 2.3f;
            })) continue;
            if (!ground(point) || !clearSegment(position, point, ground, alreadyOnPath)) continue;
            const int i = index(c);
            steps[i] = {-1, point.y, 0.0f};
            queue.push_back(i);
            if (alreadyOnPath || queue.size() == 4) break;
        }
        if (queue.empty()) return false;
        // Prefer a short trip along the roadway so characters stay within their settlement.
        constexpr Cell adjacent[]{{0,1},{1,0},{0,-1},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};
        for (std::size_t head = 0; head < queue.size(); ++head) {
            const int current = queue[head];
            const auto c = unpack(current);
            const auto& previous = steps[current];
            if (previous.length >= 5.0f && distance(position, centre(c)) > 3.0f)
                goals.push_back(current);
            if (previous.length >= 15.5f) continue;
            for (const auto& d : adjacent) {
                const Cell next{c.x + d.x, c.z + d.z};
                if (next.x < left || next.x >= left + columns ||
                    next.z < top || next.z >= top + rows || !path(next)) continue;
                if (d.x && d.z && (!path({next.x,c.z}) || !path({c.x,next.z}))) continue;
                const int i = index(next);
                if (steps[i].parent != Unvisited) continue;
                auto point = centre(next);
                if (distance(point, home) > radius || !ground(point)) {
                    steps[i].parent = Blocked;
                    continue;
                }
                auto from = centre(c);
                from.y = previous.height;
                if (std::abs(point.y - previous.height) > 0.36f ||
                    !clearSegment(from, point, ground, true)) continue;
                steps[i] = {current, point.y, previous.length + std::hypot(d.x * stepX, d.z * stepZ)};
                queue.push_back(i);
            }
        }
        if (goals.empty()) return false;
        // Vary destinations and simplify straight portions without cutting across verges.
        const auto chosen = std::uniform_int_distribution<std::size_t>(0, goals.size() - 1)(rng);
        std::vector<aiVector3D> full;
        for (int i = goals[chosen]; i >= 0; i = steps[i].parent) {
            auto p = centre(unpack(i));
            p.y = steps[i].height;
            full.push_back(p);
        }
        std::reverse(full.begin(), full.end());
        if (distance(position, full.front()) > 0.08f) route.push_back(full.front());
        for (std::size_t current = 0; current + 1 < full.size();) {
            std::size_t furthest = std::min(current + 7, full.size() - 1);
            while (furthest > current + 1 && !clearSegment(full[current], full[furthest], ground, true))
                --furthest;
            route.push_back(full[furthest]);
            current = furthest;
        }
        return !route.empty();
    }
};
