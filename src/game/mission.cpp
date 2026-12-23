#include "game/mission.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>

#include "game/world.hpp"
#include "physics/heli_physics.hpp"

namespace rcsc {
namespace {

std::string formatSeconds(float seconds) {
    int total = static_cast<int>(seconds * 100.0f);
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%02d:%02d.%02d", total / 6000, (total / 100) % 60, total % 100);
    return buffer;
}

enum class ObjectiveKind { Hover, Land, PassThrough, Pop, Paint };

struct Objective {
    ObjectiveKind kind;
    int objectIndex;
    Vec3 center;
    float radius;      ///< horizontal radius of the trigger area
    float halfHeight;  ///< vertical extent (pass-through/pop)
    bool done = false;
    int points = 0;
    int order = 0; ///< course position (checkpoints, gates, landing pads)
    float holdSeconds = 3;       ///< hover time
    float sphereRadius = 0;      ///< > 0: 3-D trigger distance (checkpoints)
    bool accuracyScoring = false; ///< points * (1 - distance / radius)
    int phase = 0; ///< 0 = main targets, 1 = landing pads afterwards
};

/// Horizontal radius of an object's first mesh in world units.
float objectRadius(const WorldObject& o) {
    if (!o.entity || o.entity->meshes.empty()) return 200;
    const Mesh& m = o.entity->meshes.front();
    float rx = std::max(std::fabs(m.boundsMin.x), std::fabs(m.boundsMax.x)) * std::fabs(o.placement.scale.x);
    float rz = std::max(std::fabs(m.boundsMin.z), std::fabs(m.boundsMax.z)) * std::fabs(o.placement.scale.z);
    return std::max(std::max(rx, rz) * kModelScale, 40.0f);
}

Vec3 objectCenter(const WorldObject& o) {
    if (!o.entity || o.entity->meshes.empty()) return o.position;
    const Mesh& m = o.entity->meshes.front();
    Vec3 local = (m.boundsMin + m.boundsMax) * 0.5f;
    Vec3 scaled{local.x * o.placement.scale.x, local.y * o.placement.scale.y, local.z * o.placement.scale.z};
    return o.position + o.rotation * (scaled * kModelScale);
}

float objectHalfHeight(const WorldObject& o) {
    if (!o.entity || o.entity->meshes.empty()) return 150;
    const Mesh& m = o.entity->meshes.front();
    return std::max((m.boundsMax.y - m.boundsMin.y) * 0.5f * std::fabs(o.placement.scale.y) * kModelScale, 60.0f);
}

bool isHoverScript(const std::string& s) { return s == "CODE_HOVER"; }
bool isLandScript(const std::string& s) { return s == "CODE_LANDING" || s == "CODE_PADSEQ" || s == "CODE_PADCLOCK"; }
bool isPassScript(const std::string& s) {
    static const std::set<std::string> v = {"CODE_RINGS", "CODE_RINGFREE", "CODE_CHECKPNT", "CODE_GATES",
                                            "CODE_GOALPOST", "CODE_HOOPS"};
    return v.contains(s);
}
bool isPopScript(const std::string& s) {
    static const std::set<std::string> v = {"CODE_BLUBALL", "CODE_TBALLN", "CODE_BALLOONS", "CODE_TARGET", "CODE_ORB"};
    return v.contains(s);
}

/// Generic objective based mission used by all level kinds: hover over pads,
/// fly through rings/gates, pop balloons, land on target pads, then (if the
/// level has one) land on the end pad. Medals from the level's time limits.
class ObjectiveMission : public Mission {
public:
    explicit ObjectiveMission(World& world) {
        const LevelData& level = world.level();
        const LevelInfo& info = world.info();
        hud_.title = std::string(missionKindName(info.kind)) + " " + std::to_string(info.number);
        for (const auto& t : level.texts)
            if (t.name.starts_with("TXT_MISSION")) hud_.briefing.push_back(t.text);
        setTimeLimits(level.var("TIMEGLD"), level.var("TIMESLV"), level.var("TIMEBRZ"));
        hoverSeconds_ = std::max(1, level.var("HOVER_MATCH_SECS", 3));
        if (info.kind == MissionKind::Hover) hoverSeconds_ = 3;
        shooting_ = level.var("SHOOTING") != 0;

        auto& objects = world.objects();
        bool ordered = false;
        std::vector<Objective> landings;
        for (size_t i = 0; i < objects.size(); ++i) {
            const WorldObject& o = objects[i];
            const std::string& s = o.placement.script;
            Objective obj{ObjectiveKind::Pop, static_cast<int>(i), objectCenter(o), objectRadius(o), objectHalfHeight(o)};
            if (isHoverScript(s)) {
                // MISSION_SCRIPTS.md: radius 280, hold extra[4] seconds,
                // points p3 scaled by the steadiness of the height.
                obj.kind = ObjectiveKind::Hover;
                obj.center = o.position;
                obj.radius = 280;
                obj.points = o.placement.params[3];
                obj.holdSeconds = o.placement.extra[4] > 0 ? static_cast<float>(o.placement.extra[4]) : 3.0f;
            } else if (isLandScript(s)) {
                // Landing pad parameter 5: low byte 0 = start pad, 1.. =
                // order in which the pads have to be landed on (after all
                // other targets); parameter 2 = points for the landing.
                int order = o.placement.params[5] & 0xFF;
                if (order == 0) continue;
                obj.kind = ObjectiveKind::Land;
                obj.center = o.position;
                obj.order = order;
                obj.phase = 1;
                obj.points = o.placement.params[2];
                obj.accuracyScoring = true;
                landings.push_back(obj);
                continue;
            } else if (isPassScript(s)) {
                obj.kind = ObjectiveKind::PassThrough;
                // Checkpoints and gates carry their position in the course.
                if (s == "CODE_CHECKPNT" || s == "CODE_GATES") {
                    obj.order = o.placement.params[5];
                    ordered = true;
                }
                obj.points = o.placement.params[3];
                if (s == "CODE_CHECKPNT" && o.placement.extra[4] > 0) obj.sphereRadius = static_cast<float>(o.placement.extra[4]);
                if (s == "CODE_RINGS") obj.accuracyScoring = true;
            } else if (isPopScript(s)) {
                obj.kind = ObjectiveKind::Pop;
                obj.points = 1000;
            } else if (s == "CODE_TRNTILE") {
                obj.kind = ObjectiveKind::Paint; // lesson 4: uncover the tiles
            } else {
                continue;
            }
            objectives_.push_back(obj);
        }
        if (ordered) {
            std::stable_sort(objectives_.begin(), objectives_.end(),
                             [](const Objective& a, const Objective& b) { return a.order < b.order; });
            sequential_ = true;
        }
        // Hover missions visit the pads in a random order, one at a time.
        if (info.kind == MissionKind::Hover) {
            std::mt19937 rng(std::random_device{}());
            std::shuffle(objectives_.begin(), objectives_.end(), rng);
            sequential_ = true;
        }
        std::stable_sort(landings.begin(), landings.end(), [](const Objective& a, const Objective& b) { return a.order < b.order; });
        objectives_.insert(objectives_.end(), landings.begin(), landings.end());
        if (objectives_.empty()) freeFlight_ = true;
        hud_.objective = describeObjective();
        hud_.timeLimitSeconds = static_cast<float>(bronzeTime_);
    }

