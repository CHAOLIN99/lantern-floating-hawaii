#include "gfx/GpuTimer.h"

namespace gfx {

GpuTimer::~GpuTimer() {
    if (created_) glDeleteQueries(kRing, queries_.data());
}

void GpuTimer::collect(int slot) {
    if (!pending_[static_cast<size_t>(slot)]) return;
    const GLuint q = queries_[static_cast<size_t>(slot)];
    GLint available = 0;
    glGetQueryObjectiv(q, GL_QUERY_RESULT_AVAILABLE, &available);
    if (!available) return;
    GLuint64 ns = 0;
    glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);
    pending_[static_cast<size_t>(slot)] = false;
    lastMs_ = static_cast<float>(static_cast<double>(ns) * 1e-6);
    smoothedMs_ = smoothedMs_ <= 0.0f ? lastMs_ : smoothedMs_ + (lastMs_ - smoothedMs_) * kSmoothing;
}

void GpuTimer::begin() {
    if (!created_) {
        glGenQueries(kRing, queries_.data());
        created_ = true;
    }
    for (int i = 0; i < kRing; ++i) collect(i);
    // All slots still in flight: skip this frame rather than wait.
    if (pending_[static_cast<size_t>(slot_)]) return;
    glBeginQuery(GL_TIME_ELAPSED, queries_[static_cast<size_t>(slot_)]);
    active_ = true;
}

void GpuTimer::end() {
    if (!active_) return;
    glEndQuery(GL_TIME_ELAPSED);
    pending_[static_cast<size_t>(slot_)] = true;
    slot_ = (slot_ + 1) % kRing;
    active_ = false;
}

} // namespace gfx
