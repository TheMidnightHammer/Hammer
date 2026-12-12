/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "EngineCommon.h"

#include <glm/gtc/matrix_transform.hpp>
#include <stdexcept>
#include <array>
#include <vector>
#include <string>
#include <cmath>

HammerRasterShadowPipeline::HammerRasterShadowPipeline(
    Hammer* engine,
    const std::string& vertPath,
    bool wireframeMode,
    bool triangleRender2SideMode,
    uint32_t resolution
    ) : pHammer(engine) {
    if (pHammer == nullptr) {
        throw std::runtime_error("HammerRasterShadowPipeline: Hammer instance is null");
    }
    if (resolution == 0) {
        throw std::runtime_error("HammerRasterShadowPipeline: resolution must be greater than 0");
    }
    if (pHammer->getDevice() == VK_NULL_HANDLE) {
        throw std::runtime_error("HammerRasterShadowPipeline: Vulkan device is not initialized. Call initVulkan() first.");
    }
    if (pHammer->shadowPipeline != nullptr) {
        throw std::runtime_error("HammerRasterShadowPipeline: a shadow pipeline already exists for this Hammer instance");
    }

    shadowMapResolution = resolution;
    lightSpaceMatrix = glm::mat4(1.0f);

    try {
        createResources();
        createPipeline(vertPath, wireframeMode, triangleRender2SideMode);
    } catch (...) {
        destroyResources();
        throw;
    }

    shadowResourcesReady = true;
    shadowsEnabled = true;

    pHammer->registerShadowPipeline(this);
}

HammerRasterShadowPipeline::~HammerRasterShadowPipeline() {
    if (pHammer == nullptr) {
        return;
    }

    if (pHammer->getDevice() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(pHammer->getDevice());
        destroyResources();
    }

    pHammer->unregisterShadowPipeline(this);
}

void HammerRasterShadowPipeline::updateLightMatrix(const glm::vec3& lightPosition,
                                                   const glm::vec3& target,
                                                   float orthoSize,
                                                   float nearPlane,
                                                   float farPlane) {
    // Directional-light style orthographic projection. This is a good default for a
    // lightweight engine and works well with a single shadow map.
    // The caller can update this every frame for a moving light.
    glm::mat4 lightProjection = glm::ortho(-orthoSize, orthoSize, -orthoSize, orthoSize, nearPlane, farPlane);

    // Match Vulkan clip-space Y direction.
    lightProjection[1][1] *= -1.0f;

    // GLM defaults to OpenGL depth range [-1, 1], but Vulkan uses [0, 1].
    // Without this correction, shadow depth comparison is incorrect/clipped.
    const glm::mat4 vulkanDepthFix(
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.5f, 0.0f,
        0.0f, 0.0f, 0.5f, 1.0f
    );
    lightProjection = vulkanDepthFix * lightProjection;

    glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
    // Avoid degenerate up vector if light is directly above/below target.
    glm::vec3 dir = glm::normalize(target - lightPosition);
    if (std::abs(glm::dot(dir, up)) > 0.99f) {
        up = glm::vec3(0.0f, 0.0f, 1.0f);
    }

    glm::mat4 lightView = glm::lookAt(lightPosition, target, up);
    lightSpaceMatrix = lightProjection * lightView;
}

