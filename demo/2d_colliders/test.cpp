/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "../../include/Hammer/Hammer.h"
#include "../../include/Hammer/HammerRect.h"
#include "../../lib/imgui/imgui.h"
#include "../../lib/imgui/imgui_impl_glfw.h"
#include "../../lib/imgui/imgui_impl_vulkan.h"
#include <glm/ext/vector_float3.hpp>
#include <vector>
#include <string>
#include <glm/glm.hpp>


int main() {
    HammerInfo info {
        .isFullscreen = false,
        .windowWidth = 1000,
        .windowHeight = 1000,
        .windowName = "Hammer",
        .maxTextures = 1000,
        .mouseLock = false,
        .cameraSpeed = 0.1f,
        .renderDistance = 16.0f,
        .stagingBufferSize = 1024*1024*16,
        .FPSTarget = 60.0f,
    };

    Hammer* Engine = new Hammer(info);
    Engine->initWindow();
    Engine->initVulkan();
    Engine->InitImgui();

    HammerTexture* mainTexture = new HammerTexture(Engine, "textures/texture.png", HammerTextureFilter::Nearest);

    HammerRectSquareF squareA{0.0f, 2.0f, 1.0f, 1.0f};
    HammerRectSquareF squareB{-2.0f, -2.0f, 1.0f, 1.0f};

    auto getVertices = [&]() {
        return std::vector<Vertex>{
            {{-0.5f, -0.5f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0000f, 0.0625f}},
            {{ 0.5f, -0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0625f, 0.0625f}},
            {{ 0.5f,  0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0625f, 0.0000f}},
            {{-0.5f,  0.5f, 0.0f}, {1.0f, 1.0f, 0.0f}, {0.0000f, 0.0000f}}
        };
    };

    std::vector<uint32_t> localIndices = { 0, 1, 2, 2, 3, 0 };

    std::string vShader = "shaders/vert.spv";
    std::string fShader = "shaders/frag.spv";

    HammerPipeline* mainPipeline = new HammerPipeline(Engine, vShader, fShader, false, true, nullptr, nullptr, nullptr);
    
    HammerMesh* meshA = new HammerMesh(Engine, mainPipeline, mainTexture, getVertices(), localIndices);
    HammerMesh* meshB = new HammerMesh(Engine, mainPipeline, mainTexture, getVertices(), localIndices);

    meshA->position = glm::vec3(squareA.getCenter().x, squareA.getCenter().y, 0.0f);
    meshB->position = glm::vec3(squareB.getCenter().x, squareB.getCenter().y, 0.0f);

    Engine->meshes.push_back(meshA);
    Engine->meshes.push_back(meshB);

    Engine->drawPassStart();
    while (!glfwWindowShouldClose(Engine->window)) {
        Engine->updateFrameTimeStart();

        Engine->sleepForTargetFrameRate();

        if (glfwGetKey(Engine->window, GLFW_KEY_I) == GLFW_PRESS) { squareA.y += 0.1f; }
        if (glfwGetKey(Engine->window, GLFW_KEY_K) == GLFW_PRESS) { squareA.y -= 0.1f; }
        if (glfwGetKey(Engine->window, GLFW_KEY_J) == GLFW_PRESS) { squareA.x -= 0.1f; }
        if (glfwGetKey(Engine->window, GLFW_KEY_L) == GLFW_PRESS) { squareA.x += 0.1f; }

        if (glfwGetKey(Engine->window, GLFW_KEY_W) == GLFW_PRESS) { squareB.y += 0.1f; }
        if (glfwGetKey(Engine->window, GLFW_KEY_S) == GLFW_PRESS) { squareB.y -= 0.1f; }
        if (glfwGetKey(Engine->window, GLFW_KEY_A) == GLFW_PRESS) { squareB.x -= 0.1f; }
        if (glfwGetKey(Engine->window, GLFW_KEY_D) == GLFW_PRESS) { squareB.x += 0.1f; }

        meshA->position = glm::vec3(squareA.getCenter().x, squareA.getCenter().y, 0.0f);
        meshB->position = glm::vec3(squareB.getCenter().x, squareB.getCenter().y, 0.0f);

        bool colliding = squareA.HammerRectCollideSquareF(squareB);

        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("2D Collision");
        ImGui::Text("FPS: %d", Engine->FPS);
        ImGui::Text("Colliding: %s", colliding ? "Yes" : "No");
        ImGui::End();

        ImGui::Render();

        Engine->drawFrame();

        Engine->updateFrameTimeEnd();
    }
    Engine->drawPassEnd();

    delete mainTexture;
    delete mainPipeline;
    
    Engine->cleanup();

    delete Engine;

    return EXIT_SUCCESS;
}
