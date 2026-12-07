#include "sim/RippleSim.h"

#include "gfx/GLCheck.h"
#include "gfx/GLPlatform.h"
#include "gfx/Shader.h"
#include "sim/LanternSim.h"

#include <algorithm>
#include <chrono>

namespace sim {

namespace {

constexpr int kPreviewSize = 256;          // texels of the panel preview
constexpr float kPreviewGain = 40.0f;      // preview color per meter of height (full color at 2.5 cm)
constexpr float kMinSplat = 1e-6f;         // m/s: smaller lantern velocity impulses are skipped
constexpr float kSplatExtent = 3.0f;       // RIPPLE_SPLAT_EXTENT in common/ripple.glsl
constexpr int kCheckGrid = 41;             // visible-surface sample points per axis in the shift check
// Capture runs wait this long for the readback. WebGL 2 allows no client-side wait (its maximum
// timeout is 0; the fence signals between browser tasks), so the web build never blocks.
constexpr GLuint64 kWaitTimeoutNs = gfx::kWebGL ? 0 : 1000000000ull;
constexpr double kPi = 3.14159265358979323846;

constexpr int kUnitState = 0;
constexpr int kUnitSplats = 1;

using Clock = std::chrono::steady_clock;

float smoothstep(float e0, float e1, float x) {
    if (e1 <= e0) return x < e0 ? 0.0f : 1.0f;
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Bilinear lookup between cell centers of a row-major grid (clamped at the border).
template <typename Get>
float bilinear(glm::vec2 g, int size, Get get) {
    const glm::vec2 f = glm::floor(g);
    const glm::vec2 t = g - f;
    const int x0 = std::clamp(static_cast<int>(f.x), 0, size - 1);
    const int z0 = std::clamp(static_cast<int>(f.y), 0, size - 1);
    const int x1 = std::clamp(static_cast<int>(f.x) + 1, 0, size - 1);
    const int z1 = std::clamp(static_cast<int>(f.y) + 1, 0, size - 1);
    const float a = get(x0, z0) + (get(x1, z0) - get(x0, z0)) * t.x;
    const float b = get(x0, z1) + (get(x1, z1) - get(x0, z1)) * t.x;
    return a + (b - a) * t.y;
}

} // namespace

float RippleFrame::weight(glm::vec2 xz) const {
    if (resolution <= 0) return 0.0f;
    return 1.0f - smoothstep(fadeInner, fadeOuter, glm::distance(xz, fadeCenter));
}

float RippleHeights::height(glm::vec2 xz) const {
    if (!valid_) return 0.0f;
    const float w = frame_.weight(xz);
    if (w <= 0.0f) return 0.0f;
    const float block = frame_.cellSize * static_cast<float>(frame_.resolution) / static_cast<float>(kSize);
    const glm::vec2 g = (xz - frame_.origin) / block - 0.5f;
    return w * bilinear(g, kSize, [this](int x, int z) { return h_[static_cast<size_t>(z * kSize + x)]; });
}

RippleSim::~RippleSim() {
    for (Readback& r : readbacks_) {
        if (r.fence) glDeleteSync(r.fence);
        if (r.pbo) glDeleteBuffers(1, &r.pbo);
    }
    if (splatVbo_) glDeleteBuffers(1, &splatVbo_);
    if (splatVao_) glDeleteVertexArrays(1, &splatVao_);
    if (emptyVao_) glDeleteVertexArrays(1, &emptyVao_);
}

void RippleSim::rebuildKernel(float capillaryLength) {
    // Tessendorf Interactive Water Surfaces: G(k,l) via ∫ q²(1+q²L²) e^{-σq²} J0(q r) dq, normalized
    // so G(0,0) = 1. L is capillary length in grid cells. P = 6 → 13×13.
    const double L = std::max(static_cast<double>(capillaryLength), 0.0) / static_cast<double>(kCellSize);
    const double L2 = L * L;
    constexpr double dq = 0.001;
    constexpr double sigma = 1.0;
    constexpr int samples = 10000;
    double norm = 0.0;
    for (int n = 1; n <= samples; ++n) {
        const double q2 = (static_cast<double>(n) * dq) * (static_cast<double>(n) * dq);
        norm += q2 * (1.0 + L2 * q2) * std::exp(-sigma * q2);
    }
    const double invNorm = norm > 0.0 ? 1.0 / norm : 0.0;
    for (int j = -kKernelRadius; j <= kKernelRadius; ++j) {
        for (int i = -kKernelRadius; i <= kKernelRadius; ++i) {
            const double r = std::sqrt(static_cast<double>(i * i + j * j));
            double kern = 0.0;
            for (int n = 1; n <= samples; ++n) {
                const double q = static_cast<double>(n) * dq;
                const double q2 = q * q;
                kern += q2 * (1.0 + L2 * q2) * std::exp(-sigma * q2) * ::j0(r * q);
            }
            kernel_[static_cast<size_t>((j + kKernelRadius) * kKernelWidth + (i + kKernelRadius))] =
                static_cast<float>(kern * invNorm);
        }
    }
    kernelCapillary_ = capillaryLength;
}

bool RippleSim::init(gfx::ShaderLibrary& shaders) {
    bool ok = true;
    for (gfx::Framebuffer& s : state_) ok = s.create(kResolution, kResolution, GL_RG32F, false) && ok;
    ok = splats_.create(kResolution, kResolution, GL_R16F, false) && ok;
    ok = small_.create(RippleHeights::kSize, RippleHeights::kSize, GL_R32F, false) && ok;
    if (!ok) return false;
    // The field is read with texelFetch only; nearest filtering keeps the textures complete everywhere.
    for (GLuint tex : {state_[0].colorTexture(), state_[1].colorTexture(), splats_.colorTexture()}) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    clearState();

    glGenVertexArrays(1, &emptyVao_);
    glGenVertexArrays(1, &splatVao_);
    glGenBuffers(1, &splatVbo_);
    glBindVertexArray(splatVao_);
    glBindBuffer(GL_ARRAY_BUFFER, splatVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), nullptr);
    glVertexAttribDivisor(0, 1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    const GLsizeiptr bytes = RippleHeights::kSize * RippleHeights::kSize * static_cast<GLsizeiptr>(sizeof(float));
    for (Readback& r : readbacks_) {
        glGenBuffers(1, &r.pbo);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, r.pbo);
        GL_CHECK(glBufferData(GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ));
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    stepShader_ = &shaders.create("fullscreen.vert", "ripple_step.frag");
    splatShader_ = &shaders.create("ripple_splat.vert", "ripple_splat.frag");
    shiftShader_ = &shaders.create("fullscreen.vert", "ripple_shift.frag");
    downShader_ = &shaders.create("fullscreen.vert", "ripple_downsample.frag");
    viewShader_ = &shaders.create("fullscreen.vert", "ripple_view.frag");
    return stepShader_->valid() && splatShader_->valid() && shiftShader_->valid() && downShader_->valid() &&
           viewShader_->valid();
}

void RippleSim::setUniforms(gfx::Shader& shader, int unit, bool enabled) const {
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, texture());
    shader.set("uRipple", unit);
    shader.set("uRippleEnabled", enabled && active_ ? 1 : 0);
    shader.set("uRippleField", glm::vec4(frame_.origin, frame_.cellSize, static_cast<float>(frame_.resolution)));
    shader.set("uRippleFade", glm::vec4(frame_.fadeCenter, frame_.fadeInner, frame_.fadeOuter));
}

void RippleSim::addSplat(glm::vec2 xz, float sigma, float amount) {
    if (static_cast<int>(queued_.size()) >= kMaxQueuedSplats) return;
    queued_.emplace_back(xz, std::max(sigma, kCellSize), amount);
}

void RippleSim::clearState() {
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    for (gfx::Framebuffer& s : state_) {
        s.bind();
        GL_CHECK(glClear(GL_COLOR_BUFFER_BIT));
    }
}

// The field center follows a point ahead of the camera in whole-texel jumps; the visible disc
// follows that point continuously. Its radius leaves room for the largest offset between the two
// (recenterDistance) plus the absorbing border, so it never reaches texels a jump could change.
void RippleSim::place(const Params::Ripples& p, glm::vec3 cameraPos, glm::vec3 cameraForward) {
    glm::vec2 heading(cameraForward.x, cameraForward.z);
    heading = glm::length(heading) > 1e-4f ? glm::normalize(heading) : glm::vec2(0.0f, -1.0f);
    const glm::vec2 target = glm::vec2(cameraPos.x, cameraPos.z) + heading * std::max(p.aheadDistance, 0.0f);
    const glm::ivec2 targetCells(glm::round(target / kCellSize));
    const float half = 0.5f * kFieldSize;
    const float edge = static_cast<float>(kEdgeTexels) * kCellSize;
    const float recenterDistance = std::clamp(p.recenterDistance, kCellSize, half - edge - 1.0f);

    if (!placed_) {
        centerCells_ = targetCells;
        clearState();
        placed_ = true;
    } else if (glm::distance(target, glm::vec2(centerCells_) * kCellSize) > recenterDistance) {
        recenter(targetCells);
    }
    frame_.cellSize = kCellSize;
    frame_.resolution = kResolution;
    frame_.origin = glm::vec2(centerCells_) * kCellSize - half;
    frame_.fadeCenter = target;
    frame_.fadeOuter = half - edge - recenterDistance;
    frame_.fadeInner = std::max(frame_.fadeOuter - std::max(p.fadeWidth, 1e-3f), 0.0f);
}

// Texel i of the new field is texel i + shift of the old one (same world position); texels that
// come from outside the old field start flat.
void RippleSim::recenter(glm::ivec2 newCenterCells) {
    const glm::ivec2 shift = newCenterCells - centerCells_;
    centerCells_ = newCenterCells;
    frame_.origin = glm::vec2(centerCells_) * kCellSize - 0.5f * kFieldSize;
    ++stats_.recenters;
    if (std::abs(shift.x) >= kResolution || std::abs(shift.y) >= kResolution || !shiftShader_->valid()) {
        clearState();
        return;
    }
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    state_[1 - cur_].bind();
    shiftShader_->use();
    shiftShader_->set("uState", kUnitState);
    shiftShader_->set("uShift", shift);
    glActiveTexture(GL_TEXTURE0 + kUnitState);
    glBindTexture(GL_TEXTURE_2D, state_[cur_].colorTexture());
    glBindVertexArray(emptyVao_);
    GL_CHECK(glDrawArrays(GL_TRIANGLES, 0, 3));
    glBindVertexArray(0);
    cur_ = 1 - cur_;
}

int RippleSim::drawSplats(const Params::Ripples& p, const LanternSim& lanterns, float stepDt) {
    splatInstances_.clear();
    const glm::vec2 center = glm::vec2(centerCells_) * kCellSize;
    const float interior = 0.5f * kFieldSize - static_cast<float>(kEdgeTexels) * kCellSize;
    auto inside = [&](glm::vec2 xz, float sigma) {
        const glm::vec2 d = glm::abs(xz - center);
        return std::max(d.x, d.y) + kSplatExtent * sigma < interior;
    };

    const int impulseSteps = std::max(p.impulseSteps, 1);
    const float stepDtSafe = std::max(stepDt, 1e-6f);

    if (p.lanternSplat > 0.0f) {
        for (const Lantern& l : lanterns.lanterns()) {
            if (l.fade <= 0.0f) continue;
            const glm::vec2 xz(l.pos.x, l.pos.z);
            const float sigma = std::max(p.lanternSplatRadius * l.size, kCellSize);
            // Downward lantern velocity → upward water impulse (displacement of water).
            const float vel = -p.lanternSplat * l.velY * l.fade;
            if (std::fabs(vel) < kMinSplat || !inside(xz, sigma)) continue;
            splatInstances_.emplace_back(xz, sigma, vel);
        }
    }
    stats_.lanternSplats = static_cast<int>(splatInstances_.size());
    for (const glm::vec4& s : queued_) {
        if (!inside(glm::vec2(s), s.z)) continue;
        // Depth (m) → velocity impulse (m/s) spread over impulseSteps: Σ δv·dt = depth.
        const float depth = s.w;
        const float vel = depth / (static_cast<float>(impulseSteps) * stepDtSafe);
        splatInstances_.emplace_back(s.x, s.y, s.z, vel);
        ++stats_.mouseSplats;
    }
    stats_.mouseSplatsEver += stats_.mouseSplats;
    queued_.clear();
    if (splatInstances_.empty() || !splatShader_->valid()) return 0;

    splats_.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    splatShader_->use();
    splatShader_->set("uFieldOrigin", frame_.origin);
    splatShader_->set("uFieldSize", kFieldSize);
    glBindBuffer(GL_ARRAY_BUFFER, splatVbo_);
    GL_CHECK(glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(splatInstances_.size() * sizeof(glm::vec4)),
                          splatInstances_.data(), GL_STREAM_DRAW));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(splatVao_);
    GL_CHECK(glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(splatInstances_.size())));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    return static_cast<int>(splatInstances_.size());
}

