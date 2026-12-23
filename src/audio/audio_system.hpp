#pragma once
// Software mixer on top of SDL audio. Sounds are mono 16 bit PCM buffers
// (decoded from the original PSX ADPCM banks); voices can loop and change
// volume / pitch while playing (engine sound follows the rotor rpm).
#include <SDL.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace rcsc {

struct SoundBuffer {
    std::vector<std::int16_t> samples;
    int sampleRate = 22050;
    int loopStart = -1; ///< sample index where looping restarts (-1 = whole sound)
};

using SoundHandle = std::shared_ptr<const SoundBuffer>;

class AudioSystem {
public:
    static constexpr int kOutputRate = 44100;
    static constexpr int kMaxVoices = 32;

    AudioSystem();
    ~AudioSystem();
    bool isAvailable() const { return device_ != 0; }

    /// Starts a sound; returns a voice id (or -1). `pan` -1 = left .. 1 = right.
    int play(const SoundHandle& sound, float volume = 1.0f, float pitch = 1.0f, bool loop = false, float pan = 0.0f,
             bool isMusic = false);
    void setVoice(int voice, float volume, float pitch, float pan = 0.0f);
    void stop(int voice);
    void stopAll();
    bool isPlaying(int voice) const;

    void setMasterVolumes(float music, float effects);
    void pauseEffects(bool paused);

private:
    struct Voice {
        SoundHandle sound;
        double position = 0;
        float volume = 1, pitch = 1, pan = 0;
        bool loop = false;
        bool active = false;
        bool music = false;
        unsigned generation = 0;
    };
    static void callback(void* user, Uint8* stream, int length);
    void mix(float* out, int frames);

    SDL_AudioDeviceID device_ = 0;
    mutable std::mutex mutex_;
    Voice voices_[kMaxVoices];
    float musicVolume_ = 0.7f, effectsVolume_ = 0.9f;
    bool effectsPaused_ = false;
};

} // namespace rcsc
