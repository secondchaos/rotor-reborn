#pragma once
// Menu sounds and the menu music (menu_sfx.wad, mus_menu.wad).
#include "audio/session_audio.hpp"

namespace rcsc {

class UiAudio {
public:
    UiAudio(AudioSystem& audio, GameData& data);

    void move() { play("CLICK", 0.7f); }
    void confirm() { play("NOB24"); }
    void back() { play("NOB21"); }
    void error() { play("WRONG"); }
    /// Starts the menu music unless it is already playing.
    void startMusic();
    void stopMusic() { music_.stop(audio_); }
    void update() { music_.update(audio_); }

private:
    void play(const char* name, float volume = 1.0f);

    AudioSystem& audio_;
    SoundLibrary sounds_;
    MusicHandle menuMusic_;
    MusicPlayer music_;
};

} // namespace rcsc
