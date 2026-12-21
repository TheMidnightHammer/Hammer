/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#version 450

// Must match HAMMER_MAX_SHADOW_MAPS in Hammer.h.
#define MAX_SHADOW_MAPS 8

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 model;
    mat4 view;
    mat4 proj;
} ubo;

layout(set = 1, binding = 0) uniform sampler2D texSampler;

// User light data (set 3). Must match HammerLight in C++.
struct Light {
    vec4 ambientLightColor;
    vec3 lightPosition;
    float padding;
    vec4 lightColor;
};

// The array size is a user choice. Change it freely (and change SceneLights in C++).
layout(set = 3, binding = 0) readonly buffer LightBuffer {
    Light lights[2];
} lightBuffer;

// Generic user SSBO (set 4). whatever the user wants
// layout(set = 4, binding = 0) readonly buffer UserBuffer {
//     vec4 test;
// } UserData;

// Shadow data (set 5), owned by HammerRasterShadowPipeline.
// One shadow map binding per light (bindings 0..MAX_SHADOW_MAPS-1) and the
// light-space matrices at binding MAX_SHADOW_MAPS. Add/remove declarations here
// if you change MAX_SHADOW_MAPS.
layout(set = 5, binding = 0) uniform sampler2D shadowMap0;
layout(set = 5, binding = 1) uniform sampler2D shadowMap1;
layout(set = 5, binding = 2) uniform sampler2D shadowMap2;
layout(set = 5, binding = 3) uniform sampler2D shadowMap3;
layout(set = 5, binding = 4) uniform sampler2D shadowMap4;
layout(set = 5, binding = 5) uniform sampler2D shadowMap5;
layout(set = 5, binding = 6) uniform sampler2D shadowMap6;
layout(set = 5, binding = 7) uniform sampler2D shadowMap7;

layout(set = 5, binding = 8) readonly buffer ShadowLightSpaceBuffer {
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
