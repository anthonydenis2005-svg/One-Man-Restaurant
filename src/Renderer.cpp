#include "Renderer.h"
#include "Camera.h"
#include "Paperwork.h"
#include "ShiftClock.h"
#include "ScreenUI.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <cstdint>
#include <iostream>
#include <limits>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#endif

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

namespace {

GLuint compileShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

    if (success == GL_FALSE) {
        char log[2048] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);

        std::cerr << "Shader compilation failed: " << log << '\n';
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

GLuint createProgram() {
    constexpr const char* vertexSource =
        "#version 330 core\n"
        "layout(location = 0) in vec3 aPosition;\n"
        "layout(location = 1) in vec3 aNormal;\n"
        "layout(location = 2) in vec2 aTexCoord;\n"
        "layout(location = 3) in vec2 aPaperUV;\n"
        "uniform mat4 uViewProjection;\n"
        "uniform mat4 uModel;\n"
        "out vec3 vNormal;\n"
        "out vec2 vPaperUV;\n"
        "out vec2 vTexCoord;\n"
        "out vec3 vOfficePosition;\n"
        "\n"
        "void main() {\n"
        "    vNormal = mat3(uModel) * aNormal;\n"
        "    vPaperUV = aPaperUV;\n"
        "    vTexCoord = aTexCoord;\n"
        "    vOfficePosition = aPosition;\n"
        "    gl_Position = uViewProjection * uModel * vec4(aPosition, 1.0);\n"
        "}\n";

    constexpr const char* fragmentSource =
        "#version 330 core\n"
        "in vec3 vNormal;\n"
        "in vec2 vTexCoord;\n"
        "in vec2 vPaperUV;\n"
        "in vec3 vOfficePosition;\n"
        "uniform vec3 uColor;\n"
        "uniform sampler2D uBaseTexture;\n"
        "uniform int uHasTexture;\n"
        "uniform int uOverridePaper;\n"
        "uniform int uUnlitScreen;\n"
        "uniform int uAlarmActive;\n"
        "uniform float uAlarmPulse;\n"
        "uniform int uPaperCheckedMask;\n"
        "uniform int uPaperStampMode;\n"
        "uniform int uClockBase;\n"
        "uniform float uOfficeGlow;\n"
        "uniform int uSprinklerPass;\n"
        "uniform vec2 uClockCenter;\n"
        "uniform float uClockRadius;\n"
        "out vec4 fragColor;\n"
        "float segmentDistance(vec2 p, vec2 a, vec2 b) {\n"
        "    vec2 v = b - a;\n"
        "    return length(p - (a + clamp(dot(p-a,v) / dot(v,v),0.0,1.0)*v));\n"
        "}\n"
        "\n"
        "void main() {\n"
        "    if (uSprinklerPass != 0) {\n"
        "        fragColor = vec4(.56, .86, 1.0, .62);\n"
        "        return;\n"
        "    }\n"
        "    if (uUnlitScreen != 0) {\n"
        "        fragColor = texture(uBaseTexture, vTexCoord);\n"
        "        return;\n"
        "    }\n"
        "    vec3 lightDirection = normalize(vec3(-0.5, 0.9, 0.6));\n"
        "    float brightness = 0.55 + 0.45 * max(\n"
        "        dot(normalize(vNormal), lightDirection), 0.0\n"
        "    );\n"
        "    vec3 baseColor = uColor;\n"
        "    if (uOverridePaper != 0) {\n"
        "        baseColor = texture(uBaseTexture, vec2(vPaperUV.x, 1.0 - vPaperUV.y)).rgb;\n"
        "    } else if (uHasTexture != 0) {\n"
        "        baseColor *= texture(uBaseTexture, vec2(vTexCoord.x, 1.0 - vTexCoord.y)).rgb;\n"
        "    }\n"
        "    if (uOverridePaper != 0 && 1.0 - vPaperUV.y >= 205.0/1685.0) {\n"
        "        float adjustedV = ((1.0 - vPaperUV.y) - 205.0/1685.0) / (1.0 - 205.0/1685.0);\n"
        "        vec2 grid = vec2(vPaperUV.x*3.0, adjustedV*4.0);\n"
        "        ivec2 cell = ivec2(clamp(floor(grid), vec2(0.0), vec2(2.0,3.0)));\n"
        "        int slot = cell.y * 3 + cell.x;\n"
        "        vec2 q = fract(grid);\n"
        "        if (slot < 9 && ((uPaperCheckedMask & (1 << slot)) != 0)) {\n"
        "            float d = min(segmentDistance(q, vec2(.32,.50), vec2(.44,.62)),\n"
        "                          segmentDistance(q, vec2(.44,.62), vec2(.68,.32)));\n"
        "            baseColor = mix(baseColor, vec3(.08,.23,.14), 1.0-smoothstep(.020,.052,d));\n"
        "        }\n"
        "        if (slot == 11) {\n"
        "            float distanceToCenter = length((q - vec2(.5)) * vec2(1.0, 0.85));\n"
        "            float ring = 1.0 - smoothstep(.015, .039, abs(distanceToCenter-.245));\n"
        "            float cross = min(abs(q.x - .5),abs(q.y - .5));\n"
        "            float ink = max(ring, (1.0-smoothstep(.015,.040,cross)) * (1.0-smoothstep(.13,.23,distanceToCenter)));\n"
        "            float strength = uPaperStampMode == 2 ? .80 : .30;\n"
        "            baseColor = mix(baseColor, vec3(.56,.09,.09), ink * strength);\n"
        "        }\n"
        "    }\n"
        "    if (uClockBase != 0) {\n"
        "        vec2 d = vOfficePosition.xy - uClockCenter;\n"
        "        float r = length(d) / max(uClockRadius, .0001);\n"
        "        float ring = smoothstep(.84, .92, r);\n"
        "        baseColor = mix(vec3(.20,.21,.22), vec3(.91,.88,.80), ring);\n"
        "        float mark = abs(sin(6.0 * atan(d.x, d.y)));\n"
        "        if (r >= .73 && r <= .82 && mark < .060) baseColor = vec3(.95,.92,.84);\n"
        "    }\n"
        "    if (uAlarmActive != 0) {\n"
        "        baseColor = mix(baseColor, vec3(1.0, 0.1, 0.1), 0.5 * uAlarmPulse);\n"
        "    }\n"
        "    fragColor = vec4(baseColor * brightness + uOfficeGlow * sqrt(max(baseColor, vec3(0.0))), 1.0);\n"
        "}\n";

    const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexSource);

