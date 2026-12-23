#include "audio/session_audio.hpp"

#include <algorithm>
#include <cmath>

#include "assets/game_data.hpp"
#include "assets/psx_audio.hpp"
#include "core/log.hpp"
#include "physics/heli_physics.hpp"

namespace rcsc {
namespace {

SoundHandle toHandle(const DecodedAdpcm& audio, int sampleRate) {
    auto buffer = std::make_shared<SoundBuffer>();
    buffer->samples = audio.samples;
    buffer->sampleRate = sampleRate;
    buffer->loopStart = audio.loops ? std::max(audio.loopStart, 0) : -1;
    return buffer;
}

} // namespace

SoundLibrary loadSoundLibrary(GameData& data, const std::string& wadName) {
    SoundLibrary library;
    if (wadName.empty() || !data.hasFile(wadName)) return library;
    try {
        for (const auto* rec : data.wad(wadName).recordsOfType(WadRecordType::SoundBank))
            for (const auto& s : decodeSoundBank(*rec))
                if (!s.audio.samples.empty()) library.emplace(s.name, toHandle(s.audio, s.sampleRate));
    } catch (const std::exception& e) {
        log::warn("sound bank {}: {}", wadName, e.what());
    }
    return library;
}

MusicHandle loadMusic(GameData& data, const std::string& wadName) {
    if (wadName.empty() || !data.hasFile(wadName)) return {};
    try {
        auto records = data.wad(wadName).recordsOfType(WadRecordType::Music);
        if (records.empty()) return {};
        MusicTrack track = decodeMusic(*records.front());
        MusicHandle music;
        for (const auto& segment : track.segments) music.segments.push_back(toHandle(segment, track.sampleRate));
        // The last segment is the loop; earlier ones play once.
        if (!music.segments.empty()) {
            auto loop = std::make_shared<SoundBuffer>(*music.segments.back());
            loop->loopStart = std::max(loop->loopStart, 0);
            music.segments.back() = loop;
        }
        return music;
    } catch (const std::exception& e) {
        log::warn("music {}: {}", wadName, e.what());
        return {};
    }
}

void MusicPlayer::start(AudioSystem& audio, const MusicHandle& music) {
    stop(audio);
    music_ = music;
    segment_ = 0;
    if (!music_.segments.empty()) voice_ = audio.play(music_.segments[0], 1.0f, 1.0f, music_.segments.size() == 1, 0, true);
}

void MusicPlayer::update(AudioSystem& audio) {
    if (music_.segments.empty() || voice_ < 0 || audio.isPlaying(voice_)) return;
    // intro finished: continue with the next segment, the last one loops
    if (segment_ + 1 < music_.segments.size()) ++segment_;
    bool last = segment_ + 1 == music_.segments.size();
    voice_ = audio.play(music_.segments[segment_], 1.0f, 1.0f, last, 0, true);
}

void MusicPlayer::stop(AudioSystem& audio) {
    if (voice_ >= 0) audio.stop(voice_);
    voice_ = -1;
}

SessionAudio::SessionAudio(AudioSystem& audio, GameData& data, const LevelInfo& level) : audio_(audio) {
    sounds_ = loadSoundLibrary(data, level.soundWad);
    music_ = loadMusic(data, level.musicWad);
    if (auto it = sounds_.find("FLITE4"); it != sounds_.end()) engineLoop_ = it->second;
    if (auto it = sounds_.find("FLITE5"); it != sounds_.end()) engineHigh_ = it->second;
    log::debug("level sounds: {} effects, music segments {}", sounds_.size(), music_.segments.size());
}

SessionAudio::~SessionAudio() { stopAll(); }

void SessionAudio::play(const char* name, float volume, float pitch) {
    auto it = sounds_.find(name);
    if (it != sounds_.end()) audio_.play(it->second, volume, pitch);
}

void SessionAudio::update(const HeliState& heli, const Vec3& listener) {
    musicPlayer_.update(audio_);
    if (paused_) return;
    // Engine: two looping layers, pitch follows the engine rpm.
    float distance = length(heli.position - listener);
    float volume = std::clamp(1.3f - distance / 3500.0f, 0.2f, 1.0f);
    float rpm = std::clamp(heli.engineRpm / 32736.0f, 0.0f, 1.0f);
    float pitch = 0.55f + 0.75f * rpm;
    float highMix = std::clamp((rpm - 0.45f) / 0.4f, 0.0f, 1.0f);
    if (engineLoop_) {
        if (engineVoice_ < 0 || !audio_.isPlaying(engineVoice_)) engineVoice_ = audio_.play(engineLoop_, 0, pitch, true);
        audio_.setVoice(engineVoice_, volume * (1.0f - 0.6f * highMix) * 0.8f, pitch);
    }
    if (engineHigh_) {
        if (engineHighVoice_ < 0 || !audio_.isPlaying(engineHighVoice_)) engineHighVoice_ = audio_.play(engineHigh_, 0, pitch, true);
        audio_.setVoice(engineHighVoice_, volume * highMix * 0.8f, pitch);
    }
    // Touch down sounds by impact speed (thresholds of the original: 10/15/24 units per frame).
    if (heli.touchedDown) {
        if (heli.impactSpeed > 24) play("LANDCH");
        else if (heli.impactSpeed > 15) play("LANDCM");
        else if (heli.impactSpeed > 10) play("LANDCS");
    }
}

void SessionAudio::playEvent(Event event) {
    switch (event) {
    case Event::Target: play("RING"); break;
    case Event::Hit: play(sounds_.contains("BALLOO") ? "BALLOO" : "RING3"); break;
    case Event::Shot: play("SHOT1", 0.8f); break;
    case Event::Crash: play(sounds_.contains("CRASHC") ? "CRASHC" : "CRASHD"); break;
    case Event::Success: play("BONUS"); break;
    case Event::Fail: play(sounds_.contains("TIMEOU") ? "TIMEOU" : "WRONG"); break;
    case Event::Land: play("LANDCS"); break;
    }
}

void SessionAudio::onRestart() {
    if (!music_.segments.empty() && !musicStarted_) {
        musicPlayer_.start(audio_, music_);
        musicStarted_ = true;
    }
}

void SessionAudio::setPaused(bool paused) {
    paused_ = paused;
    audio_.pauseEffects(paused);
    if (paused) {
        if (engineVoice_ >= 0) audio_.setVoice(engineVoice_, 0, 1);
        if (engineHighVoice_ >= 0) audio_.setVoice(engineHighVoice_, 0, 1);
    }
}

void SessionAudio::stopAll() {
    for (int* v : {&engineVoice_, &engineHighVoice_})
        if (*v >= 0) audio_.stop(*v), *v = -1;
    musicPlayer_.stop(audio_);
    audio_.pauseEffects(false);
}

} // namespace rcsc
