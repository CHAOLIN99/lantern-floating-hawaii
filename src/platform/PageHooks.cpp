#include "platform/PageHooks.h"

#include "ui/DebugUI.h"

#ifdef __EMSCRIPTEN__
#include "gfx/Camera.h"
#include "ui/ParamSchema.h"

#include <GLFW/emscripten_glfw3.h>
#include <GLFW/glfw3.h>
#include <emscripten/emscripten.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
float gUiTopInset = 0.0f;
constexpr float kMaxUiTopInset = 4096.0f; // CSS pixels; far taller than any header

Params* gParams = nullptr;
const gfx::Camera* gCamera = nullptr;
UiActions gPageActions;

// Status codes of the settings calls (PageHooks.h).
int statusOf(ui::SetResult r) {
    switch (r) {
    case ui::SetResult::Ok: return 0;
    case ui::SetResult::UnknownId: return 1;
    case ui::SetResult::WrongKind: return 2;
    case ui::SetResult::OutOfRange: return 3;
    }
    return 3;
}

int report(const char* call, const char* id, ui::SetResult r) {
    if (r == ui::SetResult::UnknownId) std::fprintf(stderr, "%s: unknown parameter '%s'\n", call, id);
    if (r == ui::SetResult::WrongKind) std::fprintf(stderr, "%s: '%s' is not that kind of value\n", call, id);
    if (r == ui::SetResult::OutOfRange) std::fprintf(stderr, "%s: value rejected for '%s'\n", call, id);
    return statusOf(r);
}

bool attached(const char* call) {
    if (gParams != nullptr) return true;
    std::fprintf(stderr, "%s: the renderer is not running\n", call);
    return false;
}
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

EMSCRIPTEN_KEEPALIVE const char* lanterns_get_schema() {
    static const std::string json = ui::schemaJson();
    return json.c_str();
}

// The returned text stays valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* lanterns_get_values() {
    static std::string json;
    if (!attached("lanterns_get_values")) return "null";
    json = "{\"params\":" + ui::valuesJson(*gParams) + ",\"cameraMode\":\"" +
           (gCamera->mode() == gfx::CameraMode::Orbit ? "orbit" : "fly") + "\"}";
    return json.c_str();
}

EMSCRIPTEN_KEEPALIVE int lanterns_set_number(const char* id, double value) {
    if (!attached("lanterns_set_number")) return 3;
    return report("lanterns_set_number", id, ui::setNumber(*gParams, id, value));
}

EMSCRIPTEN_KEEPALIVE int lanterns_set_color(const char* id, double r, double g, double b) {
    if (!attached("lanterns_set_color")) return 3;
    return report("lanterns_set_color", id, ui::setColor(*gParams, id, r, g, b));
}

EMSCRIPTEN_KEEPALIVE int lanterns_reset_section(const char* id) {
    if (!attached("lanterns_reset_section")) return 3;
    if (ui::resetSection(*gParams, id)) return 0;
    std::fprintf(stderr, "lanterns_reset_section: unknown section '%s'\n", id);
    return 1;
}

EMSCRIPTEN_KEEPALIVE int lanterns_action(const char* name) {
    struct Entry {
        const char* name;
        bool UiActions::*flag;
    };
    static const Entry kActions[] = {
        {"referenceCamera", &UiActions::referenceCamera}, {"resetOrbitCamera", &UiActions::resetOrbitCamera},
        {"highCamera", &UiActions::highCamera},           {"followLantern", &UiActions::followLantern},
        {"toggleCameraMode", &UiActions::toggleCameraMode}, {"respawnLanterns", &UiActions::respawnLanterns},
    };
    for (const Entry& e : kActions) {
        if (std::strcmp(e.name, name) == 0) {
            gPageActions.*e.flag = true;
            return 0;
        }
    }
    std::fprintf(stderr, "lanterns_action: unknown action '%s'\n", name);
    return 1;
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

void attachPageControls(Params& params, const gfx::Camera& camera) {
    gParams = &params;
    gCamera = &camera;
}

void detachPageControls() {
    gParams = nullptr;
    gCamera = nullptr;
    gPageActions = UiActions{};
}

UiActions takePageActions() {
    const UiActions actions = gPageActions;
    gPageActions = UiActions{};
    return actions;
}

#else

bool fitCanvasToContainer(GLFWwindow*, const char*) { return false; }
void letTabLeaveCanvas() {}
void reportExit(int) {}
float uiTopInset() { return 0.0f; }
void attachPageControls(Params&, const gfx::Camera&) {}
void detachPageControls() {}
UiActions takePageActions() { return UiActions{}; }

#endif

} // namespace platform
