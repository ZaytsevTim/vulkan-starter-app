#pragma once
#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>
#include "geometry.hpp"

namespace graphics {

// Максимум источников каждого типа = ёмкость storage-буферов (в шейдере размера нет)
constexpr uint32_t kMaxLights = 128;

// ---- Набор дескрипторов 0: СЦЕНА (std140) ----
struct SceneUBO {
    alignas(16) glm::mat4 viewProj;
    alignas(16) glm::vec4 cameraPos;      // xyz
    alignas(16) glm::vec4 ambient;        // rgb, w = интенсивность
    alignas(16) glm::vec4 dirLightDir;    // xyz = направление света
    alignas(16) glm::vec4 dirLightColor;  // rgb, w = интенсивность
    alignas(16) glm::ivec4 lightCounts;   // x = точечных, y = прожекторных
};

// Storage-буферы (std430, только vec4 -> без сюрпризов с выравниванием)
struct PointLightGPU {
    glm::vec4 position;   // xyz
    glm::vec4 color;      // rgb, w = интенсивность
};

struct SpotLightGPU {
    glm::vec4 position;   // xyz, w = cos(внутреннего угла)
    glm::vec4 direction;  // xyz (нормализовано), w = cos(внешнего угла)
    glm::vec4 color;      // rgb, w = интенсивность
};

// ---- Набор дескрипторов 1: МОДЕЛЬ (std140) ----
struct ModelUBO {
    alignas(16) glm::mat4 model;
    alignas(16) glm::mat4 normalMatrix;   // transpose(inverse(model))
};

struct Texture {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
};

struct MaterialUBO {
    alignas(16) glm::vec4 albedo;
    alignas(16) glm::vec4 specular;
};

struct ObjectUBO {
    ModelUBO model;
    MaterialUBO material;
};

// Push-константы unlit-пайплайна (80 байт)
struct GizmoPush {
    alignas(16) glm::mat4 model;
    alignas(16) glm::vec4 color;
};

void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VmaMemoryUsage memoryUsage,
                  VkBuffer& buffer, VmaAllocation& allocation);
void uploadBuffer(VkBuffer dstBuffer, VmaAllocation dstAllocation, const void* srcData, VkDeviceSize size);

void createMeshBuffers(const Mesh& mesh, VkBuffer& vertexBuffer, VmaAllocation& vertexAllocation,
                       VkBuffer& indexBuffer, VmaAllocation& indexAllocation);
void createUniformBuffer(VkDeviceSize size, VkBuffer& buffer, VmaAllocation& allocation);
void createStorageBuffer(VkDeviceSize size, VkBuffer& buffer, VmaAllocation& allocation);
void createTexture(const char* filename, Texture& texture);
void destroyTexture(Texture& texture);

// Раскладки наборов дескрипторов
// set 0: binding 0 = UBO сцены, binding 1 = storage точечных, binding 2 = storage прожекторных
void createSceneSetLayout(VkDescriptorSetLayout& layout);
void createModelSetLayout(VkDescriptorSetLayout& layout);

// Основной пайплайн с освещением: set 0 = сцена, set 1 = модель
void createGraphicsPipeline(VkPipelineLayout& pipelineLayout, VkPipeline& pipeline,
                            VkDescriptorSetLayout sceneLayout, VkDescriptorSetLayout modelLayout,
                            VkRenderPass renderPass);

// Unlit-пайплайны для gizmo: set 0 = сцена, push constants = GizmoPush
void createUnlitPipelineLayout(VkPipelineLayout& pipelineLayout, VkDescriptorSetLayout sceneLayout);
void createUnlitPipeline(VkPipelineLayout pipelineLayout, VkPipeline& pipeline,
                         VkRenderPass renderPass, VkPrimitiveTopology topology);

// Пул на 1 набор сцены + modelCount наборов моделей
void createDescriptorPool(VkDescriptorPool& pool, uint32_t modelCount);
VkDescriptorSet allocateDescriptorSet(VkDescriptorPool pool, VkDescriptorSetLayout layout);
void writeUniformBuffer(VkDescriptorSet set, uint32_t binding, VkBuffer buffer, VkDeviceSize range);
void writeDynamicUniformBuffer(VkDescriptorSet set, uint32_t binding, VkBuffer buffer, VkDeviceSize range);
void writeStorageBuffer(VkDescriptorSet set, uint32_t binding, VkBuffer buffer, VkDeviceSize range);
void writeTexture(VkDescriptorSet set, uint32_t binding, const Texture& texture);

} // namespace graphics
