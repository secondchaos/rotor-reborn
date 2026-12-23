#include "game/world.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include "assets/game_data.hpp"
#include "core/log.hpp"

namespace rcsc {
namespace {

/// Behaviour scripts whose objects form walkable surfaces.
bool isFloorScript(const std::string& script) {
    static const std::set<std::string> floors = {"CODE_FLOOR", "CODE_LANDING", "CODE_HOVER", "CODE_PADSEQ",
                                                 "CODE_PADCLOCK", "CODE_ISLAND"};
    return floors.contains(script);
}

/// Behaviour scripts whose objects are solid obstacles.
bool isObstacleScript(const std::string& script) {
    static const std::set<std::string> obstacles = {"CODE_OBSTACLE", "CODE_LTOWER", "CODE_TRACTOR1", "CODE_WINDMILL"};
    return obstacles.contains(script);
}

/// Objects that are pure markers and never drawn.
bool isInvisibleMarker(const ObjectPlacement& p) {
    // impact marks / aimer of the barn lesson appear only on a hit
    return p.entityName == "ENT_NODE" || p.script == "CODE_MARK" || p.script.starts_with("CODE_IBOX") ||
           p.script.starts_with("CODE_HIT") || p.script == "CODE_AIMER";
}

} // namespace

World::World(GameData& data, const LevelInfo& info, const std::string& chopperWad) : info_(info) {
    level_ = decodeLevel(data.wad(info.levelWad));
    // Shared assets (shadows, HUD sprites) and the helicopter.
    mergeAssets(level_, data.level("generalg.wad"));
    chopper_ = decodeLevel(data.wad(chopperWad));
    mergeAssets(level_, chopper_);
    buildObjects();
    buildHeliModel();
}

void World::buildObjects() {
    collision_.clear();
    collision_.setTerrain(level_.heightField.present ? &level_.heightField : nullptr);
    for (const auto& p : level_.objects) {
        WorldObject o;
        o.placement = p;
        o.position = p.position;
        o.rotation = Mat3::fromEulerXYZ(p.rotation);
        auto it = level_.entities.find(p.entityName);
        o.entity = it != level_.entities.end() ? &it->second : nullptr;
        o.isTerrainTile = p.entityName == "ENT_FLOOR_TEST";
        o.basePosition = p.position;
        if (o.entity) o.visual = classifyEntityMeshes(*o.entity);
        o.visible = !o.isTerrainTile && !isInvisibleMarker(p) && o.entity;
        if (!o.entity && !isInvisibleMarker(p)) log::debug("{}: entity {} not found", info_.id, p.entityName);
        objects_.push_back(o);
    }
    for (size_t i = 0; i < objects_.size(); ++i) {
        WorldObject& o = objects_[i];
        if (!o.entity || o.entity->meshes.empty() || o.isTerrainTile) continue;
        Mat4 transform = objectTransform(o.position, o.rotation, o.placement.scale * kModelScale);
        if (isFloorScript(o.placement.script)) {
            collision_.addFloorMesh(o.entity->meshes.front(), transform);
        } else if (isObstacleScript(o.placement.script)) {
            const Mesh& m = o.entity->meshes.front();
            Vec3 scale = o.placement.scale * kModelScale;
            Vec3 localCenter = (m.boundsMin + m.boundsMax) * 0.5f;
            Vec3 half = (m.boundsMax - m.boundsMin) * 0.5f;
            OrientedBox box;
            box.center = transform.transformPoint(localCenter);
            box.rotation = o.rotation;
            box.halfSize = {half.x * std::fabs(scale.x), half.y * std::fabs(scale.y), half.z * std::fabs(scale.z)};
            box.objectIndex = static_cast<int>(i);
            collision_.addObstacle(box);
            o.solid = true;
        }
    }
}

void World::buildHeliModel() {
    // The flyable helicopter is the entity containing MDL_FUSELAGE.
    for (const auto& [name, entity] : chopper_.entities) {
        const Mesh* fuselage = entity.findMesh("MDL_FUSELAGE");
        if (!fuselage) continue;
        const Entity& e = level_.entities.at(name);
        heliModel_.fuselage = e.findMesh("MDL_FUSELAGE");
        // "MROTOR" is the translucent blurred disc, "MROTOR1" the solid blades.
        heliModel_.mainRotorFast = e.findMesh("MDL_MROTOR");
        heliModel_.tailRotorFast = e.findMesh("MDL_TROTOR");
        heliModel_.mainRotorSlow = e.findMesh("MDL_MROTOR1");
        heliModel_.tailRotorSlow = e.findMesh("MDL_TROTOR1");
        break;
    }
    if (auto it = level_.entities.find("ENT_VSHADOW"); it != level_.entities.end() && !it->second.meshes.empty())
        heliModel_.shadow = &it->second.meshes.front();
    if (auto it = level_.entities.find("ENT_STICK"); it != level_.entities.end()) heliModel_.trainingGear = &it->second;
    heliModel_.mainRotorY = static_cast<float>(chopper_.var("MAINROTOR_YOFFSET", -400)) / 8.0f;
    heliModel_.tailRotorZ = static_cast<float>(chopper_.var("TAILROTOR_ZOFFSET", -1700)) / 8.0f;
    heliModel_.tailRotorY = static_cast<float>(chopper_.var("TAILROTOR_YOFFSET", 0)) / 8.0f;
    if (!heliModel_.fuselage) throw FormatError("helicopter model not found in chopper data");
}

float World::groundHeight(float x, float z) const {
    return collision_.floorHeight(x, z, -1e9f);
}

Vec3 World::startPosition() const {
    if (!level_.hasVar("CHOPPER_X_POS")) {
        // Levels without an explicit start use the start pad (landing pad
        // whose order byte is 0); the helicopter rests on it.
        for (const auto& o : objects_) {
            const std::string& s = o.placement.script;
            if ((s == "CODE_LANDING" || s == "CODE_PADCLOCK") && (o.placement.params[5] & 0xFF) == 0)
                return {o.position.x, o.position.y - 60.0f, o.position.z};
        }
        // No pad either: stand on the ground at the origin.
        return {0, groundHeight(0, 0) - 60.0f, 0};
    }
    Vec3 p{static_cast<float>(level_.var("CHOPPER_X_POS")), static_cast<float>(level_.var("CHOPPER_Y_POS")),
           static_cast<float>(level_.var("CHOPPER_Z_POS"))};
    return p;
}

void World::setupHeli(HeliPhysics& physics) const {
    // Geometry comes from the chopper file; levels may override it.
    // Levels may override the helicopter's values; a helicopter file that
    // leaves a value at 0 uses the standard helicopter's value.
    auto var = [this](const char* name, int fallback) {
        if (level_.hasVar(name)) return static_cast<float>(level_.var(name));
        int value = chopper_.var(name, 0);
        return static_cast<float>(value != 0 ? value : fallback);
    };
    HeliGeometry& g = physics.geometry;
    if (chopper_.var("SKIDC_HEIGHT") == 0 && chopper_.var("BALLC_HEIGHT") == 0 && !level_.hasVar("SKIDC_HEIGHT")) {
        // The small trainer helicopter has no contact data; the original
        // uses fixed points (+-20, 20, +-20) and no rotor strike in lessons.
        g.skidHalfWidth = 20;
        g.skidHeight = 20;
        g.skidFront = 20;
        g.skidBack = -20;
        g.rotorRadius = 0;
        g.tailPoint = {0, 0, 0};
        return finishHeliSetup(physics);
    }
    bool trainingGear = level_.var("STICK_ENABLE", 0) != 0 || chopper_.var("STICK_ENABLE", 0) != 0;
    if (trainingGear && var("BALLC_LEFTRIGHT", 0) > 0) {
        g.skidHalfWidth = var("BALLC_LEFTRIGHT", 230);
        g.skidHeight = var("BALLC_HEIGHT", 140);
        g.skidFront = var("BALLC_FRONT", 230);
        g.skidBack = var("BALLC_BACK", -230);
    } else {
        g.skidHalfWidth = var("SKIDC_LEFTRIGHT", 50);
        g.skidHeight = var("SKIDC_HEIGHT", 65);
        g.skidFront = var("SKIDC_FRONT", 90);
        g.skidBack = var("SKIDC_BACK", -20);
    }
    g.rotorCenter = {var("ROTC_XOFFSET", 0), var("ROTC_YOFFSET", -40), var("ROTC_ZOFFSET", 0)};
    g.rotorRadius = var("ROTC_RADIUS", 250);
    g.tailPoint = {var("TAILC_XOFFSET", 0), var("TAILC_YOFFSET", 10), var("TAILC_ZOFFSET", -240)};
    finishHeliSetup(physics);
}

void World::finishHeliSetup(HeliPhysics& physics) const {
    const HeliGeometry& g = physics.geometry;

    HeliConstraints& c = physics.constraints;
    c.lockXZ = level_.var("CHOPPER_LOCK_XZ") != 0;
    c.lockY = level_.var("CHOPPER_LOCK_Y") != 0;
    c.lockPitch = level_.var("CHOPPER_LOCK_X_ROT") != 0;
    c.lockYaw = level_.var("CHOPPER_LOCK_Y_ROT") != 0;
    c.lockRoll = level_.var("CHOPPER_LOCK_Z_ROT") != 0;
    c.ceilingY = static_cast<float>(level_.var("MAX_CHOP_HEIGHT", -1500));
    c.minX = static_cast<float>(level_.var("EXTENT_XMIN", -5000));
    c.maxX = static_cast<float>(level_.var("EXTENT_XMAX", 5000));
    c.minZ = static_cast<float>(level_.var("EXTENT_ZMIN", -5000));
    c.maxZ = static_cast<float>(level_.var("EXTENT_ZMAX", 5000));

    HeliState& s = physics.mutableState();
    s.mode = level_.var("STUNT_ON") != 0 ? FlightMode::Stunt : FlightMode::Normal;
    s.autoLevel = level_.hasVar("AUTO_ON") ? level_.var("AUTO_ON") != 0 : true;

    Vec3 start = startPosition();
    physics.reset(start, 0.0f);
    // Rest the skids on the floor if the start position is below it.
    float floor = groundHeight(start.x, start.z);
    float lowest = start.y + g.skidHeight;
    if (lowest > floor) physics.mutableState().position.y = floor - g.skidHeight;
}

Vec3 World::backgroundColor() const {
    return {static_cast<float>(level_.var("BG_COLOR_RED", 45)) / 255.0f,
            static_cast<float>(level_.var("BG_COLOR_GREEN", 90)) / 255.0f,
            static_cast<float>(level_.var("BG_COLOR_BLUE", 135)) / 255.0f};
}

void World::update(float dt) {
    for (auto& o : objects_) {
        o.animationTime += dt;
        const std::string& script = o.placement.script;
        // Simple ambient motion of decorative and target objects.
        if (script == "CODE_CLOUDS") {
            o.position.x = o.basePosition.x + std::fmod(o.animationTime * 40.0f, 6000.0f) - 3000.0f;
        } else if (script == "CODE_BLUBALL" || script == "CODE_TBALLN" || script == "CODE_BALLOONS") {
            float phase = o.basePosition.x * 0.01f + o.basePosition.z * 0.013f;
            o.position.y = o.basePosition.y + 25.0f * std::sin(o.animationTime * 2.0f + phase);
        }
        if (o.popTime >= 0) {
            o.popTime += dt;
            if (o.popTime > 0.35f) {
                o.visible = false;
                o.popTime = -1;
            }
        }
    }
}

} // namespace rcsc
