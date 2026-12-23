#pragma once
// SDL2 based input: keyboard, game controller hot plugging, capture of the
// next pressed input (for the controller configuration menu) and scripted
// input for automated tests.
#include <optional>
#include <string>
#include <vector>

#include <SDL.h>

#include "input/input_bindings.hpp"

namespace rcsc {

class InputSystem {
public:
    InputSystem();
    ~InputSystem();

    /// Feed every SDL event here.
    void handleEvent(const SDL_Event& event);
    /// Builds the logical input state for this simulation step.
    const InputState& update(const InputBindings& bindings, float dt);
    const InputState& state() const { return state_; }
    const RawInput& raw() const { return raw_; }

    bool hasGamepad() const { return controller_ != nullptr; }
    std::string gamepadName() const;
    void selectGamepad(int index);
    /// Force feedback like the original's Dual Shock use (0..1 strength).
    void rumble(float strength, int milliseconds);
    int connectedGamepadCount() const;

    /// Capture mode: the next key/button/axis movement is reported instead of
    /// being mapped. Used for rebinding.
    void beginCapture(bool acceptAxes);
    bool isCapturing() const { return capturing_; }
    std::optional<InputSource> takeCaptured();
    void cancelCapture() { capturing_ = false; captured_.reset(); }

    /// Human readable name for a binding source ("W", "Pad A", "Left stick Y+").
    static std::string describe(const InputSource& source);
    static std::string describeAxis(int padAxis);

    /// Test aid: "action:frames,..." e.g. "throttle=1.0:50,pitch=-1:20,camera:1".
    void setScript(const std::string& script);
    void resetThrottle(float value) { mapper_.resetThrottle(value); }

private:
    void openController(int deviceIndex);
    void closeController();
    void readRawState();
    void applyScript();

    SDL_GameController* controller_ = nullptr;
    SDL_JoystickID controllerId_ = -1;
    int preferredIndex_ = 0;
    RawInput raw_;
    InputState state_;
    InputMapper mapper_;
    bool capturing_ = false;
    bool captureAxes_ = false;
    std::optional<InputSource> captured_;
    std::array<float, RawInput::kPadAxes> captureAxisRest_{};

    struct ScriptStep {
        std::string action;
        float value = 1.0f;
        int frames = 1;
    };
    std::vector<ScriptStep> script_;
    size_t scriptIndex_ = 0;
    int scriptFrame_ = 0;
    float scriptThrottle_ = -1.0f;
};

} // namespace rcsc
