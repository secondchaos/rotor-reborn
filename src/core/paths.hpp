#pragma once
// Locations of user specific files (extracted game data, settings, saves).
#include <filesystem>

namespace rcsc::paths {

/// $XDG_DATA_HOME/rcstuntcopter (default ~/.local/share/rcstuntcopter).
std::filesystem::path userDataDir();
/// $XDG_CONFIG_HOME/rcstuntcopter (default ~/.config/rcstuntcopter).
std::filesystem::path userConfigDir();
/// Directory that holds the extracted original game files.
/// Can be overridden with the RCSC_DATA_DIR environment variable.
std::filesystem::path defaultGameDataDir();

} // namespace rcsc::paths
