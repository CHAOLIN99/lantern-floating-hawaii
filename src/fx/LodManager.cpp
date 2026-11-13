#include "fx/LodManager.h"

#include "sim/LanternSim.h"

#include <algorithm>
#include <cmath>

namespace fx {

namespace {

float rampToward(float value, float target, float step) {
    if (value < target) return std::min(value + step, target);
    if (value > target) return std::max(value - step, target);
    return value;
}

void snapToTarget(LodManager::State& st) {
    st.nearW = st.target == LodManager::Tier::Near ? 1.0f : 0.0f;
    st.midW = st.target == LodManager::Tier::Mid ? 1.0f : 0.0f;
    st.farW = st.target == LodManager::Tier::Far ? 1.0f : 0.0f;
}

} // namespace

float LodManager::nearWeight(int lantern) const {
    if (lantern < 0 || lantern >= static_cast<int>(state_.size())) return 0.0f;
    return state_[static_cast<size_t>(lantern)].nearW;
}

float LodManager::midWeight(int lantern) const {
    if (lantern < 0 || lantern >= static_cast<int>(state_.size())) return 0.0f;
    return state_[static_cast<size_t>(lantern)].midW;
}

float LodManager::farWeight(int lantern) const {
    if (lantern < 0 || lantern >= static_cast<int>(state_.size())) return 0.0f;
    return state_[static_cast<size_t>(lantern)].farW;
}

void LodManager::sync(const sim::LanternSim& lanterns, const Params& params, glm::vec3 cameraPos) {
    const std::vector<sim::Lantern>& ls = lanterns.lanterns();
    const bool grew = ls.size() > state_.size();
    state_.resize(ls.size());
    order_.clear();
    order_.reserve(ls.size());
    for (size_t i = 0; i < ls.size(); ++i) {
        const glm::vec3 d = ls[i].pos - cameraPos;
        order_.emplace_back(glm::dot(d, d), static_cast<int>(i));
    }
    std::sort(order_.begin(), order_.end());

    const int nearN = std::max(params.lod.nearCount, 0);
    const int midN = std::max(params.lod.midCount, 0);
    stats_.targetNear = stats_.targetMid = stats_.targetFar = 0;

    for (size_t k = 0; k < order_.size(); ++k) {
        const int i = order_[k].second;
        State& st = state_[static_cast<size_t>(i)];
        const sim::Lantern& l = ls[static_cast<size_t>(i)];
        const bool respawned = st.seed != l.seed;
        if (respawned) {
            st = State{};
            st.seed = l.seed;
        }
        if (static_cast<int>(k) < nearN) {
            st.target = Tier::Near;
            ++stats_.targetNear;
        } else if (static_cast<int>(k) < nearN + midN) {
            st.target = Tier::Mid;
            ++stats_.targetMid;
        } else {
            st.target = Tier::Far;
            ++stats_.targetFar;
        }
        // Snap on respawn, and on the first sync after the vector grew into a default-constructed slot.
        if (respawned || (grew && st.nearW == 0.0f && st.midW == 0.0f && st.farW == 1.0f &&
                          st.target != Tier::Far)) {
            snapToTarget(st);
        }
    }
}

void LodManager::step(float dt, const Params::Lod& lod) {
    const float step = dt / std::max(lod.blendTime, 1e-3f);
    stats_.nearCount = stats_.midCount = stats_.farCount = 0;
    for (State& st : state_) {
        const float nearT = st.target == Tier::Near ? 1.0f : 0.0f;
        const float midT = st.target == Tier::Mid ? 1.0f : 0.0f;
        const float farT = st.target == Tier::Far ? 1.0f : 0.0f;
        st.nearW = rampToward(st.nearW, nearT, step);
        st.midW = rampToward(st.midW, midT, step);
        st.farW = rampToward(st.farW, farT, step);
        if (st.nearW > 0.0f) ++stats_.nearCount;
        if (st.midW > 0.0f) ++stats_.midCount;
        if (st.farW > 0.0f) ++stats_.farCount;
    }
}

} // namespace fx
