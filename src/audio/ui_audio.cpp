#include "audio/ui_audio.hpp"

namespace rcsc {

UiAudio::UiAudio(AudioSystem& audio, GameData& data) : audio_(audio) {
    sounds_ = loadSoundLibrary(data, "menu_sfx.wad");
    menuMusic_ = loadMusic(data, "mus_menu.wad");
}

void UiAudio::play(const char* name, float volume) {
    auto it = sounds_.find(name);
    if (it != sounds_.end()) audio_.play(it->second, volume);
}

void UiAudio::startMusic() {
    if (!music_.isActive()) music_.start(audio_, menuMusic_);
}

} // namespace rcsc
