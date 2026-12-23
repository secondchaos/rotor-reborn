#pragma once
// Visual effects built from the original effect models: rotor down-wash
// dust, exhaust smoke, sparks and the wreckage of a crashed helicopter.
#include <random>
#include <vector>

#include "assets/model.hpp"
#include "core/math.hpp"

namespace rcsc {

struct LevelData;

/// A camera facing quad (dust, smoke, sparks).
struct Billboard {
    const Mesh* mesh = nullptr;
    Vec3 position, velocity;
    float age = 0, life = 1;
    float startScale = 1, endScale = 1;
    float startBrightness = 1;
};

/// A solid piece of wreckage that tumbles and bounces.
struct Debris {
    const Mesh* mesh = nullptr;
    Vec3 position, velocity;
    Mat3 orientation;
    Vec3 spin; ///< radians per second around body x/y/z
    bool resting = false;
};

class Effects {
public:
    /// Finds the effect meshes in the (merged) level data.
    void bind(const LevelData& level);
    void clear();

    /// Called every simulation step with the helicopter state.
    void emitRotorWash(const Vec3& heliPosition, float floorY, float rotorRpm, float dt);
    void emitSmoke(const Vec3& exhaust, float dt);
    void emitSparks(const Vec3& at, int count);
    /// Replaces the helicopter by its wreckage.
    void spawnWreckage(const Vec3& position, const Mat3& orientation, const Vec3& velocity);

    template <typename GroundFn>
    void update(float dt, GroundFn ground);

    const std::vector<Billboard>& billboards() const { return billboards_; }
    const std::vector<Debris>& debris() const { return debris_; }
    bool hasWreckage() const { return !debris_.empty(); }

private:
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng_); }

    const Mesh* dust_ = nullptr;
    const Mesh* smoke_ = nullptr;
    const Mesh* spark_ = nullptr;
    std::vector<const Mesh*> wreckParts_;
    std::vector<Billboard> billboards_;
    std::vector<Debris> debris_;
    float dustTimer_ = 0, smokeTimer_ = 0;
    std::mt19937 rng_{12345};
};

template <typename GroundFn>
void Effects::update(float dt, GroundFn ground) {
    for (auto& b : billboards_) {
        b.age += dt;
        b.position += b.velocity * dt;
    }
    std::erase_if(billboards_, [](const Billboard& b) { return b.age >= b.life; });
    constexpr float kGravity = 900.0f; // units/s^2 (Y down)
    for (auto& d : debris_) {
        if (d.resting) continue;
        d.velocity.y += kGravity * dt;
        d.position += d.velocity * dt;
        d.orientation = d.orientation * Mat3::rotationX(d.spin.x * dt) * Mat3::rotationY(d.spin.y * dt) *
                        Mat3::rotationZ(d.spin.z * dt);
        d.orientation.orthonormalize();
        float floor = ground(d.position.x, d.position.z);
        if (d.position.y > floor - 8) {
            d.position.y = floor - 8;
            d.velocity.y *= -0.35f;
            d.velocity.x *= 0.6f;
            d.velocity.z *= 0.6f;
            d.spin = d.spin * 0.5f;
            if (std::fabs(d.velocity.y) < 30.0f) d.resting = true;
        }
    }
}

} // namespace rcsc
