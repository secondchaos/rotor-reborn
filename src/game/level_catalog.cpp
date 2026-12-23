#include "game/level_catalog.hpp"

#include <cstdio>

namespace rcsc {
namespace {

std::string twoDigits(int n) {
    char buffer[16];
    std::snprintf(buffer, sizeof buffer, "%02d", n);
    return buffer;
}

std::vector<LevelInfo> buildCatalog() {
    std::vector<LevelInfo> levels;
    // Training lessons use the trainer helicopter (with training gear).
    for (int i = 1; i <= 10; ++i) {
        LevelInfo l;
        l.id = "trn" + std::to_string(i);
        l.levelWad = l.id + ".wad";
        l.soundWad = i < 5 ? "trn1_sfx.wad" : (i < 10 ? "trn5_sfx.wad" : "trna_sfx.wad");
        l.imageWad = "gi_trn" + twoDigits(i) + ".wad";
        l.group = LevelGroup::Training;
        l.kind = MissionKind::Training;
        l.number = i;
        // The lessons use the small trainer helicopter (same size as the instructor's).
        l.chopperWad = "chop01t.wad";
        levels.push_back(l);
    }
    // Challenge missions: rows of hover, landing, shooting, slalom, target.
    struct KindInfo {
        const char* prefix;
        MissionKind kind;
    };
    const KindInfo kinds[] = {{"hov", MissionKind::Hover},
                              {"lan", MissionKind::Landing},
                              {"sho", MissionKind::Shooting},
                              {"sla", MissionKind::Slalom},
                              {"tar", MissionKind::Target}};
    int image = 1;
    for (int row = 1; row <= 5; ++row)
        for (const auto& k : kinds) {
            LevelInfo l;
            l.id = std::string(k.prefix) + std::to_string(row);
            l.levelWad = l.id + ".wad";
            std::string sfx = std::string(k.prefix) + (k.kind == MissionKind::Slalom && row >= 3 ? "3" : "1") + "_sfx.wad";
            l.soundWad = sfx;
            l.imageWad = "gi_one" + twoDigits(image++) + ".wad";
            l.group = LevelGroup::Challenge;
            l.kind = k.kind;
            l.number = row;
            l.chopperWad = "chop01d.wad";
            levels.push_back(l);
        }
    {
        LevelInfo l;
        l.id = "bonus";
        l.levelWad = "bonus.wad";
        l.soundWad = "sla3_sfx.wad";
        l.imageWad = "gi_one26.wad";
        l.group = LevelGroup::Challenge;
        l.kind = MissionKind::Bonus;
        l.number = 1;
        l.chopperWad = "chop01d.wad";
        levels.push_back(l);
    }
    // Fun flight courses, each with its own music.
    const char* ffSounds[] = {"ff1_sfx.wad", "ff1_sfx.wad", "ff3_sfx.wad", "ff3_sfx.wad", "ffb_sfx.wad",
                              "ffb_sfx.wad", "ffp_sfx.wad", "ffp_sfx.wad", "ffp_sfx.wad", "ffp_sfx.wad"};
    const char* ffMusic[] = {"mus_ff1.wad", "mus_ff2.wad", "mus_ff3.wad", "mus_ff4.wad", "mus_ff5.wad",
                             "mus_ff6.wad", "mus_ff7.wad", "mus_ff8.wad", "mus_ff9.wad", "mus_ffa.wad"};
    for (int i = 1; i <= 10; ++i) {
        LevelInfo l;
        l.id = "ff" + std::to_string(i);
        l.levelWad = l.id + ".wad";
        l.soundWad = ffSounds[i - 1];
        l.musicWad = ffMusic[i - 1];
        l.imageWad = "gi_ff" + twoDigits(i) + ".wad";
        l.group = LevelGroup::FunFlight;
        l.kind = MissionKind::FreeFlight;
        l.number = i;
        l.chopperWad = "chop01d.wad";
        levels.push_back(l);
    }
    return levels;
}

} // namespace

const std::vector<LevelInfo>& levelCatalog() {
    static const std::vector<LevelInfo> catalog = buildCatalog();
    return catalog;
}

const LevelInfo* findLevel(const std::string& id) {
    for (const auto& l : levelCatalog())
        if (l.id == id) return &l;
    return nullptr;
}

const char* missionKindName(MissionKind kind) {
    switch (kind) {
    case MissionKind::Training: return "Training";
    case MissionKind::Hover: return "Schweben";
    case MissionKind::Landing: return "Landen";
    case MissionKind::Shooting: return "Schiessen";
    case MissionKind::Slalom: return "Slalom";
    case MissionKind::Target: return "Zielwurf";
    case MissionKind::Bonus: return "Bonus";
    case MissionKind::FreeFlight: return "Freiflug";
    }
    return "";
}

const char* levelGroupName(LevelGroup group) {
    switch (group) {
    case LevelGroup::Training: return "Flugschule";
    case LevelGroup::Challenge: return "Missionen";
    case LevelGroup::FunFlight: return "Freiflug";
    }
    return "";
}

const std::vector<std::string>& selectableChoppers() {
    static const std::vector<std::string> files = {"chop01d.wad", "chop02d.wad", "chop03d.wad", "chop08d.wad",
                                                   "chop04d.wad", "chop14d.wad", "chop10d.wad", "chop11d.wad",
                                                   "chop12d.wad", "chop13d.wad"};
    return files;
}

const std::vector<std::string>& chopperFiles() {
    static const std::vector<std::string> files = {"chop01d.wad", "chop02d.wad", "chop03d.wad", "chop08d.wad",
                                                   "chop04d.wad", "chop14d.wad", "chop01t.wad", "chop02t.wad",
                                                   "chop10d.wad", "chop11d.wad", "chop12d.wad", "chop13d.wad"};
    return files;
}

} // namespace rcsc
