#include "input/input_system.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "core/log.hpp"

namespace rcsc {

InputSystem::InputSystem() {
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) {
            openController(i);
            break;
        }
}

InputSystem::~InputSystem() { closeController(); }

void InputSystem::openController(int deviceIndex) {
    closeController();
    controller_ = SDL_GameControllerOpen(deviceIndex);
    if (controller_) {
        controllerId_ = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller_));
        log::info("game controller connected: {}", gamepadName());
    }
}

void InputSystem::closeController() {
    if (controller_) SDL_GameControllerClose(controller_);
    controller_ = nullptr;
    controllerId_ = -1;
}

std::string InputSystem::gamepadName() const {
    if (!controller_) return "none";
    const char* name = SDL_GameControllerName(controller_);
    return name ? name : "game controller";
}

void InputSystem::rumble(float strength, int milliseconds) {
    if (!controller_) return;
    auto value = static_cast<Uint16>(std::clamp(strength, 0.0f, 1.0f) * 65535.0f);
    SDL_GameControllerRumble(controller_, value, value, static_cast<Uint32>(milliseconds));
}

int InputSystem::connectedGamepadCount() const {
    int count = 0;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) count += SDL_IsGameController(i) ? 1 : 0;
    return count;
}

void InputSystem::selectGamepad(int index) {
    preferredIndex_ = index;
    int n = 0;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (!SDL_IsGameController(i)) continue;
        if (n++ == index) {
            openController(i);
            return;
        }
    }
}

void InputSystem::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_CONTROLLERDEVICEADDED:
        if (!controller_) openController(e.cdevice.which);
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        if (controller_ && e.cdevice.which == controllerId_) {
            log::info("game controller disconnected");
            closeController();
            for (int i = 0; i < SDL_NumJoysticks(); ++i)
                if (SDL_IsGameController(i)) {
                    openController(i);
                    break;
                }
        }
        break;
    case SDL_KEYDOWN:
        if (capturing_ && !e.key.repeat) {
            captured_ = InputSource{InputSource::Kind::Key, static_cast<int>(e.key.keysym.scancode)};
            capturing_ = false;
        }
        break;
    case SDL_CONTROLLERBUTTONDOWN:
        if (capturing_) {
            captured_ = InputSource{InputSource::Kind::PadButton, static_cast<int>(e.cbutton.button)};
            capturing_ = false;
        }
        break;
    case SDL_CONTROLLERAXISMOTION:
        if (capturing_ && captureAxes_ && e.caxis.axis < RawInput::kPadAxes) {
            float v = static_cast<float>(e.caxis.value) / 32767.0f;
            float rest = captureAxisRest_[e.caxis.axis];
            if (std::fabs(v - rest) > 0.6f) {
                captured_ = InputSource{v > rest ? InputSource::Kind::PadAxisPositive : InputSource::Kind::PadAxisNegative,
                                        static_cast<int>(e.caxis.axis)};
                capturing_ = false;
            }
        }
        break;
    default: break;
    }
}

void InputSystem::readRawState() {
    raw_.keys.clear();
    int count = 0;
    const Uint8* keys = SDL_GetKeyboardState(&count);
    for (int i = 0; i < count; ++i)
        if (keys[i]) raw_.keys.insert(i);
    raw_.padConnected = controller_ != nullptr;
    if (controller_) {
        for (int a = 0; a < RawInput::kPadAxes; ++a) {
            Sint16 v = SDL_GameControllerGetAxis(controller_, static_cast<SDL_GameControllerAxis>(a));
            raw_.padAxes[static_cast<size_t>(a)] = std::max(-1.0f, static_cast<float>(v) / 32767.0f);
        }
        for (int b = 0; b < RawInput::kPadButtons; ++b)
            raw_.padButtons[static_cast<size_t>(b)] =
                SDL_GameControllerGetButton(controller_, static_cast<SDL_GameControllerButton>(b)) != 0;
    }
}

const InputState& InputSystem::update(const InputBindings& bindings, float dt) {
    readRawState();
    if (capturing_) {
        // Nothing reaches the game while waiting for a new binding.
        state_ = InputState{};
        return state_;
    }
    state_ = mapper_.map(raw_, bindings, dt);
    applyScript();
    return state_;
}

