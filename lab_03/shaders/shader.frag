#version 450

layout(location = 0) in vec3 fragWorldPos;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) in vec3 fragColor;
layout(location = 3) in vec2 fragUV;

layout(set = 0, binding = 0) uniform SceneData {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 dirLightDir;
    vec4 dirLightColor;
    ivec4 lightCounts;   // x = точечных, y = прожекторных
} scene;

struct PointLight {
    vec4 position;   // xyz
    vec4 color;      // rgb, w = интенсивность
};

struct SpotLight {
    vec4 position;   // xyz, w = cos(внутреннего угла)
    vec4 direction;  // xyz, w = cos(внешнего угла)
    vec4 color;      // rgb, w = интенсивность
};

// Массивы без размера: сколько реально источников - берём из lightCounts
layout(std430, set = 0, binding = 1) readonly buffer PointLights { PointLight pointLights[]; };
layout(std430, set = 0, binding = 2) readonly buffer SpotLights  { SpotLight  spotLights[];  };

layout(set = 1, binding = 0) uniform ObjectData {
    mat4 model;
    mat4 normalMatrix;
    vec4 albedo;
    vec4 specular;
} materialData;

layout(set = 1, binding = 1) uniform sampler2D albedoTexture;

layout(location = 0) out vec4 outColor;

// Блинн-Фонг для одного источника: L - на источник, radiance - уже с затуханием
vec3 blinnPhong(vec3 L, vec3 N, vec3 V, vec3 radiance, vec3 base) {
    vec3 H = normalize(L + V);                       // half-вектор
    float NdotL = max(dot(N, L), 0.0);
    float spec = (NdotL > 0.0) ? pow(max(dot(N, H), 0.0), materialData.specular.w) : 0.0;
    return radiance * (base * NdotL + materialData.specular.rgb * spec);
}

void main() {
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(scene.cameraPos.xyz - fragWorldPos);

    // Базовый цвет = альбедо материала * процедурный цвет вершин (лаба 1)
    vec3 base = materialData.albedo.rgb * texture(albedoTexture, fragUV).rgb;

    // Рассеянный (ambient) свет
    vec3 color = scene.ambient.rgb * scene.ambient.w * base;

    // Направленный источник
    {
        vec3 L = normalize(-scene.dirLightDir.xyz);
        vec3 radiance = scene.dirLightColor.rgb * scene.dirLightColor.w;
        color += blinnPhong(L, N, V, radiance, base);
    }

    // Точечные источники: затухание по закону обратных квадратов
    for (int i = 0; i < scene.lightCounts.x; ++i) {
        PointLight p = pointLights[i];
        vec3 d = p.position.xyz - fragWorldPos;
        float dist2 = max(dot(d, d), 1e-4);
        vec3 L = d * inversesqrt(dist2);
        vec3 radiance = p.color.rgb * p.color.w / dist2;
        color += blinnPhong(L, N, V, radiance, base);
    }

    // Прожекторы: обратные квадраты + мягкий край между внутренним и внешним углом
    for (int i = 0; i < scene.lightCounts.y; ++i) {
        SpotLight s = spotLights[i];
        vec3 d = s.position.xyz - fragWorldPos;
        float dist2 = max(dot(d, d), 1e-4);
        vec3 L = d * inversesqrt(dist2);

        float cosAngle = dot(-L, normalize(s.direction.xyz));
        float cosInner = s.position.w;
        float cosOuter = s.direction.w;
        float cone = clamp((cosAngle - cosOuter) / max(cosInner - cosOuter, 1e-4), 0.0, 1.0);
        cone = cone * cone * (3.0 - 2.0 * cone); // smoothstep

        vec3 radiance = s.color.rgb * s.color.w / dist2 * cone;
        color += blinnPhong(L, N, V, radiance, base);
    }

    outColor = vec4(color, 1.0);
}
