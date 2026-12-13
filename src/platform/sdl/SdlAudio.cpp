#include "platform/sdl/SdlAudio.h"

#include <cmath>

#include <SDL.h>
#include <SDL_mixer.h>

#include "core/Log.h"

namespace skald {

namespace {
int mixVolume(float volume) {
    const int v = static_cast<int>(std::lround(volume * MIX_MAX_VOLUME));
    return v < 0 ? 0 : (v > MIX_MAX_VOLUME ? MIX_MAX_VOLUME : v);
}
}  // namespace

SdlAudio::~SdlAudio() {
    if (preloader_) {
        stopPreload_ = true;
        SDL_WaitThread(preloader_, nullptr);
        preloader_ = nullptr;
    }
    if (!open_ || !SDL_WasInit(SDL_INIT_AUDIO)) {  // (si SDL ya se cerró, se llevó el audio con él)
        if (mutex_) SDL_DestroyMutex(mutex_);
        return;
    }
    Mix_HaltChannel(-1);
    Mix_HaltMusic();
    if (music_) Mix_FreeMusic(music_);
    for (auto& [file, chunk] : chunks_) {
        if (chunk) Mix_FreeChunk(chunk);
    }
    Mix_CloseAudio();
    Mix_Quit();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    if (mutex_) SDL_DestroyMutex(mutex_);
}

bool SdlAudio::init() {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        logError("Audio: SDL_InitSubSystem: %s", SDL_GetError());
        return false;
    }
    if ((Mix_Init(MIX_INIT_OGG) & MIX_INIT_OGG) == 0) logError("Audio: sin soporte de OGG (%s)", Mix_GetError());
    if (Mix_OpenAudio(48000, AUDIO_S16SYS, 2, 1024) != 0) {
        logError("Audio: Mix_OpenAudio: %s", Mix_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    Mix_AllocateChannels(16);
    mutex_ = SDL_CreateMutex();
    open_ = true;
    logInfo("Audio: SDL2_mixer listo");
    return true;
}

bool SdlAudio::playMusic(const std::string& file, float volume) {
    if (!open_) return false;
    // AudioSource.clip = …; Play(): si no se puede cargar, la pista anterior sigue sonando.
    Mix_Music* next = Mix_LoadMUS(file.c_str());
    if (!next) return false;
    Mix_HaltMusic();
    if (music_) Mix_FreeMusic(music_);
    music_ = next;
    Mix_VolumeMusic(mixVolume(volume));
    Mix_PlayMusic(music_, -1);  // MusicAudio1 tiene "Loop" en la escena del original
    return true;
}

void SdlAudio::setMusicVolume(float volume) {
    if (open_) Mix_VolumeMusic(mixVolume(volume));
}

void SdlAudio::stopMusic() {
    if (open_) Mix_HaltMusic();
}

bool SdlAudio::musicPlaying() const { return open_ && Mix_PlayingMusic() != 0; }

Mix_Chunk* SdlAudio::chunk(const std::string& file) {
    SDL_LockMutex(mutex_);
    auto it = chunks_.find(file);
    if (it == chunks_.end()) it = chunks_.emplace(file, Mix_LoadWAV(file.c_str())).first;  // (nulo si no existe)
    Mix_Chunk* result = it->second;
    SDL_UnlockMutex(mutex_);
    return result;
}

bool SdlAudio::playSound(const std::string& file, float volume) {
    if (!open_) return false;
    Mix_Chunk* c = chunk(file);
    if (!c) return false;
    Mix_VolumeChunk(c, mixVolume(volume));
    return Mix_PlayChannel(-1, c, 0) >= 0;
}

void SdlAudio::preloadSounds(const std::vector<std::string>& files) {
    if (!open_ || preloader_ || files.empty()) return;
    preloadList_ = files;
    // (pila holgada: libvorbis decodifica con alloca y la pila por defecto de los hilos de la Vita es pequeña)
    preloader_ = SDL_CreateThreadWithStackSize(&SdlAudio::preloadThread, "skald_sfx", 256 * 1024, this);
    if (!preloader_) logError("Audio: no se pudo crear el hilo de precarga: %s", SDL_GetError());
}

int SdlAudio::preloadThread(void* self) {
    SdlAudio& audio = *static_cast<SdlAudio*>(self);
    const Uint32 start = SDL_GetTicks();
    int loaded = 0;
    for (const std::string& file : audio.preloadList_) {
        if (audio.stopPreload_) break;
        SDL_LockMutex(audio.mutex_);
        const bool known = audio.chunks_.count(file) != 0;
        SDL_UnlockMutex(audio.mutex_);
        if (known) continue;
        Mix_Chunk* c = Mix_LoadWAV(file.c_str());  // (se decodifica fuera del candado)
        SDL_LockMutex(audio.mutex_);
        if (!audio.chunks_.emplace(file, c).second && c) Mix_FreeChunk(c);  // otro lo cargó entretanto
        SDL_UnlockMutex(audio.mutex_);
        ++loaded;
    }
    logInfo("Audio: %d efectos precargados en %u ms", loaded, static_cast<unsigned>(SDL_GetTicks() - start));
    return 0;
}

}  // namespace skald