    if (!vertex) {
        return 0;
    }

    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);

    if (!fragment) {
        glDeleteShader(vertex);
        return 0;
    }

    const GLuint program = glCreateProgram();

    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);

    if (success == GL_FALSE) {
        char log[2048] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);

        std::cerr << "Shader linking failed: " << log << '\n';
        glDeleteProgram(program);
        return 0;
    }

    return program;
}

#ifdef _WIN32
bool decodePngWithWic(
    const std::vector<unsigned char>& png,
    std::vector<unsigned char>& rgba,
    unsigned int& width,
    unsigned int& height
) {
    const HRESULT comStatus = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitializeCom = SUCCEEDED(comStatus);

    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    bool success = false;

    do {
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
            CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) break;
        if (FAILED(factory->CreateStream(stream == nullptr ? &stream : nullptr))) break;
        if (png.size() > static_cast<size_t>(std::numeric_limits<DWORD>::max())) break;
        if (FAILED(stream->InitializeFromMemory(
            const_cast<BYTE*>(png.data()), static_cast<DWORD>(png.size())))) break;
        if (FAILED(factory->CreateDecoderFromStream(stream, nullptr,
            WICDecodeMetadataCacheOnLoad, &decoder))) break;
        if (FAILED(decoder->GetFrame(0, &frame))) break;
        if (FAILED(factory->CreateFormatConverter(&converter))) break;
        if (FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, nullptr, 0.0,
            WICBitmapPaletteTypeCustom))) break;
        UINT w = 0, h = 0;
        if (FAILED(converter->GetSize(&w, &h)) || w == 0 || h == 0) break;
        if (static_cast<uint64_t>(w) * h * 4 > std::numeric_limits<UINT>::max()) break;
        rgba.resize(static_cast<size_t>(w) * h * 4);
        if (FAILED(converter->CopyPixels(nullptr, w * 4,
            static_cast<UINT>(rgba.size()), rgba.data()))) break;
        width = w;
        height = h;
        success = true;
    } while (false);

    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    if (uninitializeCom) CoUninitialize();
    return success;
}
#endif

}

namespace {
std::string visibleTextName;

bool isOverlayText(const std::string& name) {
    return name.size() >= 4 && name.compare(name.size() - 4, 4, "Text") == 0;
}
}

void spawnText(const std::string& modelName) {
    visibleTextName = modelName;
}

void hideText() {
    visibleTextName.clear();
}

