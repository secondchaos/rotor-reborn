#pragma once
// Simple vertical menu widget used by all menu screens.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/app.hpp"
#include "input/input_bindings.hpp"

namespace rcsc {

class HudRenderer;
class UiAudio;

struct MenuItem {
    std::string label;
    std::function<std::string()> value;      ///< optional value shown on the right
    std::function<void()> activate;          ///< Confirm
    std::function<void(int)> adjust;         ///< Left/Right (-1/+1)
    bool enabled = true;
};

class Menu {
public:
    explicit Menu(std::string title) : title_(std::move(title)) {}

    MenuItem& addAction(const std::string& label, std::function<void()> action);
    MenuItem& addValue(const std::string& label, std::function<std::string()> value, std::function<void(int)> adjust);
    void clear() { items_.clear(); selected_ = 0; }

    /// Handles navigation; returns true if an item was activated. Plays the
    /// menu sounds if `sounds` is given.
    bool update(const InputState& input, UiAudio* sounds = nullptr);
    void render(HudRenderer& hud, float top, float scale = 1.0f) const;

    int selected() const { return selected_; }
    void setSelected(int index) { selected_ = std::clamp(index, 0, static_cast<int>(items_.size()) - 1); }
    std::vector<MenuItem>& items() { return items_; }
    void setTitle(std::string title) { title_ = std::move(title); }
    void setFooter(std::string footer) { footer_ = std::move(footer); }

private:
    std::string title_;
    std::string footer_;
    std::vector<MenuItem> items_;
    int selected_ = 0;
    int repeatFrames_ = 0;
};

/// Menu screens (implemented in screens.cpp / controls_menu.cpp).
std::unique_ptr<Screen> makeTitleScreen(App& app);
std::unique_ptr<Screen> makeControlsMenu(App& app);
std::unique_ptr<Screen> makeOptionsMenu(App& app);

} // namespace rcsc
