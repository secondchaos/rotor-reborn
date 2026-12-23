#pragma once
// Persistent player progress: best results per level and unlocked content.
// Stored in ~/.local/share/rcstuntcopter/progress.ini.
#include <filesystem>
#include <map>
#include <string>

namespace rcsc {

enum class Medal { None = 0, Bronze = 1, Silver = 2, Gold = 3 };

struct LevelRecord {
    Medal medal = Medal::None;
    int bestScore = 0;
    float bestTimeSeconds = 0; ///< 0 = no time recorded
    bool completed = false;
};

struct PlayerProgress {
    std::map<std::string, LevelRecord> levels; ///< key = level id ("hov1")

    const LevelRecord* find(const std::string& levelId) const;
    /// Merges a new result, keeping the best values. Returns true if improved.
    bool submit(const std::string& levelId, const LevelRecord& result);

    static std::filesystem::path defaultFile();
    static PlayerProgress load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;
};

} // namespace rcsc
