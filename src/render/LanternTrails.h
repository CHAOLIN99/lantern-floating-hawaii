#pragma once

#include "render/RenderContext.h"

#include <glm/glm.hpp>

#include <vector>

namespace render {

class DebugLines;

// Flow debug view: the recent path of every lantern, so a still frame shows how the current
// carries them (swirls on top of the overall drift). Positions are recorded at a fixed sim-time
// interval into one ring buffer per lantern; a trail restarts when its lantern is respawned.
class LanternTrails {
public:
    // Call once per frame; records a point for every lantern when the interval has passed.
    void update(const RenderContext& ctx);
    // Adds each trail (oldest point dim, newest bright) up to the lantern's current position.
    void addLines(const RenderContext& ctx, DebugLines& lines) const;

private:
    void resize(size_t lanterns, int capacity);

    int capacity_ = 0;                // points per trail
    std::vector<glm::vec3> points_;   // lanterns x capacity_ ring buffers
    std::vector<int> head_;           // next write index per trail
    std::vector<int> count_;          // recorded points per trail (<= capacity_)
    std::vector<float> lastAge_;      // lantern age at the last record; a smaller age means a respawn
    float nextTime_ = -1.0f;          // sim time of the next record
};

} // namespace render
