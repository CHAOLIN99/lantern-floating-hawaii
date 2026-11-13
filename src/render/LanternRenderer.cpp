#include "render/LanternRenderer.h"

#include "gfx/GLCheck.h"
#include "gfx/Shader.h"
#include "render/DebugLines.h"
#include "render/LightManager.h"
#include "render/SkyRenderer.h"
#include "sim/Hash.h"
#include "sim/LanternShape.h"
#include "sim/LanternSim.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace render {

namespace {

namespace shape = sim::lantern_shape;

// Material ids, matching LANTERN_MAT_* in shaders/common/lantern.glsl.
constexpr float kMatFloat = 0.0f;
constexpr float kMatFrame = 1.0f;
constexpr float kMatPaper = 2.0f;
constexpr float kMatCandle = 3.0f;

constexpr uint32_t kTintSalt = 0x68e31da4u;
constexpr uint32_t kGlowSalt = 0xb5297a4du;
constexpr uint32_t kPatternSalt = 0x1b56c4e9u;

constexpr int kCircleSegments = 24;
constexpr float kCircleLift = 0.06f; // m above the float bottom, so wave crests rarely hide the circle
const glm::vec3 kCircleColor{0.2f, 1.0f, 0.3f};
const glm::vec3 kCircleOverlapColor{1.0f, 0.15f, 0.1f};

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::vec2 part; // x: material id, y: paper panel index
};

struct MeshData {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;

    // Quad centered at c spanning +-u and +-v, facing n = normalize(cross(u, v)) (counter-clockwise).
    // uv runs 0..1 along u and v; flipU mirrors it so both sides of a panel share one mapping.
    void quad(glm::vec3 c, glm::vec3 u, glm::vec3 v, glm::vec2 part, bool flipU = false) {
        const glm::vec3 n = glm::normalize(glm::cross(u, v));
        const auto base = static_cast<uint32_t>(verts.size());
        const glm::vec2 corners[4] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
        for (const glm::vec2& k : corners) {
            const float uu = 0.5f + 0.5f * (flipU ? -k.x : k.x);
            verts.push_back({c + u * k.x + v * k.y, n, glm::vec2(uu, 0.5f + 0.5f * k.y), part});
        }
        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }

    void box(glm::vec3 mn, glm::vec3 mx, float material) {
        const glm::vec3 c = 0.5f * (mn + mx);
        const glm::vec3 h = 0.5f * (mx - mn);
        const glm::vec2 part(material, 0.0f);
        const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
        quad(c + X * h.x, -Z * h.z, Y * h.y, part);
        quad(c - X * h.x, Z * h.z, Y * h.y, part);
        quad(c + Z * h.z, X * h.x, Y * h.y, part);
        quad(c - Z * h.z, -X * h.x, Y * h.y, part);
        quad(c + Y * h.y, X * h.x, -Z * h.z, part);
        quad(c - Y * h.y, X * h.x, Z * h.z, part);
    }
};

// Box spanning a and b on each axis in either order.
void orderedBox(MeshData& m, glm::vec3 a, glm::vec3 b, float material) {
    m.box(glm::min(a, b), glm::max(a, b), material);
}

void createMesh(gfx::Mesh& mesh, const MeshData& m) {
    mesh.create(GL_TRIANGLES, m.verts.data(), m.verts.size() * sizeof(Vertex), sizeof(Vertex),
                {{0, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, pos)},
                 {1, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, normal)},
                 {2, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv)},
                 {3, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, part)}},
                m.idx.data(), m.idx.size());
}

} // namespace

