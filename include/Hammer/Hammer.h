/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HAMMER_H
#define HAMMER_H

#include <chrono>
#include <glm/ext/vector_float3.hpp>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>
#include <array>
#include <GLFW/glfw3.h>
#include <unordered_map>
#include <glm/gtx/hash.hpp>
#include <cstdint>
#include <cstring>
#include <vulkan/vulkan_core.h>
#include <thread>
#include <atomic>
#include <queue>
#include <mutex>
#include <condition_variable>

#include "../../lib/tiny_obj_loader.h"
#include "../../lib/stb_truetype.h"

// do not use

class HammerAsyncLogger {
private:
    std::queue<std::string> logQueue;
    std::mutex queueMutex;
    std::condition_variable cv;
    std::thread workerThread;
    std::atomic<bool> running{true};

    void ProcessLogs();

public:
    HammerAsyncLogger();
    ~HammerAsyncLogger();

    void Log(const std::string& message);
};

// use it like this
// std::string frameData = "X: " + std::to_string(posX) + 
//                         " | Y: " + std::to_string(posY) + 
//                         " | Z: " + std::to_string(posZ);

// g_Logger.Log(frameData); 


/*
 * Vulkan validation layers are a compile-time feature. They are enabled by
 * defining ENABLE_VULKAN_VALIDATION_LAYERS on the compiler command line,
 * which the demo CMakeLists does for every source file of the target when
 * built with:
 *   cmake -DENABLE_VULKAN_VALIDATION_LAYERS=ON ..
 * When the macro is not defined, all validation layer code is compiled out.
 */
struct HammerInfo {
public:
    // all of those var have a default because if someone forgets to add any of those it will work
    bool isFullscreen = false;
    int windowWidth = 400; // small for small screens
    int windowHeight = 340;
    std::string windowName = "Hammer";
    int maxTextures = 2048; // good for simple games
    bool mouseLock = false;
    float cameraSpeed = 1.0f;
    float renderDistance = 512.0f;
    VkDeviceSize stagingBufferSize = 1024*1024*16; // 16 mb
    float FPSTarget = 60.0f;
};

struct UniformBufferObject {
    alignas(16) glm::mat4 model;
    alignas(16) glm::mat4 view;
    alignas(16) glm::mat4 proj;
};

// Engine-owned light data (descriptor set 2, binding 0).
// This is where engine-wide light state lives. Right now that is the light-space
// matrix used by shadow-mapped shaders (it used to be a member of the UBO).
// Extend this struct when the engine needs to expose more light data globally.
struct HammerEngineLightData {
    alignas(16) glm::mat4 lightSpace = glm::mat4(1.0f);
};

// User light data (descriptor set 3, binding 0).
// Put an array of these in your own SSBO struct; the array size is completely
// up to you. There is no fixed maximum light count in Hammer.
struct HammerLight {
    // Use 0.0 - 1.0 range
    // Ambient: White at 20% intensity
    alignas(16) glm::vec4 ambientLightColor{1.0f, 1.0f, 1.0f, 0.00f};

    // Light Position
    alignas(16) glm::vec3 lightPosition{5.0f, 8.0f, 5.0f};

    // PADDING: This ensures lightColor starts on a 16-byte boundary
    float padding = 0.0f;

    // Light Color: Pure white at full intensity
    alignas(16) glm::vec4 lightColor{1.0f, 1.0f, 1.0f, 1.0f};
};

struct Vertex {
    glm::vec3 pos;
    glm::vec3 color;
    glm::vec2 texCoord;
    glm::vec3 normal;

    bool operator==(const Vertex& other) const {
        return pos == other.pos && 
               color == other.color && 
               texCoord == other.texCoord &&
               normal == other.normal; // Include normal in equality check
    }

    static VkVertexInputBindingDescription getBindingDescription();
    // Change array size from 3 to 4
    static std::array<VkVertexInputAttributeDescription, 4> getAttributeDescriptions(); 
};

// forward declaration of classes

