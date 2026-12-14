#include "Camera.h"
#include "Audio.h"
#include "Game.h"
#include "GameState.h"
#include "Input.h"
#include "ModelLoader.h"
#include "Renderer.h"
#include "SecurityCamera.h"
#include "UIController.h"
#include "Paperwork.h"
#include "Customers.h"

#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

int main() {
    const auto modelPath = findModelPath();

    std::vector<float> vertices;
    std::vector<Part> parts;
    std::vector<TextureImage> images;
    std::vector<InteractiveObject> interactiveObjects;

    if (modelPath.empty()) {
        std::cerr << "No GLB model found. Place office.glb or "
                     "tutorial_donut1.glb inside assets/models/.\n";
        return 1;
    }

    if (!loadOfficeModel(modelPath, vertices, parts, images, interactiveObjects)) {
        return 1;
    }

    const auto breakerDoor = std::find_if(parts.begin(), parts.end(), [](const Part& part) {
        return part.name == "BreakerPanelDoor";
    });
    const glm::vec3 breakerHinge = breakerDoor == parts.end()
        ? glm::vec3(0.0f) : breakerDoor->objectOrigin;

    std::vector<Part> restaurantParts;
    std::vector<ImportedSecurityCamera> restaurantViews;
    const auto restaurantPath = findRestaurantModelPath(modelPath);
    if (restaurantPath.empty()) {
        std::cerr << "Missing assets/models/Restaurants.glb. CCTV will be unavailable.\n";
    } else if (!loadRestaurantModel(restaurantPath, vertices, restaurantParts,
                                     images, restaurantViews)) {
        std::cerr << "Could not load the restaurant scene. CCTV will be unavailable.\n";
    } else if (restaurantViews.empty()) {
        std::cerr << "Restaurants.glb contains no exported Blender cameras.\n";
    }

    CustomerModels customerModels;
    const std::array<const char*, static_cast<std::size_t>(CustomerKind::Count)> customerFiles{
        "customer.glb", "Soda_Hog.glb", "Trenchcoat_Kids.glb", "Smelly_Customer.glb",
        "Kid_With_Fork.glb", "Old_Man.glb"
    };
    std::vector<Part> employeeParts;
    std::vector<ImportedSecurityCamera> characterCameras;
    const auto humansPath = modelPath.parent_path() / "humans";
    const auto employeePath = humansPath / "employee.glb";
    for (std::size_t i = 0; i < customerFiles.size(); ++i) {
        if (!loadRestaurantModel(humansPath / customerFiles[i], vertices, customerModels[i], images, characterCameras))
            std::cerr << "Could not load " << customerFiles[i] << ".\n";
    }
    if (!loadRestaurantModel(employeePath, vertices, employeeParts, images, characterCameras)) {
        std::cerr << "Could not load employee.glb.\n";
    }

    if (glfwInit() != GLFW_TRUE) {
        std::cerr << "Could not initialize GLFW.\n";
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(
        1280,
        720,
        "One Man Restaurant",
        nullptr,
        nullptr
    );

    if (!window) {
        std::cerr << "Could not create the OpenGL window.\n";
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader(
        reinterpret_cast<GLADloadproc>(glfwGetProcAddress)
    )) {
        std::cerr << "Could not initialize GLAD.\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    CameraState camera;

    glfwSetWindowUserPointer(window, &camera);
    glfwSetFramebufferSizeCallback(window, onFramebufferResize);
    glfwSetMouseButtonCallback(window, [](GLFWwindow* w, int button, int action, int mods) {
        if (button != GLFW_MOUSE_BUTTON_MIDDLE) onMouseButton(w, button, action, mods);
    });
    glfwSetCursorPosCallback(window, onCursorMove);

    RendererState renderer;
    if (!initializeRenderer(renderer, vertices, images, modelPath)) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    UIController uiController;
    if (!initializeUIController(uiController)) {
        std::cerr << "Could not initialize screen menus and HUD.\n";
        destroyRenderer(renderer);
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    SecurityCamera securityCamera;
    if (!restaurantParts.empty() && !restaurantViews.empty()) {
        securityCamera.initialize(restaurantViews);
    }
    bool foundMonitor = false;
    for (const Part& part : parts) {
        if (part.name == "CameraScreen" || part.interactiveName == "CameraScreen") {
            foundMonitor = true;
            break;
        }
    }
    if (!foundMonitor) {
        std::cerr << "office.glb is missing the CameraScreen mesh; export office05.blend.\n";
    }

#ifdef OMR_VERBOSE_LOGS
    std::cout << "Use the on-screen arrows to pan the office; click CameraScreen to switch feeds. "
                 "Left-click the clipboard and right-click to close it. P or Esc opens pause.\n";
#endif

    GameState gameState;
    assignDailyPaperwork(gameState, renderer.paperTextureNames);
    RestaurantCustomers restaurantCustomers;
    AudioState audio;
    initializeAudio(audio);
    double lastTime = glfwGetTime();

    while (!glfwWindowShouldClose(window)) {
        prepareUIInput(uiController, gameState, camera);
        glfwPollEvents();

        processUIInput(uiController, gameState, camera, restaurantCustomers, window);

        double currentTime = glfwGetTime();
        float deltaTime = static_cast<float>(currentTime - lastTime);
        lastTime = currentTime;
        if (!gameState.isPaused) {
            const float target = gameState.breakerPanelOpen ? kBreakerDoorOpenDegrees : 0.0f;
            const float step = 440.0f * std::max(deltaTime, 0.0f);
            gameState.breakerDoorAngle += std::clamp(target - gameState.breakerDoorAngle, -step, step);
        }

        if (camera.clickPending) {
            camera.clickPending = false;
            int width = 0, height = 0;
            glfwGetWindowSize(window, &width, &height);
            if (width > 0 && height > 0) {
                const Ray ray = makeMouseRay(camera, camera.clickX, camera.clickY, width, height);
                if (gameState.clipboardViewState == ClipboardViewState::OnDesk) {
                    float closestDistance = std::numeric_limits<float>::max();
                    std::string closestObject;
                    for (const InteractiveObject& object : interactiveObjects) {
                        if (object.name == "BreakerSwitch" && gameState.breakerDoorAngle < 95.0f)
                            continue;

                        Ray objectRay = ray;
                        if (object.name == "BreakerPanelDoor") {
                            const glm::mat4 inverse = breakerDoorTransform(breakerHinge, -gameState.breakerDoorAngle);
                            objectRay.origin = glm::vec3(inverse * glm::vec4(ray.origin, 1.0f));
                            objectRay.direction = glm::vec3(inverse * glm::vec4(ray.direction, 0.0f));
                        }
                        float distance = 0.0f;
                        if (rayIntersectsBox(objectRay, object.bounds, distance) &&
                            distance < closestDistance) {
                            closestDistance = distance;
                            closestObject = object.name;
                        }
                    }
                    if (closestObject == "Clipboard") {
                        openClipboard(gameState, camera, renderer.paperTextures.size());
                        playSound(audio, SoundId::ClipboardPickup);
                    } else if (closestObject == "CameraScreen") {
                        securityCamera.nextView();
                        playSound(audio, SoundId::ScreenClick);
                    } else if (closestObject == "RightFireAlarm") {
                        toggleAlarm(gameState);
                        playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "ACUp") {
                        gameState.customers.roomTemp = std::min(90.0f, gameState.customers.roomTemp + 2.0f);
                        gameState.climateDisplay = ClimateDisplay::Heating;
                        playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "ACDown") {
                        gameState.customers.roomTemp = std::max(55.0f, gameState.customers.roomTemp - 2.0f);
                        gameState.climateDisplay = ClimateDisplay::Cooling;
                        playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "BreakerSwitch") {
                        gameState.customers.breakerOff = !gameState.customers.breakerOff;
                        playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "EmergencyButton") {
                        gameState.customers.manualSprinklersOn = !gameState.customers.manualSprinklersOn;
                        if (gameState.customers.manualSprinklersOn)
                            applyHappinessDelta(gameState, -20.0f, false, "Emergency evacuation!");
                        playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "PhoneHandset") {
                        if (answerOfficePhone(gameState))
                            playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "BreakerPanelDoor") {
                        gameState.breakerPanelOpen = !gameState.breakerPanelOpen;
                        playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "SodaMachineSwitch") {
                        gameState.customers.sodaMachineOff = !gameState.customers.sodaMachineOff;
                        playSound(audio, SoundId::OfficeButton);
                    } else if (closestObject == "AlcoholDispenserSwitch") {
                        gameState.customers.beerTapOff = !gameState.customers.beerTapOff;
                        playSound(audio, SoundId::OfficeButton);
                    } else if (!closestObject.empty()) {
#ifdef OMR_VERBOSE_LOGS
                        std::cout << "Clicked: " << closestObject << '\n';
#endif
                    }
                } else if (gameState.clipboardViewState == ClipboardViewState::Raised ||
                           gameState.clipboardViewState == ClipboardViewState::Raising) {
                    const int paperSlot = hitTestClipboardPaper(ray, vertices, parts,
                                                                interactiveObjects, gameState);
                    if (paperSlot != 0) {
                        clickPaperworkSlot(gameState, paperSlot);
                        playSound(audio, paperSlot == 12 ? SoundId::PaperworkTask : SoundId::PaperMark);
                    } else {
                    bool clickedClipboard = false;
                    for (const InteractiveObject& object : interactiveObjects) {
                        if (object.name != "Clipboard") continue;
                        const glm::mat4 model = clipboardModelTransform(object.bounds, gameState.clipboardProgress);
                        const glm::mat4 inverseModel = glm::inverse(model);
                        const glm::vec3 origin = glm::vec3(inverseModel * glm::vec4(ray.origin, 1.0f));
                        const glm::vec3 direction = glm::vec3(inverseModel * glm::vec4(ray.direction, 0.0f));
                        const Ray localRay{origin, direction};
                        float distance = 0.0f;
                        clickedClipboard = rayIntersectsBox(localRay, object.bounds, distance);
                        break;
                    }
                    if (!clickedClipboard && !gameState.paperSliding) {
                        closeClipboard(gameState);
                        playSound(audio, SoundId::ClipboardPutdown);
                    }
                    }
                }
            }
        }
        if (camera.closeClipboardPending) {
            camera.closeClipboardPending = false;
            if (!gameState.paperSliding) {
                closeClipboard(gameState);
                playSound(audio, SoundId::ClipboardPutdown);
            }
        }

        if (screenUIHasMenu(gameState)) deltaTime = 0.0f;
        updateGame(gameState, window, deltaTime, currentTime);
        updatePaperwork(gameState, deltaTime);
        updateRestaurantCustomers(restaurantCustomers, gameState, deltaTime);
        if (restaurantCustomers.pendingArrivalSounds > 0) {
            playSound(audio, SoundId::CustomerArrive);
            restaurantCustomers.pendingArrivalSounds = 0;
        }
        if (restaurantCustomers.pendingServiceSounds > 0) {
            playSound(audio, SoundId::CustomerServe);
            restaurantCustomers.pendingServiceSounds = 0;
        }
        updateUIController(uiController, gameState, camera, deltaTime);
        if (gameState.clipboardViewState == ClipboardViewState::OnDesk) camera.locked = false;

        int width = 0;
        int height = 0;

        glfwGetFramebufferSize(window, &width, &height);

        if (width == 0 || height == 0) {
            continue;
        }
        if (!screenUIHasMenu(gameState)) {
        if (securityCamera.available()) {
            securityCamera.beginCapture();
            renderRestaurantScene(renderer, restaurantParts,
                                  securityCamera.viewProjection(),
                                  securityCamera.width(), securityCamera.height());
            renderRestaurantCharacters(renderer, customerModels, gameState, employeeParts,
                                       restaurantCustomers, securityCamera.viewProjection());
            if (gameState.sprinklersRunning())
                renderRestaurantSprinklers(renderer, securityCamera.viewProjection(), restaurantCustomers.employeeAnimationTime);
            securityCamera.endCapture();
        }
        }
        const glm::mat4 viewProjection = calculateViewProjection(camera, width, height);
        renderFrame(renderer, parts, interactiveObjects, viewProjection, gameState,
                    width, height, securityCamera.texture());
        renderUIController(uiController, gameState, window, width, height);
        syncLoopingAudio(audio, gameState);

        glfwSwapBuffers(window);
    }
    securityCamera.destroy();
    destroyUIController(uiController);
    shutdownAudio(audio);
    destroyRenderer(renderer);

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