    MissionEvents update(World& world, const HeliState& heli, float dt) override {
        MissionEvents events;
        if (status_ != MissionStatus::Running) return events;
        elapsed_ += dt;
        hud_.timeSeconds = elapsed_;
        hud_.hoverProgress = -1;

        bool allDone = true;
        for (auto& obj : objectives_) {
            if (obj.done) continue;
            if (!isAvailable(obj)) {
                allDone = false;
                continue;
            }
            if (checkObjective(obj, heli, dt)) {
                obj.done = true;
                Vec3 d = heli.position - obj.center;
                float distance = std::hypot(d.x, d.z);
                int points = obj.points > 0 ? obj.points : 1000;
                if (obj.accuracyScoring) points = static_cast<int>(static_cast<float>(points) * std::clamp(1.0f - distance / obj.radius, 0.0f, 1.0f));
                if (obj.kind == ObjectiveKind::Hover) points = static_cast<int>(static_cast<float>(points) * std::clamp(1.0f - hoverSpread_ / 400.0f, 0.0f, 1.0f));
                if (obj.kind == ObjectiveKind::Land && distance < 25) {
                    points += 2500;
                    events.message = "Perfekt!";
                }
                score_ += points;
                WorldObject& o = world.objects()[static_cast<size_t>(obj.objectIndex)];
                o.state = 1;
                if (obj.kind == ObjectiveKind::Pop) o.pop();
                events.targetReached = true;
                hoverTimer_ = 0;
            } else {
                allDone = false;
            }
        }
        int done = static_cast<int>(std::count_if(objectives_.begin(), objectives_.end(), [](const Objective& o) { return o.done; }));
        hud_.progressText = objectives_.empty() ? "" : std::to_string(done) + " / " + std::to_string(objectives_.size());
        hud_.score = score_;

        if (allDone && !freeFlight_) status_ = MissionStatus::Succeeded;
        updateMarker();
        // Target markers (mist columns, arrows) on the current target.
        for (auto& o : world.objects()) o.isTarget = false;
        if (currentTarget_ >= 0) world.objects()[static_cast<size_t>(currentTarget_)].isTarget = true;
        hud_.objective = describeObjective();
        return events;
    }