class Hammer;
class HammerPipeline;
class HammerSSBO;
class HammerFont;
class HammerTexture;

struct MeshPushConstants {
    glm::mat4 modelMatrix;
    glm::ivec4 params; // x = receiveShadow (0/1), y/z/w reserved
}; // pass per-mesh data to shaders; extend params as needed

struct QueueFamilyIndices {
    std::optional<uint32_t> graphicsFamily;
    std::optional<uint32_t> presentFamily;

    bool isComplete();
};

struct SwapChainSupportDetails {
    VkSurfaceCapabilitiesKHR capabilities;
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> presentModes;
};

enum class HammerTextureFilter {
    Nearest,
    Linear
};

class HammerCustomTexture {
public:
    HammerCustomTexture(Hammer* pHammer, unsigned char* bitmapData, uint32_t width, uint32_t height, HammerTextureFilter filter);
    ~HammerCustomTexture();

    HammerCustomTexture(const HammerCustomTexture&) = delete;
    HammerCustomTexture& operator=(const HammerCustomTexture&) = delete;

    VkDescriptorSet descriptorSet = VK_NULL_HANDLE; 

private:
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory imageMemory = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;

    Hammer* pHammer;

    void createTextureImage(unsigned char* pixels, uint32_t texWidth, uint32_t texHeight);
    void createTextureSampler(HammerTextureFilter filter);
    void allocateDescriptorSet(); 
};

struct Char {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    char charName;
};

// Number of printable ASCII characters (space 0x20 through tilde 0x7E)
constexpr int kPrintableAsciiCount = 95;

class HammerFont {
public:
    HammerFont(Hammer* pHammer,const char* fontPath);
    HammerCustomTexture* createTextPtr(Hammer* pHammer, const char* word, unsigned char index, const unsigned int l_h, const unsigned int b_w, const unsigned int b_h, HammerTextureFilter filter);
    HammerCustomTexture* createFontAtlasPtr(Hammer* pHammer, unsigned char index, const unsigned int l_h, const unsigned int b_w, const unsigned int b_h, HammerTextureFilter filter);

    Char charCoor(int index, int totalChars, float xOffset, float yOffset, float charWidth, float charHeight, const char name);

    void convertTextToVertexAndIndex(std::vector<Vertex>* verticesToAdd, std::vector<uint32_t>* indicesToAdd, std::string textToConvertToVertex);

