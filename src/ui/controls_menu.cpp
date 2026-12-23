// Controller configuration menu: shows the current bindings, lets the player
// rebind every button and axis, tune deadzones / sensitivity, pick a layout
// preset, restore the defaults and save to the settings file.
#include <cmath>
#include <cstdio>

#include "core/settings.hpp"
#include "input/input_system.hpp"
#include "rendering/hud_renderer.hpp"
#include "ui/menu.hpp"

namespace rcsc {
namespace {

std::string percent(float v) {
    char b[16];
    std::snprintf(b, sizeof b, "%d%%", static_cast<int>(std::lround(v * 100.0f)));
    return b;
}

/// Second level screen: details of one analog control.
class AxisMenu : public Screen {
public:
    AxisMenu(App& app, AxisAction action) : Screen(app), action_(action), menu_(axisActionLabel(action)) {
        menu_.addAction("Stick-Achse zuweisen", [this] { beginCapture(Target::Axis); })
            .value = [this] { return InputSystem::describeAxis(axis().padAxis); };
        menu_.addValue("Achse waehlen", [this] { return InputSystem::describeAxis(axis().padAxis); },
                       [this](int d) {
                           int a = axis().padAxis + d;
                           if (a < -1) a = RawInput::kPadAxes - 1;
                           if (a >= RawInput::kPadAxes) a = -1;
                           axis().padAxis = a;
                       });
        menu_.addValue("Invertiert", [this] { return axis().invert ? "Ja" : "Nein"; },
                       [this](int) { axis().invert = !axis().invert; });
        menu_.addValue("Totzone", [this] { return percent(axis().deadzone); },
                       [this](int d) { axis().deadzone = std::clamp(axis().deadzone + 0.01f * static_cast<float>(d), 0.0f, 0.6f); });
        menu_.addValue("Empfindlichkeit", [this] { return percent(axis().sensitivity); },
                       [this](int d) { axis().sensitivity = std::clamp(axis().sensitivity + 0.05f * static_cast<float>(d), 0.2f, 3.0f); });
        bool isThrottle = action_ == AxisAction::Throttle;
        menu_.addAction(isThrottle ? "Taste: weniger Gas" : "Taste: negativ", [this] { beginCapture(Target::Negative); })
            .value = [this] { return InputSystem::describe(axis().negative); };
        menu_.addAction(isThrottle ? "Taste: mehr Gas" : "Taste: positiv", [this] { beginCapture(Target::Positive); })
            .value = [this] { return InputSystem::describe(axis().positive); };
        menu_.addAction("Zurueck", [this] { app_.popScreen(); });
        menu_.setFooter("Links/Rechts aendert Werte - Dreieck/Esc zurueck");
    }

    void update() override {
        InputSystem& input = *ctx().input;
        if (capturing_) {
            if (auto source = input.takeCaptured()) {
                applyCapture(*source);
                capturing_ = false;
            } else if (!input.isCapturing()) {
                capturing_ = false;
            }
            if (++captureFrames_ > 50 * 6) { // give up after a few seconds
                input.cancelCapture();
                capturing_ = false;
            }
            return;
        }
        const InputState& in = input.state();
        if (in.wasPressed(ButtonAction::Back)) {
            app_.popScreen();
            return;
        }
        menu_.update(in, ctx().uiAudio);
    }

    void render() override {
        HudRenderer& hud = *ctx().hud;
        glClearColor(0.05f, 0.07f, 0.16f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        menu_.render(hud, 30, 0.9f);
        // live value of this control
        const InputState& in = ctx().input->state();
        float value = 0;
        switch (action_) {
        case AxisAction::Throttle: value = in.throttle * 2 - 1; break;
        case AxisAction::Yaw: value = in.yaw; break;
        case AxisAction::Pitch: value = in.pitch; break;
        case AxisAction::Roll: value = in.roll; break;
        default: break;
        }
        hud.fillRect(170, 400, 300, 14, {0, 0, 0, 0.6f});
        hud.fillRect(319, 396, 2, 22, {1, 1, 1, 0.7f});
        float w = 148 * value;
        hud.fillRect(w >= 0 ? 320 : 320 + w, 402, std::fabs(w), 10, {0.3f, 0.9f, 0.4f, 1});
        if (capturing_)
            hud.drawText(target_ == Target::Axis ? "Stick bewegen..." : "Taste druecken...", 320, 360,
                         {1, 0.9f, 0.3f, 1}, Align::Center, 0.9f);
        hud.end();
    }

private:
    enum class Target { Axis, Negative, Positive };
    AxisBinding& axis() { return ctx().settings->bindings.axis(action_); }

    void beginCapture(Target target) {
        target_ = target;
        capturing_ = true;
        captureFrames_ = 0;
        ctx().input->beginCapture(true);
    }

    void applyCapture(const InputSource& s) {
        if (target_ == Target::Axis) {
            if (s.kind == InputSource::Kind::PadAxisPositive || s.kind == InputSource::Kind::PadAxisNegative) {
                axis().padAxis = s.code;
                // Moving the stick in the "positive" direction defines the sign.
                // For the throttle "positive" means more power (stick up).
                axis().invert = s.kind == InputSource::Kind::PadAxisNegative;
            }
            return;
        }
        if (s.kind == InputSource::Kind::Key && s.code == SDL_SCANCODE_ESCAPE) return; // cancelled
        (target_ == Target::Negative ? axis().negative : axis().positive) = s;
    }

    AxisAction action_;
    Menu menu_;
    bool capturing_ = false;
    int captureFrames_ = 0;
    Target target_ = Target::Axis;
};

class ControlsMenu : public Screen {
public:
    explicit ControlsMenu(App& app) : Screen(app), menu_("STEUERUNG") { build(); }

