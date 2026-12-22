#pragma once

#include "nu/math/math.hpp"

namespace nu {

enum class CameraMode {
    Free,
    ThirdPerson
};

class Camera {
public:
    void setPerspective(float fovyDegrees, float aspect, float zNear, float zFar);
    void setAspect(float aspect);

    void setMode(CameraMode mode) { mode_ = mode; }
    [[nodiscard]] CameraMode mode() const { return mode_; }

    /// Free-fly: position + yaw/pitch (degrees).
    void setPosition(const Vec3& pos) { position_ = pos; }
    [[nodiscard]] Vec3 position() const { return position_; }

    void addYawPitch(float yawDeg, float pitchDeg);
    void moveLocal(const Vec3& localDelta);

    /// Third-person: orbit around a target.
    void setTarget(const Vec3& target) { target_ = target; }
    void setDistance(float distance) { distance_ = std::max(1.0f, distance); }
    [[nodiscard]] float distance() const { return distance_; }
    /// Third-person: never sit farther than this from the pivot (set each frame by the game's
    /// camera collision); the wanted distance() is kept for when the way clears.
    void setMaxDistance(float distance) { maxDistance_ = std::max(0.3f, distance); }
    /// Pivot the third-person camera orbits (target + height + shoulder offset).
    [[nodiscard]] Vec3 pivot() const;
    /// Orbit pivot relative to the target: `height` up, `shoulder` to the camera's right
    /// (over-the-shoulder framing). The eye sits `lift` above the orbit sphere.
    void setPivot(float height, float shoulder, float lift) {
        pivotHeight_ = height;
        shoulder_ = shoulder;
        lift_ = lift;
    }
    void setFovY(float fovyDegrees);
    void addOrbit(float yawDeg, float pitchDeg);
    void addDistance(float delta);

    void update();

    [[nodiscard]] const Mat4& view() const { return view_; }
    [[nodiscard]] const Mat4& projection() const { return projection_; }
    [[nodiscard]] Mat4 viewProjection() const { return projection_ * view_; }
    [[nodiscard]] Vec3 forward() const;
    [[nodiscard]] Vec3 right() const;

    float yaw = -90.0f;
    float pitch = -20.0f;
    float roll = 0.0f; ///< Degrees; tilts the picture only, never forward() or right().

private:
    CameraMode mode_ = CameraMode::ThirdPerson;
    Vec3 position_{0.0f, 2.0f, 6.0f};
    Vec3 target_{0.0f, 1.0f, 0.0f};
    float distance_ = 6.0f;
    float maxDistance_ = 1.0e6f;
    float pivotHeight_ = 1.0f;
    float shoulder_ = 0.0f;
    float lift_ = 0.2f;
    float fovy_ = 60.0f;
    float aspect_ = 16.0f / 9.0f;
    float zNear_ = 0.1f;
    float zFar_ = 500.0f;
    Mat4 view_{1.0f};
    Mat4 projection_{1.0f};
};

} // namespace nu