    Char space = charCoor(0, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, ' ');
    Char exclamation = charCoor(1, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '!');
    Char double_quote = charCoor(2, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '"');
    Char hash = charCoor(3, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '#');
    Char dollar = charCoor(4, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '$');
    Char percent = charCoor(5, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '%');
    Char ampersand = charCoor(6, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '&');
    Char single_quote = charCoor(7, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '\'');
    Char open_paren = charCoor(8, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '(');
    Char close_paren = charCoor(9, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, ')');
    Char asterisk = charCoor(10, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '*');
    Char plus = charCoor(11, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '+');
    Char comma = charCoor(12, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, ',');
    Char minus = charCoor(13, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '-');
    Char period = charCoor(14, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '.');
    Char slash = charCoor(15, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '/');
    Char num_0 = charCoor(16, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '0');
    Char num_1 = charCoor(17, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '1');
    Char num_2 = charCoor(18, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '2');
    Char num_3 = charCoor(19, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '3');
    Char num_4 = charCoor(20, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '4');
    Char num_5 = charCoor(21, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '5');
    Char num_6 = charCoor(22, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '6');
    Char num_7 = charCoor(23, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '7');
    Char num_8 = charCoor(24, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '8');
    Char num_9 = charCoor(25, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '9');
    Char colon = charCoor(26, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, ':');
    Char semicolon = charCoor(27, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, ';');
    Char less_than = charCoor(28, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '<');
    Char equal = charCoor(29, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '=');
    Char greater_than = charCoor(30, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '>');
    Char question_mark = charCoor(31, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '?');
    Char at = charCoor(32, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '@');
    Char A = charCoor(33, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'A');
    Char B = charCoor(34, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'B');
    Char C = charCoor(35, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'C');
    Char D = charCoor(36, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'D');
    Char E = charCoor(37, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'E');
    Char F = charCoor(38, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'F');
    Char G = charCoor(39, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'G');
    Char H = charCoor(40, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'H');
    Char I = charCoor(41, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'I');
    Char J = charCoor(42, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'J');
    Char K = charCoor(43, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'K');
    Char L = charCoor(44, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'L');
    Char M = charCoor(45, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'M');
    Char N = charCoor(46, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'N');
    Char O = charCoor(47, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'O');
    Char P = charCoor(48, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'P');
    Char Q = charCoor(49, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'Q');
    Char R = charCoor(50, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'R');
    Char S = charCoor(51, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'S');
    Char T = charCoor(52, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'T');
    Char U = charCoor(53, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'U');
    Char V = charCoor(54, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'V');
    Char W = charCoor(55, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'W');
    Char X = charCoor(56, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'X');
    Char Y = charCoor(57, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'Y');
    Char Z = charCoor(58, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'Z');
    Char open_bracket = charCoor(59, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '[');
    Char backslash = charCoor(60, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '\\');
    Char close_bracket = charCoor(61, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, ']');
    Char caret = charCoor(62, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '^');
    Char underscore = charCoor(63, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '_');
    Char backtick = charCoor(64, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '`');
    Char a = charCoor(65, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'a');
    Char b = charCoor(66, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'b');
    Char c = charCoor(67, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'c');
    Char d = charCoor(68, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'd');
    Char e = charCoor(69, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'e');
    Char f = charCoor(70, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'f');
    Char g = charCoor(71, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'g');
    Char h = charCoor(72, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'h');
    Char i = charCoor(73, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'i');
    Char j = charCoor(74, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'j');
    Char k = charCoor(75, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'k');
    Char l = charCoor(76, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'l');
    Char m = charCoor(77, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'm');
    Char n = charCoor(78, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'n');
    Char o = charCoor(79, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'o');
    Char p = charCoor(80, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'p');
    Char q = charCoor(81, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'q');
    Char r = charCoor(82, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'r');
    Char s = charCoor(83, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 's');
    Char t = charCoor(84, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 't');
    Char u = charCoor(85, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'u');
    Char v = charCoor(86, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'v');
    Char w = charCoor(87, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'w');
    Char x = charCoor(88, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'x');
    Char y = charCoor(89, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'y');
    Char z = charCoor(90, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, 'z');
    Char open_brace = charCoor(91, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '{');
    Char pipe = charCoor(92, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '|');
    Char close_brace = charCoor(93, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '}');
    Char tilde = charCoor(94, kPrintableAsciiCount, 0, 0, 0.8f, 3.0f, '~');

    std::vector<Char> allCharVectors = {
        space, exclamation, double_quote, hash, dollar, percent, ampersand, single_quote,
        open_paren, close_paren, asterisk, plus, comma, minus, period, slash,
        num_0, num_1, num_2, num_3, num_4, num_5, num_6, num_7, num_8, num_9,
        colon, semicolon, less_than, equal, greater_than, question_mark, at,
        A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        open_bracket, backslash, close_bracket, caret, underscore, backtick,
        a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v, w, x, y, z,
        open_brace, pipe, close_brace, tilde
    };

private:
    stbtt_fontinfo* fonts = NULL;
    unsigned short fontSize = 0;

    Hammer* pHammer;
};

// Custom hash for Vertex
namespace std {
    template<> struct hash<Vertex> {
        size_t operator()(Vertex const& vertex) const {
            return ((hash<glm::vec3>()(vertex.pos) ^
                   (hash<glm::vec3>()(vertex.color) << 1)) >> 1) ^
                   (hash<glm::vec2>()(vertex.texCoord) << 1) ^
                   (hash<glm::vec3>()(vertex.normal) << 1);
        }
    };
}

