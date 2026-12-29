/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */


#version 450

// Must match HAMMER_MAX_SHADOW_MAPS in Hammer.h.
#define MAX_SHADOW_MAPS 64

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 model;
    mat4 view;
    mat4 proj;
} ubo;

layout(set = 1, binding = 0) uniform sampler2D texSampler;

// User light data (set 2). Must match HammerLight in C++.
struct Light {
    vec4 ambientLightColor;
    vec3 lightPosition;
    float padding;
    vec4 lightColor;
};

// The array size is a user choice. Change it freely (and add lights to your HammerRasterShadowPipeline).
layout(set = 2, binding = 0) readonly buffer LightBuffer {
    Light lights[2];
} lightBuffer;

// Generic user SSBO (set 3). whatever the user wants
// layout(set = 3, binding = 0) readonly buffer UserBuffer {
//     vec4 test;
// } UserData;

// Shadow data (set 4), owned by HammerRasterShadowPipeline.
// One shadow map binding per light (bindings 0..MAX_SHADOW_MAPS-1) and the
// light-space matrices at binding MAX_SHADOW_MAPS. Add/remove declarations here
// if you change MAX_SHADOW_MAPS.

layout(set = 4, binding = 0) uniform sampler2D shadowMap0;
layout(set = 4, binding = 1) uniform sampler2D shadowMap1;
layout(set = 4, binding = 2) uniform sampler2D shadowMap2;
layout(set = 4, binding = 3) uniform sampler2D shadowMap3;
layout(set = 4, binding = 4) uniform sampler2D shadowMap4;
layout(set = 4, binding = 5) uniform sampler2D shadowMap5;
layout(set = 4, binding = 6) uniform sampler2D shadowMap6;
layout(set = 4, binding = 7) uniform sampler2D shadowMap7;
layout(set = 4, binding = 8) uniform sampler2D shadowMap8;
layout(set = 4, binding = 9) uniform sampler2D shadowMap9;
layout(set = 4, binding = 10) uniform sampler2D shadowMap10;
layout(set = 4, binding = 11) uniform sampler2D shadowMap11;
layout(set = 4, binding = 12) uniform sampler2D shadowMap12;
layout(set = 4, binding = 13) uniform sampler2D shadowMap13;
layout(set = 4, binding = 14) uniform sampler2D shadowMap14;
layout(set = 4, binding = 15) uniform sampler2D shadowMap15;
layout(set = 4, binding = 16) uniform sampler2D shadowMap16;
layout(set = 4, binding = 17) uniform sampler2D shadowMap17;
layout(set = 4, binding = 18) uniform sampler2D shadowMap18;
layout(set = 4, binding = 19) uniform sampler2D shadowMap19;
layout(set = 4, binding = 20) uniform sampler2D shadowMap20;
layout(set = 4, binding = 21) uniform sampler2D shadowMap21;
layout(set = 4, binding = 22) uniform sampler2D shadowMap22;
layout(set = 4, binding = 23) uniform sampler2D shadowMap23;
layout(set = 4, binding = 24) uniform sampler2D shadowMap24;
layout(set = 4, binding = 25) uniform sampler2D shadowMap25;
layout(set = 4, binding = 26) uniform sampler2D shadowMap26;
layout(set = 4, binding = 27) uniform sampler2D shadowMap27;
layout(set = 4, binding = 28) uniform sampler2D shadowMap28;
layout(set = 4, binding = 29) uniform sampler2D shadowMap29;
layout(set = 4, binding = 30) uniform sampler2D shadowMap30;
layout(set = 4, binding = 31) uniform sampler2D shadowMap31;
layout(set = 4, binding = 32) uniform sampler2D shadowMap32;
layout(set = 4, binding = 33) uniform sampler2D shadowMap33;
layout(set = 4, binding = 34) uniform sampler2D shadowMap34;
layout(set = 4, binding = 35) uniform sampler2D shadowMap35;
layout(set = 4, binding = 36) uniform sampler2D shadowMap36;
layout(set = 4, binding = 37) uniform sampler2D shadowMap37;
layout(set = 4, binding = 38) uniform sampler2D shadowMap38;
layout(set = 4, binding = 39) uniform sampler2D shadowMap39;
layout(set = 4, binding = 40) uniform sampler2D shadowMap40;
layout(set = 4, binding = 41) uniform sampler2D shadowMap41;
layout(set = 4, binding = 42) uniform sampler2D shadowMap42;
layout(set = 4, binding = 43) uniform sampler2D shadowMap43;
layout(set = 4, binding = 44) uniform sampler2D shadowMap44;
layout(set = 4, binding = 45) uniform sampler2D shadowMap45;
layout(set = 4, binding = 46) uniform sampler2D shadowMap46;
layout(set = 4, binding = 47) uniform sampler2D shadowMap47;
layout(set = 4, binding = 48) uniform sampler2D shadowMap48;
layout(set = 4, binding = 49) uniform sampler2D shadowMap49;
layout(set = 4, binding = 50) uniform sampler2D shadowMap50;
layout(set = 4, binding = 51) uniform sampler2D shadowMap51;
layout(set = 4, binding = 52) uniform sampler2D shadowMap52;
layout(set = 4, binding = 53) uniform sampler2D shadowMap53;
layout(set = 4, binding = 54) uniform sampler2D shadowMap54;
layout(set = 4, binding = 55) uniform sampler2D shadowMap55;
layout(set = 4, binding = 56) uniform sampler2D shadowMap56;
layout(set = 4, binding = 57) uniform sampler2D shadowMap57;
layout(set = 4, binding = 58) uniform sampler2D shadowMap58;
layout(set = 4, binding = 59) uniform sampler2D shadowMap59;
layout(set = 4, binding = 60) uniform sampler2D shadowMap60;
layout(set = 4, binding = 61) uniform sampler2D shadowMap61;
layout(set = 4, binding = 62) uniform sampler2D shadowMap62;
layout(set = 4, binding = 63) uniform sampler2D shadowMap63;