    bool onShot(World& world, const Vec3& from, const Vec3& direction) override {
        if (!shooting_) return false;
        for (auto& obj : objectives_) {
            if (obj.done || obj.kind != ObjectiveKind::Pop) continue;
            // Ray / sphere test.
            Vec3 toTarget = obj.center - from;
            float along = dot(toTarget, direction);
            if (along < 0 || along > 6000) continue;
            Vec3 closest = from + direction * along;
            if (length(closest - obj.center) < obj.radius + 40) {
                obj.done = true;
                score_ += 1000;
                world.objects()[static_cast<size_t>(obj.objectIndex)].pop();
                return true;
            }
        }
        return false;
    }

    MissionResult result() const override {
        MissionResult r = Mission::result();
        r.record.bestScore = score_;
        if (status_ == MissionStatus::Succeeded) {
            r.record.bestTimeSeconds = elapsed_;
            r.summary.push_back("Zeit: " + formatSeconds(elapsed_));
        }
        if (!objectives_.empty()) r.summary.push_back("Ziele: " + hud_.progressText);
        return r;
    }

private:
    /// A target can be completed once all targets of earlier phases are done;
    /// in sequential phases (hover pads, courses, landing pads) only the
    /// first open one.
    bool isAvailable(const Objective& obj) const {
        for (const auto& other : objectives_) {
            if (&other == &obj) return true;
            if (other.done) continue;
            if (other.phase < obj.phase) return false;
            if (other.phase == obj.phase && (obj.phase > 0 || sequential_)) return false;
        }
        return true;
    }

    bool checkObjective(const Objective& obj, const HeliState& heli, float dt) {
        Vec3 d = heli.position - obj.center;
        float horizontal = std::hypot(d.x, d.z);
        switch (obj.kind) {
        case ObjectiveKind::Hover: {
            // Hover above the pad (not touching it) for a few seconds.
            // more than 300 units above the pad, inside the radius
            bool above = horizontal < obj.radius && !heli.onGround && heli.position.y < obj.center.y - 300;
            if (above) {
                if (hoverTimer_ == 0) hoverMinY_ = hoverMaxY_ = heli.position.y;
                hoverMinY_ = std::min(hoverMinY_, heli.position.y);
                hoverMaxY_ = std::max(hoverMaxY_, heli.position.y);
                hoverSpread_ = std::min(hoverMaxY_ - hoverMinY_, 200.0f);
            }
            hoverTimer_ = above ? hoverTimer_ + dt : 0;
            if (above) hud_.hoverProgress = std::min(hoverTimer_ / obj.holdSeconds, 1.0f);
            return hoverTimer_ >= obj.holdSeconds;
        }
        case ObjectiveKind::Land:
            return heli.onGround && horizontal < obj.radius && std::fabs(d.y) < 300;
        case ObjectiveKind::PassThrough:
            if (obj.sphereRadius > 0) return length(d) < obj.sphereRadius;
            [[fallthrough]];
        case ObjectiveKind::Pop:
            return horizontal < obj.radius && std::fabs(d.y) < obj.halfHeight + 60;
        case ObjectiveKind::Paint:
            return std::fabs(d.x) < obj.radius * 0.7f && std::fabs(d.z) < obj.radius * 0.7f;
        }
        return false;
    }

