#include "game/game_session.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "assets/game_data.hpp"
#include "audio/session_audio.hpp"
#include "audio/ui_audio.hpp"
#include "core/log.hpp"
#include "core/settings.hpp"
#include "input/input_system.hpp"
#include "rendering/hud_renderer.hpp"
#include "rendering/renderer.hpp"
#include "ui/menu.hpp"

namespace rcsc {
namespace {

constexpr float kFrameSeconds = static_cast<float>(1.0 / kSimulationHz);
/// The original's real-time clock runs at 50 ticks per second; rotors spin
/// 199 (main) / 200 (tail) PSX angle units per tick.
constexpr float kMainRotorUnitsPerSecond = 199.0f * 50.0f;
constexpr float kTailRotorUnitsPerSecond = 200.0f * 50.0f;
/// After a crash the run ends after 4 seconds (fade starts after 3).
constexpr int kCrashFrames = static_cast<int>(4.0 * kSimulationHz);
constexpr int kCountdownFrames = static_cast<int>(1.2 * kSimulationHz);
constexpr float kHeliCollisionRadius = 120.0f;
constexpr float kShotSpeed = 160.0f;
constexpr int kShotFrames = 40;

std::string formatClock(float seconds) {
    int total = static_cast<int>(seconds * 100.0f);
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%02d:%02d.%02d", total / 6000, (total / 100) % 60, total % 100);
    return buffer;
}

const char* medalName(Medal m) {
    switch (m) {
    case Medal::Gold: return "GOLD";
    case Medal::Silver: return "SILBER";
    case Medal::Bronze: return "BRONZE";
    default: return "keine Medaille";
    }
}

/// In-game pause menu (overlay).
class PauseMenu : public Screen {
public:
    PauseMenu(App& app, std::function<void()> onRestart, std::function<void()> onQuit)
        : Screen(app), menu_("PAUSE") {
        menu_.addAction("Weiter", [this] { app_.popScreen(); });
        menu_.addAction("Neu starten", [this, onRestart] {
            app_.popScreen();
            onRestart();
        });
        menu_.addAction("Steuerung", [this] { app_.pushScreen(makeControlsMenu(app_)); });
        menu_.addAction("Level verlassen", [this, onQuit] {
            app_.popScreen();
            onQuit();
        });
    }
    void update() override {
        const InputState& in = ctx().input->state();
        if (in.wasPressed(ButtonAction::Pause) || in.wasPressed(ButtonAction::Back)) {
            app_.popScreen();
            return;
        }
        menu_.update(in, ctx().uiAudio);
    }
    void render() override {
        HudRenderer& hud = *ctx().hud;
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.fillRect(-2000, -2000, 5000, 5000, {0, 0, 0, 0.45f});
        menu_.render(hud, 150);
        hud.end();
    }
    bool isOpaque() const override { return false; }

private:
    Menu menu_;
};

} // namespace

void GameSession::uploadWorldResources() {
    Renderer& renderer = *ctx().renderer;
    renderer.clearLevelResources();
    for (const auto& [name, tex] : world_->level().textures) renderer.textures().add(tex);
    renderer.setTerrain(world_->level());
}

GameSession::GameSession(App& app, const LevelInfo& level, bool demo) : Screen(app), demo_(demo), level_(level) {
    // Lessons use the trainer; everything else the helicopter chosen in the menu.
    if (demo_) level_.chopperWad = "chop04d.wad";
    else if (level_.group != LevelGroup::Training) {
        const auto& choppers = selectableChoppers();
        level_.chopperWad = choppers[static_cast<size_t>(ctx().settings->chopperIndex) % choppers.size()];
    }
    world_ = std::make_unique<World>(*ctx().data, level_, level_.chopperWad);
    uploadWorldResources();
    for (const auto& [name, tex] : world_->level().textures) ctx().hud->addTexture(tex);
    ctx().uiAudio->stopMusic();
    audio_ = std::make_unique<SessionAudio>(*ctx().audio, *ctx().data, level_);
    restart();
}

GameSession::~GameSession() {
    if (audio_) audio_->stopAll();
}

void GameSession::restart() {
    // Rebuild the world so that popped balloons etc. come back.
    if (phase_ != Phase::Briefing || mission_) {
        world_ = std::make_unique<World>(*ctx().data, level_, level_.chopperWad);
        uploadWorldResources();
    }
    world_->setupHeli(physics_);
    const LevelData& lv = world_->level();
    CameraSettings& cs = camera_.settings;
    cs.eyeHeight = static_cast<float>(lv.var("CAMERA_FLOOR", 600));
    cs.chaseDistance = static_cast<float>(lv.var("CLOSE_CHASE_DIST", 1500));
    cs.bindMinX = static_cast<float>(lv.var("CAM_BIND_XMIN", -10000));
    cs.bindMaxX = static_cast<float>(lv.var("CAM_BIND_XMAX", 10000));
    cs.bindMinZ = static_cast<float>(lv.var("CAM_BIND_ZMIN", -10000));
    cs.bindMaxZ = static_cast<float>(lv.var("CAM_BIND_ZMAX", 10000));
    cs.allowSwitching = !lv.hasVar("CAM_CHANGE_FLAG") || lv.var("CAM_CHANGE_FLAG") != 0;
    cs.finalPosition = {static_cast<float>(lv.var("FINAL_CAM_POS_X")), static_cast<float>(lv.var("FINAL_CAM_POS_Y")),
                        static_cast<float>(lv.var("FINAL_CAM_POS_Z"))};
    cs.finalTarget = {static_cast<float>(lv.var("FINAL_CAM_TAR_X")), static_cast<float>(lv.var("FINAL_CAM_TAR_Y")),
                      static_cast<float>(lv.var("FINAL_CAM_TAR_Z"))};
    Vec3 camStart{static_cast<float>(lv.var("CAMERA_X_POS", -30)), static_cast<float>(lv.var("CAMERA_Y_POS", 0)),
                  static_cast<float>(lv.var("CAMERA_Z_POS", -2100))};
    int mode = lv.var("CAMERA_DEFAULT", 1);
    if (mode != 0 && mode != 1 && mode != 2 && mode != 3) mode = 1;
    auto ground = [this](float x, float z) { return world_->groundHeight(x, z); };
    camera_.reset(static_cast<CameraMode>(mode), camStart, physics_.state().position, ground);

    previousHeliPosition_ = physics_.state().position;
    previousHeliOrientation_ = physics_.state().orientation;
    previousCameraPosition_ = camera_.position();
    previousCameraTarget_ = camera_.lookTarget();
    if (currentPlayer_ == 0) playersAtStart_ = ctx().playerCount;
    effects_.bind(world_->level());
    effects_.clear();
    wrecked_ = false;
    mission_ = createMission(*world_);
    phase_ = Phase::Briefing;
    phaseFrames_ = 0;
    crashCount_ = 0;
    resultSubmitted_ = false;
    shots_.clear();
    shotVelocities_.clear();
    // Levels that start in the air begin with a spinning rotor and the
    // keyboard throttle near hover; on the ground everything starts idle.
    const HeliState& start = physics_.state();
    bool airborne = start.position.y + physics_.geometry.skidHeight < world_->groundHeight(start.position.x, start.position.z) - 50;
    if (airborne) physics_.mutableState().engineRpm = physics_.params.engineMaxRpm * 0.8f;
    ctx().input->resetThrottle(airborne ? 0.76f : 0.0f);
    if (audio_) audio_->onRestart();
    // Skip the briefing when there is nothing to read.
    if (mission_->hud().briefing.empty()) phase_ = Phase::Countdown;
    if (demo_ && ctx().data->hasFile("level3c.wad")) {
        try {
            if (const WadRecord* rec = ctx().data->wad("level3c.wad").find(WadRecordType::Replay, "VCR REPLAY")) {
                replay_ = decodeReplay(*rec);
                replayTick_ = 0;
                HeliState& hs = physics_.mutableState();
                hs.position = replay_.startPosition;
                hs.orientation = replay_.startOrientation;
                hs.velocity = replay_.startVelocity;
                hs.engineRpm = physics_.params.engineMaxRpm * 0.8f;
                previousHeliPosition_ = hs.position;
            }
        } catch (const std::exception& e) {
            log::warn("demo replay: {}", e.what());
        }
    }
    if (demo_) {
        phase_ = Phase::Flying;
        mission_->start();
        if (replay_.ticks.empty()) camera_.setMode(CameraMode::Orbit, physics_.state().position, ground);
    }
}

void GameSession::onResume() {
    if (audio_) audio_->setPaused(false);
}

HeliControls GameSession::demoControls() {
    if (!replay_.ticks.empty()) {
        // Original demo: pad bytes as the default layout reads them.
        const ReplayTick& t = replay_.ticks[std::min(replayTick_, replay_.ticks.size() - 1)];
        auto lin = [](std::uint8_t b) { return (static_cast<float>(b) - 128.0f) / 127.0f; };
        HeliControls c;
        c.pitch = HeliPhysics::cyclicCurve(lin(t.leftY));
        c.roll = HeliPhysics::cyclicCurve(lin(t.leftX));
        c.yaw = lin(t.rightX);
        c.throttle = std::min((256.0f - static_cast<float>(t.rightY)) / 255.0f, 1.0f);
        ++replayTick_;
        return c;
    }
    // Simple autopilot: climb to ~500 units above the floor and drift around.
    const HeliState& s = physics_.state();
    float floor = world_->groundHeight(s.position.x, s.position.z);
    float height = floor - s.position.y;
    HeliControls c;
    c.throttle = std::clamp(0.75f + (500.0f - height) * 0.002f + s.velocity.y * 0.03f, 0.55f, 1.0f);
    float t = static_cast<float>(phaseFrames_) * 0.02f;
    c.yaw = 0.35f * std::sin(t * 0.7f);
    c.pitch = height > 300 ? HeliPhysics::cyclicCurve(-0.6f * (0.5f + 0.5f * std::sin(t))) : 0.0f;
    return c;
}

HeliControls GameSession::readControls() {
    if (demo_) return demoControls();
    const InputState& in = ctx().input->state();
    HeliControls c;
    c.throttle = in.throttle;
    if (mission_ && mission_->hud().fuel == 0.0f) c.throttle = 0; // out of fuel: engine cut
    c.yaw = in.yaw;
    // Pad bytes give (b-128)/127, i.e. up to -1.008 towards forward/left.
    auto pad = [](float v) { return v < 0 ? v * (128.0f / 127.0f) : v; };
    c.pitch = HeliPhysics::cyclicCurve(pad(in.pitch));
    c.roll = HeliPhysics::cyclicCurve(pad(in.roll));
    c.cyclicCentred = std::fabs(in.pitch) < 0.05f && std::fabs(in.roll) < 0.05f;
    return c;
}

void GameSession::fireShot() {
    // The original limits the number of shots in the air (BULLETS_AT_ONCE).
    int maxShots = std::max(1, world_->level().var("BULLETS_AT_ONCE", 3));
    if (static_cast<int>(shots_.size()) >= maxShots) return;
    const HeliState& s = physics_.state();
    Vec3 forward = s.orientation.column(2);
    Vec3 from = s.position + forward * 60.0f;
    shots_.push_back(from);
    shotVelocities_.push_back(forward * kShotSpeed + s.velocity);
    if (mission_->onShot(*world_, from, normalize(forward))) {
        popupText_ = "Treffer!";
        popupFrames_ = 40;
        if (audio_) audio_->playEvent(SessionAudio::Event::Hit);
    } else if (audio_) {
        audio_->playEvent(SessionAudio::Event::Shot);
    }
}

void GameSession::handleCrash(bool hitObstacle, const Vec3& pushAway) {
    HeliState& s = physics_.mutableState();
    // The demo replays recorded inputs; small differences of the flight
    // model must not end it, so the helicopter cannot crash there.
    if (demo_) {
        if (hitObstacle) s.velocity = s.velocity * 0.5f;
        return;
    }
    // Bounce up and tumble like the original's crash handler.
    float bounce = std::min(-30.0f + 5.0f * static_cast<float>(crashCount_), 0.0f);
    s.velocity.y = bounce;
    if (hitObstacle) {
        s.velocity.x = pushAway.x / 30.0f;
        s.velocity.z = pushAway.z / 30.0f;
        s.angularVelocity.y = -200;
    } else {
        int pattern = crashCount_ % 4;
        const float yaw[4] = {-200, 200, -300, -250}, roll[4] = {200, -200, 250, -324};
        s.angularVelocity.y = yaw[pattern];
        s.angularVelocity.z = roll[pattern];
    }
    ++crashCount_;
    if (!wrecked_) {
        // The original swaps the helicopter for bent parts flying apart.
        effects_.spawnWreckage(s.position, s.orientation, s.velocity * static_cast<float>(kSimulationHz));
        wrecked_ = effects_.hasWreckage();
    }
    if (phase_ == Phase::Flying) {
        phase_ = Phase::Crashed;
        phaseFrames_ = 0;
        mission_->onCrash();
        auto ground = [this](float x, float z) { return world_->groundHeight(x, z); };
        if (camera_.mode() != CameraMode::WalkingPilot) camera_.setMode(CameraMode::WalkingPilot, s.position, ground);
        if (audio_) audio_->playEvent(SessionAudio::Event::Crash);
        ctx().input->rumble(1.0f, 600);
    }
}

void GameSession::updateFlight(bool controlsEnabled) {
    HeliControls controls = controlsEnabled ? readControls() : HeliControls{};
    if (!controlsEnabled) controls.throttle = 0.0f;
    lastControls_ = controls;
    const InputState& in = ctx().input->state();
    const LevelData& lv = world_->level();
    HeliState& state = physics_.mutableState();
    if (controlsEnabled && in.wasPressed(ButtonAction::Stunt) && lv.var("STUNT_ENABLE") == 1) {
        state.mode = state.mode == FlightMode::Stunt ? FlightMode::Normal : FlightMode::Stunt;
        popupText_ = state.mode == FlightMode::Stunt ? "Stunt-Modus" : "Normal-Modus";
        popupFrames_ = 40;
    }
    if (controlsEnabled && in.wasPressed(ButtonAction::AutoLevel)) {
        state.autoLevel = !state.autoLevel;
        popupText_ = state.autoLevel ? "Auto-Level an" : "Auto-Level aus";
        popupFrames_ = 40;
    }
    if (controlsEnabled && lv.var("SHOOTING") == 1 && in.wasPressed(ButtonAction::Fire)) fireShot();

    const World& world = *world_;
    // The physics ground query ignores floors above the helicopter's skids.
    float skidY = physics_.state().position.y + physics_.geometry.skidHeight;
    auto ground = [&world, skidY](float x, float z) { return world.collision().floorHeight(x, z, skidY - 200.0f); };
    physics_.step(controls, ground);

    const HeliState& s = physics_.state();
    if (s.rotorStrike && phase_ != Phase::Finished) handleCrash(false, {});
    auto hit = world.collision().sphereOverlap(s.position, kHeliCollisionRadius);
    if (hit && phase_ != Phase::Finished) {
        physics_.mutableState().position += hit->push;
        handleCrash(true, hit->push * 30.0f);
    }

    auto cameraGround = [this](float x, float z) { return world_->groundHeight(x, z); };
    if (in.wasPressed(ButtonAction::Camera)) camera_.cycleMode(s.position, cameraGround);
    int side = (in.isHeld(ButtonAction::CameraRight) ? 1 : 0) - (in.isHeld(ButtonAction::CameraLeft) ? 1 : 0);
    camera_.update(s.position, s.orientation.column(2), side, cameraGround);

    if (audio_) audio_->update(s, camera_.position());

    // effects
    float floorBelow = world.groundHeight(s.position.x, s.position.z);
    if (!wrecked_) {
        effects_.emitRotorWash(s.position, floorBelow, s.rotorRpm, kFrameSeconds);
        if (world.level().var("CHOP_SMOKE_FLAG") != 0 && s.engineRpm > 6000)
            effects_.emitSmoke(physics_.localToWorld({0, -10, -60}), kFrameSeconds);
    }
    if (hit) effects_.emitSparks(s.position, 6);
    if (s.touchedDown && s.impactSpeed > 4) ctx().input->rumble(std::min(s.impactSpeed / 24.0f, 1.0f), 150);
    effects_.update(kFrameSeconds, [&world](float x, float z) { return world.groundHeight(x, z); });
}

int GameSession::winner() const {
    const LevelRecord& a = playerResults_[0].record;
    const LevelRecord& b = playerResults_[1].record;
    if (a.completed != b.completed) return a.completed ? 0 : 1;
    if (a.medal != b.medal) return a.medal > b.medal ? 0 : 1;
    if (a.bestScore != b.bestScore) return a.bestScore > b.bestScore ? 0 : 1;
    if (a.bestTimeSeconds != b.bestTimeSeconds && a.bestTimeSeconds > 0 && b.bestTimeSeconds > 0)
        return a.bestTimeSeconds < b.bestTimeSeconds ? 0 : 1;
    return -1; // draw
}

void GameSession::finish() {
    phase_ = Phase::Finished;
    phaseFrames_ = 0;
    result_ = mission_->result();
    playerResults_[currentPlayer_] = result_;
    if (!resultSubmitted_) {
        resultSubmitted_ = true;
        if (result_.record.completed) {
            ctx().progress->submit(level_.id, result_.record);
            ctx().progress->save(PlayerProgress::defaultFile());
        }
    }
    if (audio_) audio_->playEvent(result_.status == MissionStatus::Succeeded ? SessionAudio::Event::Success
                                                                              : SessionAudio::Event::Fail);
}

void GameSession::update() {
    const InputState& in = ctx().input->state();
    previousHeliPosition_ = physics_.state().position;
    previousHeliOrientation_ = physics_.state().orientation;
    previousCameraPosition_ = camera_.position();
    previousCameraTarget_ = camera_.lookTarget();
    ++phaseFrames_;
    if (popupFrames_ > 0) --popupFrames_;
    rotorAngle_ -= kMainRotorUnitsPerSecond * kFrameSeconds;
    tailRotorAngle_ -= kTailRotorUnitsPerSecond * kFrameSeconds;
    world_->update(kFrameSeconds);

    for (size_t i = 0; i < shots_.size();) {
        shots_[i] += shotVelocities_[i];
        if (static_cast<int>(i) < 0 || length(shots_[i] - physics_.state().position) > kShotSpeed * kShotFrames) {
            shots_.erase(shots_.begin() + static_cast<long>(i));
            shotVelocities_.erase(shotVelocities_.begin() + static_cast<long>(i));
        } else {
            ++i;
        }
    }

    if (demo_) {
        bool anyButton = false;
        for (bool b : in.pressed) anyButton |= b;
        bool replayOver = !replay_.ticks.empty() && replayTick_ >= replay_.ticks.size();
        if (anyButton || replayOver || phaseFrames_ > static_cast<int>(70 * kSimulationHz) || phase_ == Phase::Crashed) {
            app_.popScreen();
            return;
        }
    }
    if (phase_ != Phase::Finished && phase_ != Phase::Briefing && in.wasPressed(ButtonAction::Pause)) {
        if (audio_) audio_->setPaused(true);
        app_.pushScreen(std::make_unique<PauseMenu>(app_, [this] { restart(); }, [this] { app_.popScreen(); }));
        return;
    }
    if (in.wasPressed(ButtonAction::Restart) && phase_ != Phase::Briefing) {
        restart();
        return;
    }

    switch (phase_) {
    case Phase::Briefing:
        updateFlight(false);
        if (in.wasPressed(ButtonAction::Confirm) || in.wasPressed(ButtonAction::Pause)) {
            phase_ = Phase::Countdown;
            phaseFrames_ = 0;
        } else if (in.wasPressed(ButtonAction::Back)) {
            app_.popScreen();
        }
        break;
    case Phase::Countdown:
        updateFlight(false);
        if (phaseFrames_ >= kCountdownFrames) {
            phase_ = Phase::Flying;
            phaseFrames_ = 0;
            mission_->start();
        }
        break;
    case Phase::Flying: {
        updateFlight(true);
        if (phase_ != Phase::Flying) break;
        MissionEvents events = mission_->update(*world_, physics_.state(), kFrameSeconds);
        if (events.crash) {
            popupText_ = "Pfosten!";
            popupFrames_ = 40;
            handleCrash(true, physics_.state().velocity * -30.0f);
            break;
        }
        if (events.targetReached) {
            popupText_ = events.message.empty() ? "Gut!" : events.message;
            popupFrames_ = 30;
            if (audio_) audio_->playEvent(SessionAudio::Event::Target);
        }
        if (mission_->status() == MissionStatus::Succeeded || mission_->status() == MissionStatus::Failed) finish();
        break;
    }
    case Phase::Crashed:
        updateFlight(false);
        if (phaseFrames_ >= kCrashFrames) finish();
        break;
    case Phase::Finished:
        updateFlight(false);
        if (phaseFrames_ > 20) {
            if (in.wasPressed(ButtonAction::Confirm)) {
                // Two players: the second player flies next, then both start over.
                if (playersAtStart_ == 2) currentPlayer_ = currentPlayer_ == 0 ? 1 : 0;
                restart();
            }
            else if (in.wasPressed(ButtonAction::Back)) app_.popScreen();
        }
        break;
    }
}

void GameSession::renderHeli(const Vec3& position, const Mat3& orientation) {
    Renderer& r = *ctx().renderer;
    const HeliModel& model = world_->heliModel();
    Vec3 scale{kModelScale, kModelScale, kModelScale};
    Mat4 body = objectTransform(position, orientation, scale);
    if (model.fuselage) r.drawMesh(*model.fuselage, body);

    // Main rotor: time based spin, head tilted by the cyclic (+-128 units).
    float rpm = physics_.state().rotorRpm;
    bool fast = rpm > 900.0f;
    Mat3 head = Mat3::rotationX(psxAngleToRadians(lastControls_.pitch * 128.0f)) *
                Mat3::rotationZ(psxAngleToRadians(lastControls_.roll * 128.0f)) *
                Mat3::rotationY(psxAngleToRadians(fast ? rotorAngle_ : rotorAngle_ * std::min(rpm / 900.0f, 1.0f)));
    const Mesh* mainRotor = fast && model.mainRotorFast ? model.mainRotorFast : model.mainRotorSlow;
    if (mainRotor) {
        Vec3 offset = orientation * Vec3{0, model.mainRotorY, 0};
        r.drawMesh(*mainRotor, objectTransform(position + offset, orientation * head, scale));
    }
    const Mesh* tailRotor = fast && model.tailRotorFast ? model.tailRotorFast : model.tailRotorSlow;
    if (tailRotor) {
        Vec3 offset = orientation * Vec3{0, model.tailRotorY, model.tailRotorZ};
        Mat3 spin = Mat3::rotationX(psxAngleToRadians(tailRotorAngle_));
        r.drawMesh(*tailRotor, objectTransform(position + offset, orientation * spin, scale));
    }
}

void GameSession::renderShadow(const Vec3& position, const Mat3& orientation) {
    const HeliModel& model = world_->heliModel();
    if (!model.shadow) return;
    // Flatten the shadow mesh onto the floor below the helicopter.
    float floor = world_->groundHeight(position.x, position.z) - 2.0f;
    Vec3 forward = orientation.column(2);
    float heading = std::atan2(forward.x, forward.z);
    float height = floor - position.y;
    float fade = std::clamp(1.0f - height / 2500.0f, 0.15f, 1.0f);
    Mat4 m = objectTransform({position.x, floor, position.z}, Mat3::rotationY(heading),
                             {kModelScale, 0.0f, kModelScale});
    (void)fade;
    ctx().renderer->drawMesh(*model.shadow, m);
}

void GameSession::renderEffects() {
    Renderer& r = *ctx().renderer;
    for (const auto& d : effects_.debris())
        r.drawMesh(*d.mesh, objectTransform(d.position, d.orientation, {kModelScale, kModelScale, kModelScale}));
    // Billboards face the camera (rotation around the vertical axis only).
    Vec3 toCamera = camera_.position();
    for (const auto& b : effects_.billboards()) {
        float t = b.age / b.life;
        float scale = (b.startScale + (b.endScale - b.startScale) * t) * kModelScale;
        float heading = std::atan2(toCamera.x - b.position.x, toCamera.z - b.position.z);
        Mat4 m = objectTransform(b.position, Mat3::rotationY(heading), {scale, scale, scale});
        r.drawMesh(*b.mesh, m, std::max(0.0f, b.startBrightness * (1.0f - t)));
    }
}

void GameSession::renderMarker() {
    const MissionHud& h = mission_->hud();
    if (!h.hasMarker || phase_ != Phase::Flying) return;
    Renderer& r = *ctx().renderer;
    // Pulsing ring around the current target.
    float pulse = 1.0f + 0.1f * std::sin(static_cast<float>(phaseFrames_) * 0.3f);
    r.addDebugCircle(h.markerPosition + Vec3{0, -4, 0}, 120.0f * pulse, {1.0f, 0.9f, 0.1f});
}

void GameSession::renderScene() {
    Renderer& r = *ctx().renderer;
    r.setRetroResolution(ctx().settings->retroResolution);
    r.beginFrame(ctx().screenWidth, ctx().screenHeight, world_->backgroundColor());
    float t = std::clamp(ctx().interpolation, 0.0f, 1.0f);
    CameraView view;
    view.eye = lerp(previousCameraPosition_, camera_.position(), t);
    view.target = lerp(previousCameraTarget_, camera_.lookTarget(), t);
    if (!ctx().options->fixedCamera.empty()) {
        float v[6] = {};
        std::sscanf(ctx().options->fixedCamera.c_str(), "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
        view.eye = {v[0], v[1], v[2]};
        view.target = {v[3], v[4], v[5]};
    }
    r.setCamera(view);
    r.drawTerrain();
    for (const auto& o : world_->objects()) {
        if (!o.visible || !o.entity) continue;
        Mat4 m = objectTransform(o.position, o.rotation, o.placement.scale * kModelScale);
        VisualState vs;
        vs.time = o.animationTime;
        vs.isTarget = o.isTarget && phase_ == Phase::Flying;
        vs.popping = o.popTime >= 0;
        vs.number = o.number;
        // Lesson 4: tiles stay red until the helicopter flew over them.
        bool covered = o.placement.script == "CODE_TRNTILE" && o.state == 0;
        for (const Mesh* mesh : visibleMeshes(o.visual, vs)) {
            if (covered) r.drawMeshTinted(*mesh, m, {1.4f, 0.35f, 0.35f});
            else r.drawMesh(*mesh, m);
        }
    }
    const HeliState& s = physics_.state();
    Vec3 heliPosition = lerp(previousHeliPosition_, s.position, t);
    Mat3 heliOrientation;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            heliOrientation.m[i][j] = previousHeliOrientation_.m[i][j] + (s.orientation.m[i][j] - previousHeliOrientation_.m[i][j]) * t;
    heliOrientation.orthonormalize();
    if (!wrecked_) {
        renderShadow(heliPosition, heliOrientation);
        renderHeli(heliPosition, heliOrientation);
    }
    renderEffects();
    auto shotEntity = world_->level().entities.find("ENT_SHOOT");
    for (const auto& shot : shots_) {
        if (shotEntity != world_->level().entities.end() && !shotEntity->second.meshes.empty()) {
            float heading = std::atan2(camera_.position().x - shot.x, camera_.position().z - shot.z);
            r.drawMesh(shotEntity->second.meshes.front(),
                       objectTransform(shot, Mat3::rotationY(heading), {kModelScale, kModelScale, kModelScale}));
        } else {
            r.addDebugBox(shot, {6, 6, 6}, {1, 1, 0.3f});
        }
    }
    renderMarker();
    if (ctx().debugOverlay) {
        auto skids = physics_.skidPointsLocal();
        for (const auto& p : skids) r.addDebugBox(physics_.localToWorld(p), {4, 4, 4}, {0, 1, 0});
        r.addDebugCircle(physics_.localToWorld(physics_.geometry.rotorCenter), physics_.geometry.rotorRadius, {1, 0.3f, 0.3f});
        for (const auto& box : world_->collision().obstacles()) r.addDebugBox(box.center, box.halfSize, {1, 0, 1});
    }
    r.flushDebugLines();
    r.endFrame();
}

void GameSession::renderTimeBar() {
    // Lessons with TIME_BAR_* show the elapsed time against the medal limits.
    const LevelData& lv = world_->level();
    if (!lv.hasVar("TIME_BAR_LEN") || phase_ == Phase::Briefing) return;
    float bronze = static_cast<float>(lv.var("TIMEBRZ", 120));
    if (bronze <= 0) return;
    float x = static_cast<float>(lv.var("TIME_BAR_START_X", 123));
    float y = static_cast<float>(lv.var("TIME_BAR_START_Y", 211)) * 2.0f;
    float length = static_cast<float>(lv.var("TIME_BAR_LEN", 347));
    HudRenderer& hud = *ctx().hud;
    auto at = [&](float seconds) { return x + length * std::clamp(seconds / bronze, 0.0f, 1.0f); };
    float gold = at(static_cast<float>(lv.var("TIMEGLD"))), silver = at(static_cast<float>(lv.var("TIMESLV")));
    hud.fillRect(x - 2, y - 2, length + 4, 14, {0, 0, 0, 0.55f});
    hud.fillRect(x, y, gold - x, 10, {0.95f, 0.8f, 0.2f, 0.8f});
    hud.fillRect(gold, y, silver - gold, 10, {0.8f, 0.8f, 0.85f, 0.8f});
    hud.fillRect(silver, y, x + length - silver, 10, {0.75f, 0.45f, 0.25f, 0.8f});
    float now = at(mission_->hud().timeSeconds);
    hud.fillRect(now - 2, y - 5, 4, 20, {1, 1, 1, 1});
}

const SpriteDef* GameSession::findSprite(const std::string& name) const {
    for (const auto& s : world_->level().sprites)
        if (s.name == name) return &s;
    return nullptr;
}

bool GameSession::drawSprite(const std::string& name, float x, float y, float alpha) {
    const SpriteDef* s = findSprite(name);
    if (!s) return false;
    float px = x >= 0 ? x : static_cast<float>(s->x);
    float py = y >= 0 ? y : static_cast<float>(s->y) * 2.0f;
    HudRenderer& hud = *ctx().hud;
    const GpuTexture* t = hud.textures().find(s->texture);
    if (!t) return false;
    float tw = static_cast<float>(t->width), th = static_cast<float>(t->height);
    hud.drawImageUv(t->id, px, py, static_cast<float>(s->width), static_cast<float>(s->height) * 2.0f,
                    static_cast<float>(s->u0) / tw, static_cast<float>(s->v0) / th, static_cast<float>(s->u1 + 1) / tw,
                    static_cast<float>(s->v1 + 1) / th, {1, 1, 1, alpha});
    return true;
}

void GameSession::renderHud() {
    HudRenderer& hud = *ctx().hud;
    if (demo_) {
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.drawText("DEMO", 320, 420, {1, 0.9f, 0.3f, 1}, Align::Center, 1.2f);
        hud.end();
        return;
    }
    const MissionHud& h = mission_->hud();
    const HeliState& s = physics_.state();
    hud.begin(ctx().screenWidth, ctx().screenHeight);
    const Color white{1, 1, 1, 1}, yellow{1, 0.9f, 0.3f, 1}, shadow{0, 0, 0, 0.6f};
    auto text = [&](const std::string& t, float x, float y, const Color& c, Align a, float scale = 1.0f) {
        hud.drawText(t, x + 2, y + 2, shadow, a, scale);
        hud.drawText(t, x, y, c, a, scale);
    };

    if (phase_ == Phase::Briefing) {
        hud.fillRect(60, 90, 520, 300, {0, 0, 0.1f, 0.65f});
        text(h.title, 320, 105, yellow, Align::Center, 1.2f);
        if (playersAtStart_ == 2) text("Spieler " + std::to_string(currentPlayer_ + 1), 320, 135, white, Align::Center, 0.8f);
        float y = 160;
        for (const auto& line : h.briefing) {
            text(line, 320, y, white, Align::Center, 0.8f);
            y += 30;
        }
        if (drawSprite("SPR_X_BUTTON", 180, 348)) text("Start", 212, 350, yellow, Align::Left, 0.7f);
        else text("X = Start", 260, 350, yellow, Align::Center, 0.7f);
        text("Dreieck = Zurueck", 380, 350, yellow, Align::Left, 0.7f);
    } else {
        if (playersAtStart_ == 2) text("SPIELER " + std::to_string(currentPlayer_ + 1), 320, 60, yellow, Align::Center, 0.8f);
        // clock and objective (top), status line (bottom)
        text(formatClock(h.timeSeconds), 620, 20, white, Align::Right);
        text(h.objective, 20, 20, white, Align::Left, 0.7f);
        if (!h.progressText.empty()) text(h.progressText, 20, 50, yellow, Align::Left, 0.8f);
        if (h.score > 0) text(std::to_string(h.score), 620, 50, yellow, Align::Right, 0.8f);
        // Camera icon of the original (bottom left).
        switch (camera_.mode()) {
        case CameraMode::WalkingPilot: drawSprite("SPR_WALK_CAM"); break;
        case CameraMode::StandingPilot: drawSprite("SPR_STATCAM"); break;
        case CameraMode::LooseFollow:
            drawSprite("SPR_CAM_COPTER");
            drawSprite("SPR_CHASECAM_SMOOTH");
            break;
        case CameraMode::CloseChase:
            drawSprite("SPR_CAM_COPTER");
            drawSprite("SPR_CHASECAM");
            break;
        default: break;
        }
        if (s.mode == FlightMode::Stunt) drawSprite("SPR_STUNTMOD", 540, 380, 0.9f);
        if (!s.autoLevel) text("AUTO-LEVEL AUS", 20, 440, yellow, Align::Left, 0.55f);
        // throttle bar
        hud.fillRect(600, 300, 16, 130, {0, 0, 0, 0.5f});
        float t = s.throttle;
        hud.fillRect(602, 302 + 126 * (1 - t), 12, 126 * t, {0.3f, 0.9f, 0.3f, 0.9f});
        renderTimeBar();
        if (h.fuel >= 0) {
            hud.drawText("SPRIT", 20, 400, white, Align::Left, 0.55f);
            hud.fillRect(80, 404, 120, 10, {0, 0, 0, 0.5f});
            Color c = h.fuel < 25.0f / 256 ? Color{1, 0.2f, 0.2f, 1} : h.fuel < 0.25f ? Color{1, 0.8f, 0.2f, 1} : Color{0.3f, 0.9f, 0.3f, 1};
            hud.fillRect(81, 405, 118 * h.fuel, 8, c);
        }
        if (h.hoverProgress >= 0) {
            // Original hover gauge: pole with a helicopter climbing up while
            // the hover time runs; falls back to a bar in other levels.
            const SpriteDef* pole = findSprite("SPR_HOVPOL");
            if (pole && drawSprite("SPR_HOVPOL", 560, 140)) {
                float top = 140, height = static_cast<float>(pole->height) * 2.0f;
                drawSprite("SPR_HOVCOP", 541, top + height * (1.0f - h.hoverProgress) - 12);
            } else {
                hud.fillRect(220, 400, 200, 14, {0, 0, 0, 0.5f});
                hud.fillRect(222, 402, 196 * h.hoverProgress, 10, {1, 0.8f, 0.2f, 1});
            }
        }
    }
    if (phase_ == Phase::Countdown) text(phaseFrames_ < kCountdownFrames / 2 ? "FERTIG?" : "LOS!", 320, 200, yellow, Align::Center, 1.5f);
    if (popupFrames_ > 0) text(popupText_, 320, 150, yellow, Align::Center, 1.2f);
    if (phase_ == Phase::Crashed) {
        float fade = std::clamp((static_cast<float>(phaseFrames_) - 3.0f * static_cast<float>(kSimulationHz)) /
                                    static_cast<float>(kSimulationHz), 0.0f, 1.0f);
        hud.fillRect(-2000, -2000, 5000, 5000, {0, 0, 0, fade});
        text("ABSTURZ!", 320, 200, {1, 0.3f, 0.2f, 1}, Align::Center, 1.5f);
    }
    if (phase_ == Phase::Finished) {
        bool success = result_.status == MissionStatus::Succeeded;
        hud.fillRect(100, 120, 440, 240, {0, 0, 0.1f, 0.75f});
        if (playersAtStart_ == 2 && currentPlayer_ == 1) {
            text("ERGEBNIS", 320, 135, yellow, Align::Center, 1.3f);
            for (int p = 0; p < 2; ++p) {
                const MissionResult& pr = playerResults_[p];
                std::string line = "Spieler " + std::to_string(p + 1) + ": " +
                                   (pr.record.completed ? medalName(pr.record.medal) : "nicht geschafft") + ", " +
                                   std::to_string(pr.record.bestScore) + " Punkte";
                text(line, 320, 195.0f + 40.0f * static_cast<float>(p), white, Align::Center, 0.8f);
            }
            int w = winner();
            text(w < 0 ? "Unentschieden!" : "Sieger: Spieler " + std::to_string(w + 1), 320, 285, yellow, Align::Center, 1.0f);
            text("X = Neue Runde      Dreieck = Menue", 320, 325, yellow, Align::Center, 0.7f);
            if (ctx().debugOverlay) renderDebugOverlay();
            hud.end();
            return;
        }
        text(success ? "GESCHAFFT!" : "NICHT GESCHAFFT", 320, 135, success ? yellow : Color{1, 0.4f, 0.3f, 1}, Align::Center, 1.3f);
        float y = 190;
        for (const auto& line : result_.summary) {
            text(line, 320, y, white, Align::Center, 0.9f);
            y += 32;
        }
        if (success) text(std::string("Medaille: ") + medalName(result_.record.medal), 320, y, yellow, Align::Center, 0.9f);
        text(playersAtStart_ == 2 ? "X = Spieler 2 ist dran      Dreieck = Menue" : "X = Nochmal      Dreieck = Menue", 320, 325,
             yellow, Align::Center, 0.7f);
    }
    if (ctx().debugOverlay) renderDebugOverlay();
    hud.end();
}

void GameSession::renderDebugOverlay() {
    HudRenderer& hud = *ctx().hud;
    const HeliState& s = physics_.state();
    char buffer[256];
    float y = 80;
    auto line = [&](const char* t) {
        hud.drawText(t, 12, y, {0.6f, 1, 0.6f, 1}, Align::Left, 0.55f);
        y += 16;
    };
    std::snprintf(buffer, sizeof buffer, "FPS %.0f  sim %.0f Hz", static_cast<double>(ctx().framesPerSecond), kSimulationHz);
    line(buffer);
    std::snprintf(buffer, sizeof buffer, "pos %.0f %.0f %.0f", static_cast<double>(s.position.x),
                  static_cast<double>(s.position.y), static_cast<double>(s.position.z));
    line(buffer);
    std::snprintf(buffer, sizeof buffer, "vel %.2f %.2f %.2f  speed %.2f", static_cast<double>(s.velocity.x),
                  static_cast<double>(s.velocity.y), static_cast<double>(s.velocity.z), static_cast<double>(length(s.velocity)));
    line(buffer);
    std::snprintf(buffer, sizeof buffer, "angvel %.1f %.1f %.1f", static_cast<double>(s.angularVelocity.x),
                  static_cast<double>(s.angularVelocity.y), static_cast<double>(s.angularVelocity.z));
    line(buffer);
    std::snprintf(buffer, sizeof buffer, "rpm %.0f rotor %.0f lift %.3f thr %.2f", static_cast<double>(s.engineRpm),
                  static_cast<double>(s.rotorRpm), static_cast<double>(s.lift), static_cast<double>(s.throttle));
    line(buffer);
    std::snprintf(buffer, sizeof buffer, "ground %d strike %d mode %d", s.onGround ? 1 : 0, s.rotorStrike ? 1 : 0,
                  static_cast<int>(s.mode));
    line(buffer);
    std::snprintf(buffer, sizeof buffer, "cam %d at %.0f %.0f %.0f", static_cast<int>(camera_.mode()),
                  static_cast<double>(camera_.position().x), static_cast<double>(camera_.position().y),
                  static_cast<double>(camera_.position().z));
    line(buffer);
    std::snprintf(buffer, sizeof buffer, "look %.0f %.0f %.0f", static_cast<double>(camera_.lookTarget().x),
                  static_cast<double>(camera_.lookTarget().y), static_cast<double>(camera_.lookTarget().z));
    line(buffer);
}

void GameSession::render() {
    renderScene();
    renderHud();
}

std::unique_ptr<Screen> makeDemoScreen(App& app) {
    // The original demo: recorded flight in hov3 with helicopter chop04d.
    LevelInfo info = *findLevel("hov3");
    info.imageWad = "gi_demo.wad";
    return std::make_unique<GameSession>(app, info, true);
}

std::unique_ptr<Screen> makeGameplayScreen(App& app, const std::string& levelId) {
    const LevelInfo* info = findLevel(levelId);
    if (!info) {
        log::error("unknown level '{}'", levelId);
        info = &levelCatalog().front();
    }
    return std::make_unique<GameSession>(app, *info);
}

} // namespace rcsc
