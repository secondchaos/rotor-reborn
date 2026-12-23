#include "core/paths.hpp"

#include <cstdlib>

namespace rcsc::paths {
namespace {

std::filesystem::path homeDir() {
    const char* home = std::getenv("HOME");
    return home ? std::filesystem::path(home) : std::filesystem::current_path();
}

std::filesystem::path xdgDir(const char* variable, const char* fallbackRelativeToHome) {
    const char* value = std::getenv(variable);
    if (value && *value) return std::filesystem::path(value) / "rcstuntcopter";
    return homeDir() / fallbackRelativeToHome / "rcstuntcopter";
}

} // namespace

std::filesystem::path userDataDir() { return xdgDir("XDG_DATA_HOME", ".local/share"); }
std::filesystem::path userConfigDir() { return xdgDir("XDG_CONFIG_HOME", ".config"); }

std::filesystem::path defaultGameDataDir() {
    const char* overrideDir = std::getenv("RCSC_DATA_DIR");
    if (overrideDir && *overrideDir) return overrideDir;
    return userDataDir() / "gamedata";
}

} // namespace rcsc::paths
