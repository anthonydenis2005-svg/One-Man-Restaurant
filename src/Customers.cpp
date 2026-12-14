#include "Customers.h"
#include "Game.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace {
constexpr unsigned int kMinLineSize = 3;
constexpr unsigned int kMaxLineSize = 9;
constexpr float kMinServiceSeconds = 3.0f;
constexpr float kMaxServiceSeconds = 5.0f;
constexpr std::size_t kRegularSlotsAtEachEnd = 10;
constexpr float kAverageServiceSeconds = (kMinServiceSeconds + kMaxServiceSeconds) / 2.0f;
constexpr std::size_t kShiftQueueSize =
    static_cast<std::size_t>(kShiftDurationSeconds / kAverageServiceSeconds) + kMaxLineSize;
constexpr std::array<CustomerKind, 5> kSpecialKinds{
    CustomerKind::SodaHog, CustomerKind::TrenchcoatKids, CustomerKind::Smelly,
    CustomerKind::ForkKid, CustomerKind::OldMan
};
constexpr float kQueueSpacing = 0.72f;
constexpr float kQueueApproachZ = 1.86f;
const std::array<glm::vec3, 2> kArrivalRoute{{
    {-6.25f, 0.0f, 5.22f},
    {-6.25f, 0.0f, kQueueApproachZ}
}};
const glm::vec3 kCashierPosition{1.24f, 0.0f, 1.14f};
const glm::vec3 kOutletPosition{-5.95f, 0.0f, 1.12f};
const glm::vec3 kSodaAislePosition{2.0f, 0.0f, 2.35f};
const glm::vec3 kSodaMachinePosition{6.65f, 0.0f, 1.46f};

std::mt19937& randomGenerator() {
    static std::mt19937 generator(std::random_device{}());
    return generator;
}

float randomFloat(float minimum, float maximum) {
    return std::uniform_real_distribution<float>(minimum, maximum)(randomGenerator());
}

unsigned int randomInt(unsigned int minimum, unsigned int maximum) {
    return std::uniform_int_distribution<unsigned int>(minimum, maximum)(randomGenerator());
}

RestaurantVisitor makeVisitor(RestaurantCustomers& customers, const glm::vec3& spawn) {
    RestaurantVisitor visitor;
    visitor.id = customers.nextId++;
    visitor.position = spawn;
    visitor.spawnPosition = spawn;
    visitor.serviceDuration = randomFloat(kMinServiceSeconds, kMaxServiceSeconds);
    visitor.moveSpeed = randomFloat(1.5f, 2.15f);
    return visitor;
}

void planShiftQueue(RestaurantCustomers& customers, std::uint64_t specialTarget) {
    customers.shiftQueue.assign(kShiftQueueSize, CustomerKind::Generic);
    const std::size_t first = kRegularSlotsAtEachEnd;
    const std::size_t end = customers.shiftQueue.size() - kRegularSlotsAtEachEnd;
    const std::size_t kindCount = kSpecialKinds.size();
    std::array<std::size_t, kSpecialKinds.size()> kindOrder{};
    for (std::size_t i = 0; i < kindCount; ++i)
        kindOrder[i] = i;
    std::shuffle(kindOrder.begin(), kindOrder.end(), randomGenerator());

    for (std::size_t i = 0; i < kindCount; ++i) {
        const std::size_t sectionStart = first + i * (kindCount + 1);
        const std::size_t firstKind = (sectionStart + 1) % kindCount;
        const std::size_t offset = (kindOrder[i] + kindCount - firstKind) % kindCount;
        customers.shiftQueue[sectionStart + offset] = kSpecialKinds[kindOrder[i]];
    }

    const auto totalSpecials = std::clamp<std::uint64_t>(specialTarget, kindCount, end - first);
    std::size_t remaining = static_cast<std::size_t>(totalSpecials) - kindCount;
    std::size_t emptySlots = end - first - kindCount;
    for (std::size_t slot = first; slot < end && remaining > 0; ++slot) {
        if (customers.shiftQueue[slot] != CustomerKind::Generic) continue;
        const float probability = static_cast<float>(remaining) / emptySlots;
        if (randomFloat(0.0f, 1.0f) < probability) {
            customers.shiftQueue[slot] = kSpecialKinds[(slot + 1) % kindCount];
            --remaining;
        }
        --emptySlots;
    }
}

