#pragma once

#include <glm/glm.hpp>

// Every tweakable value lives here, grouped by UI section. Each section's default
// member initializers are the "Reset" values used by DebugUI.
struct Params {
    struct Scene {
        float timeScale = 1.0f; // 0..3
        bool paused = false;
    } scene;

    struct Camera {
        float fovDeg = 50.0f;
        float nearZ = 0.1f;
        float farZ = 5000.0f;
        float lookSensitivity = 0.004f; // radians per screen point of mouse drag
        float flySpeed = 5.0f;          // m/s
        float flyBoost = 4.0f;          // speed multiplier while Shift is held
        float scrollSpeedFactor = 1.15f; // fly speed multiplier per scroll step

        // "Reference shot": low camera a few meters above the water looking at the horizon.
        glm::vec3 referencePos{0.0f, 2.5f, 6.0f};
        float referenceYawDeg = 0.0f;
        float referencePitchDeg = -3.0f;
        float referenceFovDeg = 50.0f;

        // Orbit start view.
        glm::vec3 orbitTarget{0.0f, 0.0f, 0.0f};
        float orbitYawDeg = 30.0f;
        float orbitPitchDeg = -25.0f;
        float orbitDistance = 25.0f;
    } camera;

    struct Rendering {
        glm::vec3 clearColor{0.015f, 0.02f, 0.035f}; // linear RGB
        bool showGrid = true;
        float gridExtent = 50.0f;  // half-size of the debug grid, m
        float gridSpacing = 1.0f;  // m
        float gridFadeDistance = 60.0f;
        bool vsync = true;
    } rendering;
};
