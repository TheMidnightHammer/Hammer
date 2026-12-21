/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "../include/Hammer/Hammer.h" 
#include <glm/ext/matrix_float4x4.hpp>
#include <stdexcept>

HammerPipeline::HammerPipeline(
    Hammer* engine, 
    const std::string& vertPath, 
    const std::string& fragPath,
    bool wireframeMode,
    bool triangleRender2SideMode,
    HammerSSBO* targetSSBO,
    HammerSSBO* targetLightSSBO,
    HammerRasterShadowPipeline* targetShadowPipeline
    ) : pHammer(engine), pSSBO(targetSSBO), pLightSSBO(targetLightSSBO), pShadowPipeline(targetShadowPipeline) {
    
    createGraphicsPipeline(vertPath, fragPath,  wireframeMode, triangleRender2SideMode);
}

HammerPipeline::~HammerPipeline() {

    if(graphicsPipeline != VK_NULL_HANDLE){
        vkDestroyPipeline(pHammer->getDevice(), graphicsPipeline, nullptr);
        graphicsPipeline = VK_NULL_HANDLE;
    }
    if(pipelineLayout != VK_NULL_HANDLE){
        vkDestroyPipelineLayout(pHammer->getDevice(), pipelineLayout, nullptr);
        pipelineLayout = VK_NULL_HANDLE;
    }
}


void HammerPipeline::createGraphicsPipeline(
    const std::string& vertPath, 
    const std::string& fragPath,
    bool wireframeMode,
    bool triangleRender2SideMode) {

    auto vertShaderCode = pHammer->readFile(vertPath);
    auto fragShaderCode = pHammer->readFile(fragPath);

    VkShaderModule vertShaderModule = pHammer->createShaderModule(vertShaderCode);
    VkShaderModule fragShaderModule = pHammer->createShaderModule(fragShaderCode);

    VkPipelineShaderStageCreateInfo vertShaderStageInfo{};
    vertShaderStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vertShaderStageInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vertShaderStageInfo.module = vertShaderModule;
    vertShaderStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo fragShaderStageInfo{};
    fragShaderStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    fragShaderStageInfo.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    fragShaderStageInfo.module = fragShaderModule;
    fragShaderStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo shaderStages[] = {vertShaderStageInfo, fragShaderStageInfo};

    // Vertex Input
    auto bindingDescription = Vertex::getBindingDescription();
    auto attributeDescriptions = Vertex::getAttributeDescriptions();

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 1;
    vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescriptions.size());
    vertexInputInfo.pVertexBindingDescriptions = &bindingDescription;
    vertexInputInfo.pVertexAttributeDescriptions = attributeDescriptions.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;

    // keep that just in case :|
    //inputAssembly.topology = (wireframeMode == 1) ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST : VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;

    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;

    // TODO: wireframeMode toggles polygon mode between line and fill

    if(wireframeMode){
        rasterizer.polygonMode = VK_POLYGON_MODE_LINE;
    } else {
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    }

    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = triangleRender2SideMode ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_FALSE;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    depthStencil.depthBoundsTestEnable = VK_FALSE;
    depthStencil.stencilTestEnable = VK_FALSE;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    std::vector<VkDynamicState> dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkPushConstantRange pushConstantRange{};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pushConstantRange.offset = 0;
    // Must match MeshPushConstants (model matrix + params). Shaders may declare only the mat4.
    pushConstantRange.size = sizeof(MeshPushConstants);

    // Fixed descriptor set layout. Every pipeline gets sets 0-4; set 5 only exists
    // when a HammerRasterShadowPipeline was passed to this pipeline.
    //   set 0, binding 0 = engine UBO (view, proj)
    //   set 1, binding 0 = user texture (combined image sampler)
    //   set 2, binding 0 = engine SSBO (reserved)
    //   set 3, binding 0 = user light data SSBO (array of HammerLight)
    //   set 4, binding 0 = generic user SSBO
    //   set 5, bindings 0..N-1 = shadow maps, one per light (combined image samplers)
    //   set 5, binding N = light-space matrices for the shadow maps
    VkDescriptorSetLayout ssboLayout = pHammer->getSSBOSetLayout();
    std::vector<VkDescriptorSetLayout> setLayouts = {
        pHammer->getGlobalSetLayout(),   // set 0
        pHammer->getTextureSetLayout(),  // set 1
        ssboLayout,                      // set 2: engine SSBO (reserved)
        ssboLayout,                      // set 3: user light data
        ssboLayout                       // set 4: user custom data
    };

    hasShadowMapBinding = false;
    shadowSetIndex = 0;
    if (pShadowPipeline != nullptr) {
        shadowSetIndex = static_cast<uint32_t>(setLayouts.size()); // set 5
        setLayouts.push_back(pShadowPipeline->getSetLayout());
        hasShadowMapBinding = true;
    }

    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
    pipelineLayoutInfo.pSetLayouts = setLayouts.data();

    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushConstantRange;

    if (vkCreatePipelineLayout(pHammer->getDevice(), &pipelineLayoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS) {
        throw std::runtime_error("failed to create pipeline layout!");
    }

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = shaderStages;
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = pipelineLayout;
    pipelineInfo.renderPass = pHammer->getRenderPass();
    pipelineInfo.subpass = 0;

    if (vkCreateGraphicsPipelines(pHammer->getDevice(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &graphicsPipeline) != VK_SUCCESS) {
        throw std::runtime_error("failed to create graphics pipeline!");
    }

    vkDestroyShaderModule(pHammer->getDevice(), fragShaderModule, nullptr);
    vkDestroyShaderModule(pHammer->getDevice(), vertShaderModule, nullptr);
}

void HammerPipeline::bind(VkCommandBuffer commandBuffer) {
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline);
}
