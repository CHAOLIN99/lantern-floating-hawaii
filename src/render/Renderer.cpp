#include "render/Renderer.h"

#include "fx/LodManager.h"
#include "gfx/GLCheck.h"
#include "sim/WaveModel.h"

namespace render {

namespace {

constexpr float kMarkerFadeDistance = 250.0f; // m

} // namespace

bool Renderer::init(gfx::ShaderLibrary& shaders, const Params& params) {
    lights_.init();
    bool ok = sky_.init(shaders);
    ok = shore_.init(shaders, params.shore) && ok;
    ok = water_.init(shaders, params.rendering) && ok;
    ok = lanterns_.init(shaders) && ok;
    ok = particles_.init(shaders) && ok;
    ok = grid_.init(shaders, params.rendering) && ok;
    ok = lines_.init(shaders) && ok;
    ok = waveCheck_.init(shaders) && ok;
    ok = flowDebug_.init(shaders) && ok;
    ok = reflection_.init(shaders) && ok;
    ok = post_.init(shaders) && ok;
    return ok;
}

void Renderer::render(const RenderContext& ctx, const fx::LodManager& lod) {
    if (ctx.fbWidth <= 0 || ctx.fbHeight <= 0) return; // minimized
    if (!hdr_.matches(ctx.fbWidth, ctx.fbHeight)) {
        if (!hdr_.create(ctx.fbWidth, ctx.fbHeight, GL_RGBA16F, true)) return;
        if (!post_.resize(ctx.fbWidth, ctx.fbHeight)) {
            hdr_.destroy(); // retried next frame
            return;
        }
    }
    sky_.upload(ctx.params, ctx.time);
    water_.uploadWaves(ctx.waves.makeBlock(ctx.time));
    lights_.update(ctx);
    lanterns_.prepare(ctx);
    particles_.prepare(ctx, lod);

    int draws = 0;
    GLuint reflectionTex = 0;
    stats_.reflectionGpuMs = 0.0f;
    if (ctx.params.reflection.enabled) {
        reflectionTimer_.begin();
        draws += renderReflection(ctx);
        reflectionTimer_.end();
        reflectionTex = reflection_.texture();
        stats_.reflectionGpuMs = reflectionTimer_.smoothedMs();
    }

    sceneTimer_.begin();
    hdr_.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glDepthMask(GL_TRUE);
    GL_CHECK(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    glDepthFunc(GL_LESS);

    draws += sky_.draw(ctx, fullscreen_);
    draws += shore_.drawRidge(ctx);
    draws += water_.draw(ctx, reflectionTex);
    draws += water_.drawFar(ctx);
    if (waveCheck_.pending()) {
        waveCheck_.run(ctx, water_, hdr_, fullscreen_);
        draws += WaveCheck::kPoints + 1;
    }
    if (flowDebug_.checkPending()) {
        flowDebug_.runCheck(ctx, hdr_);
        draws += 1;
    }
    draws += lanterns_.drawSolid(ctx);
    draws += shore_.drawLights(ctx);
    // Paper far → fire → far glow → paper near → smoke. Soft particles sample a depth copy.
    draws += lanterns_.drawPaper(ctx, LanternRenderer::PaperSide::Far);
    const bool needDepth =
        particles_.fireCount() > 0 || particles_.farGlowCount() > 0 || particles_.smokeCount() > 0;
    if (needDepth) copyDepth(ctx);
    const GLuint depth = depthCopy_.depthTexture();
    draws += particles_.drawFire(ctx, depth);
    draws += particles_.drawFarGlow(ctx, depth);
    draws += lanterns_.drawPaper(ctx, LanternRenderer::PaperSide::Near);
    // Smoke after the near paper so wisps rising from the top opening stay visible.
    if (particles_.smokeCount() > 0) {
        copyDepth(ctx); // include near paper in the soft-particle depth
        draws += particles_.drawSmoke(ctx, depthCopy_.depthTexture());
    }
    if (ctx.params.rendering.showGrid) draws += grid_.draw(ctx);

    lines_.clear();
    if (ctx.params.waves.showMarkers) waveCheck_.addMarkers(ctx, lines_);
    if (ctx.params.lanternPhysics.showCollisionCircles) lanterns_.addCollisionCircles(ctx, lines_);
    trails_.update(ctx);
    if (ctx.params.flow.showTrails) trails_.addLines(ctx, lines_);
    draws += lines_.draw(ctx, kMarkerFadeDistance);
    stats_.flowArrows = 0;
    if (ctx.params.flow.showArrows) {
        draws += flowDebug_.drawArrows(ctx);
        stats_.flowArrows = flowDebug_.arrowCount();
    }
    glDisable(GL_DEPTH_TEST);
    sceneTimer_.end();

    postTimer_.begin();
    // Bloom runs at scene size; the final composite writes the full output (canvas) size.
    draws += post_.apply(hdr_, ctx.params.rendering, fullscreen_, ctx.outWidth, ctx.outHeight);
    postTimer_.end();

    stats_.drawCalls = draws;
    stats_.sceneGpuMs = sceneTimer_.smoothedMs();
    stats_.postGpuMs = postTimer_.smoothedMs();
    stats_.waterVertices = water_.vertexCount();
    stats_.waterTriangles = water_.triangleCount();
    stats_.lanternInstances = lanterns_.instanceCount();
    stats_.fireInstances = particles_.fireCount();
    stats_.smokeInstances = particles_.smokeCount();
    stats_.farGlowInstances = particles_.farGlowCount();
    stats_.particlePrepareMs = particles_.prepareMs();
    stats_.reflectionWidth = ctx.params.reflection.enabled ? reflection_.width() : 0;
    stats_.reflectionHeight = ctx.params.reflection.enabled ? reflection_.height() : 0;
}

// The scene above the water seen by the mirrored camera. The sky is left out (the water
// reflects the analytic sky wherever this target is uncovered). Fire and smoke are left out;
// far-tier glow billboards are included so distant lanterns still streak.
int Renderer::renderReflection(const RenderContext& ctx) {
    const RenderContext mirrored = reflection_.begin(ctx);
    int draws = 0;
    draws += shore_.drawRidge(mirrored);
    draws += lanterns_.drawSolid(mirrored);
    draws += shore_.drawLights(mirrored);
    draws += lanterns_.drawPaper(mirrored, LanternRenderer::PaperSide::Far);
    // Far-tier glow in the reflection (no soft-particle fade: reflection depth is still attached).
    draws += particles_.drawFarGlow(mirrored, 0, 0.0f);
    draws += lanterns_.drawPaper(mirrored, LanternRenderer::PaperSide::Near);
    draws += reflection_.end(ctx.params.reflection, fullscreen_);
    return draws;
}

void Renderer::copyDepth(const RenderContext& ctx) {
    if (!depthCopy_.matches(ctx.fbWidth, ctx.fbHeight) &&
        !depthCopy_.create(ctx.fbWidth, ctx.fbHeight, GL_NONE, true)) {
        return;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, hdr_.id());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, depthCopy_.id());
    GL_CHECK(glBlitFramebuffer(0, 0, ctx.fbWidth, ctx.fbHeight, 0, 0, ctx.fbWidth, ctx.fbHeight, GL_DEPTH_BUFFER_BIT,
                               GL_NEAREST));
    hdr_.bind();
}

} // namespace render
