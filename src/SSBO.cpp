/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "../include/Hammer/Hammer.h" 
#include <stdexcept>


HammerSSBO::HammerSSBO(Hammer* engine, const void* data, VkDeviceSize size) 
    : pHammer(engine), bufferSize(size) {
    
    createStorageBuffer(data);
    allocateAndWriteDescriptorSet();
}

HammerSSBO::~HammerSSBO() {
    if (buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(pHammer->getDevice(), buffer, nullptr);
    }
    if (bufferMemory != VK_NULL_HANDLE) {
        vkFreeMemory(pHammer->getDevice(), bufferMemory, nullptr);
    }
}

VkBuffer HammerSSBO::getBuffer() { return buffer; }
VkDeviceSize HammerSSBO::getSize() { return bufferSize; }
VkDescriptorSet HammerSSBO::getDescriptorSet() {    return SSBODescriptorSet; }

void HammerSSBO::updateData(const void* newData, VkDeviceSize newSize) {
    if (newData == nullptr || newSize == 0) return;

    if (bufferSize < newSize) {
        if (buffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(pHammer->getDevice(), buffer, nullptr);
        }
        if (bufferMemory != VK_NULL_HANDLE) {
            vkFreeMemory(pHammer->getDevice(), bufferMemory, nullptr);
        }
        bufferSize = newSize;

        createStorageBuffer(newData);
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = buffer;
        bufferInfo.offset = 0;
        bufferInfo.range = bufferSize;

        VkWriteDescriptorSet descriptorWrite{};
        descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrite.dstSet = SSBODescriptorSet;
        descriptorWrite.dstBinding = 0; 
        descriptorWrite.dstArrayElement = 0;
        descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        descriptorWrite.descriptorCount = 1;
        descriptorWrite.pBufferInfo = &bufferInfo;

        vkUpdateDescriptorSets(pHammer->getDevice(), 1, &descriptorWrite, 0, nullptr);

    } else {
        
        void* mappedData;
        vkMapMemory(pHammer->getDevice(), bufferMemory, 0, newSize, 0, &mappedData);
        memcpy(mappedData, newData, static_cast<size_t>(newSize));
        vkUnmapMemory(pHammer->getDevice(), bufferMemory);
    }
}

void HammerSSBO::createStorageBuffer(const void* data) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = bufferSize;
    bufferInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(pHammer->getDevice(), &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create storage buffer!");
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(pHammer->getDevice(), buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = pHammer->findMemoryType(
        memRequirements.memoryTypeBits, 
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    if (vkAllocateMemory(pHammer->getDevice(), &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
        throw std::runtime_error("Failed to allocate storage buffer memory!");
    }

    vkBindBufferMemory(pHammer->getDevice(), buffer, bufferMemory, 0);

    if (data != nullptr) {
        void* mappedData;
        vkMapMemory(pHammer->getDevice(), bufferMemory, 0, bufferSize, 0, &mappedData);
        memcpy(mappedData, data, static_cast<size_t>(bufferSize));
        vkUnmapMemory(pHammer->getDevice(), bufferMemory);
    } else {
        throw std::runtime_error("ERROR: trying to create a shader storage buffer object without any data, data is nullptr\n");
    }
}

void HammerSSBO::allocateAndWriteDescriptorSet() {
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    // Accessing engine fields directly:
    allocInfo.descriptorPool = pHammer->getDescriptorPool(); 
    allocInfo.descriptorSetCount = 1;
    VkDescriptorSetLayout temp = pHammer->getSsboSetLayout();
    allocInfo.pSetLayouts = &temp;

    if (vkAllocateDescriptorSets(pHammer->getDevice(), &allocInfo, &SSBODescriptorSet) != VK_SUCCESS) {
        throw std::runtime_error("Failed to allocate SSBO descriptor set!");
    }

    VkDescriptorBufferInfo bufferInfo{};
    bufferInfo.buffer = buffer;
    bufferInfo.offset = 0;
    bufferInfo.range = bufferSize;

    VkWriteDescriptorSet descriptorWrite{};
    descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrite.dstSet = SSBODescriptorSet;
    descriptorWrite.dstBinding = 0; 
    descriptorWrite.dstArrayElement = 0;
    descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    descriptorWrite.descriptorCount = 1;
    descriptorWrite.pBufferInfo = &bufferInfo;

    vkUpdateDescriptorSets(pHammer->getDevice(), 1, &descriptorWrite, 0, nullptr);
}
