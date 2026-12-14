#include "Game.h"
#include "Camera.h"
#include "Paperwork.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <random>

void finalizeHappinessCheck(GameState& state, const char* reason) {
    if (state.customerHappiness <= 0.0f) {
        state.gameOver = true;
        if (reason) {
            std::cout << "[GAME OVER] " << reason << "\n";
        }
    }
}

void applyHappinessDrain(GameState& state, float deltaTime, float drainPerSecond, const char* reason) {
    if (state.gameOver || drainPerSecond <= 0.0f) return;
    state.calmTime = 0.0f;
    state.customerHappiness -= drainPerSecond * deltaTime;
    finalizeHappinessCheck(state, reason);
}

void applyHappinessDelta(GameState& state, float delta, bool instantGameOver, const char* reason) {
    if (state.gameOver) return;
    if (instantGameOver) {
        state.customerHappiness = 0.0f;
        state.gameOver = true;
        if (reason) {
            std::cout << "[GAME OVER] " << reason << "\n";
        }
        return;
    }
    if (delta < 0.0f) state.calmTime = 0.0f;
    state.customerHappiness = std::min(100.0f, state.customerHappiness + delta);
    finalizeHappinessCheck(state, reason);
}

void onCustomerServed(GameState& state) {
    if (state.gameOver) return;
    if (state.customers.beerTapOff) {
        applyHappinessDelta(state, -1.0f, false, "Served customer with beer tap off!");
    } else if (state.customers.trenchcoatKidsActive) {
        applyHappinessDelta(state, -15.0f, false, "Trench-coat kids were served alcohol!");
    }
}

void updateCustomerStates(GameState& state, float deltaTime) {
    if (state.gameOver) return;

    CustomerState& c = state.customers;
    if (c.breakerOff)
        applyHappinessDrain(state, deltaTime, 5.0f, "The electrical breaker was left off!");

    float tempDiff = std::abs(c.roomTemp - c.comfortTemp);
    if (tempDiff > 0.5f) {
        float acDrain = std::min(4.0f, tempDiff * 0.35f);
        applyHappinessDrain(state, deltaTime, acDrain, "Room temperature ruined satisfaction!");
    }

    if (c.sodaHogActive) {
        if (!state.sprinklersRunning() && !c.sodaMachineOff) {
            applyHappinessDrain(state, deltaTime, 1.5f, "Soda Hog drained too much soda!");
        }
    }

    if (c.smellyCustomerActive) {
        if (!c.smellyCustomerWashed && state.sprinklersRunning()) {
            c.smellyCustomerWashed = true;
            std::cout << "[CUSTOMER] Sprinklers washed the smelly customer!\n";
        }
        if (!c.smellyCustomerWashed) {
            applyHappinessDrain(state, deltaTime, 5.0f, "Smelly customer in line tanked happiness!");
        }
    }

    if (c.kidWithForkActive) {
        c.kidWithForkTimer += deltaTime;
        if (c.breakerOff) {
            c.kidWithForkActive = false;
            c.kidWithForkTimer = 0.0f;
            std::cout << "[SAFE] Breaker turned off in time—kid with fork stopped!\n";
        }
        else if (c.kidWithForkTimer >= 8.0f) {
            c.kidWithForkActive = false;
            applyHappinessDelta(state, -100.0f, true, "Kid with fork in outlet was harmed (-100%)!");
        }
    }

    if (c.oldManTeethTriggered) {
        c.oldManTeethTriggered = false;
        applyHappinessDelta(state, -5.0f, false, "Old man threw his teeth (-5%)!");
    }

    const bool sodaDraining = c.sodaHogActive && !state.sprinklersRunning() && !c.sodaMachineOff;
    const bool odorActive = c.smellyCustomerActive && !c.smellyCustomerWashed;
    const bool badConditions = state.alarmActive || state.sprinklersRunning() || c.breakerOff ||
                               c.beerTapOff || tempDiff > 0.5f || sodaDraining || odorActive ||
                               c.kidWithForkActive || c.trenchcoatKidsActive ||
                               state.phoneTimeLeft > 0.0f || state.paperworkPenaltyFeedback > 0.0f;
    if (state.gameOver || badConditions) {
        state.calmTime = 0.0f;
    } else {
        state.calmTime += deltaTime;
        if (state.calmTime >= 3.0f)
            applyHappinessDelta(state, 0.8f * deltaTime, false);
    }
}

