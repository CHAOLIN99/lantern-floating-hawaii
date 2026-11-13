#pragma once

#include <glad/gl.h>

#include <array>

namespace gfx {

// Measures GPU time of a section with GL_TIME_ELAPSED queries. Results are read a few frames
// later without stalling; only one GpuTimer may be active (between begin/end) at a time.
class GpuTimer {
public:
    GpuTimer() = default;
    ~GpuTimer();
    GpuTimer(const GpuTimer&) = delete;
    GpuTimer& operator=(const GpuTimer&) = delete;

    void begin();
    void end();

    float lastMs() const { return lastMs_; }
    float smoothedMs() const { return smoothedMs_; }

private:
    static constexpr int kRing = 4;
    static constexpr float kSmoothing = 0.05f; // EMA weight of each new sample

    void collect(int slot);

    std::array<GLuint, kRing> queries_{};
    std::array<bool, kRing> pending_{};
    int slot_ = 0;
    bool active_ = false;
    bool created_ = false;
    float lastMs_ = 0.0f;
    float smoothedMs_ = 0.0f;
};

} // namespace gfx
