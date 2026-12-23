#pragma once
// User settings, stored in ~/.config/rcstuntcopter/settings.ini.
#include <filesystem>

#include "input/input_bindings.hpp"

namespace rcsc {

struct Settings {
    // video
    bool fullscreen = false;
    int windowWidth = 1280;
    int windowHeight = 960;
    bool vsync = true;
    bool retroResolution = false; ///< render the 3D scene at 320x240 like the original
    // audio (0..1)
    float musicVolume = 0.7f;
    float effectsVolume = 0.9f;
    // gameplay
    bool showFlightHelp = true;
    int chopperIndex = 0; ///< index into selectableChoppers()
    // controls
    InputBindings bindings = InputBindings::defaults();
    int gamepadIndex = 0; ///< which connected controller is used

    static std::filesystem::path defaultFile();
    static Settings load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;
};

} // namespace rcsc