void HammerRasterShadowPipeline::createResources() {
    createRenderPass();
    createSampler();
    createDescriptorSetLayout();

    // Per-frame-in-flight shadow resources (image/view/framebuffer/descriptor set).
    // This avoids updating a descriptor set that may still be in use by a previous frame.
    shadowImages.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    shadowImageMemories.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    shadowImageViews.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    shadowFramebuffers.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    shadowDescriptorSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);

    const VkFormat depthFormat = pHammer->findDepthFormat();

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        pHammer->createImage(
            shadowMapResolution,
            shadowMapResolution,
            1,
            depthFormat,
            VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            shadowImages[i],
            shadowImageMemories[i]
        );

        shadowImageViews[i] = pHammer->createImageView(shadowImages[i], depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT, 1);

        // Transition shadow depth image to the layout expected by both the shadow pass
        // (initialLayout) and the main pass sampler.
        {
            VkCommandBuffer cmd = pHammer->beginSingleTimeCommands();
            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = shadowImages[i];
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            if (pHammer->hasStencilComponent(depthFormat)) {
                barrier.subresourceRange.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
            }
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = 1;
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            vkCmdPipelineBarrier(
                cmd,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                0, 0, nullptr, 0, nullptr, 1, &barrier
            );
            pHammer->endSingleTimeCommands(cmd);
        }

        VkFramebufferCreateInfo framebufferInfo{};
        framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebufferInfo.renderPass = shadowRenderPass;
        framebufferInfo.attachmentCount = 1;
        framebufferInfo.pAttachments = &shadowImageViews[i];
        framebufferInfo.width = shadowMapResolution;
        framebufferInfo.height = shadowMapResolution;
        framebufferInfo.layers = 1;

        if (vkCreateFramebuffer(pHammer->getDevice(), &framebufferInfo, nullptr, &shadowFramebuffers[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create shadow framebuffer!");
        }
    }

    // Allocate and write per-frame descriptor sets.
    std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, shadowSetLayout);
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = pHammer->getDescriptorPool();
    allocInfo.descriptorSetCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    allocInfo.pSetLayouts = layouts.data();

    if (vkAllocateDescriptorSets(pHammer->getDevice(), &allocInfo, shadowDescriptorSets.data()) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate shadow descriptor sets!");
    }

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        imageInfo.imageView = shadowImageViews[i];
        imageInfo.sampler = shadowSampler;

        VkWriteDescriptorSet descriptorWrite{};
        descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrite.dstSet = shadowDescriptorSets[i];
        descriptorWrite.dstBinding = 0;
        descriptorWrite.dstArrayElement = 0;
        descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrite.descriptorCount = 1;
        descriptorWrite.pImageInfo = &imageInfo;

        vkUpdateDescriptorSets(pHammer->getDevice(), 1, &descriptorWrite, 0, nullptr);
    }
}

