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
    int hitsNeeded = 1, hits = 0;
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
        training_ = info.group == LevelGroup::Training;
        earningsGoal_ = level.var("EARNINGS_GOAL", 0);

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
                if (order == 0) {
                    // start pad: flag 0x40 in p4 = time bonus (p6 high half per second)
                    if (o.placement.params[4] & 0x40) timeBonusPerSecond_ = (o.placement.params[6] >> 16) & 0xFFFF;
                    fuelBonus_ = o.placement.params[1];
                    fuelRate_ = o.placement.extra[4] > 0 ? fixed16ToFloat(o.placement.extra[4]) / 256.0f : 0.0f; // 16.16
                    startPosition_ = o.position;
                    continue;
                }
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
                // Animal targets need p1 hits and pay p3 (MISSION_SCRIPTS.md 3.7).
                if (s == "CODE_TARGET") {
                    obj.hitsNeeded = std::max(1, o.placement.params[1]);
                    if (o.placement.params[3] > 0) obj.points = o.placement.params[3];
                }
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
        // Fuel (256 units) is used once the helicopter has left the start.
        // The original's consumption function is unknown; here it is the
        // start pad's rate (extra[4]/256) times the throttle per frame.
        if (fuelRate_ > 0 && lengthXZ(heli.position - startPosition_) > 10) {
            fuel_ = std::max(0.0f, fuel_ - fuelRate_ * heli.throttle * dt * 25.0f);
            hud_.fuel = fuel_ / 256.0f;
        }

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
                // Stunt combo: targets completed during stunts pay extra.
                int stunts = stuntsInProgress(heli);
                if (stunts > 0) {
                    score_ += points * stunts;
                    events.message = "Stunt-Bonus x" + std::to_string(stunts);
                }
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

        if (allDone && !freeFlight_) finishCourse();
        // Lessons fail when the bronze time runs out (MISSION_SCRIPTS.md 3.9).
        if (training_ && bronzeTime_ > 0 && elapsed_ > static_cast<float>(bronzeTime_)) {
            status_ = MissionStatus::Failed;
            failReason_ = "Zeit abgelaufen";
        }
        updateMarker();
        // Target markers (mist columns, arrows) on the current target.
        for (auto& o : world.objects()) o.isTarget = false;
        if (currentTarget_ >= 0) world.objects()[static_cast<size_t>(currentTarget_)].isTarget = true;
        hud_.objective = describeObjective();
        return events;
    }

    bool onShot(World& world, const Vec3& from, const Vec3& direction) override {
        if (!shooting_) return false;
        ++shots_;
        for (auto& obj : objectives_) {
            if (obj.done || obj.kind != ObjectiveKind::Pop) continue;
            // Ray / sphere test.
            Vec3 toTarget = obj.center - from;
            float along = dot(toTarget, direction);
            if (along < 0 || along > 6000) continue;
            Vec3 closest = from + direction * along;
            if (length(closest - obj.center) < obj.radius + 40) {
                ++hits_;
                if (++obj.hits < obj.hitsNeeded) return true;
                obj.done = true;
                score_ += obj.points;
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
        for (const auto& line : bonusLines_) r.summary.push_back(line);
        r.summary.push_back("Punkte: " + std::to_string(score_));
        return r;
    }

private:
    /// Number of stunts being performed right now. The original's stunt
    /// tracker was not analysed; own definition: inverted flight, fast
    /// pirouette, flip or roll in progress (rates in PSX units per frame).
    static int stuntsInProgress(const HeliState& heli) {
        Vec3 up = heli.orientation * Vec3{0, -1, 0};
        int n = 0;
        if (up.y > 0.3f) ++n; // upside down (Y points down)
        if (std::fabs(heli.angularVelocity.y) > 20.0f) ++n;
        if (std::fabs(heli.angularVelocity.x) > 15.0f || std::fabs(heli.angularVelocity.z) > 15.0f) ++n;
        return n;
    }

    /// End of course bonuses of the start pad and the earnings goal.
    void finishCourse() {
        if (fuelBonus_ > 0) {
            int bonus = static_cast<int>(static_cast<float>(fuelBonus_) * fuel_ / 256.0f);
            score_ += bonus;
            bonusLines_.push_back("Nicht verbrauchter Sprit: " + std::to_string(bonus));
        }
        if (timeBonusPerSecond_ > 0 && elapsed_ < 61) {
            int bonus = static_cast<int>((60.0f - elapsed_) * static_cast<float>(timeBonusPerSecond_));
            score_ += std::max(bonus, 0);
            bonusLines_.push_back("Zeitbonus: " + std::to_string(std::max(bonus, 0)));
        }
        if (shooting_ && shots_ > 0) {
            float accuracy = static_cast<float>(hits_) / static_cast<float>(shots_);
            int bonus = static_cast<int>(40000.0f * accuracy);
            if (accuracy >= 1.0f) bonus += 2500;
            score_ += bonus;
            bonusLines_.push_back("Schiessgenauigkeit: " + std::to_string(bonus));
        }
        status_ = MissionStatus::Succeeded;
        if (earningsGoal_ > 0 && score_ < earningsGoal_) {
            status_ = MissionStatus::Failed;
            failReason_ = "Ziel nicht erreicht (" + std::to_string(score_) + " / " + std::to_string(earningsGoal_) + ")";
        }
    }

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
    bool training_ = false;
    float fuel_ = 256, fuelRate_ = 0;
    int fuelBonus_ = 0;
    Vec3 startPosition_;
    int earningsGoal_ = 0, timeBonusPerSecond_ = 0, shots_ = 0, hits_ = 0;
    std::vector<std::string> bonusLines_;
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
            positionTimes_.push_back(positionTime_);
            events.targetReached = true;
            if (matchedCount_ >= kPositions) status_ = MissionStatus::Succeeded;
            else nextTarget();
        }
        // Taking longer than the bronze limit for one position fails the lesson.
        if (bronzeTime_ > 0 && positionTime_ > static_cast<float>(bronzeTime_)) {
            status_ = MissionStatus::Failed;
            failReason_ = "Zeit abgelaufen";
        }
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
        // MISSION_SCRIPTS.md 3.9: each position is rated 0..2 by its time
        // against TIMEGLD / TIMESLV; grade = floor((sum(3 - r) + 3) / 6).
        int sum = 0;
        for (float t : positionTimes_)
            sum += 3 - ((t > static_cast<float>(goldTime_) ? 1 : 0) + (t > static_cast<float>(silverTime_) ? 1 : 0));
        int g = status_ == MissionStatus::Succeeded ? (sum + 3) / 6 : 0;
        char grade = g >= 3 ? 'A' : g == 2 ? 'B' : g == 1 ? 'C' : 'F';
        r.record.medal = g >= 3 ? Medal::Gold : g == 2 ? Medal::Silver : g == 1 ? Medal::Bronze : Medal::None;
        r.record.completed = g > 0;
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
    static constexpr int kPositions = 6;
    static constexpr float kLessonSeconds = 600.0f; // display only
    std::vector<float> positionTimes_;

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

/// sla1/sla2 "goalpost to goalpost": fly through the two goals alternately
/// until the countdown (start pad p3 seconds, 90) runs out; 500 points per goal.
class GoalpostMission : public Mission {
public:
    explicit GoalpostMission(World& world) {
        const LevelData& level = world.level();
        hud_.title = std::string(missionKindName(world.info().kind)) + " " + std::to_string(world.info().number);
        for (const auto& t : level.texts)
            if (t.name.starts_with("TXT_MISSION")) hud_.briefing.push_back(t.text);
        for (size_t i = 0; i < world.objects().size(); ++i) {
            const WorldObject& o = world.objects()[i];
            if (o.placement.script == "CODE_GOALPOST") goals_.push_back(static_cast<int>(i));
            if (o.placement.script == "CODE_LANDING" && (o.placement.params[5] & 0xFF) == 0 && o.placement.params[3] > 0)
                remaining_ = static_cast<float>(o.placement.params[3]);
        }
    }

    MissionEvents update(World& world, const HeliState& heli, float dt) override {
        MissionEvents events;
        if (status_ != MissionStatus::Running || goals_.empty()) return events;
        elapsed_ += dt;
        tripTime_ += dt;
        remaining_ -= dt;
        hud_.timeSeconds = std::max(remaining_, 0.0f);
        const WorldObject& goal = world.objects()[static_cast<size_t>(goals_[static_cast<size_t>(next_)])];
        // Side of the goal plane (object's local Z axis); a goal is a sign
        // change while between the posts.
        // The goal plane is perpendicular to the thin horizontal axis of
        // the goal model; a goal is a change of side while inside the
        // model's extent along the other axis (posts) and below its top.
        Vec3 local = goal.rotation.transposed() * (heli.position - goal.position) * (1.0f / kModelScale);
        Vec3 lo = goal.entity ? goal.entity->meshes.front().boundsMin : Vec3{-800, -11500, -6500};
        Vec3 hi = goal.entity ? goal.entity->meshes.front().boundsMax : Vec3{800, 0, 0};
        bool planeIsX = (hi.x - lo.x) < (hi.z - lo.z);
        float across = planeIsX ? local.x - (lo.x + hi.x) * 0.5f : local.z - (lo.z + hi.z) * 0.5f;
        float along = planeIsX ? local.z : local.x;
        float alongLo = planeIsX ? lo.z : lo.x, alongHi = planeIsX ? hi.z : hi.x;
        int side = across >= 0 ? 1 : -1;
        // Touching a post (within 100 units of either end of the goal, below
        // its top) crashes the helicopter (MISSION_SCRIPTS.md 3.3).
        for (const auto& g : goals_) {
            const WorldObject& o = world.objects()[static_cast<size_t>(g)];
            if (!o.entity) continue;
            const Mesh& gm = o.entity->meshes.front();
            bool alongX = (gm.boundsMax.x - gm.boundsMin.x) > (gm.boundsMax.z - gm.boundsMin.z);
            for (float end : {alongX ? gm.boundsMin.x : gm.boundsMin.z, alongX ? gm.boundsMax.x : gm.boundsMax.z}) {
                Vec3 postLocal = alongX ? Vec3{end, 0, (gm.boundsMin.z + gm.boundsMax.z) * 0.5f}
                                        : Vec3{(gm.boundsMin.x + gm.boundsMax.x) * 0.5f, 0, end};
                Vec3 post = o.position + o.rotation * (postLocal * kModelScale);
                float top = o.position.y + gm.boundsMin.y * kModelScale;
                if (lengthXZ(heli.position - post) < 100 && heli.position.y > top + 100) events.crash = true;
            }
        }
        bool between = along > alongLo && along < alongHi && local.y > lo.y;
        if (lastSide_ != 0 && side != lastSide_ && between) {
            ++trips_;
            score_ += 500;
            bestTrip_ = bestTrip_ == 0 ? tripTime_ : std::min(bestTrip_, tripTime_);
            tripTime_ = 0;
            next_ = (next_ + 1) % static_cast<int>(goals_.size());
            lastSide_ = 0;
            events.targetReached = true;
            events.message = "Tor!";
        } else {
            lastSide_ = side;
        }
        for (auto& o : world.objects()) o.isTarget = false;
        world.objects()[static_cast<size_t>(goals_[static_cast<size_t>(next_)])].isTarget = true;
        hud_.hasMarker = true;
        hud_.markerPosition = world.objects()[static_cast<size_t>(goals_[static_cast<size_t>(next_)])].position;
        hud_.objective = "Von Tor zu Tor fliegen";
        hud_.progressText = std::to_string(trips_) + " Tore";
        hud_.score = score_;
        if (remaining_ <= 0) status_ = trips_ > 0 ? MissionStatus::Succeeded : MissionStatus::Failed;
        if (status_ == MissionStatus::Failed) failReason_ = "Kein Tor in der Zeit";
        return events;
    }

    MissionResult result() const override {
        MissionResult r;
        r.status = status_;
        r.record.completed = status_ == MissionStatus::Succeeded;
        r.record.bestScore = score_;
        // Medal thresholds are not in the data; chosen from the course length.
        r.record.medal = trips_ >= 10 ? Medal::Gold : trips_ >= 6 ? Medal::Silver : trips_ >= 3 ? Medal::Bronze : Medal::None;
        r.summary.push_back("Tore: " + std::to_string(trips_));
        char line[64];
        std::snprintf(line, sizeof line, "Bestzeit: %.1f s", static_cast<double>(bestTrip_));
        if (trips_ > 0) r.summary.push_back(line);
        r.summary.push_back("Punkte: " + std::to_string(score_));
        return r;
    }

private:
    std::vector<int> goals_;
    int next_ = 0, lastSide_ = 0, trips_ = 0, score_ = 0;
    float remaining_ = 90, elapsed_ = 0, tripTime_ = 0, bestTrip_ = 0;
};

/// Lesson 10 "hit the broad side of a barn": fly into the barn wall as close
/// to the bull's eye as possible. Score (75 - D/4)^2 * speed factor with the
/// distance D (capped at 300) between impact and mark (MISSION_SCRIPTS.md 3.10).
class BarnMission : public Mission {
public:
    BarnMission(World& world, int barn, int bullseye) : barn_(barn), bullseye_(bullseye) {
        hud_.title = "Flugschule 10";
        for (const auto& t : world.level().texts)
            if (t.name.starts_with("TXT_MISSION")) hud_.briefing.push_back(t.text);
        hud_.objective = "Triff das Scheunentor!";
    }

    MissionEvents update(World& world, const HeliState& heli, float dt) override {
        MissionEvents events;
        if (status_ != MissionStatus::Running) return events;
        hud_.timeSeconds += dt;
        const WorldObject& barn = world.objects()[static_cast<size_t>(barn_)];
        const WorldObject& mark = world.objects()[static_cast<size_t>(bullseye_)];
        hud_.hasMarker = true;
        hud_.markerPosition = mark.position;
        if (!barn.entity || barn.entity->meshes.empty()) return events;
        const Mesh& m = barn.entity->meshes.front();
        Vec3 local = barn.rotation.transposed() * (heli.position - barn.position) * (1.0f / kModelScale);
        const float margin = 120.0f / kModelScale;
        bool inside = local.x > m.boundsMin.x - margin && local.x < m.boundsMax.x + margin && local.y > m.boundsMin.y - margin &&
                      local.y < m.boundsMax.y + margin && local.z > m.boundsMin.z - margin && local.z < m.boundsMax.z + margin;
        if (!inside) return events;
        distance_ = std::min(length(heli.position - mark.position), 300.0f);
        speed_ = length(heli.velocity);
        float speedFactor = std::clamp(speed_ / 10.0f, 0.5f, 2.0f); // exact factor unknown
        float base = 75.0f - distance_ / 4.0f;
        score_ = static_cast<int>(base * base * speedFactor);
        events.message = distance_ < 50 ? "VOLLTREFFER!" : distance_ < 150 ? "Fast ein Volltreffer!" : "Naechstes Mal!";
        status_ = MissionStatus::Succeeded;
        return events;
    }

    void onCrash() override {} // hitting the barn is the goal

    MissionResult result() const override {
        MissionResult r;
        r.status = status_;
        r.record.completed = status_ == MissionStatus::Succeeded;
        r.record.bestScore = score_;
        r.record.medal = !r.record.completed ? Medal::None
                         : distance_ < 50    ? Medal::Gold
                         : distance_ < 150   ? Medal::Silver
                         : distance_ < 310   ? Medal::Bronze
                                             : Medal::None;
        char line[64];
        std::snprintf(line, sizeof line, "Entfernung: %.0f", static_cast<double>(distance_));
        r.summary.push_back(line);
        std::snprintf(line, sizeof line, "Geschwindigkeit: %.1f", static_cast<double>(speed_));
        r.summary.push_back(line);
        r.summary.push_back("Punkte: " + std::to_string(score_));
        return r;
    }

private:
    int barn_, bullseye_;
    float distance_ = 0, speed_ = 0;
    int score_ = 0;
};

std::unique_ptr<Mission> createMission(World& world) {
    {
        int barn = -1, mark = -1;
        for (size_t i = 0; i < world.objects().size(); ++i) {
            if (world.objects()[i].placement.script == "CODE_NEWBARN") barn = static_cast<int>(i);
            if (world.objects()[i].placement.script == "CODE_BULLSEYE") mark = static_cast<int>(i);
        }
        if (barn >= 0 && mark >= 0) return std::make_unique<BarnMission>(world, barn, mark);
    }
    for (const auto& o : world.objects())
        if (o.placement.script == "CODE_GOALPOST") return std::make_unique<GoalpostMission>(world);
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