bool initializeRenderer(
    RendererState& renderer,
    const std::vector<float>& vertices,
    const std::vector<TextureImage>& images,
    const std::filesystem::path& modelPath
) {
    renderer.textures.resize(images.size(), 0);
    for (size_t i = 0; i < images.size(); ++i) {
        std::vector<unsigned char> pixels = images[i].rgbaPixels;
        unsigned int textureWidth = images[i].width;
        unsigned int textureHeight = images[i].height;
#ifdef _WIN32
        if (pixels.empty() && !images[i].encodedBytes.empty() &&
            !decodePngWithWic(images[i].encodedBytes, pixels, textureWidth, textureHeight)) {
            std::cerr << "Failed to decode embedded texture " << i << ".\n";
            continue;
        }
#else
        if (!images[i].encodedBytes.empty()) {
            std::cerr << "Embedded image decoding requires Windows WIC in this version.\n";
        }
#endif
        if (pixels.empty() || !textureWidth || !textureHeight) continue;
        GLuint& texture = renderer.textures[i];
        glGenTextures(1, &texture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
            static_cast<GLsizei>(textureWidth),
            static_cast<GLsizei>(textureHeight), 0,
            GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glGenerateMipmap(GL_TEXTURE_2D);
#ifdef OMR_VERBOSE_LOGS
        std::cout << "Loaded embedded texture " << i << " ("
                  << textureWidth << "x" << textureHeight << ").\n";
#endif
    }

    const std::filesystem::path textureRoot = modelPath.parent_path().parent_path() / "textures";
    std::filesystem::path clipboardDirectory = textureRoot / "Clipboard";
    if (!std::filesystem::is_directory(clipboardDirectory)) {
        clipboardDirectory = textureRoot / "clipboard";
    }
    if (std::filesystem::is_directory(clipboardDirectory)) {
        std::vector<std::filesystem::path> files;
        for (const auto& item : std::filesystem::directory_iterator(clipboardDirectory)) {
            if (!item.is_regular_file()) continue;
            std::string extension = item.path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (extension == ".png") files.push_back(item.path());
        }
        std::sort(files.begin(), files.end());
        for (const auto& filePath : files) {
#ifdef _WIN32
            std::ifstream stream(filePath, std::ios::binary);
            if (!stream) continue;
            std::vector<unsigned char> png(
                (std::istreambuf_iterator<char>(stream)),
                std::istreambuf_iterator<char>()
            );
            std::vector<unsigned char> rgba;
            unsigned int w = 0, h = 0;
            if (png.empty() || !decodePngWithWic(png, rgba, w, h)) {
                std::cerr << "Could not read paper texture: " << filePath.string() << '\n';
                continue;
            }
            GLuint texture = 0;
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
                         static_cast<GLsizei>(w), static_cast<GLsizei>(h),
                         0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glGenerateMipmap(GL_TEXTURE_2D);
            renderer.paperTextures.push_back(texture);
            renderer.paperTextureNames.push_back(filePath.filename().string());
#endif
        }
    }
#ifdef OMR_VERBOSE_LOGS
    std::cout << "Loaded " << renderer.paperTextures.size() << " clipboard PNG textures.\n";
#endif

    glEnable(GL_DEPTH_TEST);

    const GLuint program = createProgram();

    if (!program) {
        return false;
    }

    renderer.program = program;
    GLuint& vao = renderer.vao;
    GLuint& vbo = renderer.vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);

    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
        vertices.data(),
        GL_STATIC_DRAW
    );

    glVertexAttribPointer(
        0, 3, GL_FLOAT, GL_FALSE,
        10 * sizeof(float), nullptr
    );
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(
        1, 3, GL_FLOAT, GL_FALSE,
        10 * sizeof(float),
        reinterpret_cast<const void*>(3 * sizeof(float))
    );
    glEnableVertexAttribArray(1);

    glVertexAttribPointer(
        2, 2, GL_FLOAT, GL_FALSE,
        10 * sizeof(float),
        reinterpret_cast<const void*>(6 * sizeof(float))
    );
    glEnableVertexAttribArray(2);

    glVertexAttribPointer(
        3, 2, GL_FLOAT, GL_FALSE,
        10 * sizeof(float),
        reinterpret_cast<const void*>(8 * sizeof(float))
    );
    glEnableVertexAttribArray(3);

    glBindVertexArray(0);

    renderer.viewProjectionLocation =
        glGetUniformLocation(program, "uViewProjection");

    renderer.modelLocation = glGetUniformLocation(program, "uModel");
    renderer.paperOverrideLocation = glGetUniformLocation(program, "uOverridePaper");
    renderer.colorLocation =
        glGetUniformLocation(program, "uColor");
    renderer.texturedLocation =
        glGetUniformLocation(program, "uHasTexture");
    renderer.textureLocation =
        glGetUniformLocation(program, "uBaseTexture");
    renderer.unlitScreenLocation = glGetUniformLocation(program, "uUnlitScreen");
    renderer.sprinklerPassLocation = glGetUniformLocation(program, "uSprinklerPass");
    glGenVertexArrays(1, &renderer.sprinklerVAO);
    glGenBuffers(1, &renderer.sprinklerVBO);
    glBindVertexArray(renderer.sprinklerVAO);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.sprinklerVBO);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    renderer.coolingTexture = createClimateDisplayTexture("COOLING", 11, 92, 209);
    renderer.heatingTexture = createClimateDisplayTexture("HEATING", 194, 26, 14);
    return true;
}

