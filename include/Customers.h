#pragma once

#include "GameState.h"

#include <glm/glm.hpp>
#include <vector>

enum class CustomerKind { Generic, SodaHog, TrenchcoatKids, Smelly, ForkKid, OldMan, Count };

struct RestaurantVisitor {
    enum class Phase { Entering, Waiting, ApproachingOutlet, AtOutlet, ApproachingSodaMachine, AtSodaMachine, Leaving };
    CustomerKind kind = CustomerKind::Generic;
    glm::vec3 position{0.0f};
    glm::vec3 spawnPosition{0.0f};
    glm::vec3 direction{0.0f, 0.0f, 1.0f};
    Phase phase = Phase::Entering;
    std::size_t routeStep = 0;
    bool moving = false;
    float movementTime = 0.0f;
    float waitTime = 0.0f;
    float teethThrowTime = 0.0f;
    float serviceDuration = 5.0f;
    float moveSpeed = 1.7f;
    unsigned int id = 0;
};

struct RestaurantCustomers {
    std::vector<RestaurantVisitor> visitors;
    float spawnTimer = 0.0f;
    float nextSpawnDelay = 3.0f;
    float employeeAnimationTime = 0.0f;
    unsigned int nextId = 1;
    std::vector<CustomerKind> shiftQueue;
    std::size_t nextArrival = 0;
    unsigned int totalServed = 0;
    unsigned int pendingArrivalSounds = 0;
    unsigned int pendingServiceSounds = 0;
};

void updateRestaurantCustomers(RestaurantCustomers& customers, GameState& game, float deltaTime);
void resetRestaurantCustomers(RestaurantCustomers& customers);
bool evacuateRestaurant(RestaurantCustomers& customers, GameState& game);
