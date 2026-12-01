#include "render/LanternRenderer.h"

#include "gfx/GLCheck.h"
#include "gfx/Shader.h"
#include "render/DebugLines.h"
#include "render/LightManager.h"
#include "render/SkyRenderer.h"
#include "sim/Hash.h"
#include "sim/LanternShape.h"
#include "sim/LanternSim.h"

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
constexpr float kMatCord = 4.0f;
constexpr float kMatBlossom = 5.0f;
constexpr float kMatLeaf = 6.0f;

// Flower clusters heaped on the board against the paper at the two +z corners (either side of the
// cord's knot): small pale blossoms over a bed of dark leaves. Lantern sizes.
constexpr uint32_t kFlowerSalt = 0x3c6ef372u;
constexpr float kClusterRadius = 0.17f;  // mound radius in plan, around the paper corner
constexpr float kClusterHeight = 0.13f;  // mound height at its center
constexpr int kBlossomsPerCluster = 150;
constexpr int kLeavesPerCluster = 110;
constexpr float kBlossomRadiusMin = 0.005f;
constexpr float kBlossomRadiusMax = 0.010f;
constexpr glm::vec3 kLeafRadii{0.028f, 0.006f, 0.012f}; // length, thickness, width
constexpr float kLeafPitch = 1.6f;      // leaves tilt up or down by up to half this slope
constexpr float kBoardMargin = 0.02f;   // keep flowers this far inside the board's edge

