/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "../../include/Hammer/Hammer.h"
#include <vector>
#include <string>
#include <glm/glm.hpp>



int main() {
    HammerInfo info {
        .isFullscreen = false,
        .windowWidth = 1000,
        .windowHeight = 1000,
        .windowName = "Hammer - 3D Model (glTF)",
        .maxTextures = 1000, // what ever you want really
        .mouseLock = false,
        .cameraSpeed = 1.0f,
        .renderDistance = 16.0f,
        .stagingBufferSize = 1024*1024*16,
        .FPSTarget = 60.0f,
    };

    Hammer* Engine = new Hammer(info);
    Engine->initWindow();
    Engine->initVulkan();

    std::string vPath = "shaders/vert.spv";
    std::string fPath = "shaders/frag.spv";
    
    // Allocate pipeline with new
    HammerPipeline* mainPipeline = new HammerPipeline(Engine, vPath, fPath, false, true, nullptr, nullptr);

    // HammerModelFormat::GLTF covers both containers: .glb (binary) and
    // .gltf (JSON + its buffer files). model/model.glb is a placeholder cube;
    // drop in a real model and point this path at it (adjusting the camera
    HammerModel model("model/model.glb", HammerModelFormat::GLTF);

    // Allocate texture with new
    HammerTexture* dirtTexture = new HammerTexture(Engine, "textures/texture.png", HammerTextureFilter::Nearest);

    // Allocate mesh with new and push the raw pointer to the engine
    HammerMesh* myMesh = new HammerMesh(Engine, mainPipeline, dirtTexture, model.vertexData, model.indexData);
    
    Engine->meshes.push_back(myMesh);

    Engine->drawPassStart();
    while (!glfwWindowShouldClose(Engine->window)) {
        Engine->updateFrameTimeStart();

        Engine->sleepForTargetFrameRate();

        Engine->updateCameraDefault3D();
        
        Engine->drawFrame(); 
        
        Engine->updateFrameTimeEnd();
    }
    Engine->drawPassEnd();

    // Clean up allocated resources
    delete mainPipeline;
    delete dirtTexture;
    // myMesh is cleaned up inside Engine.cleanup() via the loop we added earlier

    Engine->cleanup();

    delete Engine;

    return EXIT_SUCCESS;
}