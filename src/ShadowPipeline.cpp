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
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

namespace {

// Transition a depth image to the layout used both as render pass initial/final
// layout and as the sampled layout in the main pass.
void transitionDepthToReadOnly(Hammer* pHammer, VkImage image, VkFormat depthFormat) {
    VkCommandBuffer cmd = pHammer->beginSingleTimeCommands();

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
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

} // namespace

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

    shadowMapResolution = resolution;
    shadowSettings.assign(HAMMER_MAX_SHADOW_MAPS, HammerShadowSettings{});
    lightSpaceMatrices.assign(HAMMER_MAX_SHADOW_MAPS, glm::mat4(1.0f));

    try {
        createResources();
        createPipeline(vertPath, wireframeMode, triangleRender2SideMode);
    } catch (...) {
        destroyResources();
        throw;
    }

    shadowResourcesReady = true;
    shadowsEnabled = true;

    pHammer->addPrePass(this);
}

HammerRasterShadowPipeline::~HammerRasterShadowPipeline() {
    if (pHammer == nullptr) {
        return;
    }

    if (pHammer->getDevice() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(pHammer->getDevice());
        destroyResources();
    }

    pHammer->removePrePass(this);
}

size_t HammerRasterShadowPipeline::addLight(const HammerLight& light) {
    if (lights.size() < HAMMER_MAX_SHADOW_MAPS) {
        lights.push_back(light);
        return lights.size() - 1;
    }
    throw std::runtime_error("ERROR: Tried adding more lights than the limit " + std::to_string(HAMMER_MAX_SHADOW_MAPS) + " per HammerRasterShadowPipeline");
}

void HammerRasterShadowPipeline::removeLight(size_t index) {
    if (index >= lights.size()) {
        std::cerr << "Warning, trying to remove light with index out of range !!!\n";
        return;
    }
    lights.erase(lights.begin() + static_cast<std::ptrdiff_t>(index));
}

HammerLight* HammerRasterShadowPipeline::getLight(size_t index) {
    if (index >= lights.size()) {
        std::cerr << "HammerRasterShadowPipeline::getLight(size_t index): index was over lights.size !!!\n";
        return nullptr;
    }
    return &lights[index];
}

const HammerLight* HammerRasterShadowPipeline::getLight(size_t index) const {
    if (index >= lights.size()) return nullptr;
    return &lights[index];
}

void HammerRasterShadowPipeline::syncLightSSBO() {
    if (lights.empty()) {
        return;
    }

    const VkDeviceSize bufferSize = static_cast<VkDeviceSize>(sizeof(HammerLight) * lights.size());
    if (lightSSBO == nullptr) {
        lightSSBO = new HammerSSBO(pHammer, lights.data(), bufferSize);
        return;
    }

    // Always refresh contents so mutations through getLight() or `lights` are visible to shaders.
    lightSSBO->updateData(lights.data(), bufferSize);
}

void HammerRasterShadowPipeline::setLightTarget(uint32_t lightIndex, const glm::vec3& target) {
    if (lightIndex >= shadowSettings.size()) return;
    shadowSettings[lightIndex].target = target;
}

void HammerRasterShadowPipeline::setLightProjection(uint32_t lightIndex, float orthoSize,
                                                    float nearPlane, float farPlane) {
    if (lightIndex >= shadowSettings.size()) return;
    shadowSettings[lightIndex].orthoSize = orthoSize;
    shadowSettings[lightIndex].nearPlane = nearPlane;
    shadowSettings[lightIndex].farPlane = farPlane;
}

void HammerRasterShadowPipeline::setShadowSettings(uint32_t lightIndex, const HammerShadowSettings& settings) {
    if (lightIndex >= shadowSettings.size()) return;
    shadowSettings[lightIndex] = settings;
}

HammerShadowSettings HammerRasterShadowPipeline::getShadowSettings(uint32_t lightIndex) const {
    if (lightIndex >= shadowSettings.size()) return HammerShadowSettings{};
    return shadowSettings[lightIndex];
}

glm::mat4 HammerRasterShadowPipeline::getLightSpaceMatrix(uint32_t lightIndex) const {
    if (lightIndex >= lightSpaceMatrices.size()) return glm::mat4(1.0f);
    return lightSpaceMatrices[lightIndex];
}

glm::mat4 HammerRasterShadowPipeline::computeLightSpaceMatrix(const glm::vec3& lightPosition,
                                                              const HammerShadowSettings& settings) const {
    glm::mat4 lightProjection = glm::ortho(
        -settings.orthoSize, settings.orthoSize,
        -settings.orthoSize, settings.orthoSize,
        settings.nearPlane, settings.farPlane
    );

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
    glm::vec3 dir = glm::normalize(settings.target - lightPosition);
    if (std::abs(glm::dot(dir, up)) > 0.99f) {
        up = glm::vec3(0.0f, 0.0f, 1.0f);
    }

    glm::mat4 lightView = glm::lookAt(lightPosition, settings.target, up);
    return lightProjection * lightView;
}

