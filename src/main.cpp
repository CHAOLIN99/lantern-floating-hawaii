#include "App.h"
#include "gfx/GLPlatform.h"
#include "platform/PageHooks.h"
#include "render/LightManager.h"
#include "sim/LanternSim.h"

#include <cmath>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

void printUsage(const char* exe) {
    std::printf("Usage: %s [options]\n"
                "  --screenshot <file.png>  render --frames frames, save the last one, and exit\n"
                "  --demo <file.mp4>        record the scripted 75 s demo (needs ffmpeg on PATH) and exit\n"
                "  --series <prefix>        save PNGs at --series-times as <prefix>_t0.png, _t01.png, …\n"
                "  --series-times <list>    comma-separated sim seconds (default 0,0.1,0.2,0.5)\n"
                "  --frames <N>             number of frames to render in screenshot mode (default 60)\n"
                "  --camera <reference|orbit|high|lantern>  start camera (default orbit; lantern follows one\n"
                "                           lantern near the reference view up close)\n"
                "  --window <W>x<H>         window size in screen points (default 1280x720)\n"
                "  --lanterns <N>           lantern count, 1..2000 (default 200)\n"
                "  --seed <N>               lantern seed (default 1)\n"
                "  --no-ui                  start with the ImGui panel hidden (F1 toggles it)\n"
                "  --ui-test                click, drag and type into every panel control in a hidden\n"
                "                           window, report what each one changed, and exit (1 on failure)\n"
                "  --wave-check             screenshot mode: run the CPU-vs-GPU wave check on the last\n"
                "                           frame, print it, and exit with code 3 if it fails\n"
                "  --flow-check             screenshot mode: run the CPU-vs-GPU flow check on the last\n"
                "                           frame, print it, and exit with code 4 if it fails\n"
                "  --flow-arrows            start with the flow arrows shown\n"
                "  --trails                 start with the lantern trails shown\n"
                "  --no-fire                start with the fire particles off\n"
                "  --no-smoke               start with the smoke wisps off\n"
                "  --no-reflection          start with the planar reflection off (water reflects the sky only)\n"
                "  --no-ripples             start with the ripple height field off\n"
                "  --splat                  screenshot mode: drop a mouse-sized ripple ahead of the camera once\n"
                "  --ripple-check           screenshot mode: re-center the ripple field and check for seams\n"
                "                           (also drops a splat); exit with code 5 if it fails\n"
                "  --lights <N>             active lantern point lights, 0..16 (default 16)\n"
                "  --canvas-container <sel> web build only: the canvas follows the size of the page\n"
                "                           element matching CSS selector <sel>\n"
                "  --help                   show this message\n",
                exe);
}

bool parsePositiveInt(const char* s, int& out) {
    char* end = nullptr;
    long v = std::strtol(s, &end, 10);
    if (end == s || *end != '\0' || v <= 0 || v > 1000000) return false;
    out = static_cast<int>(v);
    return true;
}

bool parseNonNegativeInt(const char* s, int& out) {
    if (std::strcmp(s, "0") == 0) {
        out = 0;
        return true;
    }
    return parsePositiveInt(s, out);
}

bool parseSize(const char* s, int& w, int& h) {
    const char* x = std::strchr(s, 'x');
    if (!x) return false;
    std::string ws(s, x);
    return parsePositiveInt(ws.c_str(), w) && parsePositiveInt(x + 1, h);
}

constexpr float kMaxSeriesTime = 3600.0f; // s

bool parseSeriesTimes(const char* s, std::vector<float>& out) {
    out.clear();
    const char* p = s;
    while (*p) {
        char* end = nullptr;
        const float v = std::strtof(p, &end);
        if (end == p) return false;
        if (!std::isfinite(v) || v < 0.0f || v > kMaxSeriesTime) return false;
        out.push_back(v);
        p = end;
        if (*p == ',') {
            ++p;
            continue;
        }
        if (*p == '\0') break;
        return false;
    }
    return !out.empty();
}