void InputSystem::beginCapture(bool acceptAxes) {
    readRawState();
    capturing_ = true;
    captureAxes_ = acceptAxes;
    captured_.reset();
    captureAxisRest_ = raw_.padAxes;
}

std::optional<InputSource> InputSystem::takeCaptured() {
    auto c = captured_;
    captured_.reset();
    return c;
}

std::string InputSystem::describeAxis(int padAxis) {
    switch (padAxis) {
    case SDL_CONTROLLER_AXIS_LEFTX: return "Left stick X";
    case SDL_CONTROLLER_AXIS_LEFTY: return "Left stick Y";
    case SDL_CONTROLLER_AXIS_RIGHTX: return "Right stick X";
    case SDL_CONTROLLER_AXIS_RIGHTY: return "Right stick Y";
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT: return "Left trigger";
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: return "Right trigger";
    default: return "-";
    }
}

std::string InputSystem::describe(const InputSource& s) {
    switch (s.kind) {
    case InputSource::Kind::None: return "-";
    case InputSource::Kind::Key: {
        const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(s.code));
        return name && *name ? name : "Key " + std::to_string(s.code);
    }
    case InputSource::Kind::PadButton: {
        // Show both the Xbox and the PlayStation name of the face buttons.
        switch (s.code) {
        case SDL_CONTROLLER_BUTTON_A: return "Pad A / Cross";
        case SDL_CONTROLLER_BUTTON_B: return "Pad B / Circle";
        case SDL_CONTROLLER_BUTTON_X: return "Pad X / Square";
        case SDL_CONTROLLER_BUTTON_Y: return "Pad Y / Triangle";
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "Pad LB / L1";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "Pad RB / R1";
        case SDL_CONTROLLER_BUTTON_BACK: return "Pad Back / Select";
        case SDL_CONTROLLER_BUTTON_START: return "Pad Start";
        default: break;
        }
        const char* name = SDL_GameControllerGetStringForButton(static_cast<SDL_GameControllerButton>(s.code));
        return std::string("Pad ") + (name ? name : std::to_string(s.code));
    }
    case InputSource::Kind::PadAxisPositive: return describeAxis(s.code) + " +";
    case InputSource::Kind::PadAxisNegative: return describeAxis(s.code) + " -";
    }
    return "-";
}

void InputSystem::setScript(const std::string& script) {
    script_.clear();
    std::stringstream in(script);
    std::string item;
    while (std::getline(in, item, ',')) {
        ScriptStep step;
        size_t colon = item.rfind(':');
        std::string head = colon == std::string::npos ? item : item.substr(0, colon);
        if (colon != std::string::npos) step.frames = std::max(1, std::atoi(item.c_str() + colon + 1));
        size_t eq = head.find('=');
        step.action = head.substr(0, eq);
        if (eq != std::string::npos) step.value = std::strtof(head.c_str() + eq + 1, nullptr);
        script_.push_back(step);
    }
    scriptIndex_ = 0;
    scriptFrame_ = 0;
}

void InputSystem::applyScript() {
    if (script_.empty()) return;
    // Throttle persists across steps (like a stick that stays where it was put).
    if (scriptThrottle_ >= 0) state_.throttle = scriptThrottle_;
    if (scriptIndex_ >= script_.size()) return;
    const ScriptStep& step = script_[scriptIndex_];
    const std::string& a = step.action;
    if (a == "throttle") state_.throttle = scriptThrottle_ = step.value;
    else if (a == "yaw") state_.yaw = step.value;
    else if (a == "pitch") state_.pitch = step.value;
    else if (a == "roll") state_.roll = step.value;
    else if (a != "wait") {
        for (int i = 0; i < kButtonActionCount; ++i)
            if (a == buttonActionName(static_cast<ButtonAction>(i))) {
                state_.held[static_cast<size_t>(i)] = true;
                state_.pressed[static_cast<size_t>(i)] = scriptFrame_ == 0;
            }
    }
    if (++scriptFrame_ >= step.frames) {
        scriptFrame_ = 0;
        ++scriptIndex_;
    }
}

} // namespace rcsc
