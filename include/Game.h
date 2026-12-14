#pragma once

#include "GameState.h"
#include <cstddef>

struct GLFWwindow;
struct CameraState;

void updateGame(GameState& gameState, GLFWwindow* window, float deltaTime, double currentTime);
void updateWindowTitle(GLFWwindow* window, const GameState& gameState);
void openClipboard(GameState& gameState, CameraState& camera, std::size_t paperTextureCount);
void closeClipboard(GameState& gameState);
bool toggleAlarm(GameState& state);
bool answerOfficePhone(GameState& state);
int getStressLevel(const GameState& state);
void logStressorChanges(GameState& state);
void resetGame(GameState& state, int day = 1);

void finalizeHappinessCheck(GameState& state, const char* reason = nullptr);
void applyHappinessDrain(GameState& state, float deltaTime, float drainPerSecond, const char* reason = nullptr);
void applyHappinessDelta(GameState& state, float delta, bool instantGameOver = false, const char* reason = nullptr);
void onCustomerServed(GameState& state);
void updateCustomerStates(GameState& state, float deltaTime);
