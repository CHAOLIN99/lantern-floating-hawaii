#include "platform/PageHooks.h"

#ifdef __EMSCRIPTEN__
#include <GLFW/emscripten_glfw3.h>
#include <GLFW/glfw3.h>
#include <emscripten/emscripten.h>

#include <cmath>
#include <cstdio>

namespace {
float gUiTopInset = 0.0f;
constexpr float kMaxUiTopInset = 4096.0f; // CSS pixels; far taller than any header
} // namespace

extern "C" {
// Called from the page (see PageHooks.h); EMSCRIPTEN_KEEPALIVE exports them as Module._lanterns_*.
EMSCRIPTEN_KEEPALIVE void lanterns_pause() { emscripten_pause_main_loop(); }
EMSCRIPTEN_KEEPALIVE void lanterns_resume() { emscripten_resume_main_loop(); }
EMSCRIPTEN_KEEPALIVE void lanterns_set_ui_top_inset(float points) {
    if (!std::isfinite(points) || points < 0.0f || points > kMaxUiTopInset) {
        std::fprintf(stderr, "lanterns_set_ui_top_inset: rejected %g (needs 0..%g)\n", static_cast<double>(points),
                     static_cast<double>(kMaxUiTopInset));
        return;
    }
    gUiTopInset = points;
}
}

EM_JS(void, notifyPageOfExit, (int code), {
    if (Module['onLanternsExit']) Module['onLanternsExit'](code);
});
#endif

namespace platform {

#ifdef __EMSCRIPTEN__

bool fitCanvasToContainer(GLFWwindow* window, const char* containerSelector) {
    return emscripten_glfw_make_canvas_resizable(window, containerSelector, nullptr) == EMSCRIPTEN_RESULT_SUCCESS;
}

void letTabLeaveCanvas() {
    static const emscripten::glfw3::browser_key_fun_t platformDefault =
        emscripten::glfw3::GetPlatformBrowserKeyCallback();
    emscripten::glfw3::SetBrowserKeyCallback([](GLFWwindow* window, int key, int scancode, int action, int mods) {
        // true = the browser also handles the key (no preventDefault).
        return key == GLFW_KEY_TAB || platformDefault(window, key, scancode, action, mods);
    });
}

void reportExit(int code) { notifyPageOfExit(code); }

float uiTopInset() { return gUiTopInset; }

#else

bool fitCanvasToContainer(GLFWwindow*, const char*) { return false; }
void letTabLeaveCanvas() {}
void reportExit(int) {}
float uiTopInset() { return 0.0f; }

#endif

} // namespace platform
