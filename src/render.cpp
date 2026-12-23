#include "render.h"
#include <stdexcept>
#include <cstring>
#include "shader.h"
#ifdef AX_MANY
#include "bulk_shader.h"
#endif
#define VK(call)                                                                                           \
    do {                                                                                                   \
        const VkResult result = (call);                                                                    \
        if (result != VK_SUCCESS)                                                                          \
            throw std::runtime_error(std::string(#call) + " Vulkan error " + std::to_string(result));      \
    } while (false)
void Renderer::allocate(int i, VkDeviceSize n) {
    VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    b.size = n;
    b.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    VK(vkCreateBuffer(device, &b, nullptr, &buffers[i]));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, buffers[i], &req);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(gpu, &mp);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    a.allocationSize = req.size;
    VkMemoryPropertyFlags flags =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    int best=-1;
    for (uint32_t j = 0;j<mp.memoryTypeCount;j++) {
        auto props=mp.memoryTypes[j].propertyFlags;
        if (!(req.memoryTypeBits & (1u << j)) || (props & flags) != flags) continue;
        // Pixels are read by the CPU. Reading back from write-combined
        // host memory can be much slower than executing the entire shader.
        int rank=i==0 && (props & VK_MEMORY_PROPERTY_HOST_CACHED_BIT)?2:1;
        if(rank>best){a.memoryTypeIndex=j;best=rank;}
    }
    if(best<0)throw std::runtime_error("Missing coherent host memory");
    VK(vkAllocateMemory(device, &a, nullptr, &memory[i]));
    VK(vkBindBufferMemory(device, buffers[i], memory[i], 0));
    VK(vkMapMemory(device, memory[i], 0, n, 0, &mapped[i]));
    VkDescriptorBufferInfo info{buffers[i], 0, n};
    VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    wr.dstSet = set;
    wr.dstBinding = i;
    wr.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    wr.descriptorCount = 1;
    wr.pBufferInfo = &info;
    vkUpdateDescriptorSets(device, 1, &wr, 0, nullptr);
}
Renderer::Renderer(bool manyBody) : bulk(manyBody) {
    VkInstanceCreateInfo init{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    VK(vkCreateInstance(&init, nullptr, &instance));
    uint32_t n = 0;
    VK(vkEnumeratePhysicalDevices(instance, &n, nullptr));
    std::vector<VkPhysicalDevice> list(n);
    VK(vkEnumeratePhysicalDevices(instance, &n, list.data()));
    uint32_t family = 0;
    int score = 0;
    for (auto g : list) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(g, &props);
        int rank = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3
                   : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU        ? 1
                                                                            : 2;
        uint32_t m;
        vkGetPhysicalDeviceQueueFamilyProperties(g, &m, nullptr);
        std::vector<VkQueueFamilyProperties> f(m);
        vkGetPhysicalDeviceQueueFamilyProperties(g, &m, f.data());
        for (uint32_t j = 0; j < m; j++)
            if (rank > score && (f[j].queueFlags & VK_QUEUE_COMPUTE_BIT)) {
                gpu = g;
                family = j;
                score = rank;
                name = props.deviceName;
                software = rank==1;
            }
    }
    if (!gpu)
        throw std::runtime_error("No Vulkan compute device");
    float priority = 1;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = family;
    q.queueCount = 1;
    q.pQueuePriorities = &priority;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &q;
    VK(vkCreateDevice(gpu, &di, nullptr, &device));
    vkGetDeviceQueue(device, family, 0, &queue);
    VkDescriptorSetLayoutBinding bindings[5]{};
    for (uint32_t i = 0; i < 3; ++i)
        bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo si{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    bindings[3] = {3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    bindings[4] = {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    si.bindingCount = 5;
    si.pBindings = bindings;
    VK(vkCreateDescriptorSetLayout(device, &si, nullptr, &dsl));
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Camera)};
    li.setLayoutCount = 1;
    li.pSetLayouts = &dsl;
    li.pushConstantRangeCount = 1;
    li.pPushConstantRanges = &range;
    VK(vkCreatePipelineLayout(device, &li, nullptr, &layout));
    const unsigned char *code=matter_spv;
    size_t bytes=matter_spv_len;
#ifdef AX_MANY
    if(bulk){code=bulk_spv;bytes=bulk_spv_len;}
#endif
    std::vector<uint32_t> data(bytes / 4);
    memcpy(data.data(), code, bytes);
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = bytes;
    mi.pCode = data.data();
    VkShaderModule module;
    VK(vkCreateShaderModule(device, &mi, nullptr, &module));
    VkComputePipelineCreateInfo pi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pi.layout = layout;
    pi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr,
                0,
                VK_SHADER_STAGE_COMPUTE_BIT,
                module,
                "main",
                nullptr};
    VK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr, &pipe));
    vkDestroyShaderModule(device, module, nullptr);
    VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3},
                                    {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1},
                                    {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 1;
    dpi.poolSizeCount = 3;
    dpi.pPoolSizes = sizes;
    VK(vkCreateDescriptorPool(device, &dpi, nullptr, &descriptors));
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    da.descriptorPool = descriptors;
    da.descriptorSetCount = 1;
    da.pSetLayouts = &dsl;
    VK(vkAllocateDescriptorSets(device, &da, &set));
    allocate(0, 4096 * 4096 * 4);
    allocate(1, (bulk?primitiveCapacity:4096) * sizeof(Ball));
    allocate(2, (bulk?gridCapacity:65536) * sizeof(float));
    allocateVolume();
    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cp.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cp.queueFamilyIndex = family;
    VK(vkCreateCommandPool(device, &cp, nullptr, &pool));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = pool;
    ca.commandBufferCount = 1;
    VK(vkAllocateCommandBuffers(device, &ca, &cmd));
}
QImage Renderer::draw(Camera c, const std::vector<Ball> &balls, const std::vector<float> *field) {
    if (bulk && (!field||field->size()<32||c.mode<0||c.mode>2))
        throw std::runtime_error("Missing tiled view");
    if (c.mode <= -2 && (!field || field->size() < 32))
        throw std::runtime_error("Missing molecular wavefunction");
    if (field) {
        if (field->size() > (bulk?gridCapacity:65536))
            throw std::runtime_error("Wavefunction buffer size exceeded");
        if (!bulk && c.mode >= 0 && field->size() != 4096 + 129 * 97)
            throw std::runtime_error("Invalid FCI density field");
        memcpy(mapped[2], field->data(), field->size() * sizeof(float));
    }
    if (balls.size() > (bulk?primitiveCapacity:192) || c.width < 1 || c.height < 1 || c.width > 4096 || c.height > 4096)
        throw std::runtime_error("Invalid viewport or particle count");
    c.count = int(balls.size());
    if (!balls.empty())
        memcpy(mapped[1], balls.data(), balls.size() * sizeof(Ball));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VK(vkBeginCommandBuffer(cmd, &begin));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
    prepareVolume(c, field);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(c), &c);
    vkCmdDispatch(cmd, (c.width + 7) / 8, (c.height + 7) / 8, 1);
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                         &barrier, 0, nullptr, 0, nullptr);
    VK(vkEndCommandBuffer(cmd));
    VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    sub.commandBufferCount = 1;
    sub.pCommandBuffers = &cmd;
    VK(vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE));
    VK(vkQueueWaitIdle(queue));
    return QImage((uchar *)mapped[0], c.width, c.height, QImage::Format_RGBA8888);
}
Renderer::~Renderer() {
    vkDeviceWaitIdle(device);
    vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyDescriptorPool(device, descriptors, nullptr);
    for (int i = 0; i < 3; i++) {
        vkUnmapMemory(device, memory[i]);
        vkDestroyBuffer(device, buffers[i], nullptr);
        vkFreeMemory(device, memory[i], nullptr);
    }
    vkDestroySampler(device, sampler, nullptr);
    vkDestroyImageView(device, volumeView, nullptr);
    vkDestroyImage(device, volume, nullptr);
    vkFreeMemory(device, volumeMemory, nullptr);
    vkDestroyPipeline(device, pipe, nullptr);
    vkDestroyPipelineLayout(device, layout, nullptr);
    vkDestroyDescriptorSetLayout(device, dsl, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroyInstance(instance, nullptr);
}

void Renderer::allocateVolume() {
    VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image.imageType = VK_IMAGE_TYPE_3D;
    image.format = VK_FORMAT_R32_SFLOAT;
    image.extent = {fieldEdge, fieldEdge, fieldEdge};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VK(vkCreateImage(device, &image, nullptr, &volume));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(device, volume, &req);
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(gpu, &props);
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = req.size;
    for (; ma.memoryTypeIndex < props.memoryTypeCount; ++ma.memoryTypeIndex) {
        if ((req.memoryTypeBits & (1u << ma.memoryTypeIndex)) &&
            (props.memoryTypes[ma.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
            break;
    }
    if (ma.memoryTypeIndex >= props.memoryTypeCount)
        throw std::runtime_error("No device memory for field");
    VK(vkAllocateMemory(device, &ma, nullptr, &volumeMemory));
    VK(vkBindImageMemory(device, volume, volumeMemory, 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = volume;
    vi.format = image.format;
    vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VK(vkCreateImageView(device, &vi, nullptr, &volumeView));
    VkSamplerCreateInfo sa{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sa.magFilter = sa.minFilter = VK_FILTER_LINEAR;
    sa.addressModeU = sa.addressModeV = sa.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sa.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    VK(vkCreateSampler(device, &sa, nullptr, &sampler));
    for (int i = 3; i <= 4; i++) {
        VkDescriptorImageInfo info{i == 3 ? VK_NULL_HANDLE : sampler, volumeView, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wr.dstSet = set;
        wr.dstBinding = i;
        wr.descriptorCount = 1;
        wr.descriptorType =
            i == 3 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        wr.pImageInfo = &info;
        vkUpdateDescriptorSets(device, 1, &wr, 0, nullptr);
    }
}
void Renderer::prepareVolume(Camera c, const std::vector<float> *field) {
    if (!initialized) {
        VkImageMemoryBarrier init{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        init.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        init.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        init.srcQueueFamilyIndex = init.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        init.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        init.image = volume;
        init.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &init);
        initialized = true;
    }
    if(bulk){
        if(c.mode!=2)return;
        c.mode=-20;
        // The density pass writes all voxels before the ray marcher samples.
        VkMemoryBarrier access{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        access.srcAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
        access.dstAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            0,1,&access,0,nullptr,0,nullptr);
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(c),&c);
        vkCmdDispatch(cmd,fieldEdge/8,fieldEdge/8,fieldEdge);
        access.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;access.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            0,1,&access,0,nullptr,0,nullptr);
        return;
    }
    if (c.mode > -2 || c.mode == -11)
        return;
    // Camera matrices and isovalues change independently of the basis.
    if (lastField.size() == field->size() - 16 &&
        std::equal(lastField.begin(), lastField.end(), field->begin() + 16))
        return;
    lastField.assign(field->begin() + 16, field->end());
    c.mode = -10;
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(c), &c);
    vkCmdDispatch(cmd, fieldEdge / 8, fieldEdge / 8, fieldEdge);
    VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    ready.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    ready.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                         1, &ready, 0, nullptr, 0, nullptr);
}