    void updateMarker() {
        hud_.hasMarker = false;
        const Objective* target = nullptr;
        for (const auto& o : objectives_)
            if (!o.done && isAvailable(o)) {
                target = &o;
                break;
            }
        currentTarget_ = -1;
        if (target) {
            hud_.hasMarker = true;
            hud_.markerPosition = target->center;
            currentTarget_ = target->objectIndex;
        }
    }

    std::string describeObjective() const {
        if (freeFlight_) return "Freier Flug";
        const Objective* next = nullptr;
        for (const auto& o : objectives_)
            if (!o.done) {
                next = &o;
                break;
            }
        if (!next) return "Geschafft!";
        switch (next->kind) {
        case ObjectiveKind::Hover: return "3 Sekunden ueber dem Feld schweben";
        case ObjectiveKind::Land: return "Auf dem Landefeld landen";
        case ObjectiveKind::PassThrough: return "Durch alle Tore fliegen";
        case ObjectiveKind::Paint: return "Ueber alle Felder fliegen";
        case ObjectiveKind::Pop: return shooting_ ? "Alle Ziele abschiessen" : "Alle Ballons zerplatzen";
        }
        return "";
    }

    std::vector<Objective> objectives_;
    bool sequential_ = false;
    bool freeFlight_ = false;
    bool shooting_ = false;
    int hoverSeconds_ = 3;
    float hoverTimer_ = 0;
    float hoverMinY_ = 0, hoverMaxY_ = 0, hoverSpread_ = 0;
    float elapsed_ = 0;
    int score_ = 0;
    int currentTarget_ = -1;
};

} // namespace

void Mission::setTimeLimits(int gold, int silver, int bronze) {
    goldTime_ = gold;
    silverTime_ = silver;
    bronzeTime_ = bronze;
}

Medal Mission::medalForTime(float seconds) const {
    if (goldTime_ > 0 && seconds <= static_cast<float>(goldTime_)) return Medal::Gold;
    if (silverTime_ > 0 && seconds <= static_cast<float>(silverTime_)) return Medal::Silver;
    if (bronzeTime_ > 0 && seconds <= static_cast<float>(bronzeTime_)) return Medal::Bronze;
    if (goldTime_ == 0 && silverTime_ == 0 && bronzeTime_ == 0) return Medal::Bronze;
    return Medal::None;
}

MissionResult Mission::result() const {
    MissionResult r;
    r.status = status_;
    r.record.completed = status_ == MissionStatus::Succeeded;
    if (r.record.completed) r.record.medal = medalForTime(hud_.timeSeconds);
    if (status_ == MissionStatus::Failed) r.summary.push_back(failReason_);
    return r;
}

/// Flight school lessons 1-3: the instructor helicopter takes a position
/// (height, heading or tilt) and the student has to match it for a moment.
/// Ten positions within two minutes; the grade depends on the average time
/// per position (TIMEGLD / TIMESLV / TIMEBRZ seconds -> A / B / C).
class InstructorMission : public Mission {
public:
    enum class Skill { Height, Heading, Tilt };

