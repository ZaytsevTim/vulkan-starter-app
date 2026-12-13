#version 450

layout(location = 0) in vec3 inPosition;

layout(set = 0, binding = 0) uniform SceneData {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 dirLightDir;
    vec4 dirLightColor;
    ivec4 lightCounts;
} scene;

layout(push_constant) uniform Push {
    mat4 model;
    vec4 color;
} pc;

void main() {
    gl_Position = scene.viewProj * pc.model * vec4(inPosition, 1.0);
}