void RippleSim::step(float dt, float alpha, float gDt2, bool addSplats) {
    state_[1 - cur_].bind();
    stepShader_->use();
    stepShader_->set("uState", kUnitState);
    stepShader_->set("uSplats", kUnitSplats);
    stepShader_->set("uAddSplats", addSplats ? 1 : 0);
    stepShader_->set("uDt", dt);
    stepShader_->set("uAlpha", alpha);
    stepShader_->set("uGdt2", gDt2);
    stepShader_->set("uEdgeTexels", kEdgeTexels);
    stepShader_->set("uKernel", kernel_.data(), kKernelTaps);
    glActiveTexture(GL_TEXTURE0 + kUnitState);
    glBindTexture(GL_TEXTURE_2D, state_[cur_].colorTexture());
    glActiveTexture(GL_TEXTURE0 + kUnitSplats);
    glBindTexture(GL_TEXTURE_2D, splats_.colorTexture());
    glBindVertexArray(emptyVao_);
    GL_CHECK(glDrawArrays(GL_TRIANGLES, 0, 3));
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    cur_ = 1 - cur_;
}

void RippleSim::update(const Params::Ripples& p, const LanternSim& lanterns, glm::vec3 cameraPos,
                       glm::vec3 cameraForward, int steps, float dt) {
    stats_.steps = 0;
    stats_.lanternSplats = 0;
    stats_.mouseSplats = 0;
    const float gravity = std::max(p.gravity, 0.0f);
    const float omega = maxOmega(gravity);
    stats_.courant = omega * dt;
    stats_.limited = stats_.courant > kMaxOmegaDt;
    // Reference phase speed at λ = 4 cells (a short visible ripple).
    const float kRef = static_cast<float>(2.0 * kPi) / (4.0f * kCellSize);
    stats_.speed = kRef > 0.0f ? std::sqrt(gravity * kRef) : 0.0f;
    active_ = p.enabled && stepShader_->valid();
    if (!active_) {
        queued_.clear();
        stats_.gpuMs = 0.0f;
        return;
    }

    const float capillary = std::max(p.capillaryLength, 0.0f);
    if (std::fabs(capillary - kernelCapillary_) > 1e-6f) rebuildKernel(capillary);

    timer_.begin();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    place(p, cameraPos, cameraForward);
    if (steps > 0) {
        const int impulseSteps = std::max(p.impulseSteps, 1);
        const bool splatted = drawSplats(p, lanterns, dt) > 0;
        const float alpha = std::max(p.alpha, 0.0f);
        // Kernel is in grid units (G00=1); divide by cell size so g has SI units.
        const float gDt2 = (gravity / kCellSize) * dt * dt;
        for (int s = 0; s < steps; ++s) step(dt, alpha, gDt2, splatted && s < impulseSteps);
        stats_.steps = steps;
        stats_.stepsEver += steps;
    }
    startReadback();
    timer_.end();
    stats_.gpuMs = timer_.smoothedMs();
}

