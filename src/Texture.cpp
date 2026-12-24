/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */


#include "../include/Hammer/Hammer.h"
#include "../lib/stb_truetype.h"

#define STB_IMAGE_IMPLEMENTATION
#include "../lib/stb_image.h"


HammerCustomTexture::HammerCustomTexture(Hammer* eng, unsigned char* bitmapData, uint32_t width, uint32_t height, HammerTextureFilter filter) 
    : pHammer(eng) {
    
    createTextureImage(bitmapData, width, height);
    imageView = pHammer->createImageView(image, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_ASPECT_COLOR_BIT, 1);
    createTextureSampler(filter);
    
    allocateDescriptorSet(); 
    
    if (descriptorSet == VK_NULL_HANDLE) {
        throw std::runtime_error("HammerCustomTexture Error: Descriptor set is null!");
    }
}

HammerCustomTexture::~HammerCustomTexture() {
    vkDestroySampler(pHammer->getDevice(), sampler, nullptr);
    vkDestroyImageView(pHammer->getDevice(), imageView, nullptr);
    vkDestroyImage(pHammer->getDevice(), image, nullptr);
    vkFreeMemory(pHammer->getDevice(), imageMemory, nullptr);
}

void HammerCustomTexture::createTextureImage(unsigned char* pixels, uint32_t texWidth, uint32_t texHeight) {
    VkDeviceSize imageSize = texWidth * texHeight * 4;
    unsigned char* rgbaPixels = (unsigned char*)malloc(imageSize);
    
    for (uint32_t i = 0; i < texWidth * texHeight; ++i) {
        rgbaPixels[i * 4 + 0] = pixels[i];       // R (White)
        rgbaPixels[i * 4 + 1] = pixels[i];       // G (White)
        rgbaPixels[i * 4 + 2] = pixels[i];       // B (White)
        rgbaPixels[i * 4 + 3] = pixels[i]; // A (Use the font bitmap for transparency)
    }

    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;
    pHammer->createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
                        stagingBuffer, stagingBufferMemory);

    void* data;
    vkMapMemory(pHammer->getDevice(), stagingBufferMemory, 0, imageSize, 0, &data);
    memcpy(data, rgbaPixels, static_cast<size_t>(imageSize));
    vkUnmapMemory(pHammer->getDevice(), stagingBufferMemory);

    free(rgbaPixels);

    pHammer->createImage(texWidth, texHeight, 1, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_TILING_OPTIMAL, 
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, image, imageMemory);

    pHammer->transitionImageLayout(image, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_LAYOUT_UNDEFINED, 
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1);// change to mipLevels when font gets mip maps ig
    pHammer->copyBufferToImage(stagingBuffer, image, static_cast<uint32_t>(texWidth), 
                             static_cast<uint32_t>(texHeight));
    pHammer->transitionImageLayout(image, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1); // change to mipLevels when font gets mip maps ig

    vkQueueWaitIdle(pHammer->getGraphicsQueue());

    vkDestroyBuffer(pHammer->getDevice(), stagingBuffer, nullptr);
    vkFreeMemory(pHammer->getDevice(), stagingBufferMemory, nullptr);
}

void HammerCustomTexture::allocateDescriptorSet() {
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = pHammer->getDescriptorPool();
    allocInfo.descriptorSetCount = 1;
    VkDescriptorSetLayout temp = pHammer->getTextureSetLayout();
    allocInfo.pSetLayouts = &temp;

    if (vkAllocateDescriptorSets(pHammer->getDevice(), &allocInfo, &descriptorSet) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate texture descriptor set!");
    }

    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = imageView;
    imageInfo.sampler = sampler;

    VkWriteDescriptorSet descriptorWrite{};
    descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrite.dstSet = descriptorSet;
    descriptorWrite.dstBinding = 0;
    descriptorWrite.dstArrayElement = 0;
    descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrite.descriptorCount = 1;
    descriptorWrite.pImageInfo = &imageInfo;

    vkUpdateDescriptorSets(pHammer->getDevice(), 1, &descriptorWrite, 0, nullptr);
}

void HammerCustomTexture::createTextureSampler(HammerTextureFilter filter) {
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    
    if (filter == HammerTextureFilter::Linear) {
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
    } else {
        samplerInfo.magFilter = VK_FILTER_NEAREST;
        samplerInfo.minFilter = VK_FILTER_NEAREST;
    }

    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;

    if (vkCreateSampler(pHammer->getDevice(), &samplerInfo, nullptr, &sampler) != VK_SUCCESS) {
        throw std::runtime_error("failed to create texture sampler!");
    }
}

