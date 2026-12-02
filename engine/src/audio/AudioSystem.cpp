#include "afl/audio/AudioSystem.hpp"
#include "afl/core/Log.hpp"

#include <algorithm>
#include <cmath>

#include <SDL3/SDL.h>

namespace afl {

AudioSystem::AudioSystem() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        AFL_WARN("Audio indisponible : {}", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kSampleRate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &AudioSystem::onAudio, this);
    if (!stream_) {
        AFL_WARN("Aucune sortie audio : {}", SDL_GetError());
        return;
    }
    SDL_ResumeAudioStreamDevice(stream_);
    AFL_INFO("Audio prêt ({} Hz)", kSampleRate);
}

AudioSystem::~AudioSystem() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);  // arrête le rappel audio avant de libérer les sons
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

int AudioSystem::load(const std::filesystem::path& file) {
    SDL_AudioSpec source{};
    Uint8* data = nullptr;
    Uint32 length = 0;
    if (!SDL_LoadWAV(file.string().c_str(), &source, &data, &length)) {
        AFL_WARN("Son illisible ({}) : {}", file.string(), SDL_GetError());
        return -1;
    }
    const SDL_AudioSpec target{SDL_AUDIO_F32, 1, kSampleRate};
    Uint8* converted = nullptr;
    int convertedLength = 0;
    const bool ok = SDL_ConvertAudioSamples(&source, data, static_cast<int>(length), &target, &converted, &convertedLength);
    SDL_free(data);
    if (!ok) {
        AFL_WARN("Conversion du son impossible ({}) : {}", file.string(), SDL_GetError());
        return -1;
    }
    const auto* samples = reinterpret_cast<const float*>(converted);
    std::vector<float> sound(samples, samples + convertedLength / static_cast<int>(sizeof(float)));
    SDL_free(converted);
    std::lock_guard lock(mutex_);
    sounds_.push_back(std::move(sound));
    return static_cast<int>(sounds_.size()) - 1;
}

void AudioSystem::play(int sound, float gain, float pitch) {
    if (!stream_ || sound < 0) return;
    std::lock_guard lock(mutex_);
    if (static_cast<size_t>(sound) >= sounds_.size()) return;
    if (voices_.size() >= 32) voices_.erase(voices_.begin());  // limite de polyphonie : on coupe le plus ancien
    voices_.push_back({sound, 0.0, std::max(0.25, static_cast<double>(pitch)), gain});
}

void AudioSystem::onAudio(void* self, SDL_AudioStream* stream, int additional, int) {
    if (additional > 0) {
        static_cast<AudioSystem*>(self)->mix(stream, additional);
    }
}

void AudioSystem::mix(SDL_AudioStream* stream, int bytes) {
    const auto frames = static_cast<size_t>(bytes) / sizeof(float);
    buffer_.assign(frames, 0.0f);
    {
        std::lock_guard lock(mutex_);
        for (Voice& voice : voices_) {
            const auto& sound = sounds_[static_cast<size_t>(voice.sound)];
            for (size_t i = 0; i < frames; ++i) {
                const auto index = static_cast<size_t>(voice.position);
                if (index + 1 >= sound.size()) {
                    voice.position = static_cast<double>(sound.size());
                    break;
                }
                const auto frac = static_cast<float>(voice.position - static_cast<double>(index));
                buffer_[i] += voice.gain * (sound[index] + (sound[index + 1] - sound[index]) * frac);
                voice.position += voice.step;
            }
        }
        std::erase_if(voices_, [&](const Voice& v) {
            return v.position + 1.0 >= static_cast<double>(sounds_[static_cast<size_t>(v.sound)].size());
        });
    }
    for (float& s : buffer_) {
        s = std::tanh(s);  // écrêtage doux : plusieurs clics superposés ne saturent jamais
    }
    SDL_PutAudioStreamData(stream, buffer_.data(), static_cast<int>(frames * sizeof(float)));
}

} // namespace afl