bool canAdmitNext(const RestaurantCustomers& customers) {
    if (customers.nextArrival == customers.shiftQueue.size()) return false;
    const CustomerKind kind = customers.shiftQueue[customers.nextArrival];
    if (kind == CustomerKind::Generic) return true;
    for (const RestaurantVisitor& visitor : customers.visitors) {
        if (visitor.kind == kind) return false;
    }
    return true;
}

void addGroup(RestaurantCustomers& customers, unsigned int count) {
    const float firstX = randomFloat(-1.75f, -0.90f);
    const float spawnZ = randomFloat(5.04f, 5.42f);
    for (unsigned int i = 0; i < count; ++i) {
        const glm::vec3 spawn(firstX + kQueueSpacing * static_cast<float>(i), 0.0f, spawnZ);
        RestaurantVisitor visitor = makeVisitor(customers, spawn);
        visitor.kind = customers.shiftQueue[customers.nextArrival++];
        if (visitor.kind == CustomerKind::SodaHog)
            visitor.phase = RestaurantVisitor::Phase::ApproachingSodaMachine;
        customers.visitors.push_back(visitor);
        if (!canAdmitNext(customers)) break;
    }
    ++customers.pendingArrivalSounds;
}

bool moveToward(RestaurantVisitor& visitor, const glm::vec3& target, float deltaTime) {
    const glm::vec3 difference = target - visitor.position;
    const float distance = glm::length(difference);
    if (distance <= 0.025f) {
        visitor.position = target;
        return true;
    }
    visitor.direction = difference / distance;
    const float step = std::min(distance, deltaTime * visitor.moveSpeed);
    visitor.position += visitor.direction * step;
    visitor.moving = step > 0.0f;
    visitor.movementTime += deltaTime;
    if (step >= distance - 0.025f) {
        visitor.position = target;
        return true;
    }
    return false;
}

void updateSodaHog(RestaurantVisitor& visitor, CustomerState& customers, float deltaTime) {
    using Phase = RestaurantVisitor::Phase;
    if (visitor.phase == Phase::ApproachingSodaMachine) {
        if (visitor.routeStep == 0) {
            if (moveToward(visitor, kSodaAislePosition, deltaTime))
                ++visitor.routeStep;
        } else if (moveToward(visitor, kSodaMachinePosition, deltaTime)) {
            visitor.phase = Phase::AtSodaMachine;
            visitor.direction = glm::vec3(1.0f, 0.0f, 0.0f);
            customers.sodaHogActive = true;
        }
    } else if (visitor.phase == Phase::AtSodaMachine) {
        visitor.waitTime += deltaTime;
        if (visitor.waitTime >= visitor.serviceDuration) {
            customers.sodaHogActive = false;
            visitor.phase = Phase::Leaving;
            visitor.routeStep = 0;
        }
    } else if (visitor.routeStep == 0) {
        if (moveToward(visitor, kSodaAislePosition, deltaTime))
            ++visitor.routeStep;
    } else {
        moveToward(visitor, visitor.spawnPosition, deltaTime);
    }
}

glm::vec3 queuePosition(unsigned int position) {
    return kCashierPosition + glm::vec3(-kQueueSpacing * static_cast<float>(position), 0.0f, 0.0f);
}

