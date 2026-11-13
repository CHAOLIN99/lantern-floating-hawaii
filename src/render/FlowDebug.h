#pragma once

#include "gfx/Framebuffer.h"
#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <vector>

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace sim {
class FlowField;
}

namespace render {

struct FlowCheckResult {
    static constexpr float kTolerance = 1e-4f; // m/s

    bool valid = false;
    float time = 0.0f;     // sim time of the check
    int points = 0;
    float maxError = 0.0f; // max |CPU current - GLSL current|, m/s
    float maxSpeed = 0.0f; // largest current among the points, m/s (for scale)

    bool passed() const { return valid && maxError < kTolerance; }
};

// Flow-field debug tools (§5.2): an arrow grid of the current on the water, evaluated on the GPU
// with common/flow.glsl, and a check that the GLSL current matches sim::FlowField at random points.
class FlowDebug {
public:
    static constexpr int kCheckPoints = 256;

    FlowDebug() = default;
    ~FlowDebug();
    FlowDebug(const FlowDebug&) = delete;
    FlowDebug& operator=(const FlowDebug&) = delete;

    bool init(gfx::ShaderLibrary& shaders);
    // Sets the uniforms declared in common/flow.glsl on a bound shader.
    static void setFlowUniforms(gfx::Shader& shader, const sim::FlowField& flow, float t);

    // Arrow grid around the view (depth test on, no depth write). Returns the draw-call count.
    int drawArrows(const RenderContext& ctx);
    int arrowCount() const { return arrowCount_; }

    void requestCheck() { pending_ = true; }
    bool checkPending() const { return pending_; }
    // Runs a requested check. Changes the framebuffer binding and viewport; `scene` is bound again on return.
    void runCheck(const RenderContext& ctx, const gfx::Framebuffer& scene);
    const FlowCheckResult& checkResult() const { return result_; }

private:
    GLuint vao_ = 0;     // empty VAO for the attribute-less arrow and check draws
    GLuint pointTex_ = 0; // kCheckPoints x 1 RG32F query positions
    gfx::Framebuffer target_; // kCheckPoints x 1 RGBA32F, one texel per point
    gfx::Shader* arrowShader_ = nullptr;
    gfx::Shader* checkShader_ = nullptr;
    int arrowCount_ = 0;
    bool pending_ = false;
    unsigned runs_ = 0;
    FlowCheckResult result_;
};

} // namespace render
