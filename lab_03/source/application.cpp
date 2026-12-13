#include "application.hpp"
#include "graphics.hpp"
#include "geometry.hpp"
#include <imgui.h>
#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

namespace application {
namespace {

// Один объект сцены: свои буферы геометрии, свои uniform-буферы, свой набор дескрипторов (set 1)
struct Object {
    const char* name = "";

    VkBuffer vertexBuffer = VK_NULL_HANDLE;
    VkBuffer indexBuffer = VK_NULL_HANDLE;
    VmaAllocation vertexAlloc = nullptr;
    VmaAllocation indexAlloc = nullptr;
    uint32_t indexCount = 0;


    // Трансформация
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};   // радианы
    glm::vec3 scale{1.0f};
    bool spin = false;

    // Материал (Блинн-Фонг)
    glm::vec3 albedo{1.0f};
    glm::vec3 specularColor{1.0f};
    float shininess = 32.0f;
};

// Меш для gizmo (куб источника, каркас конуса прожектора)
struct GizmoMesh {
    VkBuffer vertexBuffer = VK_NULL_HANDLE;
    VkBuffer indexBuffer = VK_NULL_HANDLE;
    VmaAllocation vertexAlloc = nullptr;
    VmaAllocation indexAlloc = nullptr;
    uint32_t indexCount = 0;
};

// Источники света на стороне CPU (в GPU уходят в упрощённом виде)
struct PointLightCPU {
    glm::vec3 position{0.0f, 2.0f, 0.0f};
    glm::vec3 color{1.0f};
    float intensity = 5.0f;
    bool orbit = false;        // вращать вокруг оси Y
    float orbitSpeed = 0.8f;   // рад/с
};

struct SpotLightCPU {
    glm::vec3 position{0.0f, 4.0f, 0.0f};
    glm::vec3 direction{0.0f, -1.0f, 0.0f};
    glm::vec3 color{1.0f};
    float intensity = 30.0f;
    float innerDeg = 12.0f;
    float outerDeg = 25.0f;
};

constexpr uint32_t kObjectCount = 3;

VkDescriptorSetLayout sceneLayout = VK_NULL_HANDLE;
VkDescriptorSetLayout modelLayout = VK_NULL_HANDLE;
VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
VkPipeline pipeline = VK_NULL_HANDLE;
VkDescriptorPool descriptorPool = VK_NULL_HANDLE;

// Unlit-пайплайны для визуализации источников (два - из-за разной топологии)
VkPipelineLayout unlitLayout = VK_NULL_HANDLE;
VkPipeline unlitTrianglePipeline = VK_NULL_HANDLE;
VkPipeline unlitLinePipeline = VK_NULL_HANDLE;

VkDescriptorSet sceneSet = VK_NULL_HANDLE;
VkDescriptorSet objectSet = VK_NULL_HANDLE;
VkBuffer objectBuffer = VK_NULL_HANDLE;
VmaAllocation objectAlloc = nullptr;
VkDeviceSize objectStride = 0;
VkBuffer sceneBuffer = VK_NULL_HANDLE;
VmaAllocation sceneAlloc = nullptr;
VkBuffer pointLightBuffer = VK_NULL_HANDLE;
VmaAllocation pointLightAlloc = nullptr;
VkBuffer spotLightBuffer = VK_NULL_HANDLE;
VmaAllocation spotLightAlloc = nullptr;

std::vector<Object> objects;
graphics::Texture albedoTexture;
GizmoMesh cubeGizmo;
GizmoMesh coneGizmo;

std::vector<PointLightCPU> pointLights;
std::vector<SpotLightCPU> spotLights;

// Камера
glm::vec3 camPos(0.0f, 2.5f, 8.0f);
float camYaw = 0.0f;      // градусы, 0 = смотрит в -Z
float camPitch = -15.0f;  // градусы
float camFov = 45.0f;     // градусы
float camNear = 0.1f;
float camFar = 100.0f;
float camSpeed = 4.0f;

// Рассеянный свет
glm::vec3 ambientColor(1.0f);
float ambientIntensity = 0.08f;

// Направленный источник
glm::vec3 dirLightDirection(-0.5f, -1.0f, -0.4f);
glm::vec3 dirLightColor(1.0f);
float dirLightIntensity = 0.4f;

float spinSpeed = 1.0f;
float orbitTime = 0.0f;

// Визуализация источников
bool showGizmos = true;
float gizmoCubeSize = 0.15f;
float gizmoConeLength = 2.5f;

glm::vec3 cameraForward() {
    const float yaw = glm::radians(camYaw);
    const float pitch = glm::radians(camPitch);
    return glm::normalize(glm::vec3(std::cos(pitch) * std::sin(yaw),
                                    std::sin(pitch),
                                    -std::cos(pitch) * std::cos(yaw)));
}

glm::vec3 cameraRight() {
    return glm::normalize(glm::cross(cameraForward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

glm::vec3 safeNormalize(glm::vec3 v, glm::vec3 fallback) {
    return (glm::length(v) > 1e-4f) ? glm::normalize(v) : fallback;
}

// Позиция точечного источника с учётом орбитальной анимации
glm::vec3 effectivePosition(const PointLightCPU& l) {
    if (!l.orbit) return l.position;
    const float a = orbitTime * l.orbitSpeed;
    const float c = std::cos(a);
    const float s = std::sin(a);
    return {l.position.x * c - l.position.z * s, l.position.y, l.position.x * s + l.position.z * c};
}

// Цвет для gizmo: делаем его яркими (максимальная компонента = 1)
glm::vec4 gizmoColor(const glm::vec3& c) {
    const float m = std::max({c.r, c.g, c.b, 1e-3f});
    return glm::vec4(c / m, 1.0f);
}

void addObject(const char* name, const Mesh& mesh, glm::vec3 position, glm::vec3 scale,
               glm::vec3 albedo, float shininess, bool spin) {
    Object o;
    o.name = name;
    o.indexCount = static_cast<uint32_t>(mesh.indices.size());

    graphics::createMeshBuffers(mesh, o.vertexBuffer, o.vertexAlloc, o.indexBuffer, o.indexAlloc);

    o.position = position;
    o.scale = scale;
    o.albedo = albedo;
    o.shininess = shininess;
    o.spin = spin;
    objects.push_back(o);
}

void createGizmoMesh(GizmoMesh& g, const Mesh& mesh) {
    g.indexCount = static_cast<uint32_t>(mesh.indices.size());
    graphics::createMeshBuffers(mesh, g.vertexBuffer, g.vertexAlloc, g.indexBuffer, g.indexAlloc);
}

void destroyGizmoMesh(GizmoMesh& g) {
    auto& ctx = graphics::internal::context;
    vmaDestroyBuffer(ctx.allocator, g.vertexBuffer, g.vertexAlloc);
    vmaDestroyBuffer(ctx.allocator, g.indexBuffer, g.indexAlloc);
}

void drawGizmoMesh(VkCommandBuffer cmd, const GizmoMesh& g, const glm::mat4& model, const glm::vec4& color) {
    graphics::GizmoPush push{};
    push.model = model;
    push.color = color;
    vkCmdPushConstants(cmd, unlitLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(push), &push);
    vkCmdDrawIndexed(cmd, g.indexCount, 1, 0, 0, 0);
}

void bindGizmoMesh(VkCommandBuffer cmd, const GizmoMesh& g) {
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &g.vertexBuffer, &offset);
    vkCmdBindIndexBuffer(cmd, g.indexBuffer, 0, VK_INDEX_TYPE_UINT16);
}

} // namespace

bool initialize() {
    auto& ctx = graphics::internal::context;
    std::cout << "--- Initializing Application (Lab 2) ---" << std::endl;

    graphics::createSceneSetLayout(sceneLayout);
    graphics::createModelSetLayout(modelLayout);
    graphics::createGraphicsPipeline(pipelineLayout, pipeline, sceneLayout, modelLayout, ctx.render_pass);

    graphics::createUnlitPipelineLayout(unlitLayout, sceneLayout);
    graphics::createUnlitPipeline(unlitLayout, unlitTrianglePipeline, ctx.render_pass,
                                  VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    graphics::createUnlitPipeline(unlitLayout, unlitLinePipeline, ctx.render_pass,
                                  VK_PRIMITIVE_TOPOLOGY_LINE_LIST);

    graphics::createDescriptorPool(descriptorPool, 1);

    // Набор 0: сцена (UBO + storage-буферы источников). Ёмкость фиксированная, а реальное
    // количество уходит в шейдер через lightCounts - в шейдере размера массива нет.
    graphics::createUniformBuffer(sizeof(graphics::SceneUBO), sceneBuffer, sceneAlloc);
    graphics::createStorageBuffer(sizeof(graphics::PointLightGPU) * graphics::kMaxLights,
                                  pointLightBuffer, pointLightAlloc);
    graphics::createStorageBuffer(sizeof(graphics::SpotLightGPU) * graphics::kMaxLights,
                                  spotLightBuffer, spotLightAlloc);
    sceneSet = graphics::allocateDescriptorSet(descriptorPool, sceneLayout);
    graphics::writeUniformBuffer(sceneSet, 0, sceneBuffer, sizeof(graphics::SceneUBO));
    graphics::writeStorageBuffer(sceneSet, 1, pointLightBuffer,
                                 sizeof(graphics::PointLightGPU) * graphics::kMaxLights);
    graphics::writeStorageBuffer(sceneSet, 2, spotLightBuffer,
                                 sizeof(graphics::SpotLightGPU) * graphics::kMaxLights);

    // Одна общая альбедо-текстура и один динамический UBO для всех моделей.
    graphics::createTexture("assets/checkerboard.png", albedoTexture);
    VkPhysicalDeviceProperties deviceProperties{};
    vkGetPhysicalDeviceProperties(ctx.physical_device, &deviceProperties);
    const VkDeviceSize alignment = deviceProperties.limits.minUniformBufferOffsetAlignment;
    objectStride = (sizeof(graphics::ObjectUBO) + alignment - 1) / alignment * alignment;
    graphics::createUniformBuffer(objectStride * kObjectCount, objectBuffer, objectAlloc);
    objectSet = graphics::allocateDescriptorSet(descriptorPool, modelLayout);
    graphics::writeDynamicUniformBuffer(objectSet, 0, objectBuffer, sizeof(graphics::ObjectUBO));
    graphics::writeTexture(objectSet, 1, albedoTexture);

    // Объекты
    objects.reserve(kObjectCount);
    addObject("Dodecahedron", createDodecahedron(), {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
              {1.0f, 1.0f, 1.0f}, 48.0f, true);
    addObject("Cube", createCube(), {2.5f, -0.5f, 0.0f}, {1.0f, 1.0f, 1.0f},
              {1.0f, 0.5f, 0.1f}, 16.0f, false);
    addObject("Floor", createPlane(8.0f), {0.0f, -1.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
              {0.55f, 0.55f, 0.6f}, 8.0f, false);

    // Gizmo-меши
    createGizmoMesh(cubeGizmo, createCube());
    createGizmoMesh(coneGizmo, createConeLines(24));

    // Источники по умолчанию: оранжевая точка на орбите + синий прожектор сверху
    {
        PointLightCPU p;
        p.position = {3.0f, 1.0f, 0.0f};
        p.color = {1.0f, 0.55f, 0.2f};
        p.intensity = 8.0f;
        p.orbit = true;
        pointLights.push_back(p);
    }
    {
        SpotLightCPU s;
        s.position = {-3.0f, 4.0f, 2.0f};
        s.direction = {0.6f, -1.0f, -0.35f};
        s.color = {0.4f, 0.6f, 1.0f};
        s.intensity = 50.0f;
        s.innerDeg = 10.0f;
        s.outerDeg = 24.0f;
        spotLights.push_back(s);
    }

    std::cout << "--- Initialization Complete ---" << std::endl;
    return true;
}

void shutdown() {
    auto& ctx = graphics::internal::context;
    vkQueueWaitIdle(ctx.graphics_queue);

    for (auto& o : objects) {
        vmaDestroyBuffer(ctx.allocator, o.vertexBuffer, o.vertexAlloc);
        vmaDestroyBuffer(ctx.allocator, o.indexBuffer, o.indexAlloc);
    }
    objects.clear();
    graphics::destroyTexture(albedoTexture);
    vmaDestroyBuffer(ctx.allocator, objectBuffer, objectAlloc);
    destroyGizmoMesh(cubeGizmo);
    destroyGizmoMesh(coneGizmo);

    vmaDestroyBuffer(ctx.allocator, sceneBuffer, sceneAlloc);
    vmaDestroyBuffer(ctx.allocator, pointLightBuffer, pointLightAlloc);
    vmaDestroyBuffer(ctx.allocator, spotLightBuffer, spotLightAlloc);

    vkDestroyDescriptorPool(ctx.device, descriptorPool, nullptr);
    vkDestroyDescriptorSetLayout(ctx.device, modelLayout, nullptr);
    vkDestroyDescriptorSetLayout(ctx.device, sceneLayout, nullptr);
    vkDestroyPipeline(ctx.device, pipeline, nullptr);
    vkDestroyPipelineLayout(ctx.device, pipelineLayout, nullptr);
    vkDestroyPipeline(ctx.device, unlitTrianglePipeline, nullptr);
    vkDestroyPipeline(ctx.device, unlitLinePipeline, nullptr);
    vkDestroyPipelineLayout(ctx.device, unlitLayout, nullptr);
}

void update(double) {
    ImGuiIO& io = ImGui::GetIO();
    const float dt = io.DeltaTime;

    // ---- Управление камерой: WASD/QE + правая кнопка мыши ----
    if (!io.WantCaptureKeyboard) {
        const glm::vec3 fwd = cameraForward();
        const glm::vec3 right = cameraRight();
        const float step = camSpeed * dt;
        if (ImGui::IsKeyDown(ImGuiKey_W)) camPos += fwd * step;
        if (ImGui::IsKeyDown(ImGuiKey_S)) camPos -= fwd * step;
        if (ImGui::IsKeyDown(ImGuiKey_D)) camPos += right * step;
        if (ImGui::IsKeyDown(ImGuiKey_A)) camPos -= right * step;
        if (ImGui::IsKeyDown(ImGuiKey_E)) camPos.y += step;
        if (ImGui::IsKeyDown(ImGuiKey_Q)) camPos.y -= step;
    }
    if (!io.WantCaptureMouse && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        camYaw += io.MouseDelta.x * 0.15f;
        camPitch -= io.MouseDelta.y * 0.15f;
        camPitch = std::clamp(camPitch, -89.0f, 89.0f);
    }

    // ---- Анимация ----
    for (auto& o : objects) {
        if (o.spin) o.rotation.y += dt * spinSpeed;
    }
    orbitTime += dt;

    // ---- Интерфейс ----
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(400, 700), ImGuiCond_FirstUseEver);
    ImGui::Begin("Lab 2 - Camera and Lighting");

    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextDisabled("WASD/QE - move, RMB drag - look");
        ImGui::DragFloat3("Position##cam", glm::value_ptr(camPos), 0.05f);
        ImGui::SliderFloat("Yaw", &camYaw, -180.0f, 180.0f);
        ImGui::SliderFloat("Pitch", &camPitch, -89.0f, 89.0f);
        ImGui::SliderFloat("FOV", &camFov, 10.0f, 120.0f);
        ImGui::SliderFloat("Near", &camNear, 0.01f, 5.0f);
        ImGui::SliderFloat("Far", &camFar, 10.0f, 500.0f);
        ImGui::SliderFloat("Move speed", &camSpeed, 0.5f, 20.0f);
    }

    if (ImGui::CollapsingHeader("Ambient light", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::ColorEdit3("Color##amb", glm::value_ptr(ambientColor));
        ImGui::SliderFloat("Intensity##amb", &ambientIntensity, 0.0f, 1.0f);
    }

    if (ImGui::CollapsingHeader("Directional light", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat3("Direction", glm::value_ptr(dirLightDirection), -1.0f, 1.0f);
        ImGui::ColorEdit3("Color##dir", glm::value_ptr(dirLightColor));
        ImGui::SliderFloat("Intensity##dir", &dirLightIntensity, 0.0f, 5.0f);
    }

    // ---- Точечные источники: добавление / удаление ----
    if (ImGui::CollapsingHeader("Point lights", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Count: %d / %u", static_cast<int>(pointLights.size()), graphics::kMaxLights);
        ImGui::BeginDisabled(pointLights.size() >= graphics::kMaxLights);
        if (ImGui::Button("Add point light##add")) pointLights.emplace_back();
        ImGui::EndDisabled();

        int removeIndex = -1;
        for (int i = 0; i < static_cast<int>(pointLights.size()); ++i) {
            PointLightCPU& l = pointLights[i];
            ImGui::PushID(i);
            if (ImGui::TreeNode("Point", "Point light %d", i)) {
                ImGui::DragFloat3("Position", glm::value_ptr(l.position), 0.05f);
                ImGui::ColorEdit3("Color", glm::value_ptr(l.color));
                ImGui::SliderFloat("Intensity", &l.intensity, 0.0f, 100.0f);
                ImGui::Checkbox("Orbit around Y", &l.orbit);
                if (l.orbit) ImGui::SliderFloat("Orbit speed", &l.orbitSpeed, -4.0f, 4.0f);
                if (ImGui::Button("Remove")) removeIndex = i;
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        if (removeIndex >= 0) pointLights.erase(pointLights.begin() + removeIndex);
    }

    // ---- Прожекторы: добавление / удаление ----
    if (ImGui::CollapsingHeader("Spot lights", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Count: %d / %u", static_cast<int>(spotLights.size()), graphics::kMaxLights);
        ImGui::BeginDisabled(spotLights.size() >= graphics::kMaxLights);
        if (ImGui::Button("Add spot light##add")) spotLights.emplace_back();
        ImGui::EndDisabled();

        int removeIndex = -1;
        for (int i = 0; i < static_cast<int>(spotLights.size()); ++i) {
            SpotLightCPU& l = spotLights[i];
            ImGui::PushID(i + 100000);
            if (ImGui::TreeNode("Spot", "Spot light %d", i)) {
                ImGui::DragFloat3("Position", glm::value_ptr(l.position), 0.05f);
                ImGui::SliderFloat3("Direction", glm::value_ptr(l.direction), -1.0f, 1.0f);
                ImGui::ColorEdit3("Color", glm::value_ptr(l.color));
                ImGui::SliderFloat("Intensity", &l.intensity, 0.0f, 300.0f);
                ImGui::SliderFloat("Inner angle", &l.innerDeg, 0.0f, 89.0f);
                ImGui::SliderFloat("Outer angle", &l.outerDeg, 0.0f, 89.0f);
                if (l.innerDeg > l.outerDeg) l.innerDeg = l.outerDeg; // внутренний <= внешнего
                if (ImGui::Button("Remove")) removeIndex = i;
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        if (removeIndex >= 0) spotLights.erase(spotLights.begin() + removeIndex);
    }

    if (ImGui::CollapsingHeader("Light visualization", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Show light gizmos", &showGizmos);
        ImGui::SliderFloat("Cube size", &gizmoCubeSize, 0.05f, 0.5f);
        ImGui::SliderFloat("Cone length", &gizmoConeLength, 0.5f, 10.0f);
    }

    if (ImGui::CollapsingHeader("Objects", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Spin speed", &spinSpeed, 0.0f, 5.0f);
        for (auto& o : objects) {
            ImGui::PushID(&o);
            if (ImGui::TreeNode(o.name)) {
                ImGui::DragFloat3("Position", glm::value_ptr(o.position), 0.05f);
                ImGui::SliderFloat3("Rotation", glm::value_ptr(o.rotation), -3.14f, 3.14f);
                ImGui::SliderFloat3("Scale", glm::value_ptr(o.scale), 0.1f, 3.0f);
                ImGui::Checkbox("Spin", &o.spin);
                ImGui::Separator();
                ImGui::ColorEdit3("Albedo", glm::value_ptr(o.albedo));
                ImGui::ColorEdit3("Specular color", glm::value_ptr(o.specularColor));
                ImGui::SliderFloat("Shininess", &o.shininess, 1.0f, 256.0f);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    ImGui::End();
}

void render(const graphics::internal::FrameData& fd) {
    auto& ctx = graphics::internal::context;

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(fd.command_buffer, &begin_info);

    VkClearValue clearValues[2]{};
    clearValues[0].color = {{0.1f, 0.1f, 0.15f, 1.0f}};
    clearValues[1].depthStencil = {1.0f, 0};

    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = ctx.render_pass;
    renderPassInfo.framebuffer = fd.framebuffer;
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = ctx.swapchain_extent;
    renderPassInfo.clearValueCount = 2;
    renderPassInfo.pClearValues = clearValues;

    vkCmdBeginRenderPass(fd.command_buffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    VkViewport viewport{};
    viewport.width = static_cast<float>(ctx.swapchain_extent.width);
    viewport.height = static_cast<float>(ctx.swapchain_extent.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(fd.command_buffer, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.extent = ctx.swapchain_extent;
    vkCmdSetScissor(fd.command_buffer, 0, 1, &scissor);

    // ---- Источники света -> GPU (storage-буферы) ----
    std::vector<graphics::PointLightGPU> pointGPU;
    for (const auto& l : pointLights) {
        if (pointGPU.size() >= graphics::kMaxLights) break;
        pointGPU.push_back({glm::vec4(effectivePosition(l), 1.0f), glm::vec4(l.color, l.intensity)});
    }
    std::vector<graphics::SpotLightGPU> spotGPU;
    for (const auto& l : spotLights) {
        if (spotGPU.size() >= graphics::kMaxLights) break;
        const glm::vec3 dir = safeNormalize(l.direction, glm::vec3(0.0f, -1.0f, 0.0f));
        graphics::SpotLightGPU g{};
        g.position = glm::vec4(l.position, std::cos(glm::radians(l.innerDeg)));
        g.direction = glm::vec4(dir, std::cos(glm::radians(l.outerDeg)));
        g.color = glm::vec4(l.color, l.intensity);
        spotGPU.push_back(g);
    }
    if (!pointGPU.empty())
        graphics::uploadBuffer(pointLightBuffer, pointLightAlloc, pointGPU.data(),
                               sizeof(graphics::PointLightGPU) * pointGPU.size());
    if (!spotGPU.empty())
        graphics::uploadBuffer(spotLightBuffer, spotLightAlloc, spotGPU.data(),
                               sizeof(graphics::SpotLightGPU) * spotGPU.size());

    // ---- Данные сцены (set 0): камера + освещение ----
    const float aspect = ctx.swapchain_extent.width / static_cast<float>(ctx.swapchain_extent.height);
    const glm::mat4 view = glm::lookAt(camPos, camPos + cameraForward(), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::perspective(glm::radians(camFov), aspect, camNear, camFar);
    proj[1][1] *= -1.0f; // Vulkan: ось Y вниз

    const glm::vec3 lightDir = safeNormalize(dirLightDirection, glm::vec3(0.0f, -1.0f, 0.0f));

    graphics::SceneUBO scene{};
    scene.viewProj = proj * view;
    scene.cameraPos = glm::vec4(camPos, 1.0f);
    scene.ambient = glm::vec4(ambientColor, ambientIntensity);
    scene.dirLightDir = glm::vec4(lightDir, 0.0f);
    scene.dirLightColor = glm::vec4(dirLightColor, dirLightIntensity);
    scene.lightCounts = glm::ivec4(static_cast<int>(pointGPU.size()), static_cast<int>(spotGPU.size()), 0, 0);
    graphics::uploadBuffer(sceneBuffer, sceneAlloc, &scene, sizeof(scene));

    // Набор сцены привязываем ОДИН раз, он общий для всех объектов
    vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
                            0, 1, &sceneSet, 0, nullptr);

    // Подготавливаем свойства всех моделей в одном динамическом uniform-буфере.
    std::vector<unsigned char> objectBytes(static_cast<size_t>(objectStride * objects.size()), 0);
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& o = objects[i];
        glm::mat4 model = glm::translate(glm::mat4(1.0f), o.position);
        model = glm::rotate(model, o.rotation.x, glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, o.rotation.y, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::rotate(model, o.rotation.z, glm::vec3(0.0f, 0.0f, 1.0f));
        model = glm::scale(model, o.scale);

        graphics::ObjectUBO data{};
        data.model.model = model;
        data.model.normalMatrix = glm::transpose(glm::inverse(model));
        data.material.albedo = glm::vec4(o.albedo, 1.0f);
        data.material.specular = glm::vec4(o.specularColor, o.shininess);
        std::memcpy(objectBytes.data() + static_cast<size_t>(objectStride * i), &data, sizeof(data));
    }
    graphics::uploadBuffer(objectBuffer, objectAlloc, objectBytes.data(), objectBytes.size());

    // Все модели используют один descriptor set; различается только dynamic offset.
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& o = objects[i];
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(fd.command_buffer, 0, 1, &o.vertexBuffer, &offset);
        vkCmdBindIndexBuffer(fd.command_buffer, o.indexBuffer, 0, VK_INDEX_TYPE_UINT16);
        const uint32_t dynamicOffset = static_cast<uint32_t>(objectStride * i);
        vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
                                1, 1, &objectSet, 1, &dynamicOffset);
        vkCmdDrawIndexed(fd.command_buffer, o.indexCount, 1, 0, 0, 0);
    }

    // ---- Визуализация источников (unlit, без Блинн-Фонга) ----
    if (showGizmos && (!pointLights.empty() || !spotLights.empty())) {
        // У unlit-layout другие push-константы, поэтому набор сцены привязываем заново
        vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, unlitLayout,
                                0, 1, &sceneSet, 0, nullptr);

        // Яркие кубики: точечные и прожекторные
        vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, unlitTrianglePipeline);
        bindGizmoMesh(fd.command_buffer, cubeGizmo);
        for (const auto& l : pointLights) {
            glm::mat4 m = glm::translate(glm::mat4(1.0f), effectivePosition(l));
            m = glm::scale(m, glm::vec3(gizmoCubeSize));
            drawGizmoMesh(fd.command_buffer, cubeGizmo, m, gizmoColor(l.color));
        }
        for (const auto& l : spotLights) {
            glm::mat4 m = glm::translate(glm::mat4(1.0f), l.position);
            m = glm::scale(m, glm::vec3(gizmoCubeSize));
            drawGizmoMesh(fd.command_buffer, cubeGizmo, m, gizmoColor(l.color));
        }

        // Конусы прожекторов линиями: внешний (белый) и внутренний (серый)
        if (!spotLights.empty()) {
            vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, unlitLinePipeline);
            bindGizmoMesh(fd.command_buffer, coneGizmo);
            for (const auto& l : spotLights) {
                const glm::vec3 dir = safeNormalize(l.direction, glm::vec3(0.0f, -1.0f, 0.0f));
                const glm::vec3 up = (std::fabs(dir.y) > 0.99f) ? glm::vec3(1.0f, 0.0f, 0.0f)
                                                                 : glm::vec3(0.0f, 1.0f, 0.0f);
                // inverse(lookAt): локальная ось -Z мира конуса смотрит вдоль направления света
                const glm::mat4 frame = glm::inverse(glm::lookAt(l.position, l.position + dir, up));

                const float outerR = gizmoConeLength * std::tan(glm::radians(std::min(l.outerDeg, 85.0f)));
                const float innerR = gizmoConeLength * std::tan(glm::radians(std::min(l.innerDeg, 85.0f)));

                drawGizmoMesh(fd.command_buffer, coneGizmo,
                              glm::scale(frame, glm::vec3(outerR, outerR, gizmoConeLength)),
                              glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
                drawGizmoMesh(fd.command_buffer, coneGizmo,
                              glm::scale(frame, glm::vec3(innerR, innerR, gizmoConeLength)),
                              glm::vec4(0.55f, 0.55f, 0.55f, 1.0f));
            }
        }
    }

    vkCmdEndRenderPass(fd.command_buffer);
    vkEndCommandBuffer(fd.command_buffer);
}

} // namespace application
