#pragma once

#include "GameState.h"

enum class SoundId {
    OfficeAmbience,
    FireAlarm,
    Sprinklers,
    PaperworkTask,
    ClipboardMove,
    HappinessPenalty,
    GameOver,
    ScreenClick,
    PaperMark,
    ClipboardPickup,
    ClipboardPutdown,
    OfficeButton,
    CustomerArrive,
    CustomerServe,
    Count
};

struct AudioEngine;

struct AudioState {
    AudioEngine* engine = nullptr;
    bool initialized = false;

    float masterVolume = 0.8f;
    float officeMusicVolume = 0.5f;
    float sfxVolume = 0.65f;
};

bool initializeAudio(AudioState& audio);
void shutdownAudio(AudioState& audio);

void playSound(AudioState& audio, SoundId id);

void syncLoopingAudio(AudioState& audio, const GameState& gameState);

void adjustMasterVolume(AudioState& audio, float delta);