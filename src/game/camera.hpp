#pragma once
// In-flight camera, re-implemented after the behaviour documented in
// docs/CAMERA_AND_INPUT.md. Like the physics it advances one step per original frame.
#include <functional>

#include "core/math.hpp"

namespace rcsc {

enum class CameraMode {
    WalkingPilot = 0,  ///< pilot on the ground who walks after the helicopter
    StandingPilot = 1, ///< pilot stands still and turns his head
    LooseFollow = 2,   ///< floating camera keeping 200..750 units distance
    CloseChase = 3,    ///< behind the helicopter
    Final = 7,         ///< scripted end-of-level view
    Orbit = 9,         ///< attract mode: circles around the helicopter
};

struct CameraSettings {
    float eyeHeight = 600;      ///< CAMERA_FLOOR: camera height above the floor
    float chaseDistance = 1500; ///< CLOSE_CHASE_DIST
    float bindMinX = -10000, bindMaxX = 10000, bindMinZ = -10000, bindMaxZ = 10000; ///< CAM_BIND_*
    bool allowSwitching = true; ///< CAM_CHANGE_FLAG
    Vec3 finalPosition, finalTarget; ///< FINAL_CAM_POS / FINAL_CAM_TAR
};

class FlightCamera {
public:
    using GroundFunction = std::function<float(float, float)>;

    CameraSettings settings;

    void reset(CameraMode mode, const Vec3& position, const Vec3& heliPosition, const GroundFunction& ground);
    /// Select button: 0 -> 1 -> 3 -> 0 (LooseFollow also goes to 3).
    void cycleMode(const Vec3& heliPosition, const GroundFunction& ground);
    void setMode(CameraMode mode, const Vec3& heliPosition, const GroundFunction& ground);

    /// One original frame. `heliForward` is the helicopter's body Z axis.
    /// `sideStep` is -1 (L1), +1 (R1) or 0.
    void update(const Vec3& heliPosition, const Vec3& heliForward, int sideStep, const GroundFunction& ground);

    CameraMode mode() const { return mode_; }
    const Vec3& position() const { return position_; }
    const Vec3& lookTarget() const { return lookTarget_; }

private:
    float bindMargin(const Vec3& p) const;
    void lookAt(const Vec3& target);
    void backOff(const Vec3& target, float radius);
    void snapToFloor(const GroundFunction& ground);
    void clampFloorAndBounds(const GroundFunction& ground);
    void applySideStep(int sideStep);
    void updateLookTarget(const Vec3& heliPosition);

    CameraMode mode_ = CameraMode::StandingPilot;
    Vec3 position_{0, 0, -2100};
    Vec3 forward_{0, 0, 1};
    Vec3 lookTarget_;
    float sideStepSpeed_ = 0;
    float orbitAngle_ = 0;
};

} // namespace rcsc