int runApp(int argc, char** argv) {
    AppOptions opts;
    bool framesGiven = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--screenshot" && hasValue) {
            opts.screenshotPath = argv[++i];
        } else if (arg == "--demo" && hasValue) {
            opts.demoPath = argv[++i];
        } else if (arg == "--series" && hasValue) {
            opts.seriesPrefix = argv[++i];
        } else if (arg == "--series-times" && hasValue && parseSeriesTimes(argv[i + 1], opts.seriesTimes)) {
            ++i;
        } else if (arg == "--frames" && hasValue && parsePositiveInt(argv[i + 1], opts.frames)) {
            framesGiven = true;
            ++i;
        } else if (arg == "--camera" && hasValue) {
            const std::string cam = argv[++i];
            if (cam == "reference") {
                opts.camera = StartCamera::Reference;
            } else if (cam == "orbit") {
                opts.camera = StartCamera::Orbit;
            } else if (cam == "high") {
                opts.camera = StartCamera::High;
            } else if (cam == "lantern") {
                opts.camera = StartCamera::Lantern;
            } else {
                std::fprintf(stderr, "Unknown camera '%s'\n", cam.c_str());
                printUsage(argv[0]);
                return 2;
            }
        } else if (arg == "--window" && hasValue && parseSize(argv[i + 1], opts.windowWidth, opts.windowHeight)) {
            ++i;
        } else if (arg == "--lanterns" && hasValue && parsePositiveInt(argv[i + 1], opts.lanternCount) &&
                   opts.lanternCount <= sim::LanternSim::kMaxCount) {
            ++i;
        } else if (arg == "--seed" && hasValue && parsePositiveInt(argv[i + 1], opts.lanternSeed)) {
            ++i;
        } else if (arg == "--no-ui") {
            opts.hideUi = true;
        } else if (arg == "--ui-test") {
            opts.uiTest = true;
        } else if (arg == "--wave-check") {
            opts.waveCheck = true;
        } else if (arg == "--flow-check") {
            opts.flowCheck = true;
        } else if (arg == "--flow-arrows") {
            opts.flowArrows = true;
        } else if (arg == "--trails") {
            opts.trails = true;
        } else if (arg == "--no-fire") {
            opts.noFire = true;
        } else if (arg == "--no-smoke") {
            opts.noSmoke = true;
        } else if (arg == "--no-reflection") {
            opts.noReflection = true;
        } else if (arg == "--no-ripples") {
            opts.noRipples = true;
        } else if (arg == "--splat") {
            opts.autoSplat = true;
        } else if (arg == "--ripple-check") {
            opts.rippleCheck = true;
        } else if (arg == "--canvas-container" && hasValue && gfx::kWebGL) {
            opts.canvasContainer = argv[++i];
        } else if (arg == "--lights" && hasValue && parseNonNegativeInt(argv[i + 1], opts.lightCount) &&
                   opts.lightCount <= render::LightBlock::kMaxLights) {
            ++i;
        } else {
            std::fprintf(stderr, "Invalid argument '%s'\n", arg.c_str());
            printUsage(argv[0]);
            return 2;
        }
    }

    // Options that only act in a timed capture must not be accepted and then silently ignored.
    const bool timedCapture = !opts.screenshotPath.empty() || !opts.seriesPrefix.empty();
    const char* needsCapture = opts.waveCheck     ? "--wave-check"
                               : opts.flowCheck   ? "--flow-check"
                               : opts.rippleCheck ? "--ripple-check"
                               : framesGiven      ? "--frames"
                                                  : nullptr;
    if (needsCapture && (!timedCapture || !opts.demoPath.empty())) {
        std::fprintf(stderr, "Invalid argument '%s': needs --screenshot or --series (and no --demo)\n", needsCapture);
        return 2;
    }
    if (!opts.seriesTimes.empty() && opts.seriesPrefix.empty()) {
        std::fprintf(stderr, "Invalid argument '--series-times': needs --series\n");
        return 2;
    }
    if (!opts.demoPath.empty() && timedCapture) {
        std::fprintf(stderr, "Invalid argument '--demo': cannot be combined with --screenshot or --series\n");
        return 2;
    }

    if (opts.uiTest && (timedCapture || !opts.demoPath.empty() || opts.hideUi)) {
        std::fprintf(stderr, "Invalid argument '--ui-test': cannot be combined with --screenshot, --series, --demo "
                             "or --no-ui\n");
        return 2;
    }

    App app(opts);
    return app.run();
}

} // namespace

int main(int argc, char** argv) {
    // On the web a running app never gets here (the browser owns the loop; App::run reports its own
    // exit), so this reports only a rejected command line or a failed start.
    const int code = runApp(argc, argv);
    platform::reportExit(code);
    return code;
}
