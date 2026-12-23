#pragma once
// Device independent input mapping.
//
// Raw device state (gamepad axes/buttons, keyboard keys) is converted into
// the logical controls of the game (InputState) according to user editable
// bindings. Codes are the numeric values of SDL2's SDL_Scancode,
// SDL_GameControllerButton and SDL_GameControllerAxis, so this file does not
// need SDL headers and can be unit tested.
#include <array>
#include <optional>
#include <set>
#include <string>

#include "core/ini_file.hpp"

namespace rcsc {

/// Logical analog controls of the helicopter (the original's four channels).
enum class AxisAction { Throttle, Yaw, Pitch, Roll, Count };
/// Logical buttons.
enum class ButtonAction {
    Confirm,       ///< menus: accept (PSX Cross)
    Back,          ///< menus: cancel (PSX Triangle)
    Pause,         ///< PSX Start
    Camera,        ///< change camera view (PSX Select)
    CameraLeft,    ///< side-step the camera while held (PSX L1)
    CameraRight,   ///< side-step the camera while held (PSX R1)
    Stunt,         ///< toggle stunt mode (where the level allows it)
    AutoLevel,     ///< toggle auto level assistance
    Fire,          ///< shooting missions
    Restart,       ///< restart the current attempt
    MenuUp,
    MenuDown,
    MenuLeft,
    MenuRight,
    DebugOverlay,
    Count
};

constexpr int kAxisActionCount = static_cast<int>(AxisAction::Count);
constexpr int kButtonActionCount = static_cast<int>(ButtonAction::Count);

const char* axisActionName(AxisAction a);      ///< stable key used in the config file
const char* buttonActionName(ButtonAction a);  ///< stable key used in the config file
const char* axisActionLabel(AxisAction a);     ///< human readable
const char* buttonActionLabel(ButtonAction a); ///< human readable

/// A single physical input.
struct InputSource {
    enum class Kind { None, Key, PadButton, PadAxisPositive, PadAxisNegative };
    Kind kind = Kind::None;
    int code = 0;

    bool operator==(const InputSource&) const = default;
    bool isSet() const { return kind != Kind::None; }
    std::string serialize() const;                       ///< e.g. "key:26", "button:0", "axis:1+"
    static InputSource parse(const std::string& text);   ///< inverse of serialize
};

/// How an analog control is driven.
struct AxisBinding {
    int padAxis = -1;      ///< SDL_GameControllerAxis, -1 = none
    bool invert = false;
    InputSource negative;  ///< digital source pushing towards -1 (or "throttle down")
    InputSource positive;  ///< digital source pushing towards +1 (or "throttle up")
    float deadzone = 0.12f;    ///< fraction of the stick range ignored around centre
    float sensitivity = 1.0f;  ///< multiplier applied after the deadzone
};

struct ButtonBinding {
    InputSource primary;
    InputSource secondary;
};

/// Named starting layouts.
///  Original: the game's default - cyclic on the left stick, throttle (Y) and
///            tail (X) on the right stick.
///  Flipped:  the original's alternative ("EuropeFlip") - throttle and tail on
///            the left stick, cyclic on the right stick.
enum class LayoutPreset { Original, Flipped };

struct InputBindings {
    std::array<AxisBinding, kAxisActionCount> axes;
    std::array<ButtonBinding, kButtonActionCount> buttons;
    /// Rate (full range per second) at which digital inputs move the throttle.
    float digitalThrottleRate = 0.9f;
    /// Rate at which digital inputs ramp the other axes.
    float digitalAxisRate = 6.0f;

    AxisBinding& axis(AxisAction a) { return axes[static_cast<size_t>(a)]; }
    const AxisBinding& axis(AxisAction a) const { return axes[static_cast<size_t>(a)]; }
    ButtonBinding& button(ButtonAction a) { return buttons[static_cast<size_t>(a)]; }
    const ButtonBinding& button(ButtonAction a) const { return buttons[static_cast<size_t>(a)]; }

    static InputBindings defaults(LayoutPreset preset = LayoutPreset::Original);
    void save(IniFile& ini) const;
    static InputBindings load(const IniFile& ini);
};

/// Snapshot of all physical inputs for one frame.
struct RawInput {
    static constexpr int kPadAxes = 6;
    static constexpr int kPadButtons = 21;
    bool padConnected = false;
    std::array<float, kPadAxes> padAxes{};        ///< -1..1 (triggers 0..1)
    std::array<bool, kPadButtons> padButtons{};
    std::set<int> keys;                           ///< pressed scancodes

    bool isActive(const InputSource& s, float axisThreshold = 0.5f) const;
};

/// Logical state the game consumes. Stick conventions follow the original
/// pad: pitch -1 = stick forward (nose down), roll -1 = left, yaw -1 = left.
struct InputState {
    float throttle = 0.0f; ///< 0 = idle, 1 = full; stick centre = 0.5
    float yaw = 0, pitch = 0, roll = 0;
    std::array<bool, kButtonActionCount> held{};
    std::array<bool, kButtonActionCount> pressed{}; ///< went down this frame
    bool throttleFromStick = false;

    bool isHeld(ButtonAction a) const { return held[static_cast<size_t>(a)]; }
    bool wasPressed(ButtonAction a) const { return pressed[static_cast<size_t>(a)]; }
};

/// Applies deadzone and sensitivity to a raw stick value (-1..1).
float shapeAxis(float value, float deadzone, float sensitivity);

/// Stateful mapper (digital throttle integrates over time).
class InputMapper {
public:
    /// `dt` = seconds since the last call.
    InputState map(const RawInput& raw, const InputBindings& bindings, float dt);
    /// Sets the throttle that digital inputs start from (e.g. 0 on level start).
    void resetThrottle(float value) { digitalThrottle_ = value; }

private:
    float digitalThrottle_ = 0.0f;
    bool stickOwnsThrottle_ = false;
    std::array<float, kAxisActionCount> digitalAxis_{};
    std::array<bool, kButtonActionCount> previous_{};
};

} // namespace rcsc
