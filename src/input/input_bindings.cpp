#include "input/input_bindings.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace rcsc {
namespace {

// Numeric values of the SDL2 enums we refer to (stable ABI values).
namespace sdl {
enum Button { A = 0, B = 1, X = 2, Y = 3, Back = 4, Guide = 5, Start = 6, LeftStick = 7, RightStick = 8,
              LeftShoulder = 9, RightShoulder = 10, DpadUp = 11, DpadDown = 12, DpadLeft = 13, DpadRight = 14 };
enum Axis { LeftX = 0, LeftY = 1, RightX = 2, RightY = 3, TriggerLeft = 4, TriggerRight = 5 };
enum Scancode { KeyA = 4, KeyC = 6, KeyD = 7, KeyE = 8, KeyF = 9, KeyJ = 13, KeyK = 14, KeyL = 15, KeyQ = 20,
                KeyR = 21, KeyS = 22, KeyT = 23, KeyV = 25, KeyW = 26, KeyI = 12, KeyX = 27, Return = 40,
                Escape = 41, Backspace = 42, Space = 44, F3 = 60, Right = 79, Left = 80, Down = 81, Up = 82,
                P = 19, LeftShift = 225, LeftCtrl = 224 };
} // namespace sdl

InputSource key(int code) { return {InputSource::Kind::Key, code}; }
InputSource padButton(int code) { return {InputSource::Kind::PadButton, code}; }
InputSource axisPositive(int code) { return {InputSource::Kind::PadAxisPositive, code}; }

const char* kAxisNames[] = {"throttle", "yaw", "pitch", "roll"};
const char* kAxisLabels[] = {"Throttle / collective", "Tail (yaw)", "Cyclic forward/back", "Cyclic left/right"};
const char* kButtonNames[] = {"confirm",  "back",      "pause",      "camera",  "camera_left",
                              "camera_right", "stunt", "autolevel", "fire",    "restart",
                              "menu_up",  "menu_down", "menu_left",  "menu_right", "debug"};
const char* kButtonLabels[] = {"Confirm",       "Back",        "Pause",      "Change camera", "Camera step left",
                               "Camera step right", "Stunt mode", "Auto level", "Fire",       "Restart",
                               "Menu up",       "Menu down",   "Menu left",  "Menu right",    "Debug overlay"};

} // namespace

const char* axisActionName(AxisAction a) { return kAxisNames[static_cast<int>(a)]; }
const char* buttonActionName(ButtonAction a) { return kButtonNames[static_cast<int>(a)]; }
const char* axisActionLabel(AxisAction a) { return kAxisLabels[static_cast<int>(a)]; }
const char* buttonActionLabel(ButtonAction a) { return kButtonLabels[static_cast<int>(a)]; }

std::string InputSource::serialize() const {
    switch (kind) {
    case Kind::None: return "none";
    case Kind::Key: return "key:" + std::to_string(code);
    case Kind::PadButton: return "button:" + std::to_string(code);
    case Kind::PadAxisPositive: return "axis:" + std::to_string(code) + "+";
    case Kind::PadAxisNegative: return "axis:" + std::to_string(code) + "-";
    }
    return "none";
}

InputSource InputSource::parse(const std::string& text) {
    InputSource s;
    size_t colon = text.find(':');
    if (colon == std::string::npos) return s;
    std::string type = text.substr(0, colon), value = text.substr(colon + 1);
    try {
        if (type == "key") s = {Kind::Key, std::stoi(value)};
        else if (type == "button") s = {Kind::PadButton, std::stoi(value)};
        else if (type == "axis" && !value.empty()) {
            bool negative = value.back() == '-';
            s = {negative ? Kind::PadAxisNegative : Kind::PadAxisPositive, std::stoi(value.substr(0, value.size() - 1))};
        }
    } catch (...) {
        s = {};
    }
    return s;
}

