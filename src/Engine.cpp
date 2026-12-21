/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "EngineCommon.h"

#include "../lib/imgui/imgui.h"
#include "../lib/imgui/imgui_impl_glfw.h"
#include "../lib/imgui/imgui_impl_vulkan.h"
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>

/*
 * Engine.cpp
 * Central lifecycle and top-level renderer orchestration.
 *
 * Design choices:
 * - Hammer owns the Vulkan "happy path" setup as one explicit sequence (initVulkan).
 * - The engine keeps a simple mesh list (`meshes`) and renders it in-order each frame.
 * - Resource ownership is intentionally simple: Hammer owns meshes added to the renderer,
 *   while pipelines/textures/SSBOs/shadow pipelines are owned by the caller.
 */

void Hammer::initVulkan() {
    // Initialization order is dependency-driven (instance -> surface -> device -> swapchain/resources).
    createInstance();
#ifdef ENABLE_VULKAN_VALIDATION_LAYERS
    setupDebugMessenger();
#endif
    createSurface();
    pickPhysicalDevice();
    createLogicalDevice();
    createSwapChain();
    createImageViews();
    createRenderPass();
    createDescriptorSetLayout();
    createCommandPool();
    createDepthResources();
    createFramebuffers();
    createStagingBuffer();
    createUniformBuffers();
    createDescriptorPool();
    createDescriptorSets();
    createCommandBuffers();
    createSyncObjects();
}

void Hammer::cleanup() {

    // Wait for all GPU work to finish before destroying resources.
    // This is simple and safe, but it blocks (a full idle stall).
    vkDeviceWaitIdle(device);

    // Hammer owns meshes registered in the render list, so cleanup deletes them.
    for (HammerMesh* mesh : meshes) {
        delete mesh;
    }
    meshes.clear();

    // Engine-owned light SSBO.
    if (lightSSBO != nullptr) {
        delete lightSSBO;
        lightSSBO = nullptr;
    }

    // Pre-pass hooks (for example HammerRasterShadowPipeline) are owned by the
    // user and must be destroyed before cleanup() reaches this point.
    prePasses.clear();

    if(useImGui){
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();

        vkDestroyDescriptorPool(device, imguiPool, nullptr);
    }

    cleanupSwapChain();

    vkDestroyRenderPass(device, renderPass, nullptr);

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        vkDestroyBuffer(device, uniformBuffers[i], nullptr);
        vkFreeMemory(device, uniformBuffersMemory[i], nullptr);
    }

    if (stagingBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        stagingBuffer = VK_NULL_HANDLE;
    }
    if (stagingBufferMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, stagingBufferMemory, nullptr);
        stagingBufferMemory = VK_NULL_HANDLE;
    }


    if (stagingBuffer2 != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, stagingBuffer2, nullptr);
        stagingBuffer2 = VK_NULL_HANDLE;
    }
    if (stagingBuffer2Memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, stagingBuffer2Memory, nullptr);
        stagingBuffer2Memory = VK_NULL_HANDLE;
    }

    vkDestroyDescriptorPool(device, descriptorPool, nullptr);

    vkDestroyDescriptorSetLayout(device, globalSetLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, textureSetLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, SSBOSetLayout, nullptr);

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        vkDestroySemaphore(device, imageAvailableSemaphores[i], nullptr);
        vkDestroyFence(device, inFlightFences[i], nullptr);
    }

    for (size_t i = 0; i < renderFinishedSemaphores.size(); i++) {
        vkDestroySemaphore(device, renderFinishedSemaphores[i], nullptr);
    }

    vkDestroyCommandPool(device, commandPool, nullptr);

    vkDestroyDevice(device, nullptr);

#ifdef ENABLE_VULKAN_VALIDATION_LAYERS
    DestroyDebugUtilsMessengerEXT(instance, debugMessenger, nullptr);
#endif

    vkDestroySurfaceKHR(instance, surface, nullptr);
    vkDestroyInstance(instance, nullptr);

    glfwDestroyWindow(window);

    glfwTerminate();
}

void Hammer::addMeshRenderer(HammerMesh* mesh) {
    meshes.push_back(mesh); // can be easily by passed sinc meshes is a public member of Hammer 
}

size_t Hammer::addLight(const HammerLight& light) {
    if(lights.size() < HAMMER_MAX_SHADOW_MAPS){
        lights.push_back(light);
    return lights.size() - 1;
    }
    throw std::runtime_error("ERROR: Tried adding more lights than the limit " + std::to_string(HAMMER_MAX_SHADOW_MAPS));
    return 0; // We can return anything since we crash right before
}

void Hammer::removeLight(size_t index) {
    if (index >= lights.size() || index < 0) {
        std::cerr << "Warning, trying to remove light with index out of range !!!\n";
        return;
    }
    lights.erase(lights.begin() + static_cast<std::ptrdiff_t>(index));
}

void Hammer::syncLightSSBO() {
    if (lights.empty()) {
        std::cerr << "Hammer::syncLightSSBO(): lights are empty !!! Please report this to the upstream repo.\n";
        return;
    }

    VkDeviceSize bufferSize = static_cast<VkDeviceSize>(sizeof(HammerLight) * lights.size());
    if (lightSSBO == nullptr) {
        lightSSBO = new HammerSSBO(this, lights.data(), bufferSize);
        return;
    }

    // Always refresh contents so mutations through getLight() are visible to shaders.
    // HammerSSBO::updateData() will reallocate if the buffer grew, but will cause a lil performance drop.
    lightSSBO->updateData(lights.data(), bufferSize);

    // TODO: fix the performance drop here
}

HammerLight* Hammer::getLight(size_t index) {
    if (index >= lights.size() || index < 0) {
        std::cerr << "Hammer::getLight(size_t index): index was under 0 or over lights.size !!!\n";
        return nullptr;
    }
    return &lights[index];
}

const HammerLight* Hammer::getLight(size_t index) const {
    if (index >= lights.size()) return nullptr; // TODO: add bettre check like above
    return &lights[index];
}

void Hammer::addPrePass(HammerPrePass* pass) {
    if (pass == nullptr) return;
    if (std::find(prePasses.begin(), prePasses.end(), pass) != prePasses.end()) return;
    prePasses.push_back(pass);
}

void Hammer::removePrePass(HammerPrePass* pass) {
    prePasses.erase(std::remove(prePasses.begin(), prePasses.end(), pass), prePasses.end());
}

void Hammer::removeMeshRenderer(int index){
    if (index < 0 || static_cast<size_t>(index) >= meshes.size()) {
        std::cerr << "Warning, trying to remove mesh from renderer with index out of range !!!\n";
        return;
    }
    // Swap-remove avoids shifting the vector, but it changes mesh draw order.
    // That tradeoff is fine for this engine's simple renderer, but callers should not rely on order.
    std::swap(meshes[index], meshes.back());
    HammerMesh* deleteMeshPtr = meshes.back();
    meshes.pop_back();
    delete deleteMeshPtr;
}
