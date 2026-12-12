#version 450

// Depth-only shadow pass vertex shader.
// Input layout must match Hammer::Vertex (location 0 = position).
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec2 inTexCoord;
layout(location = 3) in vec3 inNormal;

layout(push_constant) uniform ShadowPush {
    mat4 lightSpaceModel;
} pc;

void main() {
    gl_Position = pc.lightSpaceModel * vec4(inPosition, 1.0);
}
