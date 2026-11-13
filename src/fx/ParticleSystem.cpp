#include "fx/ParticleSystem.h"

#include <algorithm>

namespace fx {

void ParticleSystem::setCapacity(int capacity) {
    const auto n = static_cast<size_t>(std::max(capacity, 0));
    if (n == pool_.size()) return;
    pool_.assign(n, Particle{});
    free_.reserve(n);
    alive_.reserve(n);
    clear();
}

void ParticleSystem::clear() {
    alive_.clear();
    free_.clear();
    // Hand out low slots first.
    for (size_t i = pool_.size(); i > 0; --i) free_.push_back(static_cast<uint32_t>(i - 1));
}

Particle* ParticleSystem::emit() {
    if (free_.empty()) {
        ++dropped_;
        return nullptr;
    }
    const uint32_t slot = free_.back();
    free_.pop_back();
    alive_.push_back(slot);
    ++emitted_;
    Particle& p = pool_[slot];
    p = Particle{};
    return &p;
}

void ParticleSystem::clearType(ParticleType type) {
    size_t i = 0;
    while (i < alive_.size()) {
        const uint32_t slot = alive_[i];
        if (pool_[slot].type != type) {
            ++i;
            continue;
        }
        ++culled_;
        free_.push_back(slot);
        alive_[i] = alive_.back();
        alive_.pop_back();
    }
}

} // namespace fx