void startShiftWithCustomers(RestaurantCustomers& customers, std::uint64_t specialTarget) {
    planShiftQueue(customers, specialTarget);
    const unsigned int count = randomInt(5, 6);
    for (unsigned int i = 0; i < count; ++i) {
        const glm::vec3 spawn(randomFloat(-1.75f, 0.55f), 0.0f, randomFloat(5.04f, 5.42f));
        RestaurantVisitor visitor = makeVisitor(customers, spawn);
        visitor.kind = customers.shiftQueue[customers.nextArrival++];
        visitor.position = queuePosition(i);
        visitor.phase = RestaurantVisitor::Phase::Waiting;
        visitor.direction = glm::vec3(0.0f, 0.0f, -1.0f);
        customers.visitors.push_back(visitor);
    }
}

unsigned int countVisitors(const RestaurantCustomers& customers, RestaurantVisitor::Phase phase) {
    unsigned int count = 0;
    for (const RestaurantVisitor& visitor : customers.visitors) {
        if (visitor.phase == phase) ++count;
    }
    return count;
}

glm::vec3 arrivalTarget(const RestaurantVisitor& visitor, const glm::vec3& slot) {
    if (visitor.routeStep < kArrivalRoute.size())
        return kArrivalRoute[visitor.routeStep];
    if (visitor.routeStep == kArrivalRoute.size())
        return glm::vec3(slot.x, 0.0f, kQueueApproachZ);
    return slot;
}

bool canAdvanceArrival(const RestaurantVisitor& visitor, const RestaurantVisitor* ahead,
                       const glm::vec3& target) {
    if (!ahead || ahead->routeStep > visitor.routeStep + 1) return true;
    if (ahead->routeStep < visitor.routeStep) return false;
    const glm::vec3 offset = ahead->position - visitor.position;
    return glm::dot(offset, target - visitor.position) <= 0.0f ||
           glm::length(offset) >= kQueueSpacing;
}
}

void resetRestaurantCustomers(RestaurantCustomers& customers) {
    customers = RestaurantCustomers{};
}

bool evacuateRestaurant(RestaurantCustomers& customers, GameState& game) {
    if (game.isPaused || game.gameOver || game.shiftCompleted || customers.visitors.empty())
        return false;

    customers.visitors.clear();
    customers.spawnTimer = 0.0f;
    customers.pendingArrivalSounds = 0;
    customers.pendingServiceSounds = 0;
    game.customers.sodaHogActive = false;
    game.customers.trenchcoatKidsAtCashier = false;
    game.customers.smellyCustomerActive = false;
    game.customers.smellyCustomerWashed = false;
    game.customers.kidWithForkActive = false;
    game.customers.kidWithForkTimer = 0.0f;
    game.customers.oldManTeethTriggered = false;
    applyHappinessDelta(game, -20.0f, false, "Emergency evacuation!");
    return true;
}