InputBindings InputBindings::defaults(LayoutPreset preset) {
    InputBindings b;
    // Original default: cyclic on the left stick, throttle + tail on the
    // right stick. The flipped layout swaps the two sticks.
    bool flipped = preset == LayoutPreset::Flipped;
    int throttleStickX = flipped ? sdl::LeftX : sdl::RightX, throttleStickY = flipped ? sdl::LeftY : sdl::RightY;
    int cyclicStickX = flipped ? sdl::RightX : sdl::LeftX, cyclicStickY = flipped ? sdl::RightY : sdl::LeftY;
    b.axis(AxisAction::Throttle) = {throttleStickY, true, key(sdl::KeyS), key(sdl::KeyW), 0.05f, 1.0f};
    b.axis(AxisAction::Yaw) = {throttleStickX, false, key(sdl::KeyA), key(sdl::KeyD), 0.12f, 1.0f};
    b.axis(AxisAction::Pitch) = {cyclicStickY, false, key(sdl::Up), key(sdl::Down), 0.12f, 1.0f};
    b.axis(AxisAction::Roll) = {cyclicStickX, false, key(sdl::Left), key(sdl::Right), 0.12f, 1.0f};

    b.button(ButtonAction::Confirm) = {padButton(sdl::A), key(sdl::Return)};
    b.button(ButtonAction::Back) = {padButton(sdl::Y), key(sdl::Escape)};
    b.button(ButtonAction::Pause) = {padButton(sdl::Start), key(sdl::P)};
    // Original: Select = camera, L1/R1 = camera side-step, L2 = stunt mode,
    // R2 = fire. Auto level and restart have no original button.
    b.button(ButtonAction::Camera) = {padButton(sdl::Back), key(sdl::KeyC)};
    b.button(ButtonAction::CameraLeft) = {padButton(sdl::LeftShoulder), key(sdl::KeyQ)};
    b.button(ButtonAction::CameraRight) = {padButton(sdl::RightShoulder), key(sdl::KeyE)};
    b.button(ButtonAction::Stunt) = {axisPositive(sdl::TriggerLeft), key(sdl::KeyT)};
    b.button(ButtonAction::AutoLevel) = {{}, key(sdl::KeyL)};
    b.button(ButtonAction::Fire) = {axisPositive(sdl::TriggerRight), key(sdl::Space)};
    b.button(ButtonAction::Restart) = {padButton(sdl::B), key(sdl::KeyR)};
    b.button(ButtonAction::MenuUp) = {padButton(sdl::DpadUp), key(sdl::Up)};
    b.button(ButtonAction::MenuDown) = {padButton(sdl::DpadDown), key(sdl::Down)};
    b.button(ButtonAction::MenuLeft) = {padButton(sdl::DpadLeft), key(sdl::Left)};
    b.button(ButtonAction::MenuRight) = {padButton(sdl::DpadRight), key(sdl::Right)};
    b.button(ButtonAction::DebugOverlay) = {{}, key(sdl::F3)};
    return b;
}

void InputBindings::save(IniFile& ini) const {
    for (int i = 0; i < kAxisActionCount; ++i) {
        const AxisBinding& a = axes[static_cast<size_t>(i)];
        std::string section = std::string("axis.") + kAxisNames[i];
        ini.set(section, "pad_axis", std::to_string(a.padAxis));
        ini.set(section, "invert", a.invert ? "1" : "0");
        ini.set(section, "negative", a.negative.serialize());
        ini.set(section, "positive", a.positive.serialize());
        ini.set(section, "deadzone", std::to_string(a.deadzone));
        ini.set(section, "sensitivity", std::to_string(a.sensitivity));
    }
    for (int i = 0; i < kButtonActionCount; ++i) {
        const ButtonBinding& bb = buttons[static_cast<size_t>(i)];
        std::string section = std::string("button.") + kButtonNames[i];
        ini.set(section, "primary", bb.primary.serialize());
        ini.set(section, "secondary", bb.secondary.serialize());
    }
    ini.set("input", "digital_throttle_rate", std::to_string(digitalThrottleRate));
}

InputBindings InputBindings::load(const IniFile& ini) {
    InputBindings b = defaults();
    for (int i = 0; i < kAxisActionCount; ++i) {
        AxisBinding& a = b.axes[static_cast<size_t>(i)];
        std::string section = std::string("axis.") + kAxisNames[i];
        a.padAxis = std::clamp(ini.getInt(section, "pad_axis", a.padAxis), -1, RawInput::kPadAxes - 1);
        a.invert = ini.getInt(section, "invert", a.invert ? 1 : 0) != 0;
        if (auto v = ini.get(section, "negative")) a.negative = InputSource::parse(*v);
        if (auto v = ini.get(section, "positive")) a.positive = InputSource::parse(*v);
        a.deadzone = std::clamp(ini.getFloat(section, "deadzone", a.deadzone), 0.0f, 0.9f);
        a.sensitivity = std::clamp(ini.getFloat(section, "sensitivity", a.sensitivity), 0.1f, 4.0f);
    }
    for (int i = 0; i < kButtonActionCount; ++i) {
        ButtonBinding& bb = b.buttons[static_cast<size_t>(i)];
        std::string section = std::string("button.") + kButtonNames[i];
        if (auto v = ini.get(section, "primary")) bb.primary = InputSource::parse(*v);
        if (auto v = ini.get(section, "secondary")) bb.secondary = InputSource::parse(*v);
    }
    b.digitalThrottleRate = std::clamp(ini.getFloat("input", "digital_throttle_rate", b.digitalThrottleRate), 0.1f, 5.0f);
    return b;
}