glm::mat4 clipboardModelTransform(const BoundingBox& originalBounds, float progress) {
    const glm::vec3 originalCenter =
        (originalBounds.min + originalBounds.max) * 0.5f;

    const float t = std::clamp(progress, 0.0f, 1.0f);
    const float eased = t * t * (3.0f - 2.0f * t);

    const glm::vec3 cameraPosition = getCameraPosition();

    const float yaw = glm::radians(kInitialCameraYaw);
    const float pitch = glm::radians(kInitialCameraPitch);

    const glm::vec3 forward(
        std::cos(yaw) * std::cos(pitch),
        std::sin(pitch),
        std::sin(yaw) * std::cos(pitch)
    );

    const glm::mat4 view = glm::lookAt(
        cameraPosition,
        cameraPosition + glm::normalize(forward),
        glm::vec3(0.0f, 1.0f, 0.0f)
    );

    const glm::mat4 cameraTransform = glm::inverse(view);

    const glm::vec3 destination = glm::vec3(
        cameraTransform * glm::vec4(0.0f, -0.03f, -1.30f, 1.0f)
    );

    const glm::vec3 center =
        glm::mix(originalCenter, destination, eased);

    const glm::quat targetRotation =
        glm::quat_cast(glm::mat3(cameraTransform)) *
        glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

    const glm::quat rotation = glm::slerp(
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        targetRotation,
        eased
    );

    const float scale = glm::mix(1.0f, 1.85f, eased);

    glm::mat4 model = glm::translate(glm::mat4(1.0f), center);
    model *= glm::mat4_cast(rotation);
    model = glm::scale(model, glm::vec3(scale));

    return glm::translate(model, -originalCenter);
}

