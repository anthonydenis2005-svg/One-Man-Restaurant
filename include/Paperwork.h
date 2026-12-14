#pragma once

#include "Camera.h"
#include "GameState.h"
#include "ModelLoader.h"

#include <string>
#include <vector>

constexpr float kPaperworkHitboxInset = 0.22f;
constexpr float kPaperworkGridTop = 205.0f / 1685.0f;
constexpr float kPaperworkSlideSeconds = 0.72f;
constexpr float kPaperworkMistakeFeedbackSeconds = 1.35f;
constexpr int kPaperworkSheetsPerMistake = 5;

void assignDailyPaperwork(GameState& state, const std::vector<std::string>& pngFilenames);

int hitTestClipboardPaper(const Ray& ray,
                          const std::vector<float>& vertices,
                          const std::vector<Part>& parts,
                          const std::vector<InteractiveObject>& interactiveObjects,
                          const GameState& state);

void clickPaperworkSlot(GameState& state, int slot);

void updatePaperwork(GameState& state, float deltaTime);

void restartDailyPaperwork(GameState& state);
void appendPaperwork(GameState& state, std::size_t count);
std::size_t pendingExtraPaperwork(const GameState& state);

const PaperSheet* currentPaperSheet(const GameState& state);
