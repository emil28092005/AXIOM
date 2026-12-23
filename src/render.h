#pragma once
#include <QImage>
#include <QVector3D>
#include <vulkan/vulkan.h>
#include <vector>
struct Ball {
    float x, y, z, r;
    float red, green, blue, id;
};
struct Camera {
    int width, height, count, selected;
    float scale, angle, tilt, mode;
};
class Renderer {
    VkInstance instance{};
    VkDevice device{};
    VkPhysicalDevice gpu{};
    VkQueue queue{};
    VkDescriptorSetLayout dsl{};
    VkPipelineLayout layout{};
    VkPipeline pipe{};
    VkCommandPool pool{};
    VkCommandBuffer cmd{};
    VkDescriptorPool descriptors{};
    VkDescriptorSet set{};
    VkBuffer buffers[3]{};
    VkDeviceMemory memory[3]{};
    void *mapped[3]{};
    void allocate(int, VkDeviceSize);
    VkImage volume{};
    VkImageView volumeView{};
    VkDeviceMemory volumeMemory{};
    VkSampler sampler{};
    static constexpr uint32_t fieldEdge = 112;
    bool bulk = false;
    bool initialized = false;
    std::vector<float> lastField;
    void allocateVolume();
    void prepareVolume(Camera, const std::vector<float> *);

  public:
    QString name;
    explicit Renderer(bool manyBody = false);
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    static constexpr int gridCapacity = 4*1024*1024;
    static constexpr int primitiveCapacity = 131072;
    bool software = false;
    ~Renderer();
    QImage draw(Camera cam, const std::vector<Ball> &balls, const std::vector<float> *field = nullptr);
};
