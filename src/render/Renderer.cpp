#include "render/Renderer.h"

#include "gfx/GLCheck.h"

namespace render {

bool Renderer::init(gfx::ShaderLibrary& shaders, const Params& params) {
    bool ok = sky_.init(shaders);
    ok = shore_.init(shaders, params.shore) && ok;
    ok = water_.init(shaders) && ok;
    ok = grid_.init(shaders, params.rendering) && ok;
    ok = post_.init(shaders) && ok;
    return ok;
}

void Renderer::render(const RenderContext& ctx) {
    if (ctx.fbWidth <= 0 || ctx.fbHeight <= 0) return; // minimized
    if (!hdr_.matches(ctx.fbWidth, ctx.fbHeight)) {
        if (!hdr_.create(ctx.fbWidth, ctx.fbHeight, GL_RGBA16F, true)) return;
        post_.resize(ctx.fbWidth, ctx.fbHeight);
    }
    sky_.upload(ctx.params, ctx.time);

    int draws = 0;
    sceneTimer_.begin();
    hdr_.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glDepthMask(GL_TRUE);
    GL_CHECK(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    glDepthFunc(GL_LESS);

    draws += sky_.draw(ctx, fullscreen_);
    draws += shore_.drawRidge(ctx);
    draws += water_.draw(ctx);
    draws += shore_.drawLights(ctx);
    if (ctx.params.rendering.showGrid) draws += grid_.draw(ctx);
    glDisable(GL_DEPTH_TEST);
    sceneTimer_.end();

    postTimer_.begin();
    draws += post_.apply(hdr_, ctx.params.rendering, fullscreen_, ctx.fbWidth, ctx.fbHeight);
    postTimer_.end();

    stats_.drawCalls = draws;
    stats_.sceneGpuMs = sceneTimer_.smoothedMs();
    stats_.postGpuMs = postTimer_.smoothedMs();
}

} // namespace render