class HammerModel {
public:
    std::vector<Vertex> vertexData;
    std::vector<uint32_t> indexData;

    HammerModel(const std::string& path);
};

class HammerTexture {
public:
    HammerTexture(Hammer* pHammer, const std::string& path, HammerTextureFilter filter);
    ~HammerTexture();

    HammerTexture(const HammerTexture&) = delete;
    HammerTexture& operator=(const HammerTexture&) = delete;

    VkDescriptorSet descriptorSet = VK_NULL_HANDLE; 

private:
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory imageMemory = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;

    uint32_t mipLevels;
    VkImage textureImage;

    Hammer* pHammer;

    void createTextureImage(const std::string& path);
    void createTextureSampler(HammerTextureFilter filter);
    void allocateDescriptorSet(); 
};

struct ShadowPushConstants {
    glm::mat4 lightSpaceModel;
};

class HammerMesh {
public:
    HammerMesh(Hammer* pHammer, 
                HammerPipeline* pPipeline, 
                HammerTexture* pTexture, 
                const std::vector<Vertex>& vertices, 
                const std::vector<uint32_t>& indices);

    
    ~HammerMesh();

    bool draw = true;
    bool castShadow = true;
    bool receiveShadow = true;

    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 rotation = glm::vec3(0.0f);
    glm::vec3 scale    = glm::vec3(1.0f);

    std::vector<Vertex> vertexData;
    std::vector<uint32_t> indexData;

    HammerMesh(const HammerMesh&) = delete;
    HammerMesh& operator=(const HammerMesh&) = delete;

    void bindAndDraw(VkCommandBuffer commandBuffer, uint32_t currentFrame);
    void bindAndDrawShadow(VkCommandBuffer commandBuffer, VkPipelineLayout shadowPipelineLayout, const glm::mat4& lightSpaceMatrix);
    
    HammerPipeline* getPipeline() const { return pPipeline; }
    HammerTexture* getTexture() const { return pTexture; }
    
    void syncVertexIndexBuffers();

    uint32_t getIndexCount();

private:

    void createVertexBuffer(const std::vector<Vertex>& vertices);
    void createIndexBuffer(const std::vector<uint32_t>& indices);

    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingBufferMemory = VK_NULL_HANDLE;

    Hammer* pHammer;

    HammerPipeline* pPipeline;
    HammerTexture* pTexture;

    VkDeviceSize oldIndexDataSize; // should be updated on *ANY* buffer operation
    VkDeviceSize oldVertexDataSize;

    VkBuffer vertexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory vertexBufferMemory = VK_NULL_HANDLE;
    VkBuffer indexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory indexBufferMemory = VK_NULL_HANDLE;

    uint32_t indexCount;
};

// Descriptor set layout used by every HammerPipeline:
//   set 0, binding 0: engine UBO (view, proj)
//   set 1, binding 0: user texture (combined image sampler)
//   set 2, binding 0: engine light data SSBO (HammerEngineLightData)
//   set 3, binding 0: user light data SSBO (usually an array of HammerLight)
//   set 4, binding 0: generic user SSBO
//   set 5, binding 0: engine shadow map (only if a shadow pipeline exists)
class HammerPipeline {
public:
    HammerPipeline(
        Hammer* pHammer, 
        const std::string& vertPath, 
        const std::string& fragPath,
        bool wireframeMode,
        bool triangleRender2SideMode,
        HammerSSBO* targetSSBO,
        HammerSSBO* targetLightSSBO = nullptr
    );

        // TODO:
    // HammerMesh(HammerSSBO* targetSSBO) : SSBO(targetSSBO) {
    //     // i can now access SSBO->getBuffer() when setting up your 
    //     // vkUpdateDescriptorSets or binding resources.
    // }

    ~HammerPipeline();

    HammerPipeline(const HammerPipeline&) = delete;
    HammerPipeline& operator=(const HammerPipeline&) = delete;

