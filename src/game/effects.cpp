#include "game/effects.hpp"

#include "assets/level_data.hpp"

namespace rcsc {
namespace {

const Mesh* firstMesh(const LevelData& level, const char* entity) {
    auto it = level.entities.find(entity);
    if (it == level.entities.end() || it->second.meshes.empty()) return nullptr;
    return &it->second.meshes.front();
}

} // namespace

void Effects::bind(const LevelData& level) {
    dust_ = firstMesh(level, "ENT_DUST");
    smoke_ = firstMesh(level, "ENT_SMOKE1");
    spark_ = firstMesh(level, "ENT_SPARK");
    wreckParts_.clear();
    for (const char* part : {"ENT_T_BENT", "ENT_T_CANOPY", "ENT_T_EXHAUST", "ENT_T_SKID", "ENT_T_TAIL", "ENT_TRASH1",
                             "ENT_TRASH2", "ENT_TRASH3"})
        if (const Mesh* m = firstMesh(level, part)) wreckParts_.push_back(m);
}

void Effects::clear() {
    billboards_.clear();
    debris_.clear();
}

void Effects::emitRotorWash(const Vec3& heli, float floorY, float rotorRpm, float dt) {
    // Down-wash raises dust when the rotor turns fast close to the ground.
    float height = floorY - heli.y;
    if (!dust_ || rotorRpm < 1500 || height > 450 || height < 0) return;
    float strength = (1.0f - height / 450.0f) * std::min(rotorRpm / 3000.0f, 1.0f);
    dustTimer_ += dt * 12.0f * strength;
    while (dustTimer_ >= 1.0f) {
        dustTimer_ -= 1.0f;
        float angle = random(0, kTwoPi);
        Vec3 dir{std::cos(angle), 0, std::sin(angle)};
        Billboard b;
        b.mesh = dust_;
        b.position = Vec3{heli.x, floorY, heli.z} + dir * random(40, 140);
        b.velocity = dir * random(150, 320) + Vec3{0, -random(10, 40), 0};
        b.life = random(0.6f, 1.1f);
        b.startScale = 0.25f;
        b.endScale = 0.9f;
        b.startBrightness = 0.8f * strength;
        billboards_.push_back(b);
    }
}

void Effects::emitSmoke(const Vec3& exhaust, float dt) {
    if (!smoke_) return;
    smokeTimer_ += dt * 8.0f;
    while (smokeTimer_ >= 1.0f) {
        smokeTimer_ -= 1.0f;
        Billboard b;
        b.mesh = smoke_;
        b.position = exhaust;
        b.velocity = {random(-20, 20), -random(20, 50), random(-20, 20)};
        b.life = random(0.8f, 1.4f);
        b.startScale = 0.08f;
        b.endScale = 0.35f;
        b.startBrightness = 0.6f;
        billboards_.push_back(b);
    }
}

void Effects::emitSparks(const Vec3& at, int count) {
    if (!spark_) return;
    for (int i = 0; i < count; ++i) {
        Billboard b;
        b.mesh = spark_;
        b.position = at;
        b.velocity = {random(-300, 300), -random(100, 400), random(-300, 300)};
        b.life = random(0.2f, 0.5f);
        b.startScale = 1.0f;
        b.endScale = 0.5f;
        billboards_.push_back(b);
    }
}

void Effects::spawnWreckage(const Vec3& position, const Mat3& orientation, const Vec3& velocity) {
    debris_.clear();
    for (size_t i = 0; i < wreckParts_.size(); ++i) {
        Debris d;
        d.mesh = wreckParts_[i];
        d.position = position;
        d.orientation = orientation;
        // The bent fuselage keeps the helicopter's motion, parts fly off.
        bool body = i == 0;
        d.velocity = velocity + (body ? Vec3{0, -150, 0}
                                      : Vec3{random(-350, 350), -random(250, 600), random(-350, 350)});
        d.spin = body ? Vec3{random(-2, 2), random(-3, 3), random(-2, 2)}
                      : Vec3{random(-12, 12), random(-12, 12), random(-12, 12)};
        debris_.push_back(d);
    }
    emitSparks(position, 12);
}

} // namespace rcsc
