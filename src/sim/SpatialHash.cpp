#include "sim/SpatialHash.h"

namespace sim {

namespace {

constexpr uint32_t kMinBuckets = 64;

} // namespace

void SpatialHash::build(const glm::vec2* points, size_t count, float cellSize) {
    cell_ = std::max(cellSize, 1e-3f);
    uint32_t buckets = kMinBuckets;
    while (buckets < 2 * count) buckets <<= 1;
    mask_ = buckets - 1;

    start_.assign(buckets + 1, 0);
    entries_.resize(count);
    pointBucket_.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const uint32_t b = bucket(cellCoord(points[i].x), cellCoord(points[i].y));
        pointBucket_[i] = b;
        ++start_[b + 1];
    }
    for (uint32_t b = 0; b < buckets; ++b) start_[b + 1] += start_[b];

    cursor_.assign(start_.begin(), start_.end() - 1);
    for (size_t i = 0; i < count; ++i) entries_[cursor_[pointBucket_[i]]++] = static_cast<uint32_t>(i);
}

} // namespace sim