HammerMesh* Hammer::CreateTextQuad(HammerPipeline* pipeline, HammerTexture* textTexture, float x, float y, float width, float height) {
    std::vector<Vertex> vertices = {
        {{x,         y,          0.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}},
        {{x + width, y,          0.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, 1.0f}},
        {{x + width, y + height, 0.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        {{x,         y + height, 0.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}
    };

    std::vector<uint32_t> indices = {
        0, 1, 2, 
        2, 3, 0
    };
    return new HammerMesh(this, pipeline, textTexture, vertices, indices);
}

HammerMesh* Hammer::CreateTextQuad(HammerPipeline* pipeline, HammerCustomTexture* textTexture, float x, float y, float width, float height) {
    std::vector<Vertex> vertices = {
        {{x,         y,          0.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}},
        {{x + width, y,          0.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, 1.0f}},
        {{x + width, y + height, 0.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        {{x,         y + height, 0.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}
    };

    std::vector<uint32_t> indices = {
        0, 1, 2, 
        2, 3, 0
    };
    return new HammerMesh(this, pipeline, reinterpret_cast<HammerTexture*>(textTexture), vertices, indices);
}


void HammerTexture::createTextureImage(const std::string& path) {
    int texWidth, texHeight, texChannels;
    // Load image using stb_image
    stbi_uc* pixels = stbi_load(path.c_str(), &texWidth, &texHeight, &texChannels, STBI_rgb_alpha);
    VkDeviceSize imageSize = texWidth * texHeight * 4;

    if (!pixels) {
        throw std::runtime_error("Hammer: Failed to load texture ! Looking path: " + path);
    }

    mipLevels = static_cast<uint32_t>(std::floor(std::log2(std::max(texWidth, texHeight)))) + 1;

    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;
    pHammer->createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
                         stagingBuffer, stagingBufferMemory);

    void* data;
    vkMapMemory(pHammer->getDevice(), stagingBufferMemory, 0, imageSize, 0, &data);
    memcpy(data, pixels, static_cast<size_t>(imageSize));
    vkUnmapMemory(pHammer->getDevice(), stagingBufferMemory);

    stbi_image_free(pixels);

    pHammer->createImage(texWidth, texHeight, mipLevels, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_TILING_OPTIMAL,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | 
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, image, imageMemory);

    // Transition all mip levels to TRANSFER_DST_OPTIMAL so copyBufferToImage and blitting work
    pHammer->transitionImageLayout(image, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_LAYOUT_UNDEFINED, 
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mipLevels);

    // Copy base mip level data from staging buffer
    pHammer->copyBufferToImage(stagingBuffer, image, static_cast<uint32_t>(texWidth), 
                              static_cast<uint32_t>(texHeight));

    // Cleanup staging buffer
    vkDestroyBuffer(pHammer->getDevice(), stagingBuffer, nullptr);
    vkFreeMemory(pHammer->getDevice(), stagingBufferMemory, nullptr);

    // generateMipmaps transitions all levels step-by-step into SHADER_READ_ONLY_OPTIMAL
    pHammer->generateMipmaps(image, VK_FORMAT_R8G8B8A8_SRGB, texWidth, texHeight, mipLevels);
}

void HammerTexture::allocateDescriptorSet() {
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = pHammer->getDescriptorPool();
    allocInfo.descriptorSetCount = 1;
    VkDescriptorSetLayout temp = pHammer->getTextureSetLayout();
    allocInfo.pSetLayouts = &temp;

    if (vkAllocateDescriptorSets(pHammer->getDevice(), &allocInfo, &descriptorSet) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate texture descriptor set!");
    }

    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = imageView;
    imageInfo.sampler = sampler;

    VkWriteDescriptorSet descriptorWrite{};
    descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrite.dstSet = descriptorSet;
    descriptorWrite.dstBinding = 0;
    descriptorWrite.dstArrayElement = 0;
    descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrite.descriptorCount = 1;
    descriptorWrite.pImageInfo = &imageInfo;

    vkUpdateDescriptorSets(pHammer->getDevice(), 1, &descriptorWrite, 0, nullptr);
}

void HammerTexture::createTextureSampler(HammerTextureFilter filter) {
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    
    if (filter == HammerTextureFilter::Linear) {
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
    } else {
        samplerInfo.magFilter = VK_FILTER_NEAREST;
        samplerInfo.minFilter = VK_FILTER_NEAREST;
    }

    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    
    // Anisotropy (Optional, but looks much better) idk what i will do with this

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(pHammer->getPhysicalDevice(), &properties);

    samplerInfo.anisotropyEnable = VK_TRUE;
    samplerInfo.maxAnisotropy = properties.limits.maxSamplerAnisotropy;
    
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.minLod = 0.0f; // Optional
    samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
    samplerInfo.mipLodBias = 0.0f; // Optional

    if (vkCreateSampler(pHammer->getDevice(), &samplerInfo, nullptr, &sampler) != VK_SUCCESS) {
        throw std::runtime_error("failed to create texture sampler!");
    }
}

HammerTexture::HammerTexture(Hammer* eng, const std::string& path, HammerTextureFilter filter) 
    : pHammer(eng) {
    
    createTextureImage(path);
    imageView = pHammer->createImageView(image, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_ASPECT_COLOR_BIT, mipLevels);
    createTextureSampler(filter);
    
    allocateDescriptorSet(); 
    
    if (descriptorSet == VK_NULL_HANDLE) {
        throw std::runtime_error("HammerTexture Error: Descriptor set is null for " + path);
    }
}

HammerTexture::~HammerTexture() {
    vkDestroySampler(pHammer->getDevice(), sampler, nullptr);
    vkDestroyImageView(pHammer->getDevice(), imageView, nullptr);
    vkDestroyImage(pHammer->getDevice(), image, nullptr);
    vkFreeMemory(pHammer->getDevice(), imageMemory, nullptr);
    
    // Note: Descriptor Sets are usually freed automatically when the pool is destroyed i think, well i fucking hope
}


