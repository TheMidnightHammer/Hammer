/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "../../include/Hammer/Hammer.h"
#include <string>
#include <glm/glm.hpp>


int main() {

    HammerInfo info {
        .isFullscreen = false,
        .windowWidth = 1000,
        .windowHeight = 1000,
        .windowName = "Hammer",
        .maxTextures = 1000, // what ever you want really
        .mouseLock = false,
        .cameraSpeed = 1.0f,
        .renderDistance = 16.0f,
        .stagingBufferSize = 1024*1024*16,
        .FPSTarget = 60.0f,
    };

    Hammer* engine = new Hammer(info);
    engine->initWindow();
    engine->initVulkan();

    std::string vertShader = "shaders/vert.spv";
    std::string fragShader = "shaders/frag.spv";
    HammerPipeline* textPipeline = new HammerPipeline(engine, vertShader, fragShader, false, true, nullptr, nullptr, nullptr);

    HammerFont font(engine, "fonts/Arial.ttf");

    HammerCustomTexture* helloWorldTex = font.createTextPtr(engine, "wow, facy text ? -TheMidnightHammer", 0, 48, 2048, 256, HammerTextureFilter::Linear);
    //                                                                                 X     Y    W     H
    HammerMesh* textMesh = engine->CreateTextQuad(textPipeline, helloWorldTex, 0.0f, 0.0f, 8.0f, 2.0f);

    engine->addMeshRenderer(textMesh);

    engine->drawPassStart();
    while (!glfwWindowShouldClose(engine->window)) {
        engine->updateFrameTimeStart();

        engine->sleepForTargetFrameRate();
        
        engine->drawFrame();

        engine->updateCameraDefault3D();

        engine->updateFrameTimeEnd();
    }
    engine->drawPassEnd();
    
    // Clean up allocated memory instead of .reset()
    delete helloWorldTex;
    delete textPipeline;
    
    engine->cleanup();

    delete engine;

    return EXIT_SUCCESS;
}