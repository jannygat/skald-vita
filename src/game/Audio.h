#pragma once

#include <string>
#include <unordered_set>
#include <vector>

#include "core/AudioDevice.h"
#include "core/Random.h"

namespace skald {

// AudioControl: la música (una pista en bucle, base 0,4; al pararla se funde en 60 ticks) y los efectos (base 0,2;
// varios a la vez). En el original es estático: dura toda la ejecución, así que lo crea la plataforma y sobrevive a
// "Restart Game" y a las cargas (la misma pista no vuelve a empezar). Sin dispositivo, no suena nada.
class AudioControl {
public:
    AudioControl(AudioDevice* device, std::string dataRoot);

    void update();  // MusicPlayer.update: el fundido (una vez por tick)
    // (Del port) Pide al dispositivo que cargue ya los efectos que más suenan: pasos, choques, clics, golpes…
    void preloadCommonSounds();

    // MusicPlayer.playSound: la pista (sin efecto si es "" o la que ya suena).
    void playMusic(const std::string& name);
    void stopMusic();  // fundido y silencio
    // SoundFXPlayer.playSound / playRandomSound (sin efecto con "").
    void playSound(const std::string& name);
    void playRandomSound(const std::vector<std::string>& names);
    // MoveSoundPlayer: pasos alternos (1, 2, 1…) según el suelo.
    void playMoveSound() { playAlternating("MoveNormal1", "MoveNormal2"); }
    void playMoveSoundWater() { playAlternating("MoveWater1", "MoveWater2"); }
    void playMoveSoundVegetation() { playAlternating("MoveVegetation1", "MoveVegetation2"); }
    void playMoveSoundStealth() { playAlternating("MoveStealth1", "MoveStealth2"); }

    // VolumeControl (ajustes "Music Volume" / "Sound FX Volume": 0-1, por defecto 1).
    void setMusicVolume(float value);
    void setSoundVolume(float value);
    float baseMusicVolume() const { return musicCurrent_; }
    float baseSoundVolume() const { return soundCurrent_; }

private:
    float musicVolume() const { return 0.4f * musicCurrent_; }
    float soundVolume() const { return 0.2f * soundCurrent_; }
    void playAlternating(const char* first, const char* second);
    std::string file(const char* folder, const std::string& name) const;

    AudioDevice* device_;
    std::string root_;
    float musicCurrent_ = 1.0f, soundCurrent_ = 1.0f;
    // MusicPlayer
    std::string currentPath_;
    bool fade_ = false;
    float sourceVolume_ = 0.0f;  // AudioSource.volume de la música (baja durante el fundido)
    bool stepAlternator_ = true;
    Random random_{0xA0D10u};  // (su propio azar: elegir un sonido no cambia las tiradas ni los efectos visuales)
    std::unordered_set<std::string> missing_;  // los que no existen, para avisar una sola vez
};

// Acceso global, como el AudioControl estático del original. Sin AudioControl puesto (pruebas, sin audio) estas
// funciones no hacen nada.
namespace audio {
void setControl(AudioControl* control);
AudioControl* control();
void update();
void playMusic(const std::string& name);
void stopMusic();
void playSound(const std::string& name);
void playRandomSound(const std::vector<std::string>& names);
// Atajos de AudioControl con sus sonidos fijos.
inline void playBumpSound() { playRandomSound({"Bump1", "Bump2"}); }
inline void playQuillSound() { playRandomSound({"Quill1", "Quill2", "Quill3"}); }
inline void playButtonClick() { playSound("Click3"); }
inline void playCoinSound() { playSound("Money1"); }
inline void playCoinsOutSound() { playSound("Money2"); }
inline void playPaperSound() { playSound("ItemPaper1"); }
inline void playDefaultInventorySound() { playSound("Inventory1"); }
inline void playStartOfCombatSound() { playSound("Fanfare4"); }
inline void playUnlockSound() { playSound("LockUnlock1"); }
inline void playLockpickSound() { playSound("Lockpick1"); }
}  // namespace audio

}  // namespace skald
