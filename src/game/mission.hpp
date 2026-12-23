#pragma once
// Mission rules. Each level kind has its own objective; the concrete targets
// (pads, rings, balloons, ...) are the level's objects with the matching
// behaviour script. See docs/GAME_MECHANICS.md for the rules.
#include <memory>
#include <string>
#include <vector>

#include "core/math.hpp"
#include "game/level_catalog.hpp"
#include "game/progress.hpp"

namespace rcsc {

class World;
struct HeliState;

enum class MissionStatus { Intro, Running, Succeeded, Failed };

/// What the HUD shows about the mission.
struct MissionHud {
    std::string title;
    std::vector<std::string> briefing;    ///< shown before the start
    std::string objective;                ///< short line during the flight
    std::string progressText;             ///< e.g. "3 / 5"
    float timeSeconds = 0;
    float timeLimitSeconds = 0;           ///< 0 = none
    int score = 0;
    bool showScore = false;
    Vec3 markerPosition;                  ///< current target (for the arrow)
    bool hasMarker = false;
    float hoverProgress = -1;
    float fuel = -1;                      ///< 0..1, -1 = no fuel gauge             ///< 0..1 while hovering, -1 = hidden
};

/// Events the session reacts to (sounds, effects).
struct MissionEvents {
    bool targetReached = false;
    bool targetMissed = false;
    bool bonus = false;
    std::string message; ///< short popup text
    bool crash = false;  ///< the rules crash the helicopter (e.g. goal post hit)
};

struct MissionResult {
    MissionStatus status = MissionStatus::Running;
    LevelRecord record;
    std::vector<std::string> summary;
};

class Mission {
public:
    virtual ~Mission() = default;

    /// One simulation step. `dt` in seconds.
    virtual MissionEvents update(World& world, const HeliState& heli, float dt) = 0;
    /// Called when the helicopter fires (shooting levels); returns true if hit.
    virtual bool onShot(World&, const Vec3& /*from*/, const Vec3& /*direction*/) { return false; }
    /// Called when the helicopter crashed.
    virtual void onCrash() { status_ = MissionStatus::Failed; failReason_ = "Absturz!"; }

    MissionStatus status() const { return status_; }
    const MissionHud& hud() const { return hud_; }
    const std::string& failReason() const { return failReason_; }
    virtual MissionResult result() const;

    void start() { status_ = MissionStatus::Running; }

protected:
    /// Medal from the level's TIMEGLD/TIMESLV/TIMEBRZ settings (seconds).
    Medal medalForTime(float seconds) const;
    void setTimeLimits(int gold, int silver, int bronze);

    MissionStatus status_ = MissionStatus::Intro;
    MissionHud hud_;
    std::string failReason_;
    int goldTime_ = 0, silverTime_ = 0, bronzeTime_ = 0;
};

/// Creates the mission logic for a level.
std::unique_ptr<Mission> createMission(World& world);

} // namespace rcsc