namespace {

const Part* findDeskPaperPart(const std::vector<Part>& parts) {
    for (const Part& part : parts)
        if (part.name == "Paper.001") return &part;
    return nullptr;
}

glm::mat4 submittedPaperSlideTransform(const Part& source, const Part& deskPaper,
                                       const glm::mat4& raisedClipboard, float progress) {
    const float t = std::clamp(progress, 0.0f, 1.0f);
    const float eased = t*t*(3.0f-2.0f*t);
    const glm::vec3 start = glm::vec3(raisedClipboard * glm::vec4(source.center, 1.0f));
    const glm::vec3 destination = deskPaper.center + glm::vec3(0.0f, 0.008f, 0.0f);
    const float startScale = 1.85f;
    const glm::quat raisedRotation = glm::normalize(glm::quat_cast(
        glm::mat3(raisedClipboard) / startScale));
    const glm::quat deskRotation(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::translate(glm::mat4(1.0f), glm::mix(start, destination, eased)) *
           glm::mat4_cast(glm::slerp(raisedRotation, deskRotation, eased)) *
           glm::scale(glm::mat4(1.0f), glm::vec3(glm::mix(startScale, 1.0f, eased))) *
           glm::translate(glm::mat4(1.0f), -source.center);
}

}

void renderFrame(
    const RendererState& renderer,
    const std::vector<Part>& parts,
    const std::vector<InteractiveObject>& interactiveObjects,
    const glm::mat4& viewProjection,
    const GameState& gameState, int width, int height,
    GLuint monitorTexture
) {
    const Part* deskPaper = findDeskPaperPart(parts);
    glm::mat4 clipboardModel(1.0f);
    if (gameState.clipboardViewState != ClipboardViewState::OnDesk) {
        for (const InteractiveObject& object : interactiveObjects) {
            if (object.name != "Clipboard") continue;
            clipboardModel = clipboardModelTransform(object.bounds, gameState.clipboardProgress);
            break;
        }
    }

    const GLuint program = renderer.program;
    const GLuint vao = renderer.vao;
    const GLint viewProjectionLocation = renderer.viewProjectionLocation;
    const GLint colorLocation = renderer.colorLocation;
    const GLint texturedLocation = renderer.texturedLocation;
    const GLint textureLocation = renderer.textureLocation;
    const GLint clockBaseLocation = glGetUniformLocation(program, "uClockBase");
    const GLint clockCenterLocation = glGetUniformLocation(program, "uClockCenter");
    const GLint clockRadiusLocation = glGetUniformLocation(program, "uClockRadius");

    glViewport(0, 0, width, height);

    if (gameState.alarmActive) {
        float redPulse = 0.5f + 0.5f * std::sin(static_cast<float>(glfwGetTime()) * 10.0f);
        glClearColor(redPulse, 0.10f, 0.10f, 1.0f);
    }
    else {
        glClearColor(0.10f, 0.13f, 0.17f, 1.0f);
    }

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glUseProgram(program);

    glUniformMatrix4fv(
        viewProjectionLocation,
        1,
        GL_FALSE,
        glm::value_ptr(viewProjection)
    );

    const GLint alarmActiveLocation = glGetUniformLocation(program, "uAlarmActive");
    const GLint alarmPulseLocation = glGetUniformLocation(program, "uAlarmPulse");
    const float alarmPulse = 0.5f + 0.5f * std::sin(static_cast<float>(glfwGetTime()) * 10.0f);
    glUniform1i(alarmActiveLocation, gameState.alarmActive ? 1 : 0);
    glUniform1f(alarmPulseLocation, alarmPulse);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(textureLocation, 0);
    glBindVertexArray(vao);

    glm::vec3 textCenter(0.0f);
    float textWidth = 0.0f;
    int textPartCount = 0;
    for (const Part& part : parts) {
        if (isOverlayText(part.name) && part.name == visibleTextName) {
            textCenter += part.center;
            textWidth = std::max(textWidth, part.modelWidth);
            ++textPartCount;
        }
    }

    glm::mat4 textModel(1.0f);
    if (textPartCount > 0) {
        textCenter /= static_cast<float>(textPartCount);

        const float yaw = glm::radians(kInitialCameraYaw);
        const float pitch = glm::radians(kInitialCameraPitch);
        const glm::vec3 forward(
            std::cos(yaw) * std::cos(pitch),
            std::sin(pitch),
            std::sin(yaw) * std::cos(pitch)
        );
        const glm::mat4 cameraWorld = glm::inverse(glm::lookAt(
            getCameraPosition(),
            getCameraPosition() + glm::normalize(forward),
            glm::vec3(0.0f, 1.0f, 0.0f)
        ));

        const float textScale = 0.65f / std::max(0.000001f, textWidth);
        textModel =
            cameraWorld *
            glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.03f, -1.05f)) *
            glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(textScale)) *
            glm::translate(glm::mat4(1.0f), -textCenter);
    }

    const auto door = std::find_if(parts.begin(), parts.end(), [](const Part& part) {
        return part.name == "BreakerPanelDoor";
    });
    const glm::mat4 doorModel = door == parts.end() ? glm::mat4(1.0f)
        : breakerDoorTransform(door->objectOrigin, gameState.breakerDoorAngle);
    const GLint glowLocation = glGetUniformLocation(program, "uOfficeGlow");
    GLuint climateTexture = 0;
    if (gameState.climateDisplay == ClimateDisplay::Cooling)
        climateTexture = renderer.coolingTexture;
    else if (gameState.climateDisplay == ClimateDisplay::Heating)
        climateTexture = renderer.heatingTexture;
    const bool phoneBlinkOn = gameState.phoneTimeLeft > 0.0f &&
        std::fmod(gameState.phoneTimeLeft, 0.75f) >= 0.30f;

    for (const Part& part : parts) {
        const bool animatedClipboard = part.interactiveName == "Clipboard" &&
            gameState.clipboardViewState != ClipboardViewState::OnDesk;

        if (isOverlayText(part.name) && part.name != visibleTextName) {
            continue;
        }
        if (part.isClipboardPaper && !gameState.paperSliding &&
            gameState.activePaperIndex >= gameState.paperSheets.size()) {
            continue;
        }

        glm::mat4 model = animatedClipboard ? clipboardModel : glm::mat4(1.0f);
        if (part.isClipboardPaper && gameState.paperSliding && deskPaper) {
            model = submittedPaperSlideTransform(part, *deskPaper, clipboardModel,
                                                  gameState.paperSlideProgress);
        }
        if (isOverlayText(part.name) && textPartCount > 0) {
            model = textModel;
        }
        if (part.name == "ClockHour" || part.name == "ClockMinute") {
            model = clockHandTransform(part, gameState, part.name == "ClockHour");
        }

        if (part.interactiveName == "BreakerPanelDoor")
            model = doorModel;

        const bool poweredRocker =
            (part.name == "SodaMachineSwitch" && !gameState.customers.sodaMachineOff) ||
            (part.name == "AlcoholDispenserSwitch" && !gameState.customers.beerTapOff);
        if (poweredRocker) {
            model = glm::translate(model, part.objectOrigin);
            model = glm::rotate(model, glm::radians(26.0f), glm::vec3(0, 0, 1));
            model = glm::translate(model, -part.objectOrigin);
        }
        float glow = poweredRocker ? 0.56f : 0.0f;
        if (part.name == "Red_Indicator_Light" && phoneBlinkOn)
            glow = 1.15f;
        if (part.name == "Alarm_Light" && gameState.alarmActive)
            glow = alarmPulse * 0.75f;
        glUniform1f(glowLocation, glow);

        glUniformMatrix4fv(
            renderer.modelLocation,
            1,
            GL_FALSE,
            glm::value_ptr(model)
        );

        GLuint texture = 0;
        if (part.baseColorTextureIndex >= 0 &&
            static_cast<size_t>(part.baseColorTextureIndex) < renderer.textures.size()) {
            texture = renderer.textures[part.baseColorTextureIndex];
        }

        const bool overridePaper = part.isClipboardPaper &&
            gameState.selectedPaperTexture >= 0 &&
            static_cast<size_t>(gameState.selectedPaperTexture) < renderer.paperTextures.size();

        if (overridePaper) {
            texture = renderer.paperTextures[gameState.selectedPaperTexture];
        }

        const bool isCameraScreen =
            (part.name == "CameraScreen" || part.interactiveName == "CameraScreen") && monitorTexture != 0;
        const bool isClimateScreen = part.name == "Temperature_Text_Plane" && climateTexture != 0;
        if (isCameraScreen) texture = monitorTexture;
        if (isClimateScreen) texture = climateTexture;
        glBindTexture(GL_TEXTURE_2D, texture);
        glUniform1i(renderer.unlitScreenLocation, isCameraScreen || isClimateScreen);
        glUniform1i(texturedLocation, texture != 0 ? 1 : 0);
        glUniform1i(renderer.paperOverrideLocation, overridePaper ? 1 : 0);
        int checkedMask = 0;
        int stampMode = 0;
        if (overridePaper && gameState.activePaperIndex < gameState.paperSheets.size()) {
            const PaperSheet& sheet = gameState.paperSheets[gameState.activePaperIndex];
            checkedMask = static_cast<int>(sheet.checkedMask);
            stampMode = sheet.stamped ? 2 : 1;
        }
        glUniform1i(glGetUniformLocation(program, "uPaperCheckedMask"), checkedMask);
        glUniform1i(glGetUniformLocation(program, "uPaperStampMode"), stampMode);
        glUniform1i(clockBaseLocation, part.name == "ClockBase" ? 1 : 0);
        if (part.name == "ClockBase") {
            glUniform2f(clockCenterLocation, part.center.x, part.center.y);
            glUniform1f(clockRadiusLocation, 0.5f * part.modelWidth);
        }
        glm::vec3 color = part.color;
        if (part.name == "ClockHour")
            color = glm::vec3(0.98f, 0.93f, 0.78f);
        else if (part.name == "ClockMinute")
            color = glm::vec3(0.96f, 0.85f, 0.63f);
        else if (part.name == "BreakerSwitch" && gameState.customers.breakerOff)
            color = glm::vec3(0.92f, 0.19f, 0.17f);
        glUniform3fv(colorLocation, 1, glm::value_ptr(color));
        glDrawArrays(GL_TRIANGLES, part.first, part.count);
    }

    glUniform1f(glowLocation, 0.0f);
    if (deskPaper) {
        glUniform1i(clockBaseLocation, 0);
        const GLint checkedLocation = glGetUniformLocation(program, "uPaperCheckedMask");
        const GLint stampLocation = glGetUniformLocation(program, "uPaperStampMode");
        for (std::size_t i = 0; i < gameState.paperSheets.size(); ++i) {
            const PaperSheet& sheet = gameState.paperSheets[i];
            if (!sheet.stamped || (gameState.paperSliding && i == gameState.activePaperIndex) ||
                sheet.textureIndex < 0 ||
                static_cast<std::size_t>(sheet.textureIndex) >= renderer.paperTextures.size()) continue;
            const glm::mat4 tableTransform = glm::translate(glm::mat4(1.0f),
                                            glm::vec3(0.0f, 0.003f * static_cast<float>(i+1), 0.0f));
            glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE, glm::value_ptr(tableTransform));
            glBindTexture(GL_TEXTURE_2D, renderer.paperTextures[sheet.textureIndex]);
            glUniform1i(renderer.unlitScreenLocation, 0);
            glUniform1i(renderer.texturedLocation, 1);
            glUniform1i(renderer.paperOverrideLocation, 1);
            glUniform1i(checkedLocation, static_cast<int>(sheet.checkedMask));
            glUniform1i(stampLocation, 2);
            glUniform3fv(colorLocation, 1, glm::value_ptr(deskPaper->color));
            glDrawArrays(GL_TRIANGLES, deskPaper->first, deskPaper->count);
        }
    }
}

