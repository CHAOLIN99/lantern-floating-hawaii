#include "render/LanternTrails.h"

#include "render/DebugLines.h"
#include "sim/LanternSim.h"

#include <algorithm>
#include <cmath>

namespace render {

namespace {

constexpr float kLift = 0.05f; // m above the float bottom, so wave crests rarely hide the trail
const glm::vec3 kOldColor{0.05f, 0.15f, 0.4f};
const glm::vec3 kNewColor{0.3f, 1.2f, 1.6f};

} // namespace

void LanternTrails::resize(size_t lanterns, int capacity) {
    capacity_ = capacity;
    points_.assign(lanterns * static_cast<size_t>(capacity), glm::vec3(0.0f));
    head_.assign(lanterns, 0);
    count_.assign(lanterns, 0);
    lastAge_.assign(lanterns, 0.0f);
}

void LanternTrails::update(const RenderContext& ctx) {
    const Params::Flow& p = ctx.params.flow;
    const std::vector<sim::Lantern>& lanterns = ctx.lanterns.lanterns();
    const float interval = std::max(p.trailInterval, 0.05f);
    const int capacity = std::max(2, static_cast<int>(std::ceil(p.trailSeconds / interval)));
    if (capacity != capacity_ || lanterns.size() != head_.size()) {
        resize(lanterns.size(), capacity);
        nextTime_ = -1.0f;
    }
    if (ctx.time < nextTime_) return;
    nextTime_ = ctx.time + interval;

    for (size_t i = 0; i < lanterns.size(); ++i) {
        const sim::Lantern& l = lanterns[i];
        if (l.age < lastAge_[i]) count_[i] = 0;
        lastAge_[i] = l.age;
        if (count_[i] == 0) head_[i] = 0;
        points_[i * static_cast<size_t>(capacity_) + static_cast<size_t>(head_[i])] = l.pos;
        head_[i] = (head_[i] + 1) % capacity_;
        count_[i] = std::min(count_[i] + 1, capacity_);
    }
}

void LanternTrails::addLines(const RenderContext& ctx, DebugLines& lines) const {
    const std::vector<sim::Lantern>& lanterns = ctx.lanterns.lanterns();
    const glm::vec3 lift(0.0f, kLift, 0.0f);
    for (size_t i = 0; i < lanterns.size() && i < head_.size(); ++i) {
        const int n = count_[i];
        if (n == 0 || lanterns[i].age < lastAge_[i]) continue;
        const glm::vec3* ring = &points_[i * static_cast<size_t>(capacity_)];
        const int first = (head_[i] - n + capacity_) % capacity_;
        glm::vec3 prev = ring[first] + lift;
        for (int k = 1; k <= n; ++k) {
            const glm::vec3 next = (k < n ? ring[(first + k) % capacity_] : lanterns[i].pos) + lift;
            const float ago = static_cast<float>(n - k) / static_cast<float>(capacity_); // 0 = now, 1 = trail start
            lines.add(prev, next, glm::mix(kOldColor, kNewColor, 1.0f - ago));
            prev = next;
        }
    }
}

} // namespace render
