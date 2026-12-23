#include "audio/session_audio.hpp"

#include <algorithm>
#include <cmath>

#include "assets/game_data.hpp"
#include "physics/heli_physics.hpp"

namespace rcsc {

SessionAudio::SessionAudio(AudioSystem& audio, GameData& /*data*/, const LevelInfo& /*level*/) : audio_(audio) {}

SessionAudio::~SessionAudio() { stopAll(); }

void SessionAudio::update(const HeliState& heli, const Vec3& listener) {
    if (paused_ || !engineLoop_) return;
    float distance = length(heli.position - listener);
    float volume = std::clamp(1.2f - distance / 4000.0f, 0.15f, 1.0f);
    float pitch = 0.5f + heli.engineRpm / 32736.0f;
    if (engineVoice_ < 0 || !audio_.isPlaying(engineVoice_)) engineVoice_ = audio_.play(engineLoop_, volume, pitch, true);
    else audio_.setVoice(engineVoice_, volume, pitch);
    wasOnGround_ = heli.onGround;
}

void SessionAudio::playEvent(Event /*event*/) {}

void SessionAudio::onRestart() {}

void SessionAudio::setPaused(bool paused) {
    paused_ = paused;
    audio_.pauseEffects(paused);
}

void SessionAudio::stopAll() {
    if (engineVoice_ >= 0) audio_.stop(engineVoice_);
    if (musicVoice_ >= 0) audio_.stop(musicVoice_);
    engineVoice_ = musicVoice_ = -1;
}

} // namespace rcsc
