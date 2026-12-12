/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "../../include/Hammer/Hammer.h"
#include <GLFW/glfw3.h>
#include <vector>
#include <string>
#include <glm/glm.hpp>
#include <iostream>



int main() {
    HammerInfo info {
        .isFullscreen = false,
        .windowWidth = 1000,
        .windowHeight = 1000,
        .windowName = "Hammer - 3D Lighting + Shadows",
        .maxTextures = 1000, // what ever you want really
        .mouseLock = false,
        .cameraSpeed = 0.5f,
        .renderDistance = 256.0f,
        .stagingBufferSize = 1024*1024*16,
        .FPSTarget = 60.0f,
    };

    Hammer* Engine = new Hammer(info);
    Engine->initWindow();
    Engine->initVulkan();

    // Create the shadow pipeline (depth-only pass + shadow map resources).
    // Must be created after initVulkan() and before pipelines that sample the shadow map.
    // The engine owns and destroys this pipeline during cleanup().
    HammerRasterShadowPipeline* shadowPipeline = new HammerRasterShadowPipeline(
        Engine,
        "shaders/shadow_vert.spv",
        false, // wireframeMode
        true,  // triangleRender2SideMode (no culling for shadow casters)
        4096   // shadow map resolution
    );

    Engine->cameraPosition = glm::vec3(8.0f, 8.0f, 16.0f);
    Engine->cameraFront = glm::normalize(glm::vec3(-0.3f, -0.4f, -1.0f));

    std::string vPath = "shaders/vert.spv";
    std::string fPath = "shaders/frag.spv";

    // Set 3 is the user light SSBO. The array size is chosen by the user;
    // Hammer does not impose a fixed maximum light count.
    struct SceneLights {
        HammerLight lights[2];
    };

    SceneLights sceneLights{};
    sceneLights.lights[0].ambientLightColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.12f);
    sceneLights.lights[0].lightPosition = glm::vec3(5.0f, 8.0f, 5.0f);
    sceneLights.lights[0].lightColor = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);

    // A second, dimmer and cooler light to show off user-defined light arrays.
    sceneLights.lights[1].ambientLightColor = glm::vec4(0.0f);
    sceneLights.lights[1].lightPosition = glm::vec3(-6.0f, 5.0f, -4.0f);
    sceneLights.lights[1].lightColor = glm::vec4(0.25f, 0.35f, 0.6f, 0.7f);

    VkDeviceSize lightBufferSize = sizeof(SceneLights);
    HammerSSBO* lightSSBO = new HammerSSBO(Engine, &sceneLights, lightBufferSize);

    // Set 4 is a generic user SSBO. This demo only uses it for a simple tint,
    // but it can hold anything (RTS unit data, material parameters, ...).
    struct UserData { // this is just the color of the color
        alignas(16) glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
    };

    UserData userData{};
    HammerSSBO* userSSBO = new HammerSSBO(Engine, &userData, sizeof(UserData));

    // Constructor order for SSBOs: generic set 4 first, then user lights for set 3.
    HammerPipeline* mainPipeline = new HammerPipeline(Engine, vPath, fPath, false, true, userSSBO, lightSSBO);

    HammerModel model("model/teapotFixed.obj");

    // Allocate textures
    HammerTexture* dirtTexture = new HammerTexture(Engine, "textures/texture.png", HammerTextureFilter::Nearest);
    HammerTexture* whiteTexture = new HammerTexture(Engine, "textures/white.png", HammerTextureFilter::Nearest);

    // Shadow-casting teapot
    HammerMesh* myMesh1 = new HammerMesh(Engine, mainPipeline, dirtTexture, model.vertexData, model.indexData);
    myMesh1->position = glm::vec3(0.0f, 0.0f, 0.0f);
    myMesh1->castShadow = true;      // this object writes into the shadow map
    myMesh1->receiveShadow = true;   // this object samples the shadow map
    Engine->meshes.push_back(myMesh1);

    // Note: normals point up (+Y) so the light affects it.
    std::vector<Vertex> groundVertices = {
        {{-20.0f, -1.5f, -20.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{ 20.0f, -1.5f, -20.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{ 20.0f, -1.5f,  20.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},
        {{-20.0f, -1.5f,  20.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},
    };
    std::vector<uint32_t> groundIndices = {0, 1, 2, 2, 3, 0};
    HammerMesh* ground = new HammerMesh(Engine, mainPipeline, whiteTexture, groundVertices, groundIndices);
    ground->castShadow = false;      // usually the ground doesn't need to cast onto itself
    ground->receiveShadow = true;    // but it should receive shadows
    Engine->meshes.push_back(ground);

    HammerAsyncLogger logger;

    bool movingLight = true;
    bool shadowsOn = true;
    bool key1Prev = false, key2Prev = false, key3Prev = false, keyLPrev = false;

    Engine->drawPassStart();
    while (!glfwWindowShouldClose(Engine->window)) {
        Engine->updateFrameTimeStart();
        Engine->sleepForTargetFrameRate();

        static auto startTime = std::chrono::high_resolution_clock::now();
        auto currentTime = std::chrono::high_resolution_clock::now();
        float time = std::chrono::duration<float, std::chrono::seconds::period>(currentTime - startTime).count();
        
        if (movingLight) {
            float radius = 8.0f;
            sceneLights.lights[0].lightPosition = glm::vec3(
                radius * cos(time),
                8.0f + 2.0f * sin(time * 0.7f),
                radius * sin(time)
            );
        }

        // Update shadow matrix to follow the light (directional/spot-like orthographic projection).
        // The target is the scene center; ortho size covers the demo scene.
        shadowPipeline->updateLightMatrix(
            sceneLights.lights[0].lightPosition, // light position
            glm::vec3(0.0f, 0.0f, 0.0f),   // look-at target
            20.0f,                         // ortho half-size
            0.1f,                          // near
            60.0f                          // far
        );

        lightSSBO->updateData(&sceneLights, lightBufferSize);

        Engine->updateCameraDefault3D();
        Engine->drawFrame(); 
        Engine->updateFrameTimeEnd();
    }
    Engine->drawPassEnd();

    // Clean up allocated resources
    delete mainPipeline;
    delete dirtTexture;
    delete whiteTexture;
    delete lightSSBO;
    delete userSSBO;
    // meshes (myMesh1, ground) are cleaned up inside Engine::cleanup()

    Engine->cleanup();

    delete Engine;

    return EXIT_SUCCESS;
}
