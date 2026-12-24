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
    std::filesystem::path base = value && *value ? std::filesystem::path(value) : homeDir() / fallbackRelativeToHome;
    std::filesystem::path dir = base / "rotorreborn";
    // Early versions used "rcstuntcopter"; move existing files over once.
    std::error_code ec;
    std::filesystem::path old = base / "rcstuntcopter";
    if (!std::filesystem::exists(dir, ec) && std::filesystem::exists(old, ec)) std::filesystem::rename(old, dir, ec);
    return dir;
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