    void build() {
        int keep = menu_.selected();
        menu_.clear();
        menu_.addValue("Controller", [this] { return ctx().input->hasGamepad() ? ctx().input->gamepadName() : std::string("keiner"); },
                       [this](int d) {
                           int count = std::max(1, ctx().input->connectedGamepadCount());
                           ctx().settings->gamepadIndex = (ctx().settings->gamepadIndex + d + count) % count;
                           ctx().input->selectGamepad(ctx().settings->gamepadIndex);
                       });
        menu_.addValue("Layout-Vorlage", [this] { return layoutName_; }, [this](int) {
            bool flipped = layoutName_ == "Original";
            layoutName_ = flipped ? "Getauscht" : "Original";
            InputBindings preset = InputBindings::defaults(flipped ? LayoutPreset::Flipped : LayoutPreset::Original);
            for (int i = 0; i < kAxisActionCount; ++i)
                ctx().settings->bindings.axes[static_cast<size_t>(i)].padAxis = preset.axes[static_cast<size_t>(i)].padAxis;
        });
        for (int i = 0; i < kAxisActionCount; ++i) {
            auto a = static_cast<AxisAction>(i);
            menu_.addAction(axisActionLabel(a), [this, a] { app_.pushScreen(std::make_unique<AxisMenu>(app_, a)); }).value =
                [this, a] { return InputSystem::describeAxis(ctx().settings->bindings.axis(a).padAxis); };
        }
        for (int i = 0; i < kButtonActionCount; ++i) {
            auto b = static_cast<ButtonAction>(i);
            if (b == ButtonAction::MenuUp || b == ButtonAction::MenuDown || b == ButtonAction::MenuLeft ||
                b == ButtonAction::MenuRight)
                continue;
            menu_.addAction(buttonActionLabel(b), [this, b] { beginCapture(b); }).value = [this, b] {
                const ButtonBinding& bb = ctx().settings->bindings.button(b);
                std::string text = InputSystem::describe(bb.primary);
                if (bb.secondary.isSet()) text += " / " + InputSystem::describe(bb.secondary);
                return text;
            };
        }
        menu_.addAction("Standard wiederherstellen", [this] {
            ctx().settings->bindings = InputBindings::defaults();
            layoutName_ = "Original";
            message("Standardbelegung wiederhergestellt");
        });
        menu_.addAction("Speichern und zurueck", [this] {
            app_.saveSettings();
            app_.popScreen();
        });
        menu_.setSelected(keep);
        menu_.setFooter("X: aendern  Links/Rechts: Wert  Dreieck: zurueck (speichert)");
    }

    void update() override {
        InputSystem& input = *ctx().input;
        if (messageFrames_ > 0) --messageFrames_;
        if (capturing_) {
            if (auto source = input.takeCaptured()) {
                assignButton(*source);
                capturing_ = false;
            } else if (++captureFrames_ > 50 * 6) {
                input.cancelCapture();
                capturing_ = false;
            }
            return;
        }
        const InputState& in = input.state();
        if (in.wasPressed(ButtonAction::Back)) {
            app_.saveSettings();
            app_.popScreen();
            return;
        }
        menu_.update(in, ctx().uiAudio);
    }

    void render() override {
        HudRenderer& hud = *ctx().hud;
        glClearColor(0.05f, 0.07f, 0.16f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        menu_.render(hud, 8, 0.62f);
        if (capturing_)
            hud.drawText(std::string("Neue Taste fuer \"") + buttonActionLabel(captureAction_) + "\" druecken...", 320,
                         418, {1, 0.9f, 0.3f, 1}, Align::Center, 0.7f);
        if (messageFrames_ > 0) hud.drawText(message_, 320, 418, {0.5f, 1, 0.5f, 1}, Align::Center, 0.7f);
        hud.end();
    }

private:
    void beginCapture(ButtonAction action) {
        captureAction_ = action;
        capturing_ = true;
        captureFrames_ = 0;
        ctx().input->beginCapture(true);
    }

    void assignButton(const InputSource& source) {
        ButtonBinding& bb = ctx().settings->bindings.button(captureAction_);
        // Keyboard keys go to the secondary slot, controller inputs to the primary.
        if (source.kind == InputSource::Kind::Key) bb.secondary = source;
        else bb.primary = source;
        message(std::string(buttonActionLabel(captureAction_)) + ": " + InputSystem::describe(source));
    }

    void message(const std::string& text) {
        message_ = text;
        messageFrames_ = 100;
    }

    Menu menu_;
    std::string layoutName_ = "Original";
    bool capturing_ = false;
    int captureFrames_ = 0;
    ButtonAction captureAction_ = ButtonAction::Confirm;
    std::string message_;
    int messageFrames_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeControlsMenu(App& app) { return std::make_unique<ControlsMenu>(app); }

} // namespace rcsc
