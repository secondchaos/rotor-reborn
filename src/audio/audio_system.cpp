#include "audio/audio_system.hpp"

#include <algorithm>
#include <cmath>

#include "core/log.hpp"

namespace rcsc {

AudioSystem::AudioSystem() {
    SDL_AudioSpec want{}, have{};
    want.freq = kOutputRate;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = &AudioSystem::callback;
    want.userdata = this;
    device_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!device_) {
        log::warn("audio disabled: {}", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(device_, 0);
}

AudioSystem::~AudioSystem() {
    if (device_) SDL_CloseAudioDevice(device_);
}

int AudioSystem::play(const SoundHandle& sound, float volume, float pitch, bool loop, float pan, bool isMusic) {
    if (!device_ || !sound || sound->samples.empty()) return -1;
    std::lock_guard lock(mutex_);
    for (int i = 0; i < kMaxVoices; ++i) {
        Voice& v = voices_[i];
        if (v.active) continue;
        unsigned generation = v.generation + 1;
        v = Voice{sound, 0.0, volume, pitch, pan, loop, true, isMusic, generation};
        return i;
    }
    return -1;
}

void AudioSystem::setVoice(int voice, float volume, float pitch, float pan) {
    if (voice < 0 || voice >= kMaxVoices) return;
    std::lock_guard lock(mutex_);
    voices_[voice].volume = volume;
    voices_[voice].pitch = pitch;
    voices_[voice].pan = pan;
}

void AudioSystem::stop(int voice) {
    if (voice < 0 || voice >= kMaxVoices) return;
    std::lock_guard lock(mutex_);
    voices_[voice].active = false;
    voices_[voice].sound.reset();
}

void AudioSystem::stopAll() {
    std::lock_guard lock(mutex_);
    for (auto& v : voices_) {
        v.active = false;
        v.sound.reset();
    }
}

bool AudioSystem::isPlaying(int voice) const {
    if (voice < 0 || voice >= kMaxVoices) return false;
    std::lock_guard lock(mutex_);
    return voices_[voice].active;
}

void AudioSystem::setMasterVolumes(float music, float effects) {
    std::lock_guard lock(mutex_);
    musicVolume_ = music;
    effectsVolume_ = effects;
}

void AudioSystem::pauseEffects(bool paused) {
    std::lock_guard lock(mutex_);
    effectsPaused_ = paused;
}

void AudioSystem::callback(void* user, Uint8* stream, int length) {
    auto* self = static_cast<AudioSystem*>(user);
    int frames = length / static_cast<int>(2 * sizeof(float));
    self->mix(reinterpret_cast<float*>(stream), frames);
}

void AudioSystem::mix(float* out, int frames) {
    std::fill(out, out + frames * 2, 0.0f);
    std::lock_guard lock(mutex_);
    for (auto& v : voices_) {
        if (!v.active || !v.sound) continue;
        if (effectsPaused_ && !v.music) continue;
        const SoundBuffer& s = *v.sound;
        const double step = v.pitch * static_cast<double>(s.sampleRate) / kOutputRate;
        const float gain = v.volume * (v.music ? musicVolume_ : effectsVolume_);
        const float left = gain * std::min(1.0f, 1.0f - v.pan), right = gain * std::min(1.0f, 1.0f + v.pan);
        const auto count = static_cast<double>(s.samples.size());
        const double loopStart = s.loopStart >= 0 ? s.loopStart : 0.0;
        for (int i = 0; i < frames; ++i) {
            if (v.position >= count) {
                if (!v.loop || count - loopStart < 1) {
                    v.active = false;
                    v.sound.reset();
                    break;
                }
                v.position = loopStart + std::fmod(v.position - count, count - loopStart);
            }
            // linear interpolation between neighbouring samples
            auto index = static_cast<size_t>(v.position);
            double frac = v.position - static_cast<double>(index);
            float a = s.samples[index] / 32768.0f;
            float b = index + 1 < s.samples.size() ? s.samples[index + 1] / 32768.0f : a;
            float sample = a + static_cast<float>(frac) * (b - a);
            out[2 * i] += sample * left;
            out[2 * i + 1] += sample * right;
            v.position += step;
        }
    }
    for (int i = 0; i < frames * 2; ++i) out[i] = std::clamp(out[i], -1.0f, 1.0f);
}

} // namespace rcsc
