#include "Audio.h"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>

namespace {
    constexpr std::size_t kSoundCount = static_cast<std::size_t>(SoundId::Count);

    struct SoundConfig {
        const char* path;
        bool looping;
        bool isMusic;
    };

    constexpr std::array<SoundConfig, kSoundCount> kSoundConfigs = { {
        { "assets/audio/office_ambience.mp3",   true,  true  },
        { "assets/audio/fire_alarm.mp3",        true,  false },
        { "assets/audio/sprinklers.mp3",        true,  false },
        { "assets/audio/paperwork_task.wav",    false, false },
        { "assets/audio/clipboard_move.wav",    false, false },
        { "assets/audio/happiness_penalty.wav", false, false },
        { "assets/audio/game_over.wav",          false, false },
        { "assets/audio/screen_click.wav",       false, false },
        { "assets/audio/paper_mark.wav",         false, false },
        { "assets/audio/clipboard_pickup.wav",  false, false },
        { "assets/audio/clipboard_putdown.wav", false, false },
        { "assets/audio/office_button.wav",      false, false },
        { "assets/audio/customer_arrive.wav",   false, false },
        { "assets/audio/customer_serve.wav",    false, false }
    } };

    void setLoopPlaying(ma_sound& sound, bool loaded, bool shouldPlay, float volume) {
        if (!loaded) return;

        ma_sound_set_volume(&sound, volume);
        ma_bool32 isPlaying = ma_sound_is_playing(&sound);

        if (shouldPlay && !isPlaying) {
            ma_sound_start(&sound);
        }
        else if (!shouldPlay && isPlaying) {
            ma_sound_stop(&sound);
        }
    }
}

struct AudioEngine {
    ma_engine engine{};
    std::array<ma_sound, kSoundCount> loopSounds{};
    std::array<bool, kSoundCount> loopLoaded{};
    bool wasPaused = false;
};

bool initializeAudio(AudioState& audio) {
    if (audio.initialized) return true;

    audio.engine = new AudioEngine();
    if (ma_engine_init(nullptr, &audio.engine->engine) != MA_SUCCESS) {
        std::cerr << "[AUDIO] Failed to initialize miniaudio engine.\n";
        delete audio.engine;
        audio.engine = nullptr;
        return false;
    }

    ma_engine_set_volume(&audio.engine->engine, audio.masterVolume);

    for (std::size_t i = 0; i < kSoundCount; ++i) {
        if (!kSoundConfigs[i].looping) continue;

        const char* path = kSoundConfigs[i].path;
        if (!std::filesystem::exists(path)) {
            std::cout << "[AUDIO] Optional loop file not found yet (skipping): " << path << "\n";
            continue;
        }

        ma_result res = ma_sound_init_from_file(
            &audio.engine->engine,
            path,
            MA_SOUND_FLAG_DECODE,
            nullptr,
            nullptr,
            &audio.engine->loopSounds[i]
        );

        if (res == MA_SUCCESS) {
            ma_sound_set_looping(&audio.engine->loopSounds[i], MA_TRUE);
            audio.engine->loopLoaded[i] = true;
            std::cout << "[AUDIO] Loaded: " << path << "\n";
        }
        else {
            std::cerr << "[AUDIO] Could not load loop sound: " << path << "\n";
        }
    }

    audio.initialized = true;
    std::cout << "[AUDIO] Audio engine initialized.\n";
    std::cout << "[AUDIO] Running from: " << std::filesystem::current_path() << "\n";
    return true;
}

void shutdownAudio(AudioState& audio) {
    if (!audio.initialized || !audio.engine) return;

    for (std::size_t i = 0; i < kSoundCount; ++i) {
        if (audio.engine->loopLoaded[i]) {
            ma_sound_uninit(&audio.engine->loopSounds[i]);
            audio.engine->loopLoaded[i] = false;
        }
    }

    ma_engine_uninit(&audio.engine->engine);
    delete audio.engine;
    audio.engine = nullptr;
    audio.initialized = false;
}

void playSound(AudioState& audio, SoundId id) {
    if (!audio.initialized || !audio.engine) return;

    const std::size_t index = static_cast<std::size_t>(id);
    if (index >= kSoundCount) return;

    const char* path = kSoundConfigs[index].path;
    if (!std::filesystem::exists(path)) return;

    ma_engine_play_sound(&audio.engine->engine, path, nullptr);
}

void syncLoopingAudio(AudioState& audio, const GameState& gameState) {
    if (!audio.initialized || !audio.engine) return;

    ma_engine_set_volume(&audio.engine->engine, audio.masterVolume);

    if (gameState.isPaused && !audio.engine->wasPaused) {
        ma_engine_stop(&audio.engine->engine);
        audio.engine->wasPaused = true;
        return;
    }
    else if (!gameState.isPaused && audio.engine->wasPaused) {
        ma_engine_start(&audio.engine->engine);
        audio.engine->wasPaused = false;
    }

    if (gameState.isPaused) return;

    const bool activeShift = !gameState.gameOver;

    setLoopPlaying(
        audio.engine->loopSounds[static_cast<std::size_t>(SoundId::OfficeAmbience)],
        audio.engine->loopLoaded[static_cast<std::size_t>(SoundId::OfficeAmbience)],
        activeShift,
        audio.officeMusicVolume
    );

    setLoopPlaying(
        audio.engine->loopSounds[static_cast<std::size_t>(SoundId::FireAlarm)],
        audio.engine->loopLoaded[static_cast<std::size_t>(SoundId::FireAlarm)],
        activeShift && gameState.alarmActive,
        audio.sfxVolume
    );

    setLoopPlaying(
        audio.engine->loopSounds[static_cast<std::size_t>(SoundId::Sprinklers)],
        audio.engine->loopLoaded[static_cast<std::size_t>(SoundId::Sprinklers)],
        activeShift && gameState.sprinklersRunning(),
        audio.sfxVolume * 0.7f
    );
}

void adjustMasterVolume(AudioState& audio, float delta) {
    audio.masterVolume = std::clamp(audio.masterVolume + delta, 0.0f, 1.0f);
    if (audio.initialized && audio.engine) {
        ma_engine_set_volume(&audio.engine->engine, audio.masterVolume);
    }
    std::cout << "[AUDIO] Master volume: " << static_cast<int>(audio.masterVolume * 100.0f) << "%\n";
}