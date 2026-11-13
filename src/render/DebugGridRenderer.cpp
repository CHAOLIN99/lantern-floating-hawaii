#include "render/DebugGridRenderer.h"

#include "gfx/Shader.h"

#include <cmath>
#include <cstddef>
#include <vector>

namespace render {

namespace {

struct GridVertex {
    glm::vec3 pos;
    glm::vec3 color;
};

} // namespace

bool DebugGridRenderer::init(gfx::ShaderLibrary& shaders, const Params::Rendering& r) {
    const int half = static_cast<int>(std::round(r.gridExtent / r.gridSpacing));
    const float e = static_cast<float>(half) * r.gridSpacing;
    const glm::vec3 minor(0.10f), major(0.30f), xAxis(0.9f, 0.15f, 0.1f), zAxis(0.1f, 0.3f, 0.9f);

    std::vector<GridVertex> v;
    v.reserve(static_cast<size_t>(half * 2 + 1) * 4 + 2);
    for (int i = -half; i <= half; ++i) {
        const float c = static_cast<float>(i) * r.gridSpacing;
        const glm::vec3 color = (i % 10 == 0) ? major : minor;
        v.push_back({{c, 0.0f, -e}, i == 0 ? zAxis : color});
        v.push_back({{c, 0.0f, e}, i == 0 ? zAxis : color});
        v.push_back({{-e, 0.0f, c}, i == 0 ? xAxis : color});
        v.push_back({{e, 0.0f, c}, i == 0 ? xAxis : color});
    }
    const glm::vec3 yAxis(0.2f, 0.85f, 0.2f);
    v.push_back({{0.0f, 0.0f, 0.0f}, yAxis});
    v.push_back({{0.0f, 2.0f, 0.0f}, yAxis});

    mesh_.create(GL_LINES, v.data(), v.size() * sizeof(GridVertex), sizeof(GridVertex),
                 {{0, 3, GL_FLOAT, GL_FALSE, offsetof(GridVertex, pos)},
                  {1, 3, GL_FLOAT, GL_FALSE, offsetof(GridVertex, color)}});

    shader_ = &shaders.create("debug_lines.vert", "debug_lines.frag");
    return shader_->valid();
}

int DebugGridRenderer::draw(const RenderContext& ctx) {
    if (!shader_->valid()) return 0;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader_->use();
    shader_->set("uViewProj", ctx.viewProj);
    shader_->set("uCameraPos", ctx.cameraPos);
    shader_->set("uFadeDistance", ctx.params.rendering.gridFadeDistance);
    mesh_.draw();
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    return 1;
}

} // namespace render