void updateRestaurantCustomers(RestaurantCustomers& customers, GameState& game, float deltaTime) {
    if (deltaTime <= 0.0f || game.isPaused || game.gameOver || game.shiftCompleted) return;

    if (customers.shiftQueue.empty()) {
        startShiftWithCustomers(customers, game.specialCustomerTarget);
    }

    using Phase = RestaurantVisitor::Phase;
    customers.employeeAnimationTime += deltaTime;
    customers.spawnTimer += deltaTime;

    unsigned int waiting = countVisitors(customers, Phase::Waiting);
    const unsigned int approaching = countVisitors(customers, Phase::Entering);
    const unsigned int lineSize = waiting + approaching;
    if (customers.spawnTimer >= customers.nextSpawnDelay && canAdmitNext(customers) &&
        (lineSize < kMaxLineSize || customers.shiftQueue[customers.nextArrival] == CustomerKind::SodaHog)) {
        const unsigned int groupSize = lineSize < kMaxLineSize
            ? randomInt(1, std::min(3u, kMaxLineSize - lineSize)) : 1;
        addGroup(customers, groupSize);
        customers.spawnTimer = 0.0f;
        customers.nextSpawnDelay = randomFloat(2.4f, 6.2f);
    }

    const bool lineCanRefill = countVisitors(customers, Phase::Entering) > 0 || canAdmitNext(customers);
    unsigned int lineIndex = 0;
    const RestaurantVisitor* previousArrival = nullptr;
    for (RestaurantVisitor& visitor : customers.visitors) {
        visitor.moving = false;
        if (visitor.kind == CustomerKind::SodaHog) {
            updateSodaHog(visitor, game.customers, deltaTime);
            continue;
        }
        if (visitor.phase == Phase::Leaving) {
            if (visitor.kind == CustomerKind::ForkKid && visitor.routeStep < kArrivalRoute.size()) {
                const glm::vec3& waypoint = kArrivalRoute[kArrivalRoute.size() - 1 - visitor.routeStep];
                if (moveToward(visitor, waypoint, deltaTime))
                    ++visitor.routeStep;
            } else {
                moveToward(visitor, visitor.spawnPosition, deltaTime);
            }
            continue;
        }

        if (visitor.phase == Phase::ApproachingOutlet) {
            if (moveToward(visitor, kOutletPosition, deltaTime)) {
                visitor.phase = Phase::AtOutlet;
                visitor.direction = glm::vec3(0.0f, 0.0f, -1.0f);
                game.customers.kidWithForkActive = true;
                game.customers.kidWithForkTimer = 0.0f;
            }
            continue;
        }
        if (visitor.phase == Phase::AtOutlet) {
            if (!game.customers.kidWithForkActive) {
                visitor.phase = Phase::Leaving;
                visitor.routeStep = 0;
            }
            continue;
        }

        const glm::vec3 slot = queuePosition(lineIndex);
        if (visitor.phase == Phase::Entering) {
            const glm::vec3 target = arrivalTarget(visitor, slot);
            if (canAdvanceArrival(visitor, previousArrival, target) &&
                moveToward(visitor, target, deltaTime)) {
                ++visitor.routeStep;
                if (visitor.kind == CustomerKind::ForkKid && visitor.routeStep == kArrivalRoute.size()) {
                    visitor.phase = Phase::ApproachingOutlet;
                    continue;
                }
                if (visitor.routeStep > kArrivalRoute.size() + 1) {
                    visitor.phase = Phase::Waiting;
                    ++waiting;
                    if (visitor.kind == CustomerKind::Smelly) {
                        game.customers.smellyCustomerActive = true;
                        game.customers.smellyCustomerWashed = false;
                    }
                }
            }
            if (visitor.phase == Phase::Entering) previousArrival = &visitor;
        } else if (moveToward(visitor, slot, deltaTime)) {
            visitor.direction = glm::vec3(0.0f, 0.0f, -1.0f);
            if (lineIndex == 0) {
                visitor.waitTime += deltaTime;
                if (visitor.kind == CustomerKind::TrenchcoatKids)
                    game.customers.trenchcoatKidsAtCashier = true;
                if (visitor.kind == CustomerKind::OldMan && visitor.teethThrowTime < 0.8f) {
                    if (visitor.teethThrowTime == 0.0f)
                        game.customers.oldManTeethTriggered = true;
                    visitor.teethThrowTime = std::min(0.8f, visitor.teethThrowTime + deltaTime);
                }
                if (visitor.waitTime >= visitor.serviceDuration && (waiting > kMinLineSize || !lineCanRefill)) {
                    visitor.phase = Phase::Leaving;
                    --waiting;
                    ++customers.totalServed;
                    ++customers.pendingServiceSounds;
                    onCustomerServed(game);
                    if (visitor.kind == CustomerKind::Smelly)
                        game.customers.smellyCustomerActive = false;
                    if (visitor.kind == CustomerKind::TrenchcoatKids)
                        game.customers.trenchcoatKidsAtCashier = false;
                    continue;
                }
            }
        }
        ++lineIndex;
    }

    customers.visitors.erase(std::remove_if(customers.visitors.begin(), customers.visitors.end(),
        [](const RestaurantVisitor& visitor) {
            return visitor.phase == Phase::Leaving && visitor.position == visitor.spawnPosition;
        }), customers.visitors.end());
}
