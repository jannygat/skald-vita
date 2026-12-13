#pragma once

#include <string>
#include <vector>

namespace skald {

// Lo que el juego necesita del audio de la plataforma (en el PC, SDL2_mixer): reproducir archivos .ogg. Las rutas
// son completas; los volúmenes, de 0 a 1 (lineales, como el AudioSource.volume de Unity).
class AudioDevice {
public:
    virtual ~AudioDevice() = default;
    // Una pista de música en bucle (sustituye a la que sonaba). Devuelve false si no se ha podido cargar.
    virtual bool playMusic(const std::string& file, float volume) = 0;
    virtual void setMusicVolume(float volume) = 0;
    virtual void stopMusic() = 0;
    virtual bool musicPlaying() const = 0;
    // Un efecto que suena una vez, a la vez que los demás (AudioSource.PlayOneShot). False si no se ha podido cargar.
    virtual bool playSound(const std::string& file, float volume) = 0;
    // Cargar estos efectos de antemano (en segundo plano), para que la primera vez que suenan no den un tirón.
    virtual void preloadSounds(const std::vector<std::string>& files) { (void)files; }
};

}  // namespace skald
