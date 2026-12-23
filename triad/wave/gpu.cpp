#include "grid.hpp"
#include <cstring>
#include <vulkan/vulkan.h>
#include "wfft.hpp"
#include "wturn.hpp"

namespace wave {
namespace {
#define WAVEVK(expr) do { VkResult r_=(expr); if(r_!=VK_SUCCESS) throw std::runtime_error(std::string(#expr)+" failed ("+std::to_string(int(r_))+")"); } while(false)

struct Buffer {VkBuffer buf{}; VkDeviceMemory memory{};};
class Compute final:public Engine {
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice handle{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkFence fence{};
    VkCommandBuffer transfer{},program{};
    VkDescriptorSetLayout schema{};
    VkPipelineLayout layout{};
    VkDescriptorPool descriptors{};
    VkDescriptorSet table{};
    VkPipeline rows{},turn{};
    uint32_t family=0;
    int recorded=0;
    std::array<Buffer,6> buffers{};
    void *host=nullptr;
    const Grid &g;
    std::string name;
    VkDeviceSize bytes;

    void allocate(Buffer &out,bool staging) {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size=bytes;
        info.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if(!staging)info.usage|=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        WAVEVK(vkCreateBuffer(handle,&info,nullptr,&out.buf));
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(handle,out.buf,&req);
        VkPhysicalDeviceMemoryProperties mem;
        vkGetPhysicalDeviceMemoryProperties(physical,&mem);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.allocationSize=req.size;
        VkMemoryPropertyFlags required=staging?
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT:
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        int score=-1;
        for(uint32_t j=0;j<mem.memoryTypeCount;j++) {
            auto f=mem.memoryTypes[j].propertyFlags;
            if((f&required)!=required || !(req.memoryTypeBits&(1u<<j)))continue;
            int rank=staging && (f&VK_MEMORY_PROPERTY_HOST_CACHED_BIT)?1:0;
            if(rank>score){a.memoryTypeIndex=j;score=rank;}
        }
        need(score>=0,"No compatible Vulkan memory");
        WAVEVK(vkAllocateMemory(handle,&a,nullptr,&out.memory));
        WAVEVK(vkBindBufferMemory(handle,out.buf,out.memory,0));
    }
    void select(bool software) {
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        WAVEVK(vkCreateInstance(&ci,nullptr,&instance));
        uint32_t count=0;
        WAVEVK(vkEnumeratePhysicalDevices(instance,&count,nullptr));
        std::vector<VkPhysicalDevice> list(count);
        WAVEVK(vkEnumeratePhysicalDevices(instance,&count,list.data()));
        int best=0;
        for(auto dev:list) {
            VkPhysicalDeviceFeatures f;
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceFeatures(dev,&f);
            vkGetPhysicalDeviceProperties(dev,&p);
            if(!f.shaderFloat64 || bytes>p.limits.maxStorageBufferRange ||
                p.limits.maxComputeSharedMemorySize<unsigned(g.n)*sizeof(C) ||
                p.limits.maxComputeWorkGroupInvocations<256 ||
                p.limits.maxComputeWorkGroupSize[0]<128 || p.limits.maxComputeWorkGroupSize[1]<16 ||
                p.limits.maxPerStageDescriptorStorageBuffers<5)continue;
            bool cpu=p.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU;
            if(cpu!=software)continue;
            int rank=p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?3:2;
            uint32_t num=0;
            vkGetPhysicalDeviceQueueFamilyProperties(dev,&num,nullptr);
            std::vector<VkQueueFamilyProperties> options(num);
            vkGetPhysicalDeviceQueueFamilyProperties(dev,&num,options.data());
            for(uint32_t j=0;j<num;j++)if(rank>best && (options[j].queueFlags&VK_QUEUE_COMPUTE_BIT)) {
                best=rank; family=j; physical=dev; name=p.deviceName;
            }
        }
        need(physical,"Vulkan compute with shaderFloat64 and enough shared memory is required");
        float priority=.3f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex=family;
        q.queueCount=1;
        q.pQueuePriorities=&priority;
        VkPhysicalDeviceFeatures flags{};
        flags.shaderFloat64=VK_TRUE;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.queueCreateInfoCount=1;
        di.pQueueCreateInfos=&q;
        di.pEnabledFeatures=&flags;
        WAVEVK(vkCreateDevice(physical,&di,nullptr,&handle));
        vkGetDeviceQueue(handle,family,0,&queue);
    }
    void build(VkPipeline &pipeline,const unsigned char *code,size_t size) {
        std::vector<uint32_t> words(size/4);
        std::memcpy(words.data(),code,size);
        VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mi.codeSize=size;
        mi.pCode=words.data();
        VkShaderModule module{};
        WAVEVK(vkCreateShaderModule(handle,&mi,nullptr,&module));
        uint32_t length=g.n;
        VkSpecializationMapEntry entry{0,0,sizeof(length)};
        VkSpecializationInfo spec{1,&entry,sizeof(length),&length};
        VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pc.layout=layout;
        pc.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pc.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
        pc.stage.module=module;
        pc.stage.pName="main";
        pc.stage.pSpecializationInfo=&spec;
        VkResult result=vkCreateComputePipelines(handle,VK_NULL_HANDLE,1,&pc,nullptr,&pipeline);
        vkDestroyShaderModule(handle,module,nullptr);
        WAVEVK(result);
    }
    void begin(VkCommandBuffer cmd) {
        WAVEVK(vkResetCommandBuffer(cmd,0));
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        WAVEVK(vkBeginCommandBuffer(cmd,&info));
    }
    void execute(VkCommandBuffer cmd) {
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount=1;
        si.pCommandBuffers=&cmd;
        WAVEVK(vkResetFences(handle,1,&fence));
        WAVEVK(vkQueueSubmit(queue,1,&si,fence));
        WAVEVK(vkWaitForFences(handle,1,&fence,VK_TRUE,UINT64_MAX));
    }
    static void barrier(VkCommandBuffer cmd,VkPipelineStageFlags src,VkPipelineStageFlags dst,
                        VkAccessFlags writes,VkAccessFlags access) {
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        m.srcAccessMask=writes;
        m.dstAccessMask=access;
        vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
    }
    void upload(int slot,const Field &f) {
        need(f.size()*sizeof(C)<=bytes,"Upload too large");
        std::memcpy(host,f.data(),f.size()*sizeof(C));
        begin(transfer);
        VkBufferCopy copy{0,0,f.size()*sizeof(C)};
        vkCmdCopyBuffer(transfer,buffers[5].buf,buffers[slot].buf,1,&copy);
        barrier(transfer,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_TRANSFER_READ_BIT);
        WAVEVK(vkEndCommandBuffer(transfer));
        execute(transfer);
    }
    void record(int count) {
        begin(program);
        vkCmdBindDescriptorSets(program,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&table,0,nullptr);
        auto dispatch=[&](VkPipeline p,uint32_t mode) {
            vkCmdBindPipeline(program,VK_PIPELINE_BIND_POINT_COMPUTE,p);
            vkCmdPushConstants(program,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(mode),&mode);
            if(p==rows)vkCmdDispatch(program,g.n,1,1);
            else vkCmdDispatch(program,g.n/16,g.n/16,1);
            barrier(program,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
        };
        for(int i=0;i<count;i++) {
            dispatch(rows,0);
            dispatch(turn,0);
            dispatch(rows,1);
            dispatch(turn,1);
            dispatch(rows,2);
        }
        WAVEVK(vkEndCommandBuffer(program));
        recorded=count;
    }
public:
    explicit Compute(const Grid &grid):g(grid),bytes(g.n*g.n*sizeof(C)){}
    void init(bool software) {
        select(software);
        for(int j=0;j<6;j++)allocate(buffers[j],j==5);
        WAVEVK(vkMapMemory(handle,buffers[5].memory,0,bytes,0,&host));
        VkCommandPoolCreateInfo poolinfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolinfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolinfo.queueFamilyIndex=family;
        WAVEVK(vkCreateCommandPool(handle,&poolinfo,nullptr,&pool));
        VkCommandBufferAllocateInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ci.commandPool=pool;
        ci.commandBufferCount=1;
        ci.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        WAVEVK(vkAllocateCommandBuffers(handle,&ci,&transfer));
        WAVEVK(vkAllocateCommandBuffers(handle,&ci,&program));
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        WAVEVK(vkCreateFence(handle,&fi,nullptr,&fence));
        VkDescriptorSetLayoutBinding bindings[5]{};
        for(uint32_t j=0;j<5;j++)
            bindings[j]={j,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo sc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        sc.bindingCount=5;
        sc.pBindings=bindings;
        WAVEVK(vkCreateDescriptorSetLayout(handle,&sc,nullptr,&schema));
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,4};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount=1;
        li.pSetLayouts=&schema;
        li.pushConstantRangeCount=1;
        li.pPushConstantRanges=&range;
        WAVEVK(vkCreatePipelineLayout(handle,&li,nullptr,&layout));
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,5};
        VkDescriptorPoolCreateInfo pi0{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi0.maxSets=1;
        pi0.poolSizeCount=1;
        pi0.pPoolSizes=&ps;
        WAVEVK(vkCreateDescriptorPool(handle,&pi0,nullptr,&descriptors));
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool=descriptors;
        alloc.descriptorSetCount=1;
        alloc.pSetLayouts=&schema;
        WAVEVK(vkAllocateDescriptorSets(handle,&alloc,&table));
        VkDescriptorBufferInfo info[5]{};
        VkWriteDescriptorSet writes[5]{};
        for(uint32_t j=0;j<5;j++) {
            info[j]={buffers[j].buf,0,bytes};
            writes[j].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[j].dstSet=table;
            writes[j].dstBinding=j;
            writes[j].descriptorCount=1;
            writes[j].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[j].pBufferInfo=&info[j];
        }
        vkUpdateDescriptorSets(handle,5,writes,0,nullptr);
        build(rows,wfft_spv,wfft_spv_len);
        build(turn,wturn_spv,wturn_spv_len);
        upload(2,g.pot);
        upload(3,g.kin);
        upload(4,g.roots);
    }
    ~Compute() override {
        if(handle) {
            vkDeviceWaitIdle(handle);
            if(host)vkUnmapMemory(handle,buffers[5].memory);
            vkDestroyCommandPool(handle,pool,nullptr);
            vkDestroyFence(handle,fence,nullptr);
            vkDestroyPipeline(handle,turn,nullptr);
            vkDestroyPipeline(handle,rows,nullptr);
            vkDestroyDescriptorPool(handle,descriptors,nullptr);
            vkDestroyPipelineLayout(handle,layout,nullptr);
            vkDestroyDescriptorSetLayout(handle,schema,nullptr);
            for(auto b:buffers) {
                vkDestroyBuffer(handle,b.buf,nullptr);
                vkFreeMemory(handle,b.memory,nullptr);
            }
            vkDestroyDevice(handle,nullptr);
        }
        if(instance)vkDestroyInstance(instance,nullptr);
    }
    std::string device() const override {return name;}
    void load(const Field &f) override {
        need(f.size()*sizeof(C)==bytes,"Wrong initial grid");
        Field z=f;g.prepare(z);
        upload(0,z);
    }
    void steps(int count) override {
        while(count>0) {
            int k=std::min(count,16);
            if(k!=recorded)record(k);
            execute(program);
            count-=k;
        }
    }
    Field state() override {
        begin(transfer);
        barrier(transfer,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
        VkBufferCopy copy{0,0,bytes};
        vkCmdCopyBuffer(transfer,buffers[0].buf,buffers[5].buf,1,&copy);
        barrier(transfer,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT);
        WAVEVK(vkEndCommandBuffer(transfer));
        execute(transfer);
        Field f(g.n*g.n);std::memcpy(f.data(),host,bytes);
        g.finish(f);
        return f;
    }
};
}
std::unique_ptr<Engine> make_vulkan(const Grid &g,bool software) {
    auto p=std::make_unique<Compute>(g);
    p->init(software);
    return p;
}
} // namespace wave
