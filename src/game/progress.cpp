#include "game/progress.hpp"

#include <algorithm>

#include "core/ini_file.hpp"
#include "core/paths.hpp"

namespace rcsc {

const LevelRecord* PlayerProgress::find(const std::string& levelId) const {
    auto it = levels.find(levelId);
    return it == levels.end() ? nullptr : &it->second;
}

bool PlayerProgress::submit(const std::string& levelId, const LevelRecord& result) {
    LevelRecord& r = levels[levelId];
    bool improved = false;
    if (result.medal > r.medal) r.medal = result.medal, improved = true;
    if (result.bestScore > r.bestScore) r.bestScore = result.bestScore, improved = true;
    if (result.bestTimeSeconds > 0 && (r.bestTimeSeconds <= 0 || result.bestTimeSeconds < r.bestTimeSeconds))
        r.bestTimeSeconds = result.bestTimeSeconds, improved = true;
    if (result.completed && !r.completed) r.completed = true, improved = true;
    return improved;
}

std::filesystem::path PlayerProgress::defaultFile() { return paths::userDataDir() / "progress.ini"; }

PlayerProgress PlayerProgress::load(const std::filesystem::path& file) {
    PlayerProgress p;
    IniFile ini;
    if (!ini.load(file)) return p;
    for (const auto& [section, values] : ini.sections()) {
        if (!section.starts_with("level.")) continue;
        LevelRecord r;
        std::string id = section.substr(6);
        r.medal = static_cast<Medal>(std::clamp(ini.getInt(section, "medal", 0), 0, 3));
        r.bestScore = ini.getInt(section, "score", 0);
        r.bestTimeSeconds = ini.getFloat(section, "time", 0);
        r.completed = ini.getInt(section, "completed", 0) != 0;
        p.levels[id] = r;
    }
    return p;
}

bool PlayerProgress::save(const std::filesystem::path& file) const {
    IniFile ini;
    for (const auto& [id, r] : levels) {
        std::string section = "level." + id;
        ini.set(section, "medal", std::to_string(static_cast<int>(r.medal)));
        ini.set(section, "score", std::to_string(r.bestScore));
        ini.set(section, "time", std::to_string(r.bestTimeSeconds));
        ini.set(section, "completed", r.completed ? "1" : "0");
    }
    return ini.save(file);
}

} // namespace rcsc
