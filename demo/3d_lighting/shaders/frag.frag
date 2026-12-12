/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#version 450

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

// Generic user SSBO (set 4). This demo uses it as a simple tint.
layout(set = 4, binding = 0) readonly buffer UserBuffer {
    vec4 tint;
} userData;

// Shadow map (depth). Bound as set 5 when the pipeline includes shadow support.
layout(set = 5, binding = 0) uniform sampler2D shadowMap;

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 fragWorldPos;
layout(location = 3) in vec3 fragNormal; 
layout(location = 4) in vec4 fragPosLightSpace;
layout(location = 5) flat in int fragReceiveShadow;

layout(location = 0) out vec4 outColor;

float calculateShadow(vec4 fragPosLightSpaceNdc, vec3 normal, vec3 lightDir) {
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

    // Slope-scaled bias to reduce acne on grazing angles (self-shadowing).
    float ndotl = max(dot(normal, lightDir), 0.0);
    float texelSizeWorld = 1.0 / float(textureSize(shadowMap, 0).x);
    float bias = max(0.004 * (1.0 - ndotl), 0.0015) + texelSizeWorld * 0.5;

    // Simple 3x3 PCF for softer edges
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }
    shadow /= 9.0;
    return shadow;
}

void main() {
    vec3 normal = normalize(fragNormal);

    // The shadow map is generated for the first light. Use its direction for
    // the bias calculation, then apply the shadow term to all direct light.
    vec3 primaryLightDir = normalize(lightBuffer.lights[0].lightPosition - fragWorldPos);

    float shadow = 0.0;
    if (fragReceiveShadow == 1) {
        shadow = calculateShadow(fragPosLightSpace, normal, primaryLightDir);
    }

    vec3 lighting = vec3(0.0);
    for (int i = 0; i < 2; ++i) { // for every light
        vec3 lightDir = normalize(lightBuffer.lights[i].lightPosition - fragWorldPos);
        float diffIntensity = max(dot(normal, lightDir), 0.0);

        vec3 diffuse = diffIntensity * (lightBuffer.lights[i].lightColor.rgb * lightBuffer.lights[i].lightColor.a);
        vec3 ambient = lightBuffer.lights[i].ambientLightColor.rgb * lightBuffer.lights[i].ambientLightColor.a;

        // Shadow affects direct light only (keep ambient).
        lighting += ambient + (1.0 - shadow) * diffuse;
    }

    vec4 texColor = texture(texSampler, fragTexCoord);
    vec3 finalColor = lighting * texColor.rgb * userData.tint.rgb;

    outColor = vec4(finalColor, texColor.a);
}
