#pragma once

// How the WebAssembly build talks to the web page around its canvas. Everything here is a no-op on
// desktop, so App.cpp and main.cpp call it unconditionally. The page-side half of this contract is
// web/src/renderer/ (the site) and src/platform/web/shell.html (the test page):
//
//   Module.onLanternsExit(code)   called once when the app stops: a failed start, an invalid
//                                 command line, or the end of a --screenshot/--series run.
//   Module._lanterns_pause()      stop / restart the browser main loop (exported C functions, for a
//   Module._lanterns_resume()     page that hides the canvas). The sim clamps the long frame after a
//                                 resume like any other stall (kMaxFrameDt).
//   Module._lanterns_set_ui_top_inset(points)
//                                 the page covers the top `points` CSS pixels of the canvas (a
//                                 see-through header); the ImGui toolbar and panel start below it.
//                                 Must be finite and 0..4096; anything else is rejected with a message.
//
// Settings (the page's control panel; ids and ranges come from the schema in src/ui/ParamSchema.h).
// Call these through Module.ccall, which converts the strings. Status codes: 0 ok, 1 unknown id,
// 2 wrong kind, 3 out of range / not allowed. A rejected call changes nothing and prints why.
//   lanterns_get_schema() -> JSON    sections and parameters with ranges, formats and defaults
//   lanterns_get_values() -> JSON    {"params": {id: value}, "cameraMode": "orbit" | "fly"}
//   lanterns_set_number(id, value)   Float, Int, Seed, or Bool (0/1). Outside the range is refused.
//                                    A value that would break an ordering rule (fire.lifeMax,
//                                    fire.upSpeedMax, fire.stop2, smoke.lifeMax, smoke.size1,
//                                    flicker.gustIntervalMax) is accepted and the dependent field
//                                    follows the rule, as in the ImGui panel; read the values back.
//   lanterns_set_color(id, r, g, b)  linear HDR color, each component finite and >= 0
//   lanterns_reset_section(id)       restore the section's parameters listed in the schema
//   lanterns_action(name)            referenceCamera, resetOrbitCamera, highCamera, followLantern,
//                                    toggleCameraMode or respawnLanterns, run on the next frame

struct GLFWwindow;
struct Params;
struct UiActions;

namespace gfx {
class Camera;
}

namespace platform {

// Web: the canvas follows the size of the element matched by `containerSelector` (CSS selector),
// including later resizes. Returns false if the selector matches nothing.
bool fitCanvasToContainer(GLFWwindow* window, const char* containerSelector);

// Web: keyboard events the app receives are kept from the browser (so arrow keys and Space do not
// scroll the page), except Tab, which must still move focus out of the canvas.
void letTabLeaveCanvas();

// Web: tells the page the app stopped with `code` (see Module.onLanternsExit above).
void reportExit(int code);

// Height in window points that the page covers at the top of the canvas (see
// Module._lanterns_set_ui_top_inset above). Always 0 on desktop.
float uiTopInset();

// Web: lets the page read and change `params` and see the camera mode (the settings calls above)
// until detachPageControls, which clears the pointers and any actions the page queued. Both are
// no-ops on desktop. Call detach before those objects are destroyed.
void attachPageControls(Params& params, const gfx::Camera& camera);
void detachPageControls();

// Actions the page queued since the last call (lanterns_action). Always empty on desktop.
UiActions takePageActions();

} // namespace platform
