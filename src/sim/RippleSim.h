#pragma once

// Interactive ripple height field (Tessendorf iWave / ocean realism Step 6). The field itself lives
// on the GPU; the CPU keeps a block-averaged copy for buoyancy. GLSL twin of RippleFrame::weight and
// RippleHeights::height: shaders/common/ripple.glsl (rippleWeight, rippleHeight); change both together.

#include "Params.h"
#include "gfx/Framebuffer.h"
#include "gfx/GpuTimer.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <vector>

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace sim {

class LanternSim;

// Where the ripple texture lies in the world, and the part of it that is shown and felt: a disc
// around a point that follows the camera continuously. The disc always stays inside the field's
// interior (away from the absorbing edges), whichever way the field last re-centered, so a re-center
// never changes the visible surface.
struct RippleFrame {
    glm::vec2 origin{0.0f};     // world XZ of the field's min corner, m (texel (i, j) covers origin + [i, i + 1) * cellSize)
    float cellSize = 0.0f;      // m per texel
    int resolution = 0;         // texels per side
    glm::vec2 fadeCenter{0.0f}; // center of the visible disc, world XZ
    float fadeInner = 0.0f;     // full strength within this radius, m
    float fadeOuter = 0.0f;     // zero beyond this radius, m

    // GLSL: rippleWeight.
    float weight(glm::vec2 xz) const;
};

// CPU copy of the field, block-averaged to kSize x kSize and read back one frame late.
class RippleHeights {
public:
    static constexpr int kSize = 64;

    // Visible ripple height at world XZ (bilinear between block centers, times the frame's weight);
    // 0 when there is no valid copy. GLSL: rippleHeight (which reads the full-resolution field).
    float height(glm::vec2 xz) const;
    bool valid() const { return valid_; }
    const RippleFrame& frame() const { return frame_; }

private:
    friend class RippleSim;
    std::array<float, kSize * kSize> h_{}; // row-major, row j = z
    RippleFrame frame_;
    bool valid_ = false;
};

struct RippleStats {
    float courant = 0.0f;       // ω_max · dt (Nyquist gravity wave); should stay well below ~2
    float speed = 0.0f;         // phase speed √(g/k) at λ = 4·dx, m/s (reference, not a hard limit)
    bool limited = false;       // ω_max · dt exceeded the soft stability threshold
    int steps = 0;              // fixed steps run this frame
    long long stepsEver = 0;
    int lanternSplats = 0;      // splats drawn this frame
    int mouseSplats = 0;
    long long mouseSplatsEver = 0;
    int recenters = 0;
    float gpuMs = 0.0f;         // smoothed GPU time of the ripple passes
    float readbackMs = 0.0f;    // CPU time to map and copy the last readback
    long long readbacks = 0;    // readbacks collected
    long long readbackSkips = 0; // frames whose readback was not ready yet (interactive mode only)
    float maxAbs = 0.0f;        // max |h| of the last read-back copy (block-averaged), m
};

// Result of the re-centering check (CLI --ripple-check, panel button).
struct RippleShiftCheck {
    static constexpr float kTolerance = 1e-6f; // m
    bool valid = false;
    glm::ivec2 shift{0};        // texels the field content moved
    float maxCopyError = 0.0f;  // overlapping texels: |after - before at the same world position|
    float maxExposed = 0.0f;    // newly exposed texels: |after| (must be 0)
    float maxVisibleError = 0.0f; // visible (weighted) height at points in the disc, before vs. after
    int visiblePoints = 0;
    float maxAbsBefore = 0.0f;  // full-resolution max |h| before the shift, m
    bool passed() const {
        return valid && maxCopyError <= kTolerance && maxExposed <= kTolerance && maxVisibleError <= kTolerance;
    }
};

// GPU iWave ripple simulation: h_new = (h·(2−αΔt) − h_prev − gΔt²·(G∗h)) / (1+αΔt) on a ping-pong
// pair of RG32F textures (R = h, G = h_prev). Splats (lanterns, mouse) are velocity impulses
// accumulated into an R16F texture and added as δv·Δt on the first few steps of a frame.
class RippleSim {
public:
    static constexpr int kResolution = 512;
    static constexpr float kFieldSize = 32.0f; // m (6.25 cm texels)
    static constexpr float kCellSize = kFieldSize / static_cast<float>(kResolution);
    static constexpr int kEdgeTexels = 16;     // absorbing border
    static constexpr int kKernelRadius = 6;    // Tessendorf P = 6 → 13×13
    static constexpr int kKernelWidth = 2 * kKernelRadius + 1;
    static constexpr int kKernelTaps = kKernelWidth * kKernelWidth;
    static constexpr float kMaxOmegaDt = 1.5f; // soft stability ceiling on ω_max · dt
    static constexpr int kMaxQueuedSplats = 64;

    RippleSim() = default;
    ~RippleSim();
    RippleSim(const RippleSim&) = delete;
    RippleSim& operator=(const RippleSim&) = delete;

    bool init(gfx::ShaderLibrary& shaders);

    // Queues a splat (peak integrated depth `amount`, m; negative = depression) for the next update.
    // Converted to a velocity impulse when drawn.
    void addSplat(glm::vec2 xz, float sigma, float amount);
    // Takes the oldest finished readback as the CPU copy (one frame late). With `wait`, blocks until
    // it is ready (deterministic --screenshot runs); otherwise it keeps the old copy if not.
    void collectReadback(const Params::Ripples& p, bool wait);
    // §8 step 2: re-centers on the camera, splats the lanterns and queued splats, runs `steps` fixed
    // steps of `dt`, then starts the downsampled readback.
    void update(const Params::Ripples& p, const LanternSim& lanterns, glm::vec3 cameraPos, glm::vec3 cameraForward,
                int steps, float dt);

    bool active() const { return active_; } // enabled and simulated (the water should sample it)
    GLuint texture() const { return state_[cur_].colorTexture(); }
    const RippleFrame& frame() const { return frame_; }
    const RippleHeights& heights() const { return heights_; }
    const RippleStats& stats() const { return stats_; }
    // Binds the field to texture `unit` and sets the uniforms of common/ripple.glsl on the bound
    // `shader`. With `enabled` false (or the field inactive) the shader ignores the ripples.
    void setUniforms(gfx::Shader& shader, int unit, bool enabled) const;
    // Nyquist gravity-wave angular frequency √(g · π / dx); used for the soft stability readout.
    static float maxOmega(float gravity) {
        return std::sqrt(std::max(gravity, 0.0f) * static_cast<float>(3.14159265358979323846) / kCellSize);
    }

    // Moves the field content by `shift` texels through the same path as a camera re-center and
    // compares the full-resolution field before and after (stalls; for checks only).
    RippleShiftCheck checkShift(glm::ivec2 shift);
    // Full-resolution max |h| (stalls; for the --screenshot summary).
    float readMaxAbs();
    // Renders a color preview of the field (red up, blue down, rings of the visible disc) and
    // returns its texture.
    GLuint renderPreview(const Params::Ripples& p);

private:
    struct Readback {
        GLuint pbo = 0;
        GLsync fence = nullptr;
        RippleFrame frame;
    };
    static constexpr int kReadbackSlots = 3;
    static constexpr int kBlock = kResolution / RippleHeights::kSize;

    void rebuildKernel(float capillaryLength);
    void place(const Params::Ripples& p, glm::vec3 cameraPos, glm::vec3 cameraForward);
    void recenter(glm::ivec2 newCenterCells);
    void clearState();
    int drawSplats(const Params::Ripples& p, const LanternSim& lanterns, float frameDt, float stepDt);
    void step(float dt, float alpha, float gDt2, bool addSplats);
    void startReadback();
    void readFull(std::vector<glm::vec2>& out); // RG: current and previous height
    float visibleHeight(const std::vector<glm::vec2>& field, const RippleFrame& f, glm::vec2 xz) const;

    gfx::Framebuffer state_[2]; // ping-pong RG32F
    gfx::Framebuffer splats_;   // R16F accumulator
    gfx::Framebuffer small_;    // R32F kSize x kSize block averages
    gfx::Framebuffer preview_;  // RGBA8 panel preview
    int cur_ = 0;
    GLuint splatVao_ = 0;
    GLuint splatVbo_ = 0;
    GLuint emptyVao_ = 0;
    gfx::Shader* stepShader_ = nullptr;
    gfx::Shader* splatShader_ = nullptr;
    gfx::Shader* shiftShader_ = nullptr;
    gfx::Shader* downShader_ = nullptr;
    gfx::Shader* viewShader_ = nullptr;
    gfx::GpuTimer timer_;

    std::array<float, kKernelTaps> kernel_{};
    float kernelCapillary_ = -1.0f; // last capillary length baked into kernel_

    glm::ivec2 centerCells_{0};    // field center in texels from the world origin
    bool placed_ = false;
    bool active_ = false;
    RippleFrame frame_;
    RippleHeights heights_;
    std::array<Readback, kReadbackSlots> readbacks_{};
    int nextSlot_ = 0;
    std::vector<glm::vec4> splatInstances_; // xz, sigma, velocity (m/s)
    std::vector<glm::vec4> queued_;         // xz, sigma, depth (m)
    RippleStats stats_;
};

} // namespace sim