constexpr int kCordSides = 6;           // tube cross-section
constexpr int kCordCornerSteps = 4;     // segments per rounded corner of the loop
constexpr int kCordTailSteps = 7;       // rings along each hanging end
constexpr float kKnotRingRadius = 1.7f; // knot wraps, in cord radii
constexpr float kKnotTubeRadius = 0.9f;
constexpr int kKnotRingSteps = 8;
constexpr float kTwoPi = 6.28318530718f;
constexpr int kBoardCornerSteps = 6; // segments per rounded board corner (plan)
constexpr int kBoardEdgeSteps = 4;   // segments across the rounded top edge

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

    // Tube of the given radius along a path (closed: the last point joins the first). uv.x is the
    // distance along the path, uv.y runs 0..1 around the tube. Open ends are left uncapped.
    void tube(const std::vector<glm::vec3>& path, bool closed, float radius, float material) {
        const size_t n = path.size();
        const size_t rings = closed ? n + 1 : n;
        const auto base = static_cast<uint32_t>(verts.size());
        float along = 0.0f;
        for (size_t i = 0; i < rings; ++i) {
            const glm::vec3 p = path[i % n];
            const glm::vec3 prev = closed ? path[(i + n - 1) % n] : path[i == 0 ? 0 : i - 1];
            const glm::vec3 next = closed ? path[(i + 1) % n] : path[i + 1 < n ? i + 1 : n - 1];
            if (i > 0) along += glm::length(p - path[(i - 1) % n]);
            const glm::vec3 t = glm::normalize(next - prev);
            const glm::vec3 up = std::abs(t.y) > 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 side = glm::normalize(glm::cross(t, up));
            const glm::vec3 up2 = glm::cross(side, t);
            for (int s = 0; s <= kCordSides; ++s) { // the seam column is duplicated for uv.y = 1
                const float k = static_cast<float>(s) / kCordSides;
                const glm::vec3 nrm = std::cos(kTwoPi * k) * side + std::sin(kTwoPi * k) * up2;
                verts.push_back({p + radius * nrm, nrm, glm::vec2(along, k), glm::vec2(material, 0.0f)});
            }
        }
        const uint32_t cols = kCordSides + 1;
        for (uint32_t i = 0; i + 1 < rings; ++i) {
            for (uint32_t s = 0; s < kCordSides; ++s) {
                const uint32_t a = base + i * cols + s;
                const uint32_t b = a + cols;
                idx.insert(idx.end(), {a, b, b + 1, a, b + 1, a + 1});
            }
        }
    }

    // Triangle wound counter-clockwise as seen from the side `facing` points to.
    void tri(uint32_t a, uint32_t b, uint32_t c, glm::vec3 facing) {
        const glm::vec3 n = glm::cross(verts[b].pos - verts[a].pos, verts[c].pos - verts[a].pos);
        if (glm::dot(n, facing) >= 0.0f) {
            idx.insert(idx.end(), {a, b, c});
        } else {
            idx.insert(idx.end(), {a, c, b});
        }
    }

    // Octahedron around c with half-axes a, b, d (smooth normals, so small ones read as round buds).
    // `variation` goes to part.y for per-piece color variation.
    void octahedron(glm::vec3 c, glm::vec3 a, glm::vec3 b, glm::vec3 d, float material, float variation) {
        const auto base = static_cast<uint32_t>(verts.size());
        const glm::vec2 part(material, variation);
        for (const glm::vec3& axis : {a, -a, b, -b, d, -d}) {
            verts.push_back({c + axis, glm::normalize(axis), glm::vec2(0.0f), part});
        }
        for (uint32_t i : {0u, 1u}) {
            for (uint32_t j : {2u, 3u}) {
                for (uint32_t k : {4u, 5u}) {
                    const glm::vec3 facing = verts[base + i].pos + verts[base + j].pos + verts[base + k].pos - 3.0f * c;
                    tri(base + i, base + j, base + k, facing);
                }
            }
        }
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

// The float: a board of the given half-width and height with corners rounded in plan and a rounded
// top edge, so it catches a soft highlight along its rim. The bottom (under water) is flat and square-edged.
void addBoard(MeshData& m, float halfWidth, float height) {
    const float rv = shape::kFloatCornerRadius;
    const float rb = shape::kFloatEdgeRadius;
    const glm::vec2 part(kMatFloat, 0.0f);
    const glm::vec3 Y(0.0f, 1.0f, 0.0f);

    // Outline in plan: (position, outward normal), counter-clockwise from above.
    std::vector<std::pair<glm::vec3, glm::vec3>> outline;
    const glm::vec2 corners[4] = {{1.0f, 1.0f}, {-1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}};
    for (int c = 0; c < 4; ++c) {
        const glm::vec2 center = corners[c] * (halfWidth - rv);
        for (int s = 0; s <= kBoardCornerSteps; ++s) {
            const float a = 0.25f * kTwoPi * (static_cast<float>(c) + static_cast<float>(s) / kBoardCornerSteps);
            const glm::vec3 n(std::cos(a), 0.0f, std::sin(a));
            outline.emplace_back(glm::vec3(center.x, 0.0f, center.y) + rv * n, n);
        }
    }
    const auto count = static_cast<uint32_t>(outline.size());

    // Side and rounded edge: one column per outline point, rows from the bottom up over the edge.
    const uint32_t rows = kBoardEdgeSteps + 2; // bottom, start of the edge, edge steps
    const auto sideBase = static_cast<uint32_t>(m.verts.size());
    for (const auto& [o, n] : outline) {
        m.verts.push_back({o, n, glm::vec2(0.0f), part});
        for (int j = 0; j <= kBoardEdgeSteps; ++j) {
            const float t = 0.25f * kTwoPi * static_cast<float>(j) / kBoardEdgeSteps;
            const glm::vec3 p = o - n * (rb * (1.0f - std::cos(t))) + Y * (height - rb + rb * std::sin(t));
            m.verts.push_back({p, n * std::cos(t) + Y * std::sin(t), glm::vec2(0.0f), part});
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t i1 = (i + 1) % count;
        for (uint32_t j = 0; j + 1 < rows; ++j) {
            const uint32_t a = sideBase + i * rows + j;
            const uint32_t b = sideBase + i1 * rows + j;
            const glm::vec3 facing = m.verts[a].normal + m.verts[b + 1].normal;
            m.tri(a, b, b + 1, facing);
            m.tri(a, b + 1, a + 1, facing);
        }
    }

    // Flat top inside the rounded edge, and the bottom: fans around their centers.
    for (const bool top : {true, false}) {
        const glm::vec3 n = top ? Y : -Y;
        const auto base = static_cast<uint32_t>(m.verts.size());
        m.verts.push_back({top ? Y * height : glm::vec3(0.0f), n, glm::vec2(0.0f), part});
        for (const auto& [o, outward] : outline) {
            m.verts.push_back({top ? o - outward * rb + Y * height : o, n, glm::vec2(0.0f), part});
        }
        for (uint32_t i = 0; i < count; ++i) m.tri(base, base + 1 + i, base + 1 + (i + 1) % count, n);
    }
}

// Two mounds of flowers on the board, centered on the paper's +z corners and kept outside the paper
// and inside the board. Leaves lie low and flat; blossoms sit near the mound's surface.
void addFlowers(MeshData& m, float bodyHalf, float boardHalf, float floatTop) {
    uint32_t counter = kFlowerSalt;
    auto rnd = [&counter]() { return sim::hash01(counter++); };
    for (int sx = -1; sx <= 1; sx += 2) {
        const glm::vec2 corner(sx * bodyHalf, bodyHalf);
        for (const bool blossom : {false, true}) {
            const int want = blossom ? kBlossomsPerCluster : kLeavesPerCluster;
            const float pad = blossom ? kBlossomRadiusMax : kLeafRadii.z;
            int placed = 0;
            for (int attempt = 0; attempt < 8 * want && placed < want; ++attempt) {
                const glm::vec2 q = corner + kClusterRadius * sim::diskPoint(rnd(), rnd());
                const float u = rnd(), v = rnd(), w = rnd(); // drawn every attempt to keep the sequence fixed
                const bool outsidePaper = std::abs(q.x) > bodyHalf + pad || q.y > bodyHalf + pad;
                const bool onBoard = std::max(std::abs(q.x), std::abs(q.y)) < boardHalf - kBoardMargin - pad;
                if (!outsidePaper || !onBoard) continue;
                const float d = glm::length(q - corner) / kClusterRadius;
                const float mound = kClusterHeight * (1.0f - d * d);
                if (blossom) {
                    const float r = kBlossomRadiusMin + (kBlossomRadiusMax - kBlossomRadiusMin) * u;
                    const glm::vec3 c(q.x, floatTop + r + mound * (0.8f + 0.2f * v), q.y);
                    m.octahedron(c, glm::vec3(r, 0.0f, 0.0f), glm::vec3(0.0f, r, 0.0f), glm::vec3(0.0f, 0.0f, r),
                                 kMatBlossom, w);
                } else {
                    const float yaw = kTwoPi * u;
                    const glm::vec3 along(std::cos(yaw), kLeafPitch * (w - 0.5f), std::sin(yaw));
                    const glm::vec3 len = glm::normalize(along) * kLeafRadii.x;
                    const glm::vec3 wide = glm::normalize(glm::cross(len, glm::vec3(0.0f, 1.0f, 0.0f))) * kLeafRadii.z;
                    const glm::vec3 thick = glm::normalize(glm::cross(wide, len)) * kLeafRadii.y;
                    const glm::vec3 c(q.x, floatTop + kLeafRadii.y + 0.9f * mound * v, q.y);
                    m.octahedron(c, len, thick, wide, kMatLeaf, w);
                }
                ++placed;
            }
        }
    }
}

// Twine tied around the bottom of the paper: a loop hugging the panels with rounded corners, a knot
// on the +z face, and two loose ends that fall onto the board.
void addCord(MeshData& m, float halfWidth, float floatTop) {
    const float r = shape::kCordRadius;
    const float y = floatTop + shape::kCordHeight;
    const float h = halfWidth + r; // cord axis, touching the paper
    const float rc = 2.0f * r;     // corner rounding
    const glm::vec2 corners[4] = {{1.0f, 1.0f}, {-1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}};
    std::vector<glm::vec3> loop;
    for (int c = 0; c < 4; ++c) {
        const glm::vec2 center = corners[c] * (h - rc);
        for (int s = 0; s <= kCordCornerSteps; ++s) {
            const float a = 0.25f * kTwoPi * (static_cast<float>(c) + static_cast<float>(s) / kCordCornerSteps);
            loop.emplace_back(center.x + rc * std::cos(a), y, center.y + rc * std::sin(a));
        }
    }
    m.tube(loop, true, r, kMatCord);

    // Knot: two wraps around the cord, side by side.
    for (int sx = -1; sx <= 1; sx += 2) {
        std::vector<glm::vec3> wrap;
        for (int s = 0; s < kKnotRingSteps; ++s) {
            const float a = kTwoPi * static_cast<float>(s) / kKnotRingSteps;
            wrap.emplace_back(sx * 1.1f * r, y + kKnotRingRadius * r * std::sin(a), h + kKnotRingRadius * r * std::cos(a));
        }
        m.tube(wrap, true, kKnotTubeRadius * r, kMatCord);
    }

    // Loose ends: drop from the knot and settle on the board, spreading apart and toward the viewer side.
    const float yRest = floatTop + r;
    for (int sx = -1; sx <= 1; sx += 2) {
        std::vector<glm::vec3> tail;
        for (int s = 0; s < kCordTailSteps; ++s) {
            const float t = static_cast<float>(s) / (kCordTailSteps - 1);
            const float drop = (1.0f - t) * (1.0f - t);
            tail.emplace_back(sx * (1.5f * r + 0.11f * t), yRest + (y - 2.0f * r - yRest) * drop,
                              h + 2.0f * r + 0.07f * t);
        }
        m.tube(tail, false, r, kMatCord);
    }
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

float lanternGlow(const sim::Lantern& l, const Params::LanternLook& look) {
    // The paper glow follows the candle's flicker, smoothed over ~50 ms.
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
    const float fo = bw - shape::kFrameInset; // frame's outer faces, just inside the paper
    const float beam = shape::kBeamWidth;
    const float y0 = fh;
    const float y1 = fh + shape::kBodyHeight;

    MeshData solid;
    addBoard(solid, fw, fh);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) { // corner posts
            const glm::vec3 outer(sx * fo, y0, sz * fo);
            orderedBox(solid, outer, glm::vec3(sx * (fo - beam), y1, sz * (fo - beam)), kMatFrame);
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        for (const float y : {y0, y1 - beam}) { // bottom and top rails
            orderedBox(solid, glm::vec3(-fo, y, s * fo), glm::vec3(fo, y + beam, s * (fo - beam)), kMatFrame);
            orderedBox(solid, glm::vec3(s * fo, y, -(fo - beam)), glm::vec3(s * (fo - beam), y + beam, fo - beam),
                       kMatFrame);
        }
    }
    // Dark wax candle on the float, top just below the wick so the flame has a visible source.
    {
        const float cr = shape::kCandleRadius;
        const float cTop = shape::kCandleHeight - shape::kCandleTopGap;
        solid.box(glm::vec3(-cr, fh, -cr), glm::vec3(cr, std::max(cTop, fh + 0.01f), cr), kMatCandle);
    }
    // Small details last: the reflection pass draws only the indices before them (see drawSolid).
    solidCoreCount_ = static_cast<GLsizei>(solid.idx.size());
    addCord(solid, bw, fh);
    addFlowers(solid, bw, fw, fh);
    createMesh(solid_, solid);

    // Paper: the 4 inward-facing quads first, then the 4 outward-facing ones (see the class comment).
    MeshData paper;
    const float pw = bw; // the paper wraps the outside of the frame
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
        instances_.push_back({sim::lanternModel(l), glm::vec4(tint, lanternGlow(l, look)),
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
    shader_->set("uFlameBloom", look.flameBloom);
    shader_->set("uFlameHeight", shape::kCandleHeight + ctx.params.fire.haloLift);
    shader_->set("uPaperAlbedo", look.paperAlbedo);
    shader_->set("uFibre", look.fibre);
    shader_->set("uTextChance", look.textChance);
    shader_->set("uFloatColor", look.floatColor);
    shader_->set("uFrameColor", look.frameColor);
    shader_->set("uCordColor", look.cordColor);
    shader_->set("uBlossomColor", look.blossomColor);
    shader_->set("uLeafColor", look.leafColor);
    shader_->set("uCandleWaxColor", look.candleWaxColor);
    shader_->set("uAmbient", look.ambient);
    shader_->set("uSunDiffuse", look.sunDiffuse);
    shader_->set("uCandleOnWood", look.candleOnWood);
    shader_->set("uWoodGrain", look.woodGrain);
    shader_->set("uWetDarkening", look.wetDarkening);
    shader_->set("uWaterline", ctx.params.lanternPhysics.draft * shape::kFloatHeight);
}

int LanternRenderer::drawSolid(const RenderContext& ctx) {
    if (instances_.empty() || !shader_->valid()) return 0;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    setUniforms(ctx, true);
    // The blurred, half-resolution reflection can't resolve the cord and flowers; leave them out there.
    const GLsizei count = ctx.mirrored ? solidCoreCount_ : solid_.count();
    solid_.drawInstancedRange(0, count, static_cast<GLsizei>(instances_.size()));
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