void HammerRasterShadowPipeline::createRenderPass() {
    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = pHammer->findDepthFormat();
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE; // must store so main pass can sample it
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    // Images are pre-transitioned to DEPTH_STENCIL_READ_ONLY_OPTIMAL after creation.
    // Using the same initial layout avoids UNDEFINED->layout hazards on reused per-frame images.
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    // Final layout is shader-read-only so the main pass can sample the shadow map.
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    VkAttachmentReference depthAttachmentRef{};
    depthAttachmentRef.attachment = 0;
    depthAttachmentRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 0;
    subpass.pColorAttachments = nullptr;
    subpass.pDepthStencilAttachment = &depthAttachmentRef;

    // Dependency: external -> shadow pass (depth write)
    std::array<VkSubpassDependency, 2> dependencies{};

    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    // Dependency: shadow pass -> external (make depth readable by fragment shader)
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependencies[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments = &depthAttachment;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = static_cast<uint32_t>(dependencies.size());
    renderPassInfo.pDependencies = dependencies.data();

    if (vkCreateRenderPass(pHammer->getDevice(), &renderPassInfo, nullptr, &shadowRenderPass) != VK_SUCCESS) {
        throw std::runtime_error("failed to create shadow render pass!");
    }
}

void HammerRasterShadowPipeline::createSampler() {
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.mipLodBias = 0.0f;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.compareEnable = VK_FALSE; // manual comparison in shader for portability
    samplerInfo.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 1.0f;
    // Border white (1.0) means areas outside the shadow map are treated as lit.
    samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;

    if (vkCreateSampler(pHammer->getDevice(), &samplerInfo, nullptr, &shadowSampler) != VK_SUCCESS) {
        throw std::runtime_error("failed to create shadow sampler!");
    }
}

void HammerRasterShadowPipeline::createDescriptorSetLayout() {
    VkDescriptorSetLayoutBinding samplerLayoutBinding{};
    samplerLayoutBinding.binding = 0;
    samplerLayoutBinding.descriptorCount = 1;
    samplerLayoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    samplerLayoutBinding.pImmutableSamplers = nullptr;
    samplerLayoutBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings = &samplerLayoutBinding;

    if (vkCreateDescriptorSetLayout(pHammer->getDevice(), &layoutInfo, nullptr, &shadowSetLayout) != VK_SUCCESS) {
        throw std::runtime_error("failed to create shadow descriptor set layout!");
    }
}

void HammerRasterShadowPipeline::createPipeline(const std::string& vertPath,
                                                bool wireframeMode,
                                                bool triangleRender2SideMode) {
    auto vertShaderCode = pHammer->readFile(vertPath);
    VkShaderModule vertShaderModule = pHammer->createShaderModule(vertShaderCode);

    VkPipelineShaderStageCreateInfo vertShaderStageInfo{};
    vertShaderStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vertShaderStageInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vertShaderStageInfo.module = vertShaderModule;
    vertShaderStageInfo.pName = "main";

    // Depth-only pipeline: no fragment shader stage.
    auto bindingDescription = Vertex::getBindingDescription();
    auto attributeDescriptions = Vertex::getAttributeDescriptions();

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 1;
    vertexInputInfo.pVertexBindingDescriptions = &bindingDescription;
    vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescriptions.size());
    vertexInputInfo.pVertexAttributeDescriptions = attributeDescriptions.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(shadowMapResolution);
    viewport.height = static_cast<float>(shadowMapResolution);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {shadowMapResolution, shadowMapResolution};

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = &viewport;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = wireframeMode ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    // Culling matches the normal pipeline option. Keeping both sides visible avoids
    // holes from open/thin/double-sided meshes; with back-face culling enabled the
    // fragment-level depth bias still handles self-shadow acne.
    rasterizer.cullMode = triangleRender2SideMode ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_TRUE;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    depthStencil.depthBoundsTestEnable = VK_FALSE;
    depthStencil.stencilTestEnable = VK_FALSE;

    // No color attachments.
    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = 0;
    colorBlending.pAttachments = nullptr;

    // Depth bias and viewport/scissor are dynamic so they can be adjusted at runtime.
    std::vector<VkDynamicState> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_DEPTH_BIAS
    };

    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkPushConstantRange pushConstantRange{};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(ShadowPushConstants); // mat4 lightSpaceModel

    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 0;
    pipelineLayoutInfo.pSetLayouts = nullptr;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushConstantRange;

    if (vkCreatePipelineLayout(pHammer->getDevice(), &pipelineLayoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS) {
        vkDestroyShaderModule(pHammer->getDevice(), vertShaderModule, nullptr);
        throw std::runtime_error("failed to create shadow pipeline layout!");
    }

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 1;
    pipelineInfo.pStages = &vertShaderStageInfo;
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = pipelineLayout;
    pipelineInfo.renderPass = shadowRenderPass;
    pipelineInfo.subpass = 0;
    pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;

    if (vkCreateGraphicsPipelines(pHammer->getDevice(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &graphicsPipeline) != VK_SUCCESS) {
        vkDestroyShaderModule(pHammer->getDevice(), vertShaderModule, nullptr);
        throw std::runtime_error("failed to create shadow graphics pipeline!");
    }

    vkDestroyShaderModule(pHammer->getDevice(), vertShaderModule, nullptr);
}

void HammerRasterShadowPipeline::record(VkCommandBuffer commandBuffer,
                                        const std::vector<HammerMesh*>& meshes,
                                        uint32_t frameIndex) {
    if (!shadowResourcesReady || graphicsPipeline == VK_NULL_HANDLE) {
        return;
    }
    if (frameIndex >= shadowFramebuffers.size()) {
        return;
    }

    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = shadowRenderPass;
    renderPassInfo.framebuffer = shadowFramebuffers[frameIndex];
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = {shadowMapResolution, shadowMapResolution};

    VkClearValue clearValue{};
    clearValue.depthStencil = {1.0f, 0};
    renderPassInfo.clearValueCount = 1;
    renderPassInfo.pClearValues = &clearValue;

    vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

    // Always run the render pass so the shadow image transitions to
    // DEPTH_STENCIL_READ_ONLY_OPTIMAL, even when shadows are disabled.
    // When disabled, we clear to depth=1.0 and draw no casters => no shadows.
    if (shadowsEnabled) {
        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = static_cast<float>(shadowMapResolution);
        viewport.height = static_cast<float>(shadowMapResolution);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.offset = {0, 0};
        scissor.extent = {shadowMapResolution, shadowMapResolution};
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        // Constant + slope depth bias to reduce shadow acne. Tune these values per scene.
        vkCmdSetDepthBias(commandBuffer, shadowDepthBiasConstant, 0.0f, shadowDepthBiasSlope);

        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline);

        for (const auto& mesh : meshes) {
            if (!mesh) continue;
            if (!mesh->draw) continue;
            if (!mesh->castShadow) continue;

            mesh->bindAndDrawShadow(commandBuffer, pipelineLayout, lightSpaceMatrix);
        }
    }

    vkCmdEndRenderPass(commandBuffer);
}

