#pragma once

#include <glm/glm.hpp>

namespace gfx {

enum class CameraMode { Orbit, Fly };

// Shared yaw/pitch camera. Yaw 0 looks down -Z, positive yaw turns toward +X; pitch > 0 looks up.
// Orbit mode keeps the eye at `distance` behind `target`; fly mode moves the eye directly.
class Camera {
public:
    void setMode(CameraMode mode);
    CameraMode mode() const { return mode_; }

    void setFly(const glm::vec3& position, float yawRad, float pitchRad);
    void setOrbit(const glm::vec3& target, float yawRad, float pitchRad, float distance);
    // Orbit: moves the target, keeping yaw, pitch, and distance.
    void setTarget(const glm::vec3& target) { target_ = target; }

    // Mouse look (both modes). Deltas are in radians.
    void rotate(float dYaw, float dPitch);
    // Orbit: zoom toward the target by a factor per scroll step.
    void zoom(float scrollSteps);
    // Fly: move along local axes (x = right, y = world up, z = forward), already scaled by speed * dt.
    void moveLocal(const glm::vec3& delta);

    void setPerspective(float fovYDeg, float aspect, float nearZ, float farZ);

    glm::vec3 position() const;
    glm::vec3 target() const { return target_; }
    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::mat4 view() const;
    glm::mat4 projection() const;
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float distance() const { return distance_; }

private:
    CameraMode mode_ = CameraMode::Orbit;
    glm::vec3 eye_{0.0f, 2.5f, 6.0f};
    glm::vec3 target_{0.0f};
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
    float distance_ = 10.0f;

    float fovYDeg_ = 50.0f;
    float aspect_ = 16.0f / 9.0f;
    float near_ = 0.1f;
    float far_ = 5000.0f;
};

} // namespace gfx
