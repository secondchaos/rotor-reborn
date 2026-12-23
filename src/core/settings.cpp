#include "core/settings.hpp"

#include <algorithm>

#include "core/ini_file.hpp"
#include "core/paths.hpp"

namespace rcsc {

std::filesystem::path Settings::defaultFile() { return paths::userConfigDir() / "settings.ini"; }

Settings Settings::load(const std::filesystem::path& file) {
    Settings s;
    IniFile ini;
    if (!ini.load(file)) return s;
    s.fullscreen = ini.getInt("video", "fullscreen", 0) != 0;
    s.windowWidth = std::clamp(ini.getInt("video", "window_width", s.windowWidth), 320, 7680);
    s.windowHeight = std::clamp(ini.getInt("video", "window_height", s.windowHeight), 240, 4320);
    s.vsync = ini.getInt("video", "vsync", 1) != 0;
    s.retroResolution = ini.getInt("video", "retro_resolution", 0) != 0;
    s.musicVolume = std::clamp(ini.getFloat("audio", "music_volume", s.musicVolume), 0.0f, 1.0f);
    s.effectsVolume = std::clamp(ini.getFloat("audio", "effects_volume", s.effectsVolume), 0.0f, 1.0f);
    s.showFlightHelp = ini.getInt("gameplay", "flight_help", 1) != 0;
    s.chopperIndex = std::max(0, ini.getInt("gameplay", "chopper", 0));
    s.gamepadIndex = std::max(0, ini.getInt("input", "gamepad_index", 0));
    s.bindings = InputBindings::load(ini);
    return s;
}

bool Settings::save(const std::filesystem::path& file) const {
    IniFile ini;
    ini.set("video", "fullscreen", fullscreen ? "1" : "0");
    ini.set("video", "window_width", std::to_string(windowWidth));
    ini.set("video", "window_height", std::to_string(windowHeight));
    ini.set("video", "vsync", vsync ? "1" : "0");
    ini.set("video", "retro_resolution", retroResolution ? "1" : "0");
    ini.set("audio", "music_volume", std::to_string(musicVolume));
    ini.set("audio", "effects_volume", std::to_string(effectsVolume));
    ini.set("gameplay", "flight_help", showFlightHelp ? "1" : "0");
    ini.set("gameplay", "chopper", std::to_string(chopperIndex));
    ini.set("input", "gamepad_index", std::to_string(gamepadIndex));
    bindings.save(ini);
    return ini.save(file);
}

} // namespace rcsc
