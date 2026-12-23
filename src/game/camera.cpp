#include "game/camera.hpp"

#include <algorithm>
#include <cmath>

namespace rcsc {
namespace {

constexpr float kPilotDistance = 400;   ///< pilots step back when the heli is closer
constexpr float kWalkNear = 200;        ///< walking pilot backs away below this distance
constexpr float kFollowNear = 200, kFollowFar = 750;
constexpr float kChaseMaxStep = 256;
constexpr float kSideStepSpeed = 100;
constexpr float kTargetDeadbandXZ = 16, kTargetDeadbandY = 32;

float distanceXZ(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

/// Moves `value` towards zero by `deadband`, then returns it.
float applyDeadband(float value, float deadband) {
    float magnitude = std::max(std::fabs(value) - deadband, 0.0f);
    return std::copysign(magnitude, value);
}

} // namespace

void FlightCamera::reset(CameraMode mode, const Vec3& position, const Vec3& heliPosition, const GroundFunction& ground) {
    position_ = position;
    lookTarget_ = heliPosition;
    sideStepSpeed_ = 0;
    lookAt(heliPosition);
    setMode(mode, heliPosition, ground);
}

void FlightCamera::setMode(CameraMode mode, const Vec3& heliPosition, const GroundFunction& ground) {
    mode_ = mode;
    // Never start a view right on top of the helicopter.
    if (std::fabs(position_.x - heliPosition.x) < kPilotDistance) position_.x += kPilotDistance;
    if (std::fabs(position_.z - heliPosition.z) < kPilotDistance) position_.z += kPilotDistance;
    if (mode == CameraMode::WalkingPilot || mode == CameraMode::StandingPilot) snapToFloor(ground);
    lookTarget_ = heliPosition;
    lookAt(heliPosition);
}

void FlightCamera::cycleMode(const Vec3& heliPosition, const GroundFunction& ground) {
    if (!settings.allowSwitching) return;
    CameraMode next = CameraMode::WalkingPilot;
    switch (mode_) {
    case CameraMode::WalkingPilot: next = CameraMode::StandingPilot; break;
    case CameraMode::StandingPilot: next = CameraMode::CloseChase; break;
    case CameraMode::LooseFollow: next = CameraMode::CloseChase; break;
    case CameraMode::CloseChase: next = CameraMode::WalkingPilot; break;
    default: return;
    }
    setMode(next, heliPosition, ground);
}

float FlightCamera::bindMargin(const Vec3& p) const {
    return std::min({p.x - settings.bindMinX, settings.bindMaxX - p.x, p.z - settings.bindMinZ, settings.bindMaxZ - p.z});
}

void FlightCamera::lookAt(const Vec3& target) {
    Vec3 f = normalize(target - position_);
    if (length(f) > 0.5f) forward_ = f;
}

void FlightCamera::backOff(const Vec3& target, float radius) {
    radius = std::min(radius, bindMargin(target));
    float d = distanceXZ(position_, target);
    if (d < radius) {
        lookAt(target);
        position_ -= forward_ * ((radius - d) / 2.0f);
    }
}

void FlightCamera::snapToFloor(const GroundFunction& ground) {
    position_.y = ground(position_.x, position_.z) - settings.eyeHeight;
}

void FlightCamera::clampFloorAndBounds(const GroundFunction& ground) {
    position_.y = std::min(position_.y, ground(position_.x, position_.z) - settings.eyeHeight);
    position_.x = std::clamp(position_.x, settings.bindMinX, settings.bindMaxX);
    position_.z = std::clamp(position_.z, settings.bindMinZ, settings.bindMaxZ);
}

void FlightCamera::applySideStep(int sideStep) {
    float target = static_cast<float>(sideStep) * kSideStepSpeed;
    float divisor = sideStep != 0 ? 2.0f : 8.0f;
    sideStepSpeed_ += (target - sideStepSpeed_) / divisor;
    // Camera right vector (horizontal): forward x down.
    Vec3 right = normalize(cross(Vec3{0, 1, 0}, forward_));
    position_ += right * sideStepSpeed_;
}

void FlightCamera::updateLookTarget(const Vec3& heli) {
    if (mode_ == CameraMode::StandingPilot) {
        lookTarget_ = heli;
        return;
    }
    Vec3 target = mode_ == CameraMode::Final ? settings.finalTarget : heli;
    Vec3 e = target - lookTarget_;
    if (mode_ != CameraMode::Final) {
        // Small movements inside the dead-band do not move the view, larger
        // ones are followed with a quarter of the remaining error per frame.
        // (The analysis left open whether the dead-band applies before or
        // after the division; applying it to the error keeps the helicopter
        // framed, see CAMERA_AND_INPUT.md 3.5.)
        e.x = applyDeadband(e.x, kTargetDeadbandXZ);
        e.y = applyDeadband(e.y, kTargetDeadbandY);
        e.z = applyDeadband(e.z, kTargetDeadbandXZ);
    }
    lookTarget_ += e / 4.0f;
}

void FlightCamera::update(const Vec3& heli, const Vec3& heliForward, int sideStep, const GroundFunction& ground) {
    switch (mode_) {
    case CameraMode::WalkingPilot:
    case CameraMode::StandingPilot: {
        float d = distanceXZ(position_, heli);
        if (d <= kPilotDistance) {
            backOff(heli, kPilotDistance);
            applySideStep(sideStep);
            snapToFloor(ground);
            break;
        }
        if (mode_ == CameraMode::WalkingPilot) {
            Vec3 flat = normalize(Vec3{forward_.x, 0, forward_.z});
            if (d > kPilotDistance) position_ += flat * ((d - kPilotDistance) / 16.0f);
            if (d < kWalkNear) position_ -= flat * ((kWalkNear - d) / 16.0f);
        }
        applySideStep(sideStep);
        snapToFloor(ground);
        clampFloorAndBounds(ground);
        break;
    }
    case CameraMode::LooseFollow: {
        float d = length(position_ - heli);
        if (d > kFollowFar) position_ += forward_ * ((d - kFollowFar) / 32.0f);
        if (d < kFollowNear) position_ -= forward_ * ((kFollowNear - d) / 32.0f);
        applySideStep(sideStep);
        clampFloorAndBounds(ground);
        break;
    }
    case CameraMode::CloseChase: {
        Vec3 chase = heli - heliForward * settings.chaseDistance;
        chase.y = heli.y;
        lookAt(chase);
        float d = length(chase - position_);
        if (d > 6) position_ += forward_ * std::min(d / 8.0f, kChaseMaxStep);
        float radius = std::min(settings.chaseDistance, bindMargin(heli));
        float minimum = radius * 5.0f / 8.0f;
        float d2 = length(position_ - heli);
        if (d2 < minimum) {
            lookAt(heli);
            position_ -= forward_ * ((minimum - d2) / 2.0f);
        }
        applySideStep(sideStep);
        clampFloorAndBounds(ground);
        break;
    }
    case CameraMode::Final:
        position_ += (settings.finalPosition - position_) / 4.0f;
        break;
    case CameraMode::Orbit: {
        orbitAngle_ += 45.5f;
        Vec3 offset = Mat3::rotationY(psxAngleToRadians(orbitAngle_)) * Vec3{-3500, -900, 0};
        position_ = heli + offset;
        break;
    }
    }
    updateLookTarget(heli);
    lookAt(lookTarget_);
}

} // namespace rcsc