void RippleSim::startReadback() {
    Readback& r = readbacks_[static_cast<size_t>(nextSlot_)];
    if (r.fence || !downShader_->valid()) return; // every slot still in flight: skip this frame
    small_.bind();
    downShader_->use();
    downShader_->set("uState", kUnitState);
    downShader_->set("uBlock", kBlock);
    glActiveTexture(GL_TEXTURE0 + kUnitState);
    glBindTexture(GL_TEXTURE_2D, state_[cur_].colorTexture());
    glBindVertexArray(emptyVao_);
    GL_CHECK(glDrawArrays(GL_TRIANGLES, 0, 3));
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, small_.id());
    glBindBuffer(GL_PIXEL_PACK_BUFFER, r.pbo);
    // Chrome keeps a shadow of this GL_STREAM_READ buffer across fenceSync and does not drop it
    // when collectReadback copies the bytes, so the next fill would warn. Desktop does not.
    const GLsizeiptr bytes = RippleHeights::kSize * RippleHeights::kSize * static_cast<GLsizeiptr>(sizeof(float));
    gfx::reallocatePackBuffer(bytes);
    GL_CHECK(glReadPixels(0, 0, RippleHeights::kSize, RippleHeights::kSize, GL_RED, GL_FLOAT, nullptr));
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    r.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    r.frame = frame_;
    nextSlot_ = (nextSlot_ + 1) % kReadbackSlots;
}

