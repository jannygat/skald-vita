#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL_mixer.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>

#include "core/AudioDevice.h"

namespace skald {

// AudioDevice con SDL2_mixer: la música se lee del archivo mientras suena; los efectos se cargan la primera vez y
// se guardan. 48 kHz estéreo (la frecuencia nativa de la Vita); 16 canales para efectos.
class SdlAudio : public AudioDevice {
public:
    ~SdlAudio() override;
    bool init();  // false si no hay audio (el juego sigue, en silencio)

    bool playMusic(const std::string& file, float volume) override;
    void setMusicVolume(float volume) override;
    void stopMusic() override;
    bool musicPlaying() const override;
    bool playSound(const std::string& file, float volume) override;
    // Un hilo decodifica los efectos de la lista mientras el juego sigue (en la Vita, durante las diapositivas).
    void preloadSounds(const std::vector<std::string>& files) override;

private:
    static int preloadThread(void* self);
    Mix_Chunk* chunk(const std::string& file);  // el guardado o, si no, se carga ahora

    bool open_ = false;
    Mix_Music* music_ = nullptr;
    std::unordered_map<std::string, Mix_Chunk*> chunks_;  // (protegido por mutex_: también lo llena el hilo)
    SDL_mutex* mutex_ = nullptr;
    SDL_Thread* preloader_ = nullptr;
    std::vector<std::string> preloadList_;
    std::atomic<bool> stopPreload_{false};
};

}  // namespace skald
