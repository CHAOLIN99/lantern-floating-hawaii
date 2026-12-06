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

struct GLFWwindow;

namespace platform {

// Web: the canvas follows the size of the element matched by `containerSelector` (CSS selector),
// including later resizes. Returns false if the selector matches nothing.
bool fitCanvasToContainer(GLFWwindow* window, const char* containerSelector);

// Web: keyboard events the app receives are kept from the browser (so arrow keys and Space do not
// scroll the page), except Tab, which must still move focus out of the canvas.
void letTabLeaveCanvas();

// Web: tells the page the app stopped with `code` (see Module.onLanternsExit above).
void reportExit(int code);

} // namespace platform