void destroyRenderer(const RendererState& renderer) {
    const GLuint vbo = renderer.vbo;
    const GLuint vao = renderer.vao;
    const GLuint program = renderer.program;

    for (GLuint texture : renderer.textures) {
        if (texture != 0) glDeleteTextures(1, &texture);
    }

    for (GLuint texture : renderer.paperTextures) {
        if (texture != 0) glDeleteTextures(1, &texture);
    }

    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteVertexArrays(1, &renderer.sprinklerVAO);
    glDeleteBuffers(1, &renderer.sprinklerVBO);
    glDeleteTextures(1, &renderer.coolingTexture);
    glDeleteTextures(1, &renderer.heatingTexture);
    glDeleteProgram(program);
}
void renderRestaurantScene(
    const RendererState& renderer,
    const std::vector<Part>& restaurantParts,
    const glm::mat4& cameraViewProjection,
    int width, int height
) {
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.10f, 0.13f, 0.17f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(renderer.program);
    glUniform1i(glGetUniformLocation(renderer.program, "uAlarmActive"), 0);
    glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE,
                       glm::value_ptr(cameraViewProjection));
    glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE,
                       glm::value_ptr(glm::mat4(1.0f)));
    glUniform1i(renderer.unlitScreenLocation, 0);
    glUniform1i(renderer.paperOverrideLocation, 0);
    glUniform1i(glGetUniformLocation(renderer.program, "uClockBase"), 0);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(renderer.textureLocation, 0);
    glBindVertexArray(renderer.vao);
    for (const Part& part : restaurantParts) {
        GLuint texture = 0;
        if (part.baseColorTextureIndex >= 0 &&
            static_cast<size_t>(part.baseColorTextureIndex) < renderer.textures.size()) {
            texture = renderer.textures[part.baseColorTextureIndex];
        }
        glBindTexture(GL_TEXTURE_2D, texture);
        glUniform1i(renderer.texturedLocation, texture ? 1 : 0);
        glUniform3fv(renderer.colorLocation, 1, glm::value_ptr(part.color));
        glDrawArrays(GL_TRIANGLES, part.first, part.count);
    }
    glBindVertexArray(0);
}