void HammerRasterShadowPipeline::createResources() {
    createRenderPass();
    createSampler();
    createDescriptorSetLayout();
    createFallbackShadowMap();
    createLightMatrixBuffers();
    createDescriptorSets();

    // Create a shadow map for every light already in this pipeline, then make sure
    // the descriptor sets point at valid images (fallback when there are none).
    syncShadowMaps();
    updateDescriptorSets();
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
    // bindings 0..HAMMER_MAX_SHADOW_MAPS-1: one shadow map sampler per light
    // binding HAMMER_MAX_SHADOW_MAPS: light-space matrices for those shadow maps
    //
    // Each shadow map is a separate binding (instead of an array of samplers) so
    // shaders never have to index a sampler array dynamically, which some
    // drivers fail to compile.
    std::vector<VkDescriptorSetLayoutBinding> bindings(HAMMER_MAX_SHADOW_MAPS + 1);

    for (uint32_t i = 0; i < HAMMER_MAX_SHADOW_MAPS; i++) {
        bindings[i].binding = i;
        bindings[i].descriptorCount = 1;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].pImmutableSamplers = nullptr;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }

    VkDescriptorSetLayoutBinding& lightMatrixBinding = bindings[HAMMER_MAX_SHADOW_MAPS];
    lightMatrixBinding.binding = HAMMER_MAX_SHADOW_MAPS;
    lightMatrixBinding.descriptorCount = 1;
    lightMatrixBinding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    lightMatrixBinding.pImmutableSamplers = nullptr;
    lightMatrixBinding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    layoutInfo.pBindings = bindings.data();

    if (vkCreateDescriptorSetLayout(pHammer->getDevice(), &layoutInfo, nullptr, &shadowSetLayout) != VK_SUCCESS) {
        throw std::runtime_error("failed to create shadow descriptor set layout!");
    }
}

