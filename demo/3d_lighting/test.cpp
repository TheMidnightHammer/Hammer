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

    // Create the shadow pipeline (depth-only pass + one shadow map per light).
    // Must be created after initVulkan() and before pipelines that sample the shadow map.
    // You own it: destroy it before Engine->cleanup().
    HammerRasterShadowPipeline* shadowPipeline = new HammerRasterShadowPipeline(
        Engine,
        "shaders/shadow_vert.spv",
        false, // wireframeMode
        true,  // triangleRender2SideMode (no culling for shadow casters)
        4096   // shadow map resolution
    );

    // Lights are added to a shadow pipeline, not the engine. Each HammerRasterShadowPipeline
    // can hold up to HAMMER_MAX_SHADOW_MAPS lights (one shadow map per light in that pipeline).
    HammerLight whiteLight;
    whiteLight.ambientLightColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.12f);
    whiteLight.lightPosition = glm::vec3(-6.0f, 6.0f, 0.0f);
    whiteLight.lightColor = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    shadowPipeline->addLight(whiteLight);

    HammerLight blueLight;
    blueLight.ambientLightColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.12f);
    blueLight.lightPosition = glm::vec3(6.0f, 6.0f, 0.0f);
    blueLight.lightColor = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
    shadowPipeline->addLight(blueLight);

    // Optional per-light shadow tuning. Defaults are 20 / 0.1 / 100.
    shadowPipeline->setLightTarget(0, glm::vec3(0.0f));
    shadowPipeline->setLightProjection(0, 20.0f, 0.1f, 60.0f);
    shadowPipeline->setLightTarget(1, glm::vec3(0.0f));
    shadowPipeline->setLightProjection(1, 20.0f, 0.1f, 60.0f);

    Engine->cameraPosition = glm::vec3(8.0f, 8.0f, 16.0f);
    Engine->cameraFront = glm::normalize(glm::vec3(-0.3f, -0.4f, -1.0f));

    std::string vPath = "shaders/vert.spv";
    std::string fPath = "shaders/frag.spv";

    // Lights are added to the shadow pipeline (shadowPipeline->addLight) and that
    // pipeline's light SSBO is synced and bound automatically at set 2.
    HammerPipeline* mainPipeline = new HammerPipeline(Engine, vPath, fPath, false, true, nullptr, shadowPipeline);

    HammerModel model("model/teapotFixed.obj", HammerModelFormat::OBJ);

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

    Engine->drawPassStart();
    while (!glfwWindowShouldClose(Engine->window)) {
        Engine->updateFrameTimeStart();
        Engine->sleepForTargetFrameRate();

        static auto startTime = std::chrono::high_resolution_clock::now();
        auto currentTime = std::chrono::high_resolution_clock::now();
        float time = std::chrono::duration<float, std::chrono::seconds::period>(currentTime - startTime).count();
        
        float radius = 8.0f;
        shadowPipeline->getLight(0)->lightPosition = glm::vec3(
            radius * cos(time),
            8.0f + 2.0f * sin(time * 0.7f),
            radius * sin(time)
        );

        // The shadow pipeline syncs its light SSBO each frame, so mutating lights via
        // shadowPipeline->getLight() is all that's needed.

        Engine->updateCameraDefault3D();
        Engine->drawFrame(); 
        Engine->updateFrameTimeEnd();
    }
    Engine->drawPassEnd();

    // Clean up allocated resources. The main pipeline references the shadow
    // set layout, so it must be destroyed before the shadow pipeline.
    delete mainPipeline;
    delete shadowPipeline;
    delete dirtTexture;
    delete whiteTexture;
    // meshes (myMesh1, ground) are cleaned up inside Engine::cleanup()

    Engine->cleanup();

    delete Engine;

    return EXIT_SUCCESS;
}