void renderRestaurantSprinklers(const RendererState& renderer,
                                const glm::mat4& cameraViewProjection, float time) {
    constexpr int headsAcross = 5;
    constexpr int headRows = 3;
    constexpr int dropsPerHead = 96;
    std::vector<glm::vec3> spray;
    spray.reserve(headsAcross * headRows * dropsPerHead * 2);
    for (int row = 0; row < headRows; ++row) {
        for (int col = 0; col < headsAcross; ++col) {
            const glm::vec3 head(-5.2f + 2.6f * col, 2.88f, -.95f + 2.35f * row);
            for (int drop = 0; drop < dropsPerHead; ++drop) {
                const float phase = static_cast<float>((drop * 37 + row * 13 + col * 7) % 96) / 96.0f;
                const float speed = .80f + .07f * (drop % 6);
                const float age = std::fmod(time * speed + phase, 1.0f);
                const float angle = glm::radians(22.5f * (drop % 16) + 5.0f * (drop / 16));
                const float spread = .35f + .18f * (drop % 7);
                const float xSpeed = std::cos(angle) * spread;
                const float zSpeed = std::sin(angle) * spread;
                const float tailAge = std::max(0.0f, age - .041f);
                spray.push_back(head + glm::vec3(xSpeed * age, -.38f * age - 2.48f * age * age, zSpeed * age));
                spray.push_back(head + glm::vec3(xSpeed * tailAge,
                    -.38f * tailAge - 2.48f * tailAge * tailAge, zSpeed * tailAge));
            }
        }
    }

    const glm::mat4 model(1.0f);
    glUseProgram(renderer.program);
    glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE,
                       glm::value_ptr(cameraViewProjection));
    glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE, glm::value_ptr(model));
    glUniform1i(renderer.sprinklerPassLocation, 1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindVertexArray(renderer.sprinklerVAO);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.sprinklerVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(spray.size() * sizeof(glm::vec3)),
                 spray.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(spray.size()));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUniform1i(renderer.sprinklerPassLocation, 0);
}

