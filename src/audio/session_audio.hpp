#pragma once
// Sounds of a running level: engine/rotor loop following the rpm, effect
// sounds for events, background music.
#include <map>
#include <string>
#include <vector>

#include "audio/audio_system.hpp"
#include "core/math.hpp"
#include "game/level_catalog.hpp"

namespace rcsc {

class GameData;
struct HeliState;

class SessionAudio {
public:
    enum class Event { Target, Hit, Shot, Crash, Success, Fail, Land };

    SessionAudio(AudioSystem& audio, GameData& data, const LevelInfo& level);
    ~SessionAudio();

    void update(const HeliState& heli, const Vec3& listener);
    void playEvent(Event event);
    void onRestart();
    void setPaused(bool paused);
    void stopAll();

private:
    AudioSystem& audio_;
    std::vector<SoundHandle> bank_;     ///< decoded sounds of the level's sound bank
    std::vector<SoundHandle> menuBank_;
    SoundHandle engineLoop_;
    int engineVoice_ = -1;
    int musicVoice_ = -1;
    SoundHandle music_;
    bool paused_ = false;
    bool wasOnGround_ = true;
};

} // namespace rcsc
