#include "ui/menu.hpp"

#include <algorithm>

#include "audio/ui_audio.hpp"
#include "rendering/hud_renderer.hpp"

namespace rcsc {

MenuItem& Menu::addAction(const std::string& label, std::function<void()> action) {
    items_.push_back({label, {}, std::move(action), {}, true});
    return items_.back();
}

MenuItem& Menu::addValue(const std::string& label, std::function<std::string()> value, std::function<void(int)> adjust) {
    items_.push_back({label, std::move(value), {}, std::move(adjust), true});
    return items_.back();
}

bool Menu::update(const InputState& in, UiAudio* sounds) {
    if (items_.empty()) return false;
    int count = static_cast<int>(items_.size());
    // Analog stick navigation with auto repeat, plus the d-pad/arrow buttons.
    int vertical = (in.wasPressed(ButtonAction::MenuDown) ? 1 : 0) - (in.wasPressed(ButtonAction::MenuUp) ? 1 : 0);
    int horizontal = (in.wasPressed(ButtonAction::MenuRight) ? 1 : 0) - (in.wasPressed(ButtonAction::MenuLeft) ? 1 : 0);
    bool heldVertical = in.isHeld(ButtonAction::MenuDown) || in.isHeld(ButtonAction::MenuUp);
    bool heldHorizontal = in.isHeld(ButtonAction::MenuLeft) || in.isHeld(ButtonAction::MenuRight);
    if (heldVertical || heldHorizontal) {
        if (++repeatFrames_ > 12 && repeatFrames_ % 3 == 0) {
            if (heldVertical) vertical = in.isHeld(ButtonAction::MenuDown) ? 1 : -1;
            if (heldHorizontal) horizontal = in.isHeld(ButtonAction::MenuRight) ? 1 : -1;
        }
    } else {
        repeatFrames_ = 0;
    }
    if (vertical != 0) {
        if (sounds) sounds->move();
        for (int i = 0; i < count; ++i) {
            selected_ = (selected_ + vertical + count) % count;
            if (items_[static_cast<size_t>(selected_)].enabled) break;
        }
    }
    MenuItem& item = items_[static_cast<size_t>(selected_)];
    if (horizontal != 0 && item.adjust && item.enabled) {
        if (sounds) sounds->move();
        item.adjust(horizontal);
    }
    if (in.wasPressed(ButtonAction::Confirm) && item.enabled) {
        if (sounds) sounds->confirm();
        if (item.activate) {
            item.activate();
            return true;
        }
        if (item.adjust) item.adjust(1);
    }
    return false;
}

void Menu::render(HudRenderer& hud, float top, float scale) const {
    const Color title{1.0f, 0.85f, 0.25f, 1}, normal{0.9f, 0.9f, 0.95f, 1}, highlight{1, 1, 0.4f, 1},
        disabled{0.5f, 0.5f, 0.55f, 1}, shadow{0, 0, 0, 0.6f};
    hud.drawText(title_, 322, top + 2, shadow, Align::Center, 1.2f * scale);
    hud.drawText(title_, 320, top, title, Align::Center, 1.2f * scale);
    float y = top + 60 * scale;
    float lineHeight = 34 * scale;
    bool hasValues = std::any_of(items_.begin(), items_.end(), [](const MenuItem& i) { return static_cast<bool>(i.value); });
    // Long lists scroll so that the selection stays visible.
    int visible = std::max(1, static_cast<int>((420.0f - y) / lineHeight));
    int count = static_cast<int>(items_.size());
    int first = std::clamp(selected_ - visible / 2, 0, std::max(0, count - visible));
    int last = std::min(count, first + visible);
    if (first > 0) hud.drawText("...", 320, y - lineHeight * 0.6f, normal, Align::Center, 0.6f * scale);
    for (size_t i = static_cast<size_t>(first); i < static_cast<size_t>(last); ++i) {
        const MenuItem& item = items_[i];
        bool isSelected = static_cast<int>(i) == selected_;
        Color c = !item.enabled ? disabled : (isSelected ? highlight : normal);
        if (isSelected) hud.fillRect(70, y - 4, 500, lineHeight - 2, {0.2f, 0.3f, 0.6f, 0.55f});
        if (hasValues) {
            hud.drawText(item.label, 90, y, c, Align::Left, 0.8f * scale);
            if (item.value) hud.drawText(item.value(), 550, y, c, Align::Right, 0.8f * scale);
        } else {
            hud.drawText(item.label, 320, y, c, Align::Center, 0.9f * scale);
        }
        y += lineHeight;
    }
    if (last < count) hud.drawText("...", 320, y - lineHeight * 0.3f, normal, Align::Center, 0.6f * scale);
    if (!footer_.empty()) hud.drawText(footer_, 320, 445, {0.7f, 0.7f, 0.8f, 1}, Align::Center, 0.6f);
}

} // namespace rcsc