layout(set = 4, binding = 64) readonly buffer ShadowLightSpaceBuffer {
    mat4 lightSpace[MAX_SHADOW_MAPS];
} shadowLights;

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 fragWorldPos;
layout(location = 3) in vec3 fragNormal;
layout(location = 4) flat in int fragReceiveShadow;

layout(location = 0) out vec4 outColor;

// Sampler arrays cannot be indexed dynamically on every driver, so select the
// shadow map with constant expressions in an if-ladder instead.
float sampleShadowMap(int index, vec2 uv) {
    if (index == 0) return texture(shadowMap0, uv).r;
    if (index == 1) return texture(shadowMap1, uv).r;
    if (index == 2) return texture(shadowMap2, uv).r;
    if (index == 3) return texture(shadowMap3, uv).r;
    if (index == 4) return texture(shadowMap4, uv).r;
    if (index == 5) return texture(shadowMap5, uv).r;
    if (index == 6) return texture(shadowMap6, uv).r;
    if (index == 7) return texture(shadowMap7, uv).r;
    if (index == 8) return texture(shadowMap8, uv).r;
    if (index == 9) return texture(shadowMap9, uv).r;
    if (index == 10) return texture(shadowMap10, uv).r;
    if (index == 11) return texture(shadowMap11, uv).r;
    if (index == 12) return texture(shadowMap12, uv).r;
    if (index == 13) return texture(shadowMap13, uv).r;
    if (index == 14) return texture(shadowMap14, uv).r;
    if (index == 15) return texture(shadowMap15, uv).r;
    if (index == 16) return texture(shadowMap16, uv).r;
    if (index == 17) return texture(shadowMap17, uv).r;
    if (index == 18) return texture(shadowMap18, uv).r;
    if (index == 19) return texture(shadowMap19, uv).r;
    if (index == 20) return texture(shadowMap20, uv).r;
    if (index == 21) return texture(shadowMap21, uv).r;
    if (index == 22) return texture(shadowMap22, uv).r;
    if (index == 23) return texture(shadowMap23, uv).r;
    if (index == 24) return texture(shadowMap24, uv).r;
    if (index == 25) return texture(shadowMap25, uv).r;
    if (index == 26) return texture(shadowMap26, uv).r;
    if (index == 27) return texture(shadowMap27, uv).r;
    if (index == 28) return texture(shadowMap28, uv).r;
    if (index == 29) return texture(shadowMap29, uv).r;
    if (index == 30) return texture(shadowMap30, uv).r;
    if (index == 31) return texture(shadowMap31, uv).r;
    if (index == 32) return texture(shadowMap32, uv).r;
    if (index == 33) return texture(shadowMap33, uv).r;
    if (index == 34) return texture(shadowMap34, uv).r;
    if (index == 35) return texture(shadowMap35, uv).r;
    if (index == 36) return texture(shadowMap36, uv).r;
    if (index == 37) return texture(shadowMap37, uv).r;
    if (index == 38) return texture(shadowMap38, uv).r;
    if (index == 39) return texture(shadowMap39, uv).r;
    if (index == 40) return texture(shadowMap40, uv).r;
    if (index == 41) return texture(shadowMap41, uv).r;
    if (index == 42) return texture(shadowMap42, uv).r;
    if (index == 43) return texture(shadowMap43, uv).r;
    if (index == 44) return texture(shadowMap44, uv).r;
    if (index == 45) return texture(shadowMap45, uv).r;
    if (index == 46) return texture(shadowMap46, uv).r;
    if (index == 47) return texture(shadowMap47, uv).r;
    if (index == 48) return texture(shadowMap48, uv).r;
    if (index == 49) return texture(shadowMap49, uv).r;
    if (index == 50) return texture(shadowMap50, uv).r;
    if (index == 51) return texture(shadowMap51, uv).r;
    if (index == 52) return texture(shadowMap52, uv).r;
    if (index == 53) return texture(shadowMap53, uv).r;
    if (index == 54) return texture(shadowMap54, uv).r;
    if (index == 55) return texture(shadowMap55, uv).r;
    if (index == 56) return texture(shadowMap56, uv).r;
    if (index == 57) return texture(shadowMap57, uv).r;
    if (index == 58) return texture(shadowMap58, uv).r;
    if (index == 59) return texture(shadowMap59, uv).r;
    if (index == 60) return texture(shadowMap60, uv).r;
    if (index == 61) return texture(shadowMap61, uv).r;
    if (index == 62) return texture(shadowMap62, uv).r;
    if (index == 63) return texture(shadowMap63, uv).r;
    return 1.0;
}