bool RawInput::isActive(const InputSource& s, float axisThreshold) const {
    switch (s.kind) {
    case InputSource::Kind::None: return false;
    case InputSource::Kind::Key: return keys.contains(s.code);
    case InputSource::Kind::PadButton:
        return padConnected && s.code >= 0 && s.code < kPadButtons && padButtons[static_cast<size_t>(s.code)];
    case InputSource::Kind::PadAxisPositive:
        return padConnected && s.code >= 0 && s.code < kPadAxes && padAxes[static_cast<size_t>(s.code)] > axisThreshold;
    case InputSource::Kind::PadAxisNegative:
        return padConnected && s.code >= 0 && s.code < kPadAxes && padAxes[static_cast<size_t>(s.code)] < -axisThreshold;
    }
    return false;
}

float shapeAxis(float value, float deadzone, float sensitivity) {
    float magnitude = std::fabs(value);
    if (magnitude <= deadzone) return 0.0f;
    float scaled = (magnitude - deadzone) / std::max(1.0f - deadzone, 1e-3f);
    return std::copysign(std::min(scaled * sensitivity, 1.0f), value);
}

InputState InputMapper::map(const RawInput& raw, const InputBindings& bindings, float dt) {
    InputState state;
    auto approach = [](float current, float target, float maxStep) {
        if (current < target) return std::min(current + maxStep, target);
        return std::max(current - maxStep, target);
    };

    for (int i = 0; i < kAxisActionCount; ++i) {
        auto action = static_cast<AxisAction>(i);
        const AxisBinding& b = bindings.axis(action);
        float stick = 0;
        bool stickActive = false;
        if (raw.padConnected && b.padAxis >= 0 && b.padAxis < RawInput::kPadAxes) {
            stick = raw.padAxes[static_cast<size_t>(b.padAxis)];
            if (b.invert) stick = -stick;
            stickActive = true;
        }
        bool neg = raw.isActive(b.negative), pos = raw.isActive(b.positive);

        if (action == AxisAction::Throttle) {
            // The stick is absolute (centre = half throttle, like the original
            // pad). Digital inputs work like a slider that keeps its position.
            // Whichever was used last is in control, so a resting gamepad
            // does not force keyboard players to half throttle.
            if (neg || pos) {
                stickOwnsThrottle_ = false;
                float direction = (pos ? 1.0f : 0.0f) - (neg ? 1.0f : 0.0f);
                digitalThrottle_ = std::clamp(digitalThrottle_ + direction * bindings.digitalThrottleRate * dt, 0.0f, 1.0f);
            } else if (stickActive && std::fabs(stick) > b.deadzone) {
                stickOwnsThrottle_ = true;
            }
            if (stickOwnsThrottle_ && stickActive) {
                state.throttle = 0.5f + 0.5f * shapeAxis(stick, b.deadzone, b.sensitivity);
                state.throttleFromStick = true;
                digitalThrottle_ = state.throttle;
            } else {
                state.throttle = digitalThrottle_;
            }
            continue;
        }

        float value = stickActive ? shapeAxis(stick, b.deadzone, b.sensitivity) : 0.0f;
        float digitalTarget = (pos ? 1.0f : 0.0f) - (neg ? 1.0f : 0.0f);
        float& d = digitalAxis_[static_cast<size_t>(i)];
        d = approach(d, digitalTarget * std::min(b.sensitivity, 1.0f), bindings.digitalAxisRate * dt);
        if (std::fabs(d) > std::fabs(value)) value = d;
        switch (action) {
        case AxisAction::Yaw: state.yaw = value; break;
        case AxisAction::Pitch: state.pitch = value; break;
        case AxisAction::Roll: state.roll = value; break;
        default: break;
        }
    }

    for (int i = 0; i < kButtonActionCount; ++i) {
        const ButtonBinding& b = bindings.buttons[static_cast<size_t>(i)];
        bool held = raw.isActive(b.primary) || raw.isActive(b.secondary);
        state.held[static_cast<size_t>(i)] = held;
        state.pressed[static_cast<size_t>(i)] = held && !previous_[static_cast<size_t>(i)];
        previous_[static_cast<size_t>(i)] = held;
    }
    return state;
}

} // namespace rcsc