void HammerRasterShadowPipeline::createFallbackShadowMap() {
    const VkFormat depthFormat = pHammer->findDepthFormat();

    pHammer->createImage(
        1, 1, 1, depthFormat,
        VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        fallbackImage,
        fallbackImageMemory
    );
    fallbackImageView = pHammer->createImageView(fallbackImage, depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT, 1);

    transitionDepthToReadOnly(pHammer, fallbackImage, depthFormat);

    // Clear the fallback to depth 1.0 so unused shadow map slots never darken
    // anything. Using the shadow render pass keeps the layout consistent.
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkFramebufferCreateInfo framebufferInfo{};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = shadowRenderPass;
    framebufferInfo.attachmentCount = 1;
    framebufferInfo.pAttachments = &fallbackImageView;
    framebufferInfo.width = 1;
    framebufferInfo.height = 1;
    framebufferInfo.layers = 1;
    if (vkCreateFramebuffer(pHammer->getDevice(), &framebufferInfo, nullptr, &framebuffer) != VK_SUCCESS) {
        throw std::runtime_error("failed to create fallback shadow framebuffer!");
    }

    VkCommandBuffer cmd = pHammer->beginSingleTimeCommands();

    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = shadowRenderPass;
    renderPassInfo.framebuffer = framebuffer;
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = {1, 1};

    VkClearValue clearValue{};
    clearValue.depthStencil = {1.0f, 0};
    renderPassInfo.clearValueCount = 1;
    renderPassInfo.pClearValues = &clearValue;

    vkCmdBeginRenderPass(cmd, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdEndRenderPass(cmd);

    pHammer->endSingleTimeCommands(cmd);

    vkDestroyFramebuffer(pHammer->getDevice(), framebuffer, nullptr);
}

void HammerRasterShadowPipeline::createLightMatrixBuffers() {
    const VkDeviceSize bufferSize = sizeof(glm::mat4) * HAMMER_MAX_SHADOW_MAPS;

    lightMatrixBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    lightMatrixBufferMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    lightMatrixBuffersMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        pHammer->createBuffer(
            bufferSize,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            lightMatrixBuffers[i],
            lightMatrixBufferMemories[i]
        );

        if (vkMapMemory(pHammer->getDevice(), lightMatrixBufferMemories[i], 0, bufferSize, 0, &lightMatrixBuffersMapped[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to map shadow light matrix buffer!");
        }
    }
}

void HammerRasterShadowPipeline::createDescriptorSets() {
    shadowDescriptorSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);

    std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, shadowSetLayout);
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = pHammer->getDescriptorPool();
    allocInfo.descriptorSetCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    allocInfo.pSetLayouts = layouts.data();

    if (vkAllocateDescriptorSets(pHammer->getDevice(), &allocInfo, shadowDescriptorSets.data()) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate shadow descriptor sets!");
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

void HammerRasterShadowPipeline::syncShadowMaps() {
    const uint32_t desired = std::min<uint32_t>(
        static_cast<uint32_t>(lights.size()),
        HAMMER_MAX_SHADOW_MAPS
    );

    if (desired == shadowMaps.size()) {
        return;
    }

    vkDeviceWaitIdle(pHammer->getDevice());

    while (shadowMaps.size() < desired) {
        shadowMaps.emplace_back();
        createShadowMap(static_cast<uint32_t>(shadowMaps.size() - 1));
    }
    while (shadowMaps.size() > desired) {
        destroyShadowMap(shadowMaps.back());
        shadowMaps.pop_back();
    }

    updateDescriptorSets();
}

void HammerRasterShadowPipeline::createShadowMap(uint32_t index) {
    if (index >= shadowMaps.size()) return;

    ShadowMap& shadowMap = shadowMaps[index];
    const VkFormat depthFormat = pHammer->findDepthFormat();

    shadowMap.images.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    shadowMap.imageMemories.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    shadowMap.imageViews.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    shadowMap.framebuffers.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        pHammer->createImage(
            shadowMapResolution,
            shadowMapResolution,
            1,
            depthFormat,
            VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            shadowMap.images[i],
            shadowMap.imageMemories[i]
        );

        shadowMap.imageViews[i] = pHammer->createImageView(shadowMap.images[i], depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT, 1);

        transitionDepthToReadOnly(pHammer, shadowMap.images[i], depthFormat);

        VkFramebufferCreateInfo framebufferInfo{};
        framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebufferInfo.renderPass = shadowRenderPass;
        framebufferInfo.attachmentCount = 1;
        framebufferInfo.pAttachments = &shadowMap.imageViews[i];
        framebufferInfo.width = shadowMapResolution;
        framebufferInfo.height = shadowMapResolution;
        framebufferInfo.layers = 1;

        if (vkCreateFramebuffer(pHammer->getDevice(), &framebufferInfo, nullptr, &shadowMap.framebuffers[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create shadow framebuffer!");
        }
    }
}

void HammerRasterShadowPipeline::destroyShadowMap(ShadowMap& shadowMap) {
    VkDevice device = pHammer->getDevice();

    for (auto fb : shadowMap.framebuffers) {
        if (fb != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(device, fb, nullptr);
        }
    }
    shadowMap.framebuffers.clear();

    for (auto view : shadowMap.imageViews) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, view, nullptr);
        }
    }
    shadowMap.imageViews.clear();

    for (size_t i = 0; i < shadowMap.images.size(); i++) {
        if (shadowMap.images[i] != VK_NULL_HANDLE) {
            vkDestroyImage(device, shadowMap.images[i], nullptr);
        }
        if (i < shadowMap.imageMemories.size() && shadowMap.imageMemories[i] != VK_NULL_HANDLE) {
            vkFreeMemory(device, shadowMap.imageMemories[i], nullptr);
        }
    }
    shadowMap.images.clear();
    shadowMap.imageMemories.clear();
}