float calculateShadow(int shadowMapIndex, vec4 fragPosLightSpaceNdc, vec3 normal, vec3 lightDir) {
    // Perspective divide to NDC
    vec3 projCoords = fragPosLightSpaceNdc.xyz / fragPosLightSpaceNdc.w;

    // Outside the light frustum = no shadow
    if (projCoords.z > 1.0 || projCoords.z < 0.0) {
        return 0.0;
    }

    // Transform XY from NDC [-1,1] to UV [0,1]
    projCoords.xy = projCoords.xy * 0.5 + 0.5;

    // If outside shadow map, treat as lit (sampler border is also white).
    if (projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 0.0;
    }

    float currentDepth = projCoords.z;

    // All shadow maps of one HammerRasterShadowPipeline share a resolution.
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap0, 0));

    // Slope-scaled bias to reduce acne on grazing angles (self-shadowing).
    float ndotl = max(dot(normal, lightDir), 0.0);
    float texelSizeWorld = texelSize.x;
    float bias = max(0.004 * (1.0 - ndotl), 0.0015) + texelSizeWorld * 0.5;

    // Simple 3x3 PCF for softer edges
    float shadow = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = sampleShadowMap(shadowMapIndex, projCoords.xy + vec2(x, y) * texelSize);
            shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }
    shadow /= 9.0;
    return shadow;
}

void main() {
    vec3 normal = normalize(fragNormal);

    vec3 lighting = vec3(0.0);
    for (int i = 0; i < 2; ++i) { // for every light
        vec3 lightDir = normalize(lightBuffer.lights[i].lightPosition - fragWorldPos);
        float diffIntensity = max(dot(normal, lightDir), 0.0);

        vec3 diffuse = diffIntensity * (lightBuffer.lights[i].lightColor.rgb * lightBuffer.lights[i].lightColor.a);
        vec3 ambient = lightBuffer.lights[i].ambientLightColor.rgb * lightBuffer.lights[i].ambientLightColor.a;

        // Each light has its own shadow map and light-space matrix, both indexed
        // by the light index. Shadow affects direct light only (keep ambient).
        float shadow = 0.0;
        if (fragReceiveShadow == 1) {
            vec4 fragPosLightSpace = shadowLights.lightSpace[i] * vec4(fragWorldPos, 1.0);
            shadow = calculateShadow(i, fragPosLightSpace, normal, lightDir);
        }

        lighting += ambient + (1.0 - shadow) * diffuse;
    }

    vec4 texColor = texture(texSampler, fragTexCoord);
    vec3 finalColor = lighting * texColor.rgb;

    outColor = vec4(finalColor, texColor.a);
}
