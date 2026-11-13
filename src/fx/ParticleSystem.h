#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace fx {

enum class ParticleType : uint8_t { Fire = 0, Smoke = 1 };

struct Particle {
    glm::vec3 pos{0.0f};  // fire: lantern-local (lantern sizes); smoke: world meters
    glm::vec3 vel{0.0f};
    float age = 0.0f;     // s
    float life = 1.0f;    // s
    float size0 = 0.0f;   // sprite diameter at birth (fire: lantern sizes; smoke: m)
    float size1 = 0.0f;   // fire: peak diameter; smoke: end-of-life diameter
    uint32_t seed = 0;
    ParticleType type = ParticleType::Fire;
    int32_t owner = -1;      // lantern index (fire local space / smoke emitter id)
    uint32_t ownerSeed = 0;  // the owner's seed at emission; a different seed means it was respawned
};

// What a particle's forces callback returns for one step.
struct ParticleForce {
    glm::vec3 accel{0.0f};
    float ageRate = 1.0f; // > 1 makes the particle age faster (fade out sooner)
};

// Fixed-size CPU particle pool (§6.1) with a free list and a dense list of live slots. Emitting,
// updating, and killing never allocate; only `setCapacity` with a new size does (and clears the pool).
class ParticleSystem {
public:
    void setCapacity(int capacity);
    void clear();

    // A slot for a new particle, or nullptr when the pool is full (counted in dropped()).
    Particle* emit();

    // One step for every live particle of `type`: acceleration from `forces(p)`, semi-implicit Euler,
    // aging, then removal when age >= life or `keep(p)` returns false (counted in culled()). Other
    // types are left alone so fire and smoke can share the pool with separate emitters.
    template <class Forces, class Keep>
    void update(float dt, ParticleType type, Forces&& forces, Keep&& keep) {
        size_t i = 0;
        while (i < alive_.size()) {
            const uint32_t slot = alive_[i];
            Particle& p = pool_[slot];
            if (p.type != type) {
                ++i;
                continue;
            }
            const ParticleForce f = forces(static_cast<const Particle&>(p));
            p.vel += f.accel * dt;
            p.pos += p.vel * dt;
            p.age += dt * f.ageRate;
            const bool expired = p.age >= p.life;
            if (expired || !keep(static_cast<const Particle&>(p))) {
                if (!expired) ++culled_;
                free_.push_back(slot);
                alive_[i] = alive_.back();
                alive_.pop_back();
                continue;
            }
            ++i;
        }
    }

    // Remove every live particle of `type` (counted as culled).
    void clearType(ParticleType type);

    template <class Fn>
    void forEach(Fn&& fn) const {
        for (const uint32_t slot : alive_) fn(pool_[slot]);
    }

    int capacity() const { return static_cast<int>(pool_.size()); }
    int alive() const { return static_cast<int>(alive_.size()); }
    long long emitted() const { return emitted_; }
    long long dropped() const { return dropped_; }
    long long culled() const { return culled_; }

private:
    std::vector<Particle> pool_;
    std::vector<uint32_t> free_;  // stack of free slots
    std::vector<uint32_t> alive_; // live slots, unordered
    long long emitted_ = 0;
    long long dropped_ = 0;
    long long culled_ = 0;
};

} // namespace fx
