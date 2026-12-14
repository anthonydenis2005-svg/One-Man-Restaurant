#pragma once

#include "GameState.h"
#include "ModelLoader.h"

#include <glm/glm.hpp>

constexpr float kShiftStartHour = 12.0f;
constexpr float kShiftEndHour = 18.0f;

float getShiftClockHour(const GameState& gameState);

glm::mat4 clockHandTransform(const Part& part, const GameState& gameState,
                              bool hourHand);
