#pragma once

#include <filesystem>
#include <mutex>
#include <vector>

struct SDL_AudioStream;

namespace afl {

// Sons courts (interface, effets) mixés en temps réel : plusieurs sons peuvent se superposer.
// Si aucune sortie audio n'est disponible, le jeu continue en silence.
class AudioSystem {
public:
    static constexpr int kSampleRate = 48000;

    AudioSystem();
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    // Charge un .wav (converti en flottant mono 48 kHz) ; renvoie son identifiant, -1 en cas d'échec.
    int load(const std::filesystem::path& file);
    // pitch : 1 = hauteur d'origine (légères variations = sons moins répétitifs).
    void play(int sound, float gain = 1.0f, float pitch = 1.0f);
    bool available() const { return stream_ != nullptr; }

private:
    struct Voice {
        int sound = 0;
        double position = 0.0;
        double step = 1.0;
        float gain = 1.0f;
    };
    static void onAudio(void* self, SDL_AudioStream* stream, int additional, int total);
    void mix(SDL_AudioStream* stream, int bytes);

    SDL_AudioStream* stream_ = nullptr;
    std::mutex mutex_;
    std::vector<std::vector<float>> sounds_;
    std::vector<Voice> voices_;
    std::vector<float> buffer_;
};

} // namespace afl
