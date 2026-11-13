#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sim {

// Uniform-grid spatial hash in XZ (§5.4 step 5). Grid cells are hashed into a power-of-two bucket
// table and the points are sorted into buckets with a counting sort, so a rebuild every step does
// not allocate once the arrays have grown. Queries visit the 3x3 cells around a point, so the
// interaction distance must not exceed the cell size.
class SpatialHash {
public:
    void build(const glm::vec2* points, size_t count, float cellSize);

    // Calls visit(index) for every point in the 3x3 cells around p. Points in other cells that share
    // a bucket are visited too, so callers must check the distance.
    template <typename Visit>
    void forEachNear(glm::vec2 p, Visit&& visit) const {
        if (start_.empty()) return;
        const int cx = cellCoord(p.x);
        const int cz = cellCoord(p.y);
        uint32_t buckets[9];
        int n = 0;
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const uint32_t b = bucket(cx + dx, cz + dz);
                if (std::find(buckets, buckets + n, b) == buckets + n) buckets[n++] = b;
            }
        }
        for (int k = 0; k < n; ++k) {
            for (uint32_t s = start_[buckets[k]]; s < start_[buckets[k] + 1]; ++s) visit(entries_[s]);
        }
    }

    float cellSize() const { return cell_; }

private:
    int cellCoord(float v) const { return static_cast<int>(std::floor(v / cell_)); }
    uint32_t bucket(int cx, int cz) const {
        return (static_cast<uint32_t>(cx) * 73856093u ^ static_cast<uint32_t>(cz) * 19349663u) & mask_;
    }

    float cell_ = 1.0f;
    uint32_t mask_ = 0;
    std::vector<uint32_t> start_;   // bucket b owns entries_[start_[b] .. start_[b + 1])
    std::vector<uint32_t> cursor_;  // fill position per bucket during build
    std::vector<uint32_t> entries_; // point indices grouped by bucket
    std::vector<uint32_t> pointBucket_;
};

} // namespace sim