    void bind(VkCommandBuffer commandBuffer);
    void createGraphicsPipeline(
        const std::string& vertPath, 
        const std::string& fragPath,
        bool wireframeMode,
        bool triangleRender2SideMode);

    Hammer* pHammer;
    VkPipeline graphicsPipeline = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    // Set 4: generic user SSBO. Use it for anything (unit data, material data...).
    HammerSSBO* pSSBO = nullptr;
    // Set 3: user light SSBO. Typically an array of HammerLight inside a struct.
    HammerSSBO* pLightSSBO = nullptr;
    // True when this pipeline's layout includes the shadow map set.
    bool hasShadowMapBinding = false;
    uint32_t shadowSetIndex = 0;
};


// Dedicated depth-only pipeline for shadow-map rendering. It owns the shadow
// render pass, depth textures, sampler, descriptor sets and the graphics
// pipeline, so shadows no longer have to be initialized through Hammer.
// The constructor mirrors HammerPipeline's rasterization inputs (minus the
// fragment shader and SSBO, which a depth-only pass does not need).
class HammerRasterShadowPipeline {
public:
    HammerRasterShadowPipeline(
        Hammer* pHammer,
        const std::string& vertPath,
        bool wireframeMode,
        bool triangleRender2SideMode,
        uint32_t resolution = 2048
    );

    ~HammerRasterShadowPipeline();

    HammerRasterShadowPipeline(const HammerRasterShadowPipeline&) = delete;
    HammerRasterShadowPipeline& operator=(const HammerRasterShadowPipeline&) = delete;

    void setEnabled(bool enabled) { shadowsEnabled = enabled && shadowResourcesReady; }
    bool isEnabled() const { return shadowsEnabled && shadowResourcesReady; }

    void updateLightMatrix(const glm::vec3& lightPosition,
                           const glm::vec3& target = glm::vec3(0.0f),
                           float orthoSize = 20.0f,
                           float nearPlane = 0.1f,
                           float farPlane = 100.0f);

    void record(VkCommandBuffer commandBuffer,
                const std::vector<HammerMesh*>& meshes,
                uint32_t frameIndex);

    VkDescriptorSet getDescriptorSet(uint32_t frameIndex) const {
        if (shadowDescriptorSets.empty()) return VK_NULL_HANDLE;
        return shadowDescriptorSets[frameIndex % shadowDescriptorSets.size()];
    }
    VkDescriptorSetLayout getSetLayout() const { return shadowSetLayout; }
    VkRenderPass getRenderPass() const { return shadowRenderPass; }
    uint32_t getResolution() const { return shadowMapResolution; }
    glm::mat4 getLightSpaceMatrix() const { return lightSpaceMatrix; }

    Hammer* pHammer;
    VkPipeline graphicsPipeline = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;

private:
    void createResources();
    void createRenderPass();
    void createSampler();
    void createDescriptorSetLayout();
    void createPipeline(const std::string& vertPath,
                        bool wireframeMode,
                        bool triangleRender2SideMode);
    void destroyResources();

    bool shadowsEnabled = false;
    bool shadowResourcesReady = false;
    uint32_t shadowMapResolution = 2048;
    float shadowDepthBiasConstant = 1.5f;
    float shadowDepthBiasSlope = 2.0f;

    // Per-frame-in-flight resources to avoid GPU hazards when MAX_FRAMES_IN_FLIGHT > 1.
    std::vector<VkImage> shadowImages;
    std::vector<VkDeviceMemory> shadowImageMemories;
    std::vector<VkImageView> shadowImageViews;
    std::vector<VkFramebuffer> shadowFramebuffers;
    std::vector<VkDescriptorSet> shadowDescriptorSets;

    VkSampler shadowSampler = VK_NULL_HANDLE;
    VkRenderPass shadowRenderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout shadowSetLayout = VK_NULL_HANDLE;

    glm::mat4 lightSpaceMatrix = glm::mat4(1.0f);
};


