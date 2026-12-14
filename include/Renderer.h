#pragma once

#include "GameState.h"
#include "Customers.h"
#include "ModelLoader.h"

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <filesystem>
#include <string>
#include <vector>

struct RendererState {
    std::vector<GLuint> textures;
    std::vector<GLuint> paperTextures;
    std::vector<std::string> paperTextureNames;
    GLuint program = 0;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint sprinklerVAO = 0;
    GLuint sprinklerVBO = 0;
    GLuint coolingTexture = 0;
    GLuint heatingTexture = 0;
    GLint viewProjectionLocation = -1;
    GLint modelLocation = -1;
    GLint colorLocation = -1;
    GLint texturedLocation = -1;
    GLint paperOverrideLocation = -1;
    GLint textureLocation = -1;
    GLint unlitScreenLocation = -1;
    GLint sprinklerPassLocation = -1;
};

bool initializeRenderer(
    RendererState& renderer,
    const std::vector<float>& vertices,
    const std::vector<TextureImage>& images,
    const std::filesystem::path& modelPath
);

void spawnText(const std::string& modelName);
void hideText();

glm::mat4 clipboardModelTransform(const BoundingBox& originalBounds, float progress);

void renderFrame(
    const RendererState& renderer,
    const std::vector<Part>& parts,
    const std::vector<InteractiveObject>& interactiveObjects,
    const glm::mat4& viewProjection,
    const GameState& gameState, int width, int height,
    GLuint monitorTexture = 0
);

void renderRestaurantScene(
    const RendererState& renderer,
    const std::vector<Part>& restaurantParts,
    const glm::mat4& cameraViewProjection,
    int width, int height
);

void renderRestaurantSprinklers(const RendererState& renderer,
                                const glm::mat4& cameraViewProjection, float time);
void destroyRenderer(const RendererState& renderer);

using CustomerModels = std::array<std::vector<Part>, static_cast<std::size_t>(CustomerKind::Count)>;

void renderRestaurantCharacters(
    const RendererState& renderer,
    const CustomerModels& customerModels,
    const GameState& game,
    const std::vector<Part>& employeeParts,
    const RestaurantCustomers& customers,
    const glm::mat4& cameraViewProjection,
    bool showSodaHog
);