void HammerRasterShadowPipeline::destroyResources() {
    // Assumes device is idle or caller has synchronized appropriately.
    VkDevice device = pHammer->getDevice();

    if (graphicsPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, graphicsPipeline, nullptr);
        graphicsPipeline = VK_NULL_HANDLE;
    }

    if (pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        pipelineLayout = VK_NULL_HANDLE;
    }

    for (auto fb : shadowFramebuffers) {
        if (fb != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(device, fb, nullptr);
        }
    }
    shadowFramebuffers.clear();

    if (shadowSampler != VK_NULL_HANDLE) {
        vkDestroySampler(device, shadowSampler, nullptr);
        shadowSampler = VK_NULL_HANDLE;
    }

    for (auto view : shadowImageViews) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, view, nullptr);
        }
    }
    shadowImageViews.clear();

    for (size_t i = 0; i < shadowImages.size(); i++) {
        if (shadowImages[i] != VK_NULL_HANDLE) {
            vkDestroyImage(device, shadowImages[i], nullptr);
        }
        if (i < shadowImageMemories.size() && shadowImageMemories[i] != VK_NULL_HANDLE) {
            vkFreeMemory(device, shadowImageMemories[i], nullptr);
        }
    }
    shadowImages.clear();
    shadowImageMemories.clear();

    if (shadowRenderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device, shadowRenderPass, nullptr);
        shadowRenderPass = VK_NULL_HANDLE;
    }

    // Descriptor sets are freed when the descriptor pool is destroyed/reset; layout must be destroyed.
    if (shadowSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, shadowSetLayout, nullptr);
        shadowSetLayout = VK_NULL_HANDLE;
    }
    shadowDescriptorSets.clear();

    shadowResourcesReady = false;
    shadowsEnabled = false;
}

void Hammer::registerShadowPipeline(HammerRasterShadowPipeline* pipeline) {
    if (shadowPipeline != nullptr && shadowPipeline != pipeline) {
        throw std::runtime_error("a shadow pipeline is already registered with this Hammer instance");
    }
    shadowPipeline = pipeline;
}

void Hammer::unregisterShadowPipeline(HammerRasterShadowPipeline* pipeline) {
    if (shadowPipeline == pipeline) {
        shadowPipeline = nullptr;
    }
}

void Hammer::updateShadowLightMatrix(const glm::vec3& lightPosition,
                                     const glm::vec3& target,
                                     float orthoSize,
                                     float nearPlane,
                                     float farPlane) {
    if (shadowPipeline != nullptr) {
        shadowPipeline->updateLightMatrix(lightPosition, target, orthoSize, nearPlane, farPlane);
    }
}

void Hammer::recordShadowPass(VkCommandBuffer commandBuffer) {
    if (shadowPipeline == nullptr) {
        return;
    }
    shadowPipeline->record(commandBuffer, meshes, currentFrame);
}
