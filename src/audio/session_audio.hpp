#pragma once
// Sounds of a running level: engine loops following the rpm, effect sounds
// for events and the background music.
#include <map>
#include <string>
#include <vector>

#include "audio/audio_system.hpp"
#include "core/math.hpp"
#include "game/level_catalog.hpp"

namespace rcsc {

class GameData;
struct HeliState;

/// Decoded sounds of a bank, by name (names are at most 6 characters).
using SoundLibrary = std::map<std::string, SoundHandle>;
SoundLibrary loadSoundLibrary(GameData& data, const std::string& wadName);

struct MusicHandle {
    std::vector<SoundHandle> segments; ///< intro segments, last one loops
};
MusicHandle loadMusic(GameData& data, const std::string& wadName);

/// Plays a music track: intro segments once, then the last segment looped.
class MusicPlayer {
public:
    void start(AudioSystem& audio, const MusicHandle& music);
    void update(AudioSystem& audio);
    void stop(AudioSystem& audio);
    bool isActive() const { return voice_ >= 0; }

private:
    MusicHandle music_;
    size_t segment_ = 0;
    int voice_ = -1;
};

class SessionAudio {
public:
    enum class Event { Target, Hit, Shot, Crash, Success, Fail, Land };

    SessionAudio(AudioSystem& audio, GameData& data, const LevelInfo& level);
    ~SessionAudio();

    void update(const HeliState& heli, const Vec3& listener);
    void playEvent(Event event);
    void play(const char* name, float volume = 1.0f, float pitch = 1.0f);
    void onRestart();
    void setPaused(bool paused);
    void stopAll();

private:
    AudioSystem& audio_;
    SoundLibrary sounds_;
    MusicHandle music_;
    MusicPlayer musicPlayer_;
    bool musicStarted_ = false;
    SoundHandle engineLoop_, engineHigh_;
    int engineVoice_ = -1, engineHighVoice_ = -1;
    bool paused_ = false;
};

} // namespace rcsc
