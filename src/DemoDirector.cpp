#include "DemoDirector.h"

#include <glm/glm.hpp>

#include <cmath>
#include <cstdio>

namespace {

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float smooth01(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float lerp(float a, float b, float t) { return a + (b - a) * t; }

float segment(float t, float a, float b) { return smooth01((t - a) / (b - a)); }

} // namespace

bool DemoDirector::begin(const std::string& outputPath, int width, int height) {
    end();
    if (width <= 0 || height <= 0 || (width & 1) || (height & 1)) {
        std::fprintf(stderr, "[Demo] framebuffer must be positive and even (%dx%d)\n", width, height);
        return false;
    }
    width_ = width;
    height_ = height;
    frame_ = 0;
    splatMask_ = 0;

    // yuv420p needs even dims; CRF 20 is a good size/quality trade for a course demo.
    char cmd[1024];
    std::snprintf(cmd, sizeof(cmd),
                  "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i - "
                  "-an -c:v libx264 -preset fast -crf 20 -pix_fmt yuv420p \"%s\"",
                  width, height, kFps, outputPath.c_str());
    pipe_ = popen(cmd, "w");
    if (!pipe_) {
        std::fprintf(stderr, "[Demo] failed to start ffmpeg\n");
        return false;
    }
    std::printf("[Demo] recording %s (%dx%d @ %d fps, %.0f s, %d frames)\n", outputPath.c_str(), width, height,
                kFps, kDuration, totalFrames());
    return true;
}

void DemoDirector::end() {
    if (pipe_) {
        const int status = pclose(pipe_);
        pipe_ = nullptr;
        if (status != 0) {
            std::fprintf(stderr, "[Demo] ffmpeg exited with status %d\n", status);
        } else {
            std::printf("[Demo] finished (%d frames written)\n", frame_);
        }
    }
}

bool DemoDirector::writeFrame(const unsigned char* rgb, int width, int height) {
    if (!pipe_ || !rgb || width != width_ || height != height_) return false;
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 3u;
    if (std::fwrite(rgb, 1, bytes, pipe_) != bytes) {
        std::fprintf(stderr, "[Demo] short write to ffmpeg at frame %d\n", frame_);
        return false;
    }
    return true;
}

bool DemoDirector::tick(float simTime, gfx::Camera& camera, Params& params, bool& showUi,
                        void (*addSplat)(void* user, float x, float z), void* splatUser) {
    if (frame_ == 0) defaults_ = params;
    const float t = static_cast<float>(frame_) / static_cast<float>(kFps);
    applyAt(t, camera, params, showUi, addSplat, splatUser);
    (void)simTime;
    ++frame_;
    return frame_ < totalFrames();
}

void DemoDirector::applyAt(float t, gfx::Camera& camera, Params& params, bool& showUi,
                           void (*addSplat)(void* user, float x, float z), void* splatUser) {
    // Restore base look, then layer the active section on top.
    params.fire.flameSize = defaults_.fire.flameSize;
    params.flow.curlStrength = defaults_.flow.curlStrength;
    params.waves.amplitudeScale = defaults_.waves.amplitudeScale;
    params.flow.showArrows = false;
    params.flow.showTrails = false;
    params.demoUiFocus = 0;
    showUi = false;

    const Params::Camera& c = params.camera;

    auto setReference = [&]() {
        camera.setFly(c.referencePos, glm::radians(c.referenceYawDeg), glm::radians(c.referencePitchDeg));
        params.camera.fovDeg = c.referenceFovDeg;
    };

    auto setHigh = [&]() {
        camera.setOrbit(c.highTarget, glm::radians(c.highYawDeg), glm::radians(c.highPitchDeg), c.highDistance);
        params.camera.fovDeg = c.referenceFovDeg;
    };

    // --- 0–12 s: reference shot ---
    if (t < 12.0f) {
        setReference();
        return;
    }

    // --- 12–25 s: slow fly-over (rise, drift toward the horizon, gentle look) ---
    if (t < 25.0f) {
        const float u = segment(t, 12.0f, 25.0f);
        const glm::vec3 start = c.referencePos;
        const glm::vec3 end(2.0f, 8.0f, -18.0f);
        const glm::vec3 pos = glm::mix(start, end, u);
        const float yaw = glm::radians(lerp(c.referenceYawDeg, 12.0f, u));
        const float pitch = glm::radians(lerp(c.referencePitchDeg, -22.0f, u));
        camera.setFly(pos, yaw, pitch);
        params.camera.fovDeg = c.referenceFovDeg;
        return;
    }

    // --- 25–35 s: stay on the water and drop several ripple clicks ---
    if (t < 35.0f) {
        camera.setFly(glm::vec3(2.0f, 8.0f, -18.0f), glm::radians(12.0f), glm::radians(-22.0f));
        params.camera.fovDeg = c.referenceFovDeg;
        // Splat events at 26, 28, 30, 32 s — ahead of the camera on the water.
        const float splatTimes[] = {26.0f, 28.0f, 30.0f, 32.0f};
        const glm::vec2 splatXZ[] = {
            {0.0f, -28.0f},
            {3.5f, -32.0f},
            {-2.5f, -36.0f},
            {1.0f, -40.0f},
        };
        for (int i = 0; i < 4; ++i) {
            if (t >= splatTimes[i] && (splatMask_ & (1u << i)) == 0) {
                splatMask_ |= (1u << i);
                if (addSplat) addSplat(splatUser, splatXZ[i].x, splatXZ[i].y);
            }
        }
        return;
    }

    // --- 35–50 s: reference-ish view with the panel; sweep flame, flow, waves ---
    if (t < 50.0f) {
        // Ease back toward a slightly higher reference for the UI section.
        const float u = segment(t, 35.0f, 38.0f);
        const glm::vec3 pos = glm::mix(glm::vec3(2.0f, 8.0f, -18.0f), glm::vec3(0.0f, 3.5f, 4.0f), u);
        const float yaw = glm::radians(lerp(12.0f, 0.0f, u));
        const float pitch = glm::radians(lerp(-22.0f, -14.5f, u));
        camera.setFly(pos, yaw, pitch);
        params.camera.fovDeg = c.referenceFovDeg;
        showUi = true;

        if (t < 40.0f) {
            params.demoUiFocus = 1; // Fire
            // Flame size: 1 → 2.2
            params.fire.flameSize = lerp(1.0f, 2.2f, segment(t, 36.0f, 40.0f));
        } else if (t < 45.0f) {
            params.demoUiFocus = 2; // Flow
            params.fire.flameSize = 2.2f;
            // Flow swirl: 0.25 → 0.7
            params.flow.curlStrength = lerp(0.25f, 0.7f, segment(t, 40.0f, 45.0f));
        } else {
            params.demoUiFocus = 3; // Waves
            params.fire.flameSize = 2.2f;
            params.flow.curlStrength = 0.7f;
            // Wave height: 1 → 2.5
            params.waves.amplitudeScale = lerp(1.0f, 2.5f, segment(t, 45.0f, 50.0f));
        }
        return;
    }

    // --- 50–65 s: high view + flow arrows (params back to defaults) ---
    if (t < 65.0f) {
        setHigh();
        params.flow.showArrows = true;
        // A slow yaw orbit so the eddies read while the camera turns.
        const float u = segment(t, 50.0f, 65.0f);
        const float yawDeg = lerp(c.highYawDeg, c.highYawDeg + 40.0f, u);
        camera.setOrbit(c.highTarget, glm::radians(yawDeg), glm::radians(c.highPitchDeg), c.highDistance);
        return;
    }

    // --- 65–75 s: return to the reference shot ---
    {
        const float u = segment(t, 65.0f, 70.0f);
        if (u < 1.0f) {
            // Blend high → reference by teleporting once the blend finishes; during the blend keep high
            // then cut to reference (avoids a broken orbit/fly mix).
            if (u < 0.5f) {
                setHigh();
                params.flow.showArrows = true;
            } else {
                setReference();
            }
        } else {
            setReference();
        }
    }
}
