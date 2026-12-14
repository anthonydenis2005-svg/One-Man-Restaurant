#pragma once

#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>

constexpr float kShiftDurationSeconds = 180.0f;

enum class ClipboardViewState {
    OnDesk, Raising, Raised, Lowering
};

enum class ClimateDisplay { Idle, Cooling, Heating };

struct PaperSheet {
    std::string filename;
    int textureIndex = -1;
    unsigned int requiredMask = 0;
    unsigned int checkedMask = 0;
    bool stamped = false;
    bool completedOnStamp = false;
};

struct CustomerState {
    bool sodaHogActive = false;

    bool trenchcoatKidsAtCashier = false;

    bool smellyCustomerActive = false;
    bool smellyCustomerWashed = false;

    bool kidWithForkActive = false;
    float kidWithForkTimer = 0.0f;

    bool oldManTeethTriggered = false;

    bool breakerOff = false;
    bool sodaMachineOff = false;
    bool beerTapOff = false;
    float roomTemp = 72.0f;
};

struct StressorLogState {
    bool fireAlarm = false;
    bool breakerOff = false;
    bool sodaHog = false;
    bool smellyCustomer = false;
    bool kidWithFork = false;
    bool trenchcoatKids = false;
    bool alcoholDispenserOff = false;
    bool roomTooCold = false;
    bool roomTooHot = false;
};

struct GameState {
    int currentDay = 1;
    std::uint64_t specialCustomerTarget = 5;
    float shiftTimer = kShiftDurationSeconds;
    float customerHappiness = 100.0f;
    float calmTime = 0.0f;
    bool isPaused = false;
    bool shiftCompleted = false;

    bool paperworkActive = false;
    float paperworkTimer = 0.0f;
    float paperworkDuration = 0.0f;
    bool payrollCompleted = true;
    bool safetyCheckCompleted = true;
    bool inventoryChecked = true;

    bool alarmActive = false;
    float alarmTimer = 0.0f;
    float alarmDuration = 0.0f;
    float alarmSwitchCooldown = 0.0f;
    bool gameOver = false;
    float timeSinceLastPaperworkWarning = 0.0f;

    CustomerState customers;
    StressorLogState loggedStressors;

    ClipboardViewState clipboardViewState = ClipboardViewState::OnDesk;
    float clipboardProgress = 0.0f;
    int selectedPaperTexture = -1;

    std::vector<PaperSheet> paperSheets;
    std::size_t dailyPaperworkCount = 0;
    bool missedPaperworkDeadline = false;
    std::size_t activePaperIndex = 0;
    bool paperSliding = false;
    float paperSlideProgress = 0.0f;
    float paperworkMistakeFeedback = 0.0f;
    int paperworkStampedCount = 0;
    int paperworkCorrectCount = 0;
    float paperworkAccuracy = 0.0f;

    bool breakerPanelOpen = false;
    float breakerDoorAngle = 0.0f;
    ClimateDisplay climateDisplay = ClimateDisplay::Heating;
    float phoneCallDelay = -1.0f;
    float phoneTimeLeft = 0.0f;

    bool sprinklersRunning() const {
        return alarmActive;
    }

};
