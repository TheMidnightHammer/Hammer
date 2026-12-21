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

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec2 inTexCoord;
layout(location = 3) in vec3 inNormal;

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec2 fragTexCoord;
layout(location = 2) out vec3 fragWorldPos;
layout(location = 3) out vec3 fragNormal;
layout(location = 4) flat out int fragReceiveShadow;

layout(push_constant) uniform MeshData {
    mat4 modelMatrix;
    ivec4 params; // x = receiveShadow
} push;

void main() {
    vec4 worldPosition = push.modelMatrix * vec4(inPosition, 1.0);
    gl_Position = ubo.proj * ubo.view * worldPosition;
    
    fragColor = inColor;
    fragTexCoord = inTexCoord;
    fragWorldPos = vec3(worldPosition);
    
    // Note: If you use non-uniform scaling, use mat3(transpose(inverse(push.modelMatrix))) * inNormal.
    vec3 worldNormal = normalize(mat3(push.modelMatrix) * inNormal);
    fragNormal = worldNormal;

    fragReceiveShadow = push.params.x;
}