    InstructorMission(World& world, int instructorIndex, Skill skill) : instructor_(instructorIndex), skill_(skill) {
        const LevelData& level = world.level();
        hud_.title = "Flugschule " + std::to_string(world.info().number);
        for (const auto& t : level.texts)
            if (t.name.starts_with("TXT_MISSION")) hud_.briefing.push_back(t.text);
        if (hud_.briefing.empty()) hud_.briefing.push_back("Fliege die Position des Fluglehrers nach.");
        setTimeLimits(level.var("TIMEGLD", 10), level.var("TIMESLV", 20), level.var("TIMEBRZ", 30));
        matchRange_ = static_cast<float>(level.var("HOVER_MATCH_RANGE", 24));
        matchSeconds_ = static_cast<float>(std::max(1, level.var("HOVER_MATCH_SECS", 1)));
        const WorldObject& o = world.objects()[static_cast<size_t>(instructor_)];
        basePosition_ = o.basePosition;
        groundY_ = world.groundHeight(o.basePosition.x, o.basePosition.z);
        ceilingY_ = static_cast<float>(level.var("MAX_CHOP_HEIGHT", 500));
        nextTarget();
        hud_.timeLimitSeconds = kLessonSeconds;
    }

    MissionEvents update(World& world, const HeliState& heli, float dt) override {
        MissionEvents events;
        WorldObject& instructor = world.objects()[static_cast<size_t>(instructor_)];
        animateInstructor(instructor, dt);
        if (status_ != MissionStatus::Running) return events;
        elapsed_ += dt;
        positionTime_ += dt;
        hud_.timeSeconds = elapsed_;

        bool matched = isMatched(instructor, heli);
        matchTimer_ = matched ? matchTimer_ + dt : 0;
        hud_.hoverProgress = matched ? std::min(matchTimer_ / matchSeconds_, 1.0f) : -1;
        if (matchTimer_ >= matchSeconds_) {
            ++matchedCount_;
            matchTimes_ += positionTime_;
            events.targetReached = true;
            if (matchedCount_ >= kPositions) status_ = MissionStatus::Succeeded;
            else nextTarget();
        }
        if (elapsed_ >= kLessonSeconds) status_ = matchedCount_ > 0 ? MissionStatus::Succeeded : MissionStatus::Failed;
        if (status_ == MissionStatus::Failed) failReason_ = "Zeit abgelaufen";
        hud_.progressText = std::to_string(std::min(matchedCount_ + 1, kPositions)) + " von " + std::to_string(kPositions);
        hud_.objective = skill_ == Skill::Height ? "Hoehe des Fluglehrers halten"
                         : skill_ == Skill::Heading ? "Richtung des Fluglehrers halten"
                                                    : "Neigung des Fluglehrers halten";
        return events;
    }

    MissionResult result() const override {
        MissionResult r;
        r.status = status_;
        r.record.completed = status_ == MissionStatus::Succeeded;
        float average = matchedCount_ > 0 ? matchTimes_ / static_cast<float>(matchedCount_) : 0;
        char grade = 'F';
        if (matchedCount_ >= kPositions && average <= static_cast<float>(goldTime_)) grade = 'A';
        else if (matchedCount_ >= kPositions && average <= static_cast<float>(silverTime_)) grade = 'B';
        else if (matchedCount_ >= kPositions && average <= static_cast<float>(bronzeTime_)) grade = 'C';
        else if (matchedCount_ >= kPositions / 2) grade = 'D';
        r.record.medal = grade == 'A' ? Medal::Gold : grade == 'B' ? Medal::Silver : grade == 'C' ? Medal::Bronze : Medal::None;
        r.record.completed = grade != 'F';
        r.status = r.record.completed ? MissionStatus::Succeeded : MissionStatus::Failed;
        char line[64];
        std::snprintf(line, sizeof line, "Positionen getroffen: %d", matchedCount_);
        r.summary.push_back(line);
        std::snprintf(line, sizeof line, "Durchschnitt pro Position: %.1f s", static_cast<double>(average));
        r.summary.push_back(line);
        r.summary.push_back(std::string("Note: ") + grade);
        return r;
    }

private:
    static constexpr int kPositions = 10;
    static constexpr float kLessonSeconds = 120.0f;