class Hammer {
public:

    Hammer(HammerInfo info) {
        this->windowWidth = info.windowWidth;
        this->windowHeight = info.windowHeight;
        this->windowName = info.windowName;
        this->maxTextures = info.maxTextures;
        this->mouseLock = info.mouseLock;
        this->cameraSpeed = info.cameraSpeed;
        this->renderDistance = info.renderDistance;
        this->setMaxBufferSize(info.stagingBufferSize); // 16 mb of staging size
        this->setFPSTarget(info.FPSTarget);
    }

    uint32_t windowWidth;
    uint32_t windowHeight;

    float yaw = -90.0f; // Horizontal angle
    float pitch = 0.0f; // Vertical angle
    float cameraSpeed = 0.01f; // Speed of movement
    float sensitivity = 0.05f; 
    bool mouseCapture = true;

    glm::vec3 cameraPosition = glm::vec3(0.0f, 0.0f, 3.0f); // Initial position
    glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);   // Forward direction
    glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);       // Up direction

    std::vector<HammerMesh*> meshes;

    GLFWwindow* window; // GLFW window

    GLFWmonitor* targetMonitor = nullptr;

    // system info
    std::string windowName = "Hammer";
    std::string GPUName = "NONE SELECTED";
    std::string driverName = "NONE SELECTED";
    std::string driverInfo = "NONE SELECTED";
    uint32_t driverVersion = 0;

    bool mouseLock = false;

    float renderDistance = 512.0f; // how fare the camera can see, bigger the numbre bigger the buffers more memory needed

    float cameraFallSpeed = 0.01; // how fast the camera falls in gravaty enabled.

    // Frame rate funcs/vars
    int FPS = 0;
    void setFPSTarget(float nextFPSTarget);
    void setFrameMSTarget(float nextFrameMSTarget);
    void sleepForTargetFrameRate(); // note this will fuck everything up when/if i add any multithreading
    float getFPSTarget();
    float getFrameMSTarget();

    // init functions
    void InitImgui();
    void initWindow(); // GLFW window init
    void initVulkan(); // vulkan init

    // rendering functions
    void drawPassStart();
    void addMeshRenderer(HammerMesh* mesh);
    void drawPassEnd();
    void drawFrame(); // function to call a new frame
    void updateFrameTimeStart();
    void removeMeshRenderer(int index);


    void cleanup(); // engine clean up.

    void updateCameraDefaultGravety3D(bool fall);

    void updateCameraDefault3D();

    void updateCameraDefault2D();

    void updateFrameTimeEnd();

    HammerMesh* CreateTextQuad(HammerPipeline* pPipeline, HammerTexture* textTexture, float x, float y, float width, float height);
    HammerMesh* CreateTextQuad(HammerPipeline* pPipeline, HammerCustomTexture* textTexture, float x, float y, float width, float height);

    void setMaxBufferSize(VkDeviceSize size);

    // Shadow mapping. The shadow pipeline is created by constructing a
    // HammerRasterShadowPipeline; there is no engine-side initShadows() entry
    // point anymore. These helpers forward to the registered shadow pipeline.
    void updateShadowLightMatrix(const glm::vec3& lightPosition,
                                 const glm::vec3& target = glm::vec3(0.0f),
                                 float orthoSize = 20.0f,
                                 float nearPlane = 0.1f,
                                 float farPlane = 100.0f);
    void setShadowsEnabled(bool enabled) {
        if (shadowPipeline != nullptr) shadowPipeline->setEnabled(enabled);
    }
    bool isShadowsEnabled() const {
        return shadowPipeline != nullptr && shadowPipeline->isEnabled();
    }
    VkDescriptorSet getShadowDescriptorSet(uint32_t frameIndex) const {
        if (shadowPipeline == nullptr) return VK_NULL_HANDLE;
        return shadowPipeline->getDescriptorSet(frameIndex);
    }
    VkDescriptorSetLayout getShadowSetLayout() const {
        return shadowPipeline != nullptr ? shadowPipeline->getSetLayout() : VK_NULL_HANDLE;
    }
    glm::mat4 getLightSpaceMatrix() const {
        return shadowPipeline != nullptr ? shadowPipeline->getLightSpaceMatrix() : glm::mat4(1.0f);
    }
    HammerRasterShadowPipeline* getShadowPipeline() const { return shadowPipeline; }




    // functions which the users should not call

    void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory);

    void copyBuffer(VkBuffer srcBuffer, VkBuffer dstBuffer, VkDeviceSize size);

    VkShaderModule createShaderModule(const std::vector<char>& code);

    std::vector<char> readFile(const std::string& filename);

    VkCommandBuffer beginSingleTimeCommands();

    void endSingleTimeCommands(VkCommandBuffer commandBuffer);

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);

    void copyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height);

    void createImage(uint32_t width, uint32_t height, uint32_t mipLevels, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VkDeviceMemory& imageMemory);

    void transitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels);

    VkImageView createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags, uint32_t mipLevels);

    void generateMipmaps(VkImage image, VkFormat imageFormat, int32_t texWidth, int32_t texHeight, uint32_t mipLevels);

    VkDescriptorPool getDescriptorPool() {
        return descriptorPool;
    }

    VkDevice getDevice() {
        return device;
    }

    VkPhysicalDevice getPhysicalDevice() {
        return physicalDevice;
    }

    VkQueue getGraphicsQueue() {
        return graphicsQueue;
    }

    std::vector<VkDescriptorSet> getGlobalDescriptorSets() {
        return globalDescriptorSets;
    }

    VkRenderPass getRenderPass() {
        return renderPass;
    }

    VkDescriptorSetLayout getGlobalSetLayout(){
        return globalSetLayout;
    }

    VkDescriptorSetLayout getTextureSetLayout() {
        return textureSetLayout;
    }

    VkDescriptorSetLayout getSSBOSetLayout() {
        return SSBOSetLayout;
    }

    // Engine-owned light data descriptor set (set 2). Bound automatically by meshes.
    VkDescriptorSet getEngineLightDescriptorSet(uint32_t frameIndex);

    // used for updating buffers super fast and avoiding buffer creating overhead
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingBufferMemory = VK_NULL_HANDLE;
    VkDeviceSize stagingBufferSize = 0;

    VkBuffer stagingBuffer2 = VK_NULL_HANDLE;
    VkDeviceMemory stagingBuffer2Memory = VK_NULL_HANDLE;
    VkDeviceSize stagingBuffer2Size = 0;

