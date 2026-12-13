#include "game/Audio.h"

#include "core/Files.h"

#include <algorithm>
#include <cctype>

#include "core/Log.h"

namespace skald {

AudioControl::AudioControl(AudioDevice* device, std::string dataRoot) : device_(device), root_(std::move(dataRoot)) {
    while (!root_.empty() && (root_.back() == '/' || root_.back() == '\\')) root_.pop_back();
}

std::string AudioControl::file(const char* folder, const std::string& name) const {
    // SkaldFileIO.Load<AudioClip>("Sounds/<carpeta>/" + nombre): Resources.Load no distingue mayúsculas.
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return root_ + "/sounds/" + folder + "/" + lower + ".ogg";
}

void AudioControl::preloadCommonSounds() {
    if (!device_) return;
    static const char* const kPrefixes[] = {"move", "bump", "click", "quill", "dice", "inventory", "money", "hit",
                                            "weapon", "item", "doorwood", "chestopen", "stairs", "fire"};
    const std::string dir = root_ + "/sounds/soundfx";
    std::vector<std::string> list;
    for (const std::string& name : files::list(dir, ".ogg")) {
        for (const char* prefix : kPrefixes) {
            if (name.rfind(prefix, 0) == 0) {
                list.push_back(dir + "/" + name);
                break;
            }
        }
    }
    device_->preloadSounds(list);
}

void AudioControl::update() {
    // MusicPlayer.fadeOut: baja getVolume()/60 por tick y, al llegar a 0 (o si ya no suena), se para.
    if (!fade_) return;
    if (device_ && device_->musicPlaying() && sourceVolume_ > 0.0f) {
        sourceVolume_ = std::max(0.0f, sourceVolume_ - musicVolume() / 60.0f);
        device_->setMusicVolume(sourceVolume_);
        return;
    }
    if (device_) device_->stopMusic();
    currentPath_.clear();
    fade_ = false;
}

void AudioControl::playMusic(const std::string& name) {
    if (name.empty() || name == currentPath_) return;
    currentPath_ = name;
    fade_ = false;
    if (!device_) return;
    sourceVolume_ = musicVolume();
    if (device_->playMusic(file("music", name), sourceVolume_)) logInfo("Musica: %s", name.c_str());
    else if (missing_.insert("music/" + name).second) logError("No se encuentra la musica %s", name.c_str());
}

void AudioControl::stopMusic() {
    fade_ = true;
    currentPath_.clear();
}

void AudioControl::playSound(const std::string& name) {
    if (name.empty() || !device_) return;
    if (!device_->playSound(file("soundfx", name), soundVolume()) && missing_.insert(name).second) {
        logError("Could not find audio clip: %s", name.c_str());  // (o no queda canal libre)
    }
}

void AudioControl::playRandomSound(const std::vector<std::string>& names) {
    if (names.empty()) return;
    playSound(names[static_cast<size_t>(random_.range(0, static_cast<int>(names.size())))]);
}

void AudioControl::playAlternating(const char* first, const char* second) {
    playSound(stepAlternator_ ? first : second);
    stepAlternator_ = !stepAlternator_;
}

void AudioControl::setMusicVolume(float value) {
    musicCurrent_ = std::clamp(value, 0.0f, 1.0f);
    sourceVolume_ = musicVolume();
    if (device_) device_->setMusicVolume(sourceVolume_);
}

void AudioControl::setSoundVolume(float value) { soundCurrent_ = std::clamp(value, 0.0f, 1.0f); }

namespace audio {
namespace {
AudioControl* g_control = nullptr;
}
void setControl(AudioControl* control) { g_control = control; }
AudioControl* control() { return g_control; }
void update() {
    if (g_control) g_control->update();
}
void playMusic(const std::string& name) {
    if (g_control) g_control->playMusic(name);
}
void stopMusic() {
    if (g_control) g_control->stopMusic();
}
void playSound(const std::string& name) {
    if (g_control) g_control->playSound(name);
}
void playRandomSound(const std::vector<std::string>& names) {
    if (g_control) g_control->playRandomSound(names);
}
}  // namespace audio

}  // namespace skald
