#pragma once
// The gameplay screen: runs one attempt of a level (briefing, flight,
// crash/finish handling, pause menu).
#include <memory>
#include <string>

#include "core/app.hpp"
#include "assets/replay.hpp"
#include "game/camera.hpp"
#include "game/effects.hpp"
#include "game/mission.hpp"
#include "game/world.hpp"
#include "physics/heli_physics.hpp"

namespace rcsc {

class SessionAudio;

class GameSession : public Screen {
public:
    /// `demo`: attract mode - an autopilot flies, the camera orbits, any
    /// button returns to the title.
    GameSession(App& app, const LevelInfo& level, bool demo = false);
    ~GameSession() override;

    void update() override;
    void render() override;
    void onResume() override;

private:
    enum class Phase { Briefing, Countdown, Flying, Crashed, Finished };

    void restart();
    void uploadWorldResources();
    void updateFlight(bool controlsEnabled);
    void handleCrash(bool hitObstacle, const Vec3& pushAway);
    void finish();
    HeliControls readControls();
    void fireShot();

    void renderScene();
    void renderHeli(const Vec3& position, const Mat3& orientation);
    void renderShadow(const Vec3& position, const Mat3& orientation);
    void renderEffects();
    void renderHud();
    void renderDebugOverlay();
    void renderMarker();
    void renderTimeBar();
    /// Draws an original sprite (SPR_*) at its stored position, or at x/y if
    /// given. Original UI coordinates are 640 x 240; the HUD uses 640 x 480.
    bool drawSprite(const std::string& name, float x = -1, float y = -1, float alpha = 1.0f);
    const SpriteDef* findSprite(const std::string& name) const;

    HeliControls demoControls();
    bool demo_ = false;
    Replay replay_;
    size_t replayTick_ = 0;
    LevelInfo level_;
    std::unique_ptr<World> world_;
    HeliPhysics physics_;
    FlightCamera camera_;
    std::unique_ptr<Mission> mission_;
    std::unique_ptr<SessionAudio> audio_;
    Effects effects_;
    bool wrecked_ = false; ///< the helicopter was replaced by its wreckage

    Phase phase_ = Phase::Briefing;
    int phaseFrames_ = 0;       ///< frames spent in the current phase
    int crashCount_ = 0;
    float rotorAngle_ = 0;      ///< PSX units, time based like the original
    float tailRotorAngle_ = 0;
    HeliControls lastControls_;
    // previous simulation state, for drawing between two steps
    Vec3 previousHeliPosition_;
    Mat3 previousHeliOrientation_;
    Vec3 previousCameraPosition_, previousCameraTarget_;
    std::string popupText_;
    int popupFrames_ = 0;
    std::vector<Vec3> shots_;   ///< active shot positions (visual)
    std::vector<Vec3> shotVelocities_;
    bool resultSubmitted_ = false;
    MissionResult result_;
    // two player mode (turns): results of both players
    int currentPlayer_ = 0;
    MissionResult playerResults_[2];
    int playersAtStart_ = 1;
    int winner() const;
};

std::unique_ptr<Screen> makeGameplayScreen(App& app, const std::string& levelId);
std::unique_ptr<Screen> makeDemoScreen(App& app);

} // namespace rcsc
