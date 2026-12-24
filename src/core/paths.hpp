#pragma once
// Locations of user specific files (extracted game data, settings, saves).
#include <filesystem>

namespace rcsc::paths {

/// $XDG_DATA_HOME/rotorreborn (default ~/.local/share/rotorreborn).
std::filesystem::path userDataDir();
/// $XDG_CONFIG_HOME/rotorreborn (default ~/.config/rotorreborn).
std::filesystem::path userConfigDir();
/// Directory that holds the extracted original game files.
/// Can be overridden with the RCSC_DATA_DIR environment variable.
std::filesystem::path defaultGameDataDir();

} // namespace rcsc::paths