void renderRestaurantCharacters(
    const RendererState& renderer,
    const CustomerModels& customerModels,
    const GameState& game,
    const std::vector<Part>& employeeParts,
    const RestaurantCustomers& customers,
    const glm::mat4& cameraViewProjection,
    bool showSodaHog
) {
    glUseProgram(renderer.program);
    glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE,
                       glm::value_ptr(cameraViewProjection));
    glUniform1i(glGetUniformLocation(renderer.program, "uAlarmActive"), 0);
    glUniform1i(glGetUniformLocation(renderer.program, "uClockBase"), 0);
    glUniform1i(renderer.unlitScreenLocation, 0);
    glUniform1i(renderer.paperOverrideLocation, 0);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(renderer.textureLocation, 0);
    glBindVertexArray(renderer.vao);

    const auto draw = [&](const std::vector<Part>& body, const glm::mat4& model,
                          bool hideOdor, float teethTime) {
        for (const Part& part : body) {
            if (hideOdor && part.name.rfind("Odor_Wisp_", 0) == 0) continue;
            glm::mat4 partModel = model;
            if (teethTime > 0.0f && part.name.rfind("Denture", 0) == 0 && part.name != "Denture_Hand") {
                if (teethTime >= 0.8f) continue;
                const glm::vec3 throwOffset(-0.25f * teethTime,
                    1.25f * teethTime - 2.1f * teethTime * teethTime, -1.9f * teethTime);
                partModel = glm::translate(glm::mat4(1.0f), throwOffset) * model;
            }
            glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE, glm::value_ptr(partModel));
            GLuint texture = 0;
            if (part.baseColorTextureIndex >= 0 &&
                static_cast<std::size_t>(part.baseColorTextureIndex) < renderer.textures.size()) {
                texture = renderer.textures[part.baseColorTextureIndex];
            }
            glBindTexture(GL_TEXTURE_2D, texture);
            glUniform1i(renderer.texturedLocation, texture != 0 ? 1 : 0);
            glUniform3fv(renderer.colorLocation, 1, glm::value_ptr(part.color));
            glDrawArrays(GL_TRIANGLES, part.first, part.count);
        }
    };

    if (!employeeParts.empty()) {
        const float idleBob = 0.018f * std::sin(customers.employeeAnimationTime * 2.2f);
        const glm::mat4 model = glm::translate(glm::mat4(1.0f),
            glm::vec3(1.15f, idleBob, -0.64f));
        draw(employeeParts, model, false, 0.0f);
    }
    for (const RestaurantVisitor& visitor : customers.visitors) {
        if (visitor.kind == CustomerKind::SodaHog && !showSodaHog) continue;
        const float bob = visitor.moving ? 0.07f * std::abs(std::sin(visitor.movementTime * 8.5f)) : 0.0f;
        const float yaw = std::atan2(visitor.direction.x, visitor.direction.z);
        const glm::mat4 model = glm::translate(glm::mat4(1.0f), visitor.position +
                glm::vec3(0.0f, bob, 0.0f)) *
            glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        const auto& parts = customerModels[static_cast<std::size_t>(visitor.kind)];
        const bool hideOdor = visitor.kind == CustomerKind::Smelly && game.customers.smellyCustomerWashed;
        draw(parts.empty() ? customerModels.front() : parts, model, hideOdor, visitor.teethThrowTime);
    }
    glBindVertexArray(0);
}