int getStressLevel(const GameState& state) {
    const CustomerState& customers = state.customers;
    const std::size_t extraPages = pendingPhonePaperwork(state);
    const bool sodaDraining = customers.sodaHogActive && !state.sprinklersRunning() && !customers.sodaMachineOff;
    const bool odorActive = customers.smellyCustomerActive && !customers.smellyCustomerWashed;
    int stress = 0;
    if (state.alarmActive) stress += state.alarmDuration >= 10.0f ? 3 : 2;
    if (customers.kidWithForkActive) stress += customers.kidWithForkTimer >= 5.0f ? 4 : 3;
    if (state.phoneTimeLeft > 0.0f) stress += state.phoneTimeLeft <= 5.0f ? 2 : 1;
    if (extraPages > 0) stress += extraPages >= 6 || state.shiftTimer <= 30.0f ? 2 : 1;
    if (customers.breakerOff) stress += 2;
    if (odorActive) stress += 2;
    if (sodaDraining) ++stress;
    if (customers.beerTapOff || customers.trenchcoatKidsActive) ++stress;
    if (std::abs(customers.roomTemp - customers.comfortTemp) > 0.5f) ++stress;
    if (state.paperworkPenaltyFeedback > 0.0f) ++stress;
    return std::min(4, stress);
}

bool answerOfficePhone(GameState& state) {
    if (state.phoneTimeLeft <= 0.0f || state.isPaused || state.gameOver || state.shiftCompleted) return false;
    state.phoneTimeLeft = 0.0f;
    return true;
}

namespace {

constexpr float kPhoneAnswerSeconds = 15.0f;
constexpr float kPhoneCallCutoffSeconds = 30.0f;

void updateOfficePhone(GameState& state, float deltaTime) {
    static std::mt19937 random(std::random_device{}());
    state.missedCallNoticeTime = std::max(0.0f, state.missedCallNoticeTime - deltaTime);
    if (state.phoneTimeLeft > 0.0f) {
        state.phoneTimeLeft = std::max(0.0f, state.phoneTimeLeft - deltaTime);
        if (state.phoneTimeLeft == 0.0f) {
            std::uniform_int_distribution<std::size_t> pages(4, 10);
            state.missedCallPageCount = appendPhonePaperwork(state, pages(random));
            state.missedCallNoticeTime = 5.0f;
        }
        return;
    }
    if (state.shiftTimer <= kPhoneCallCutoffSeconds) return;
    if (state.phoneCallDelay < 0.0f) {
        std::uniform_real_distribution<float> delay(20.0f, 42.0f);
        state.phoneCallDelay = delay(random);
    }
    state.phoneCallDelay -= deltaTime;
    if (state.phoneCallDelay <= 0.0f) {
        state.phoneTimeLeft = kPhoneAnswerSeconds;
        state.phoneCallDelay = -1.0f;
    }
}

void applyHappinessPenalty(GameState& state, float deltaTime, float drainRate) {
    if (state.gameOver || state.shiftCompleted) return;
    state.customerHappiness = std::max(0.0f, state.customerHappiness - drainRate * deltaTime);
    if (state.customerHappiness <= 0.0f) {
        state.gameOver = true;
        std::cout << "[GAME OVER] Customer happiness dropped to 0%! Restaurant failed.\n";
    }
}

}

void toggleAlarm(GameState& state) {
    if (state.gameOver || state.shiftCompleted) return;
    state.alarmActive = !state.alarmActive;
    state.alarmDuration = 0.0f;
    state.alarmTimer = 0.0f;
    std::cout << (state.alarmActive
        ? "[ALARM] Fire alarm triggered! Press E or click the fire alarm to turn it off.\n"
        : "[ALARM] Fire alarm turned off.\n");
}