private:

    float FPSTarget = 0.0f;
    float frameTargetMS = 0.0f;

    bool isFullscreen = false;

    bool useImGui = false;

    int maxTextures = 1000;

    double currentTime = glfwGetTime();
    std::chrono::time_point<std::chrono::high_resolution_clock> start;

	double mouseX;
	double mouseY;

	float lastX = 0, lastY = 0;
	bool firstMouse = true;

	VkInstance instance;
#ifdef ENABLE_VULKAN_VALIDATION_LAYERS
	VkDebugUtilsMessengerEXT debugMessenger;
#endif
	VkSurfaceKHR surface;

	VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
	VkDevice device;

	VkQueue graphicsQueue;
	VkQueue presentQueue;

	VkSwapchainKHR swapChain;
	std::vector<VkImage> swapChainImages;
	VkFormat swapChainImageFormat;
	VkExtent2D swapChainExtent;
	std::vector<VkImageView> swapChainImageViews;
	std::vector<VkFramebuffer> swapChainFramebuffers;

	VkRenderPass renderPass;
	VkDescriptorSetLayout globalSetLayout; 
    VkDescriptorSetLayout textureSetLayout;
    VkDescriptorSetLayout SSBOSetLayout;
    std::vector<VkDescriptorSet> globalDescriptorSets;

	VkCommandPool commandPool;

	VkImage depthImage;
	VkDeviceMemory depthImageMemory;
	VkImageView depthImageView;

    std::vector<VkFence> imagesInFlight;

	std::vector<VkBuffer> uniformBuffers;
	std::vector<VkDeviceMemory> uniformBuffersMemory;
	std::vector<void*> uniformBuffersMapped;

    // Engine-owned light data SSBOs (set 2). One per frame in flight so the
    // CPU can update the light-space matrix without racing the GPU.
    std::vector<HammerSSBO*> engineLightSSBOs;

	VkDescriptorPool descriptorPool;
	std::vector<VkDescriptorSet> descriptorSets;

    VkDescriptorPool imguiPool;

	std::vector<VkCommandBuffer> commandBuffers;

	std::vector<VkSemaphore> imageAvailableSemaphores;
	std::vector<VkSemaphore> renderFinishedSemaphores;
	std::vector<VkFence> inFlightFences;
	uint32_t currentFrame = 0;

    // Shadow pipeline registered by HammerRasterShadowPipeline. The pipeline
    // object owns all shadow resources; Hammer only forwards to it.
    HammerRasterShadowPipeline* shadowPipeline = nullptr;

    void registerShadowPipeline(HammerRasterShadowPipeline* pipeline);
    void unregisterShadowPipeline(HammerRasterShadowPipeline* pipeline);

    friend class HammerRasterShadowPipeline;

    double previousTime = glfwGetTime();
    int frameCount = 0;

    std::chrono::milliseconds totalFrameTime;

	bool framebufferResized = false;

    void createStagingBuffer();

    static void framebufferResizeCallback(GLFWwindow* window, int width, int height);

    void mouseCallback(double xpos, double ypos);

    void cleanupSwapChain();

    void recreateSwapChain();

    void createInstance();