void RippleSim::collectReadback(const Params::Ripples& p, bool wait) {
    const Clock::time_point start = Clock::now();
    bool collected = false;
    // Oldest first: nextSlot_ is the slot written longest ago.
    for (int k = 0; k < kReadbackSlots; ++k) {
        Readback& r = readbacks_[static_cast<size_t>((nextSlot_ + k) % kReadbackSlots)];
        if (!r.fence) continue;
        const GLenum status = glClientWaitSync(r.fence, wait ? GL_SYNC_FLUSH_COMMANDS_BIT : 0,
                                               wait ? kWaitTimeoutNs : 0);
        if (status != GL_ALREADY_SIGNALED && status != GL_CONDITION_SATISFIED) {
            ++stats_.readbackSkips;
            break;
        }
        glDeleteSync(r.fence);
        r.fence = nullptr;
        glBindBuffer(GL_PIXEL_PACK_BUFFER, r.pbo);
        const auto bytes = static_cast<GLsizeiptr>(heights_.h_.size() * sizeof(float));
        if (gfx::readPackBuffer(bytes, heights_.h_.data())) {
            heights_.frame_ = r.frame;
            collected = true;
            ++stats_.readbacks;
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    if (collected) {
        float m = 0.0f;
        for (float h : heights_.h_) m = std::max(m, std::fabs(h));
        stats_.maxAbs = m;
        stats_.readbackMs = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    }
    heights_.valid_ = p.enabled && p.feedLanterns && stats_.readbacks > 0;
}

void RippleSim::readFull(std::vector<glm::vec2>& out) {
    out.resize(static_cast<size_t>(kResolution) * kResolution);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, state_[cur_].id());
    GL_CHECK(glReadPixels(0, 0, kResolution, kResolution, GL_RG, GL_FLOAT, out.data()));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// CPU replica of rippleHeight (common/ripple.glsl) on a full-resolution read-back field.
float RippleSim::visibleHeight(const std::vector<glm::vec2>& field, const RippleFrame& f, glm::vec2 xz) const {
    const float w = f.weight(xz);
    if (w <= 0.0f) return 0.0f;
    const glm::vec2 g = (xz - f.origin) / f.cellSize - 0.5f;
    return w * bilinear(g, kResolution, [&field](int x, int z) { return field[static_cast<size_t>(z * kResolution + x)].x; });
}

RippleShiftCheck RippleSim::checkShift(glm::ivec2 shift) {
    RippleShiftCheck c;
    if (!active_ || !placed_) return c;
    std::vector<glm::vec2> before, after;
    readFull(before);
    const RippleFrame f0 = frame_;
    recenter(centerCells_ + shift);
    readFull(after);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    c.valid = true;
    c.shift = shift;
    for (const glm::vec2& v : before) c.maxAbsBefore = std::max(c.maxAbsBefore, std::fabs(v.x));
    for (int j = 0; j < kResolution; ++j) {
        for (int i = 0; i < kResolution; ++i) {
            const glm::vec2& a = after[static_cast<size_t>(j * kResolution + i)];
            const int si = i + shift.x, sj = j + shift.y;
            if (si < 0 || sj < 0 || si >= kResolution || sj >= kResolution) {
                c.maxExposed = std::max({c.maxExposed, std::fabs(a.x), std::fabs(a.y)});
                continue;
            }
            const glm::vec2& b = before[static_cast<size_t>(sj * kResolution + si)];
            c.maxCopyError = std::max({c.maxCopyError, std::fabs(a.x - b.x), std::fabs(a.y - b.y)});
        }
    }
    // The visible surface at fixed world points inside the disc must not change.
    for (int j = 0; j < kCheckGrid; ++j) {
        for (int i = 0; i < kCheckGrid; ++i) {
            const glm::vec2 u = glm::vec2(i, j) / static_cast<float>(kCheckGrid - 1) * 2.0f - 1.0f;
            const glm::vec2 xz = f0.fadeCenter + u * f0.fadeOuter;
            if (glm::distance(xz, f0.fadeCenter) > f0.fadeOuter) continue;
            ++c.visiblePoints;
            RippleFrame f1 = frame_;
            f1.fadeCenter = f0.fadeCenter;
            c.maxVisibleError = std::max(c.maxVisibleError,
                                         std::fabs(visibleHeight(after, f1, xz) - visibleHeight(before, f0, xz)));
        }
    }
    return c;
}

float RippleSim::readMaxAbs() {
    if (!active_) return 0.0f;
    std::vector<glm::vec2> field;
    readFull(field);
    float m = 0.0f;
    for (const glm::vec2& v : field) m = std::max(m, std::fabs(v.x));
    return m;
}

GLuint RippleSim::renderPreview(const Params::Ripples& p) {
    if (!p.enabled || !viewShader_->valid()) return 0;
    if (!preview_.matches(kPreviewSize, kPreviewSize) && !preview_.create(kPreviewSize, kPreviewSize, GL_RGBA8, false)) {
        return 0;
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    preview_.bind();
    viewShader_->use();
    setUniforms(*viewShader_, kUnitState, true);
    viewShader_->set("uGain", kPreviewGain);
    viewShader_->set("uEdgeTexels", kEdgeTexels);
    glBindVertexArray(emptyVao_);
    GL_CHECK(glDrawArrays(GL_TRIANGLES, 0, 3));
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return preview_.colorTexture();
}

} // namespace sim