glm::mat4 lanternModel(const sim::Lantern& l) {
    glm::mat4 model = glm::translate(glm::mat4(1.0f), l.pos) * glm::mat4_cast(l.orientation);
    model = glm::rotate(model, l.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::scale(model, glm::vec3(l.size));
}

float lanternGlow(const sim::Lantern& l, const Params::LanternLook& look) {
    // §5.5: the paper glow follows the candle's flicker, smoothed over ~50 ms.
    return (1.0f + look.glowVariation * (2.0f * sim::hash01(l.seed ^ kGlowSalt) - 1.0f)) * l.flicker.glow;
}

LanternRenderer::~LanternRenderer() {
    if (instanceVbo_) glDeleteBuffers(1, &instanceVbo_);
}

bool LanternRenderer::init(gfx::ShaderLibrary& shaders) {
    glGenBuffers(1, &instanceVbo_);
    buildMeshes();
    shader_ = &shaders.create("lantern.vert", "lantern.frag");
    SkyRenderer::attach(*shader_);
    LightManager::attach(*shader_);
    return shader_->valid();
}

// Unit lantern (size 1): origin at the float's bottom center, +Y up.
void LanternRenderer::buildMeshes() {
    const float fh = shape::kFloatHeight;
    const float fw = 0.5f * shape::kFloatWidth;
    const float bw = 0.5f * shape::kBodyWidth;
    const float beam = shape::kBeamWidth;
    const float y0 = fh;
    const float y1 = fh + shape::kBodyHeight;

    MeshData solid;
    solid.box(glm::vec3(-fw, 0.0f, -fw), glm::vec3(fw, fh, fw), kMatFloat);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) { // corner posts
            const glm::vec3 outer(sx * bw, y0, sz * bw);
            orderedBox(solid, outer, glm::vec3(sx * (bw - beam), y1, sz * (bw - beam)), kMatFrame);
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        for (const float y : {y0, y1 - beam}) { // bottom and top rails
            orderedBox(solid, glm::vec3(-bw, y, s * bw), glm::vec3(bw, y + beam, s * (bw - beam)), kMatFrame);
            orderedBox(solid, glm::vec3(s * bw, y, -(bw - beam)), glm::vec3(s * (bw - beam), y + beam, bw - beam),
                       kMatFrame);
        }
    }
    // Dark wax candle on the float, top just below the wick so the flame has a visible source.
    {
        const float cr = shape::kCandleRadius;
        const float cTop = shape::kCandleHeight - shape::kCandleTopGap;
        solid.box(glm::vec3(-cr, fh, -cr), glm::vec3(cr, std::max(cTop, fh + 0.01f), cr), kMatCandle);
    }
    createMesh(solid_, solid);

    // Paper: the 4 inward-facing quads first, then the 4 outward-facing ones (see the class comment).
    MeshData paper;
    const float pw = bw - shape::kPaperInset;
    const glm::vec3 Y(0.0f, 1.0f, 0.0f);
    const glm::vec3 halfV = Y * (0.5f * (y1 - y0));
    const glm::vec3 sides[4] = {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}};
    for (int outward = 0; outward < 2; ++outward) {
        for (int p = 0; p < 4; ++p) {
            const glm::vec3 n = sides[p];
            const glm::vec3 c = n * pw + Y * (0.5f * (y0 + y1));
            const glm::vec3 u = glm::cross(Y, n) * pw; // left to right seen from outside
            const glm::vec2 part(kMatPaper, static_cast<float>(p));
            if (outward) {
                paper.quad(c, u, halfV, part);
            } else {
                paper.quad(c, -u, halfV, part, true);
            }
        }
    }
    createMesh(paper_, paper);

    const auto stride = static_cast<GLsizei>(sizeof(Instance));
    for (gfx::Mesh* mesh : {&solid_, &paper_}) {
        mesh->setInstanceAttribs(instanceVbo_, stride,
                                 {{4, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, model)},
                                  {5, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, model) + sizeof(glm::vec4)},
                                  {6, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, model) + 2 * sizeof(glm::vec4)},
                                  {7, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, model) + 3 * sizeof(glm::vec4)},
                                  {8, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, tintGlow)},
                                  {9, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, misc)}});
    }
}