#ifdef ENABLE_VULKAN_VALIDATION_LAYERS
    void populateDebugMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT& createInfo);

    void setupDebugMessenger();
#endif

    void createSurface();

    void pickPhysicalDevice();

    void createLogicalDevice();

    void createSwapChain();

    void createImageViews();

    void createRenderPass();

    void createDescriptorSetLayout();

    void createGraphicsPipeline();

    void createFramebuffers();

    void createCommandPool();

    void createDepthResources();

    VkFormat findSupportedFormat(const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features);

    VkFormat findDepthFormat();

    bool hasStencilComponent(VkFormat format);

    // Shadow mapping internals
    void recordShadowPass(VkCommandBuffer commandBuffer);

    void createTextureImage();

    void createTextureSampler();

    void createVertexBuffer();

    void createIndexBuffer();

    void createUniformBuffers();

    void createEngineLightData();

    void createDescriptorPool();

    void createDescriptorSets();

    void createCommandBuffers();

    void recordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex);

    void createSyncObjects();

    void updateUniformBuffer(uint32_t currentImage);

    VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats);

    VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes);

    VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities);

    SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice device);

    bool isDeviceSuitable(VkPhysicalDevice device);

    bool checkDeviceExtensionSupport(VkPhysicalDevice device);

    QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device);

    std::vector<const char*> getRequiredExtensions();

#ifdef ENABLE_VULKAN_VALIDATION_LAYERS
    bool checkValidationLayerSupport();

    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity, VkDebugUtilsMessageTypeFlagsEXT messageType, const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData);
#endif

};

class HammerSSBO {
private:
    Hammer* pHammer;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
    VkDeviceSize bufferSize;
    VkDescriptorSet SSBODescriptorSet = VK_NULL_HANDLE;

public:
    HammerSSBO(Hammer* pHammer, const void* data, VkDeviceSize size);

    ~HammerSSBO();

    VkBuffer getBuffer();
    VkDeviceSize getSize();
    VkDescriptorSet getDescriptorSet();

    void updateData(const void* newData, VkDeviceSize newSize);

private:
    void createStorageBuffer(const void* data);

    void allocateAndWriteDescriptorSet();
};

#endif