    void nextTarget() {
        positionTime_ = 0;
        matchTimer_ = 0;
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        switch (skill_) {
        case Skill::Height: {
            // between just above the ground and the lesson ceiling
            float low = groundY_ - 120.0f, high = std::max(ceilingY_ + 40.0f, groundY_ - 300.0f);
            float y;
            do y = high + (low - high) * unit(rng_);
            while (std::fabs(y - targetY_) < 60.0f);
            targetY_ = y;
            break;
        }
        case Skill::Heading: {
            float h;
            do h = (unit(rng_) * 2.0f - 1.0f) * kPi;
            while (std::fabs(wrapAngle(h - targetHeading_)) < 0.6f);
            targetHeading_ = h;
            break;
        }
        case Skill::Tilt:
            targetPitch_ = (unit(rng_) * 2.0f - 1.0f) * 0.35f;
            targetRoll_ = (unit(rng_) * 2.0f - 1.0f) * 0.35f;
            break;
        }
    }

    void animateInstructor(WorldObject& o, float dt) {
        float k = std::min(1.0f, dt * 2.0f);
        if (skill_ == Skill::Height) o.position.y += (targetY_ - o.position.y) * k;
        else o.position.y = basePosition_.y;
        heading_ += wrapAngle(targetHeading_ - heading_) * (skill_ == Skill::Heading ? k : 0.0f);
        pitch_ += (targetPitch_ - pitch_) * k;
        roll_ += (targetRoll_ - roll_) * k;
        o.rotation = Mat3::rotationY(heading_) * Mat3::rotationX(skill_ == Skill::Tilt ? pitch_ : 0.0f) *
                     Mat3::rotationZ(skill_ == Skill::Tilt ? roll_ : 0.0f);
    }

    bool isMatched(const WorldObject& instructor, const HeliState& heli) const {
        switch (skill_) {
        case Skill::Height: return std::fabs(heli.position.y - instructor.position.y) < matchRange_;
        case Skill::Heading: {
            Vec3 f = heli.orientation.column(2);
            float heading = std::atan2(f.x, f.z);
            return std::fabs(wrapAngle(heading - heading_)) < 0.14f && std::fabs(wrapAngle(heading_ - targetHeading_)) < 0.05f;
        }
        case Skill::Tilt: {
            Vec3 up = heli.orientation * Vec3{0, -1, 0};
            Vec3 want = instructor.rotation * Vec3{0, -1, 0};
            return dot(up, want) > std::cos(0.12f) && std::fabs(targetPitch_ - pitch_) < 0.02f;
        }
        }
        return false;
    }

    int instructor_;
    Skill skill_;
    Vec3 basePosition_;
    float groundY_ = 800, ceilingY_ = 500;
    float matchRange_ = 24, matchSeconds_ = 1;
    float targetY_ = 700, targetHeading_ = 0, targetPitch_ = 0, targetRoll_ = 0;
    float heading_ = 0, pitch_ = 0, roll_ = 0;
    float elapsed_ = 0, positionTime_ = 0, matchTimer_ = 0, matchTimes_ = 0;
    int matchedCount_ = 0;
    std::mt19937 rng_{std::random_device{}()};
};

std::unique_ptr<Mission> createMission(World& world) {
    const auto& objects = world.objects();
    for (size_t i = 0; i < objects.size(); ++i) {
        const std::string& s = objects[i].placement.script;
        int index = static_cast<int>(i);
        if (s == "CODE_TRAIN_1") return std::make_unique<InstructorMission>(world, index, InstructorMission::Skill::Height);
        if (s == "CODE_TRAIN_2") return std::make_unique<InstructorMission>(world, index, InstructorMission::Skill::Heading);
        if (s == "CODE_TRAIN_3") return std::make_unique<InstructorMission>(world, index, InstructorMission::Skill::Tilt);
    }
    return std::make_unique<ObjectiveMission>(world);
}

} // namespace rcsc