void LanternRenderer::prepare(const RenderContext& ctx) {
    const std::vector<sim::Lantern>& lanterns = ctx.lanterns.lanterns();
    const Params::LanternLook& look = ctx.params.lanternLook;

    order_.clear();
    for (size_t i = 0; i < lanterns.size(); ++i) {
        const sim::Lantern& l = lanterns[i];
        if (l.fade <= 0.0f) continue;
        const glm::vec3 center = l.pos + glm::vec3(0.0f, 0.5f * shape::kBodyHeight * l.size, 0.0f);
        const glm::vec3 d = center - ctx.cameraPos;
        order_.emplace_back(glm::dot(d, d), static_cast<uint32_t>(i));
    }
    std::sort(order_.begin(), order_.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

    instances_.clear();
    for (const auto& entry : order_) {
        const sim::Lantern& l = lanterns[entry.second];
        const glm::vec3 tint = glm::mix(look.paperCream, look.paperOrange, sim::hash01(l.seed ^ kTintSalt));
        instances_.push_back({lanternModel(l), glm::vec4(tint, lanternGlow(l, look)),
                              glm::vec4(l.fade, sim::hash01(l.seed ^ kPatternSalt), 0.0f, 0.0f)});
    }

    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    const auto bytes = static_cast<GLsizeiptr>(instances_.size() * sizeof(Instance));
    glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_STREAM_DRAW); // orphan last frame's data
    if (bytes > 0) GL_CHECK(glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, instances_.data()));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void LanternRenderer::setUniforms(const RenderContext& ctx, bool ditherFade) {
    const Params::LanternLook& look = ctx.params.lanternLook;
    shader_->use();
    shader_->set("uViewProj", ctx.viewProj);
    shader_->set("uClipPlane", ctx.clipPlane);
    shader_->set("uCameraPos", ctx.cameraPos);
    shader_->set("uFogDensity", ctx.params.rendering.fogDensity);
    shader_->set("uLightHeight", ctx.params.lights.height);
    shader_->set("uLightsOnLanterns", ctx.params.lights.onLanterns);
    shader_->set("uGroundColor", ctx.params.rendering.waterDeepColor);
    shader_->set("uDitherFade", ditherFade ? 1 : 0);
    shader_->set("uCandleHeight", shape::kCandleHeight);
    shader_->set("uCandleBase", shape::kFloatHeight);
    shader_->set("uCandleRadius", shape::kCandleRadius);
    shader_->set("uCandleColor", look.candleColor * look.glow);
    shader_->set("uGlowRadius", look.glowRadius);
    shader_->set("uPaperAlpha", look.paperAlpha);
    shader_->set("uPaperAlphaNearFlame", look.paperAlphaNearFlame);
    shader_->set("uFlameWindow", look.flameWindow);
    shader_->set("uFlameSpotBoost", look.flameSpotBoost);
    shader_->set("uPaperAlbedo", look.paperAlbedo);
    shader_->set("uFibre", look.fibre);
    shader_->set("uTextChance", look.textChance);
    shader_->set("uFloatColor", look.floatColor);
    shader_->set("uFrameColor", look.frameColor);
    shader_->set("uCandleWaxColor", look.candleWaxColor);
    shader_->set("uAmbient", look.ambient);
    shader_->set("uSunDiffuse", look.sunDiffuse);
    shader_->set("uCandleOnWood", look.candleOnWood);
}

int LanternRenderer::drawSolid(const RenderContext& ctx) {
    if (instances_.empty() || !shader_->valid()) return 0;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    setUniforms(ctx, true);
    solid_.drawInstanced(static_cast<GLsizei>(instances_.size()));
    glDisable(GL_CULL_FACE);
    return 1;
}

// The paper index buffer holds the 4 inward-facing quads, then the 4 outward-facing ones; with back-face
// culling the first half draws each lantern's far walls (seen from inside), the second its near walls.
int LanternRenderer::drawPaper(const RenderContext& ctx, PaperSide side) {
    if (instances_.empty() || !shader_->valid()) return 0;
    const bool far = side == PaperSide::Far;
    const GLsizei half = paper_.count() / 2;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(far ? GL_TRUE : GL_FALSE);
    glEnable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    // Alpha accumulates as coverage ("over"), which the reflection target needs.
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    setUniforms(ctx, far);
    paper_.drawInstancedRange(far ? 0 : half, half, static_cast<GLsizei>(instances_.size()));
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    return 1;
}

void LanternRenderer::addCollisionCircles(const RenderContext& ctx, DebugLines& lines) const {
    const std::vector<sim::Lantern>& lanterns = ctx.lanterns.lanterns();
    const float radiusScale = ctx.params.lanternPhysics.collisionRadius;
    constexpr float kStep = 6.28318530718f / kCircleSegments;
    for (size_t i = 0; i < lanterns.size(); ++i) {
        const sim::Lantern& l = lanterns[i];
        const glm::vec3 color = ctx.lanterns.overlapping(i) ? kCircleOverlapColor : kCircleColor;
        const float r = radiusScale * l.size;
        const glm::vec3 c = l.pos + glm::vec3(0.0f, kCircleLift, 0.0f);
        for (int s = 0; s < kCircleSegments; ++s) {
            const float a0 = kStep * static_cast<float>(s);
            const float a1 = kStep * static_cast<float>(s + 1);
            lines.add(c + r * glm::vec3(std::cos(a0), 0.0f, std::sin(a0)),
                      c + r * glm::vec3(std::cos(a1), 0.0f, std::sin(a1)), color);
        }
    }
}

} // namespace render
