#pragma once
// Runtime representation of a loaded level: placed objects, terrain and the
// player's helicopter model.
#include <string>
#include <vector>

#include "assets/level_data.hpp"
#include "core/math.hpp"
#include "game/level_catalog.hpp"
#include "game/object_visuals.hpp"
#include "physics/collision.hpp"
#include "physics/heli_physics.hpp"

namespace rcsc {

class GameData;

struct WorldObject {
    ObjectPlacement placement;
    const Entity* entity = nullptr;
    Mat3 rotation;
    Vec3 position;
    bool visible = true;
    bool solid = false;      ///< blocks the helicopter
    float animationTime = 0; ///< seconds, for simple object animation
    int state = 0;           ///< mission specific (e.g. ring passed, target hit)
    bool isTerrainTile = false;
    EntityVisual visual;     ///< which meshes are parts, frames, markers
    bool isTarget = false;   ///< current mission target (markers visible)
    float popTime = -1;      ///< >= 0: burst animation running (seconds)
    int number = -1;         ///< checkpoint number shown on the object
    Vec3 basePosition;       ///< placement position (animations offset from it)

    /// Starts the "collected" effect: burst mesh if available, then hidden.
    void pop() { popTime = 0; }
};

/// The helicopter's visual parts (from the chopper WAD).
struct HeliModel {
    const Mesh* fuselage = nullptr;
    const Mesh* mainRotorSlow = nullptr;  ///< individual blades
    const Mesh* mainRotorFast = nullptr;  ///< blurred disc
    const Mesh* tailRotorSlow = nullptr;
    const Mesh* tailRotorFast = nullptr;
    const Mesh* shadow = nullptr;
    const Entity* trainingGear = nullptr; ///< training balls/stick (training levels)
    float mainRotorY = -50;   ///< MAINROTOR_YOFFSET / 8
    float tailRotorZ = -212;  ///< TAILROTOR_ZOFFSET / 8
    float tailRotorY = 0;     ///< TAILROTOR_YOFFSET / 8
};

class World {
public:
    /// Loads the level and its helicopter. Throws FormatError on broken data.
    World(GameData& data, const LevelInfo& info, const std::string& chopperWad);

    const LevelInfo& info() const { return info_; }
    const LevelData& level() const { return level_; }
    std::vector<WorldObject>& objects() { return objects_; }
    const std::vector<WorldObject>& objects() const { return objects_; }
    const HeliModel& heliModel() const { return heliModel_; }
    const CollisionWorld& collision() const { return collision_; }

    /// Floor height (Y, down) at x/z including solid object tops.
    float groundHeight(float x, float z) const;

    /// Configures physics geometry, constraints and start position from the level.
    void setupHeli(HeliPhysics& physics) const;
    Vec3 startPosition() const;

    Vec3 backgroundColor() const;
    void update(float dt);

private:
    void finishHeliSetup(HeliPhysics& physics) const;
    void buildObjects();
    void buildHeliModel();

    LevelInfo info_;
    LevelData level_;
    LevelData chopper_;
    std::vector<WorldObject> objects_;
    HeliModel heliModel_;
    CollisionWorld collision_;
};

} // namespace rcsc
