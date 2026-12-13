#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;
layout(location = 3) in vec2 inUV;

// Набор 0: данные сцены (общие для всех объектов)
layout(set = 0, binding = 0) uniform SceneData {
    mat4 viewProj;
    vec4 cameraPos;      // xyz
    vec4 ambient;        // rgb, w = интенсивность
    vec4 dirLightDir;    // xyz = куда светит свет
    vec4 dirLightColor;  // rgb, w = интенсивность
    ivec4 lightCounts;   // x = точечных, y = прожекторных
} scene;

// Набор 1: данные модели
layout(set = 1, binding = 0) uniform ObjectData {
    mat4 model;
    mat4 normalMatrix;
    vec4 albedo;
    vec4 specular;
} obj;

layout(location = 0) out vec3 fragWorldPos;
layout(location = 1) out vec3 fragNormal;
layout(location = 2) out vec3 fragColor;
layout(location = 3) out vec2 fragUV;

void main() {
    vec4 worldPos = obj.model * vec4(inPosition, 1.0);
    fragWorldPos = worldPos.xyz;
    fragNormal = mat3(obj.normalMatrix) * inNormal;
    fragColor = inColor;
    fragUV = inUV;
    gl_Position = scene.viewProj * worldPos;
}