void HammerRasterShadowPipeline::updateDescriptorSets() {
    if (shadowDescriptorSets.empty() || lightMatrixBuffers.empty()) {
        return;
    }

    const VkDeviceSize matrixBufferSize = sizeof(glm::mat4) * HAMMER_MAX_SHADOW_MAPS;

    for (int frame = 0; frame < MAX_FRAMES_IN_FLIGHT; frame++) {
        std::array<VkDescriptorImageInfo, HAMMER_MAX_SHADOW_MAPS> imageInfos{};
        std::vector<VkWriteDescriptorSet> writes(HAMMER_MAX_SHADOW_MAPS + 1);

        for (uint32_t i = 0; i < HAMMER_MAX_SHADOW_MAPS; i++) {
            VkImageView view = fallbackImageView;
            if (i < shadowMaps.size() && frame < static_cast<int>(shadowMaps[i].imageViews.size())) {
                view = shadowMaps[i].imageViews[frame];
            }
            imageInfos[i].imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
            imageInfos[i].imageView = view;
            imageInfos[i].sampler = shadowSampler;

            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = shadowDescriptorSets[frame];
            writes[i].dstBinding = i;
            writes[i].dstArrayElement = 0;
            writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[i].descriptorCount = 1;
            writes[i].pImageInfo = &imageInfos[i];
        }

        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = lightMatrixBuffers[frame];
        bufferInfo.offset = 0;
        bufferInfo.range = matrixBufferSize;

        VkWriteDescriptorSet& lightMatrixWrite = writes[HAMMER_MAX_SHADOW_MAPS];
        lightMatrixWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        lightMatrixWrite.dstSet = shadowDescriptorSets[frame];
        lightMatrixWrite.dstBinding = HAMMER_MAX_SHADOW_MAPS;
        lightMatrixWrite.dstArrayElement = 0;
        lightMatrixWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        lightMatrixWrite.descriptorCount = 1;
        lightMatrixWrite.pBufferInfo = &bufferInfo;

        vkUpdateDescriptorSets(pHammer->getDevice(), static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

void HammerRasterShadowPipeline::recordPrePass(VkCommandBuffer commandBuffer, uint32_t frameIndex) {
    if (!shadowResourcesReady || graphicsPipeline == VK_NULL_HANDLE) {
        return;
    }

    frameIndex %= MAX_FRAMES_IN_FLIGHT;

    // Picks up lights added/removed since the last frame.
    syncShadowMaps();

    // Keep this pipeline's light SSBO in sync so set 2 matches the shadow maps at set 4.
    syncLightSSBO();

    const uint32_t shadowMapCount = static_cast<uint32_t>(shadowMaps.size());

    for (uint32_t i = 0; i < HAMMER_MAX_SHADOW_MAPS; i++) {
        if (i < shadowMapCount && i < lights.size()) {
            lightSpaceMatrices[i] = computeLightSpaceMatrix(
                lights[i].lightPosition,
                shadowSettings[i]
            );
        } else {
            lightSpaceMatrices[i] = glm::mat4(1.0f);
        }
    }

    if (lightMatrixBuffersMapped[frameIndex] != nullptr) {
        memcpy(
            lightMatrixBuffersMapped[frameIndex],
            lightSpaceMatrices.data(),
            sizeof(glm::mat4) * HAMMER_MAX_SHADOW_MAPS
        );
    }

    for (uint32_t i = 0; i < shadowMapCount; i++) {
        VkRenderPassBeginInfo renderPassInfo{};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        renderPassInfo.renderPass = shadowRenderPass;
        renderPassInfo.framebuffer = shadowMaps[i].framebuffers[frameIndex];
        renderPassInfo.renderArea.offset = {0, 0};
        renderPassInfo.renderArea.extent = {shadowMapResolution, shadowMapResolution};

        VkClearValue clearValue{};
        clearValue.depthStencil = {1.0f, 0};
        renderPassInfo.clearValueCount = 1;
        renderPassInfo.pClearValues = &clearValue;

        vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

        // Always run the render pass so the shadow image transitions correctly,
        // even when shadows are disabled. When disabled, the pass only clears
        // the map to depth 1.0 => no shadows.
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

            for (const auto& mesh : pHammer->meshes) {
                if (!mesh) continue;
                if (!mesh->draw) continue;
                if (!mesh->castShadow) continue;

                mesh->bindAndDrawShadow(commandBuffer, pipelineLayout, lightSpaceMatrices[i]);
            }
        }

        vkCmdEndRenderPass(commandBuffer);
    }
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

    for (auto& shadowMap : shadowMaps) {
        destroyShadowMap(shadowMap);
    }
    shadowMaps.clear();

    if (lightSSBO != nullptr) {
        delete lightSSBO;
        lightSSBO = nullptr;
    }

    if (fallbackImageView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, fallbackImageView, nullptr);
        fallbackImageView = VK_NULL_HANDLE;
    }
    if (fallbackImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, fallbackImage, nullptr);
        fallbackImage = VK_NULL_HANDLE;
    }
    if (fallbackImageMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, fallbackImageMemory, nullptr);
        fallbackImageMemory = VK_NULL_HANDLE;
    }

    for (size_t i = 0; i < lightMatrixBuffers.size(); i++) {
        if (i < lightMatrixBuffersMapped.size() && lightMatrixBuffersMapped[i] != nullptr) {
            vkUnmapMemory(device, lightMatrixBufferMemories[i]);
            lightMatrixBuffersMapped[i] = nullptr;
        }
        if (lightMatrixBuffers[i] != VK_NULL_HANDLE) {
            vkDestroyBuffer(device, lightMatrixBuffers[i], nullptr);
        }
        if (i < lightMatrixBufferMemories.size() && lightMatrixBufferMemories[i] != VK_NULL_HANDLE) {
            vkFreeMemory(device, lightMatrixBufferMemories[i], nullptr);
        }
    }
    lightMatrixBuffers.clear();
    lightMatrixBufferMemories.clear();
    lightMatrixBuffersMapped.clear();

    if (shadowSampler != VK_NULL_HANDLE) {
        vkDestroySampler(device, shadowSampler, nullptr);
        shadowSampler = VK_NULL_HANDLE;
    }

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
