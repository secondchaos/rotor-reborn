#pragma once
// The list of playable levels and the files that belong to each of them.
// Derived from the original file tables (see docs/GAME_MECHANICS.md).
#include <string>
#include <vector>

namespace rcsc {

enum class LevelGroup {
    Training,   ///< "TRN" - 10 flight lessons
    Challenge,  ///< "P1" - 5 x 5 missions (hover, landing, shooting, slalom, target) + bonus
    FunFlight,  ///< "FF" - free flight courses with music
};

enum class MissionKind { Training, Hover, Landing, Shooting, Slalom, Target, Bonus, FreeFlight };

struct LevelInfo {
    std::string id;          ///< "hov1"
    std::string levelWad;    ///< "hov1.wad"
    std::string soundWad;    ///< sound bank used by the level (may be shared)
    std::string musicWad;    ///< background music (fun flight), empty otherwise
    std::string imageWad;    ///< loading picture
    LevelGroup group = LevelGroup::Challenge;
    MissionKind kind = MissionKind::Hover;
    int number = 1;          ///< 1-based number within its kind
    std::string chopperWad;  ///< default helicopter
};

/// All levels in menu order.
const std::vector<LevelInfo>& levelCatalog();
const LevelInfo* findLevel(const std::string& id);
const char* missionKindName(MissionKind kind);   ///< German, like the original UI
const char* levelGroupName(LevelGroup group);

/// The helicopters of the original file table (index -> file).
const std::vector<std::string>& chopperFiles();
/// The flyable helicopters offered in the selection menu (without the
/// training variants).
const std::vector<std::string>& selectableChoppers();

} // namespace rcsc