void openClipboard(GameState& state, CameraState& camera, std::size_t paperTextureCount) {
    if (state.clipboardViewState != ClipboardViewState::OnDesk) return;
    resetCameraDirection(camera);
    camera.locked = true;
    state.clipboardViewState = ClipboardViewState::Raising;
    state.clipboardProgress = 0.0f;
    const PaperSheet* sheet = currentPaperSheet(state);
    state.selectedPaperTexture = sheet ? sheet->textureIndex : -1;
    (void)paperTextureCount;
}

void closeClipboard(GameState& state) {
    if (state.clipboardViewState == ClipboardViewState::Raising ||
        state.clipboardViewState == ClipboardViewState::Raised) {
        state.clipboardViewState = ClipboardViewState::Lowering;
    }
}

void updateGame(GameState& state, GLFWwindow* window, float deltaTime, double currentTime) {
    if (state.clipboardViewState == ClipboardViewState::Raising) {
        state.clipboardProgress = std::min(1.0f, state.clipboardProgress + deltaTime / 0.28f);
        if (state.clipboardProgress >= 1.0f)
            state.clipboardViewState = ClipboardViewState::Raised;
    } else if (state.clipboardViewState == ClipboardViewState::Lowering) {
        state.clipboardProgress = std::max(0.0f, state.clipboardProgress - deltaTime / 0.24f);
        if (state.clipboardProgress <= 0.0f)
            state.clipboardViewState = ClipboardViewState::OnDesk;
    }

    if (state.gameOver || state.shiftCompleted || state.isPaused) return;

    state.shiftTimer = std::max(0.0f, state.shiftTimer - deltaTime);
    if (state.shiftTimer == 0.0f) {
        state.missedPaperworkDeadline = pendingPhonePaperwork(state) > 0;
        state.gameOver = state.missedPaperworkDeadline;
        state.shiftCompleted = !state.gameOver;
        if (state.shiftCompleted)
            std::cout << "[VICTORY] Shift completed successfully!\n";
        else
            std::cout << "[GAME OVER] Required phone paperwork was unfinished.\n";
        return;
    }

    if (!state.alarmActive) {
        state.alarmTimer += deltaTime;
        if (state.alarmTimer > 15.0f) {
            if (static_cast<int>(currentTime) % 2 == 0) {
                toggleAlarm(state);
            } else {
                state.alarmTimer = 0.0f;
            }
        }
    } else {
        state.alarmDuration += deltaTime;
        if (state.alarmDuration > 10.0f)
            applyHappinessPenalty(state, deltaTime, 2.5f);
    }


    updateOfficePhone(state, deltaTime);
    updateCustomerStates(state, deltaTime);

    static bool priorE = false;
    const bool keyE = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    if (keyE && !priorE && state.alarmActive) toggleAlarm(state);
    priorE = keyE;
}

void updateWindowTitle(GLFWwindow* window, const GameState& state) {
    char title[256];
    if (state.isPaused) {
        std::snprintf(title, sizeof(title), "One Man Restaurant | PAUSED - Press P to Resume");
    } else if (state.shiftCompleted) {
        std::snprintf(title, sizeof(title), "One Man Restaurant | SHIFT COMPLETE! Press Enter for Next Shift");
    } else if (state.gameOver) {
        std::snprintf(title, sizeof(title), "One Man Restaurant | GAME OVER! Press R to Restart");
    } else {
        std::snprintf(title, sizeof(title),
            "One Man Restaurant | Day %d | Time %.1fs | Happy %.1f%% | Papers %zu/%zu %s",
            state.currentDay, state.shiftTimer, state.customerHappiness,
            state.activePaperIndex, state.paperSheets.size(),
            state.alarmActive ? "[FIRE ALARM - E / Click]" : "");
    }
    glfwSetWindowTitle(window, title);
}

void resetGame(GameState& state, int day) {
    const auto assignedSheets = state.paperSheets;
    const std::size_t dailyPaperworkCount = state.dailyPaperworkCount;
    state = GameState{};
    state.currentDay = std::max(1, day);
    const int doublings = std::min(state.currentDay - 1, 61);
    for (int i = 0; i < doublings; ++i) {
        state.specialCustomerTarget *= 2;
    }
    state.paperSheets = assignedSheets;
    state.dailyPaperworkCount = dailyPaperworkCount;
    restartDailyPaperwork(state);
    std::cout << "[GAME] Game state fully reset, all tasks cleared.\n";
}
