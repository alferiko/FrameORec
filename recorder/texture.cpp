#include "texture.hpp"
#include <iostream>
#ifdef FRAMEOREC_VULKAN
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <cstring>
#include <dlfcn.h>
#include <stdexcept>
#endif

namespace rec {
#ifdef FRAMEOREC_VULKAN
namespace {
void check(VkResult result,const char* operation) {
    if(result!=VK_SUCCESS) throw std::runtime_error(std::string(operation)+" ("+std::to_string(result)+")");
}
struct Extensions {
    std::vector<char> data;
    std::vector<const char*> names;
    template<class Read> explicit Extensions(Read read) {
        const auto size=read(nullptr,0);
        if(!size) return;
        data.resize(size+1);
        if(read(data.data(),size)>size) throw std::runtime_error("Vulkan extension list changed");
        char* context=nullptr;
        for(auto p=strtok_r(data.data()," ",&context);p;p=strtok_r(nullptr," ",&context)) names.push_back(p);
    }
};
}

// Both overlays share a single Vulkan device, queue and command pool.
// Each panel keeps its image across changes to the other panel or its pose.
struct OverlayTextures::Gpu {
    void* library=nullptr;
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    VkCommandPool pool{};
    unsigned family=0;
    struct Surface {
        VkCommandBuffer cmd{};
        VkBuffer staging{};
        VkImage image{};
        VkDeviceMemory host{},local{};
        void* pixels=nullptr;
        vr::VRVulkanTextureData_t descriptor{};
    };
    Surface surfaces[2]{};

#define GPU_FUNCTIONS(F) \
    F(vkCreateInstance) F(vkDestroyInstance) F(vkGetPhysicalDeviceQueueFamilyProperties) \
    F(vkGetPhysicalDeviceMemoryProperties) F(vkCreateDevice) F(vkDestroyDevice) F(vkGetDeviceQueue) \
    F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkDestroyBuffer) F(vkBindBufferMemory) \
    F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkDestroyImage) F(vkBindImageMemory) \
    F(vkAllocateMemory) F(vkFreeMemory) F(vkMapMemory) F(vkUnmapMemory) \
    F(vkCreateCommandPool) F(vkDestroyCommandPool) F(vkAllocateCommandBuffers) \
    F(vkBeginCommandBuffer) F(vkCmdPipelineBarrier) F(vkCmdCopyBufferToImage) F(vkEndCommandBuffer) \
    F(vkQueueSubmit) F(vkQueueWaitIdle) F(vkDeviceWaitIdle)
#define DECLARE(name) PFN_##name name=nullptr;
    GPU_FUNCTIONS(DECLARE)
#undef DECLARE

    ~Gpu() {
        if(device) {
            vkDeviceWaitIdle(device);
            if(pool) vkDestroyCommandPool(device,pool,nullptr);
            for(auto& surface:surfaces) {
                if(surface.pixels) vkUnmapMemory(device,surface.host);
                if(surface.staging) vkDestroyBuffer(device,surface.staging,nullptr);
                if(surface.image) vkDestroyImage(device,surface.image,nullptr);
                if(surface.host) vkFreeMemory(device,surface.host,nullptr);
                if(surface.local) vkFreeMemory(device,surface.local,nullptr);
            }
            vkDestroyDevice(device,nullptr);
        }
        if(instance) vkDestroyInstance(instance,nullptr);
        if(library) dlclose(library);
    }
    void allocate(const VkMemoryRequirements& req,VkMemoryPropertyFlags flags,VkDeviceMemory& memory) {
        VkPhysicalDeviceMemoryProperties props{};
        vkGetPhysicalDeviceMemoryProperties(physical,&props);
        for(unsigned i=0;i<props.memoryTypeCount;++i) {
            if(!(req.memoryTypeBits&(1u<<i)) || (props.memoryTypes[i].propertyFlags&flags)!=flags)continue;
            VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,req.size,i};
            check(vkAllocateMemory(device,&info,nullptr,&memory),"vkAllocateMemory");
            return;
        }
        throw std::runtime_error("No compatible Vulkan memory type");
    }
    void init(const char* name) {
        library=dlopen("libvulkan.so.1",RTLD_NOW|RTLD_LOCAL);
        if(!library)throw std::runtime_error("Vulkan loader unavailable");
#define LOAD(name) name=reinterpret_cast<PFN_##name>(dlsym(library,#name)); if(!name)throw std::runtime_error(#name);
        GPU_FUNCTIONS(LOAD)
#undef LOAD
#undef GPU_FUNCTIONS
        auto compositor=vr::VRCompositor();
        if(!compositor)throw std::runtime_error("SteamVR compositor unavailable");
        Extensions instanceExt([&](char* out,unsigned n){return compositor->GetVulkanInstanceExtensionsRequired(out,n);});
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO,nullptr,name,1,nullptr,0,VK_API_VERSION_1_1};
        VkInstanceCreateInfo ci{};
        ci.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo=&app;
        ci.enabledExtensionCount=instanceExt.names.size();
        ci.ppEnabledExtensionNames=instanceExt.names.data();
        check(vkCreateInstance(&ci,nullptr,&instance),"vkCreateInstance");
        std::uint64_t output=0;
        vr::VRSystem()->GetOutputDevice(&output,vr::TextureType_Vulkan,instance);
        if(!output)throw std::runtime_error("SteamVR did not select a Vulkan adapter");
        physical=reinterpret_cast<VkPhysicalDevice>(std::uintptr_t(output));
        std::uint32_t count=0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,families.data());
        while(family<count && !(families[family].queueFlags&VK_QUEUE_GRAPHICS_BIT))++family;
        if(family==count)throw std::runtime_error("Missing graphics queue");
        Extensions deviceExt([&](char* out,unsigned n){
            return compositor->GetVulkanDeviceExtensionsRequired(physical,out,n);
        });
        float priority=.5f;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,nullptr,0,family,1,&priority};
        VkDeviceCreateInfo di{};
        di.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        di.queueCreateInfoCount=1;
        di.pQueueCreateInfos=&qi;
        di.enabledExtensionCount=deviceExt.names.size();
        di.ppEnabledExtensionNames=deviceExt.names.data();
        check(vkCreateDevice(physical,&di,nullptr,&device),"vkCreateDevice");
        vkGetDeviceQueue(device,family,0,&queue);

        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,nullptr,0,family};
        check(vkCreateCommandPool(device,&pi,nullptr,&pool),"vkCreateCommandPool");
    }
    void prepare(Surface& surface,const foc::Image& frame) {
        VkMemoryRequirements req{};
        VkBufferCreateInfo bi{};
        bi.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bi.size=frame.rgba.size();
        bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        check(vkCreateBuffer(device,&bi,nullptr,&surface.staging),"vkCreateBuffer");
        vkGetBufferMemoryRequirements(device,surface.staging,&req);
        allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,surface.host);
        check(vkBindBufferMemory(device,surface.staging,surface.host,0),"vkBindBufferMemory");
        check(vkMapMemory(device,surface.host,0,VK_WHOLE_SIZE,0,&surface.pixels),"vkMapMemory");

        VkImageCreateInfo ii{};
        ii.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType=VK_IMAGE_TYPE_2D;
        ii.format=VK_FORMAT_R8G8B8A8_UNORM;
        ii.extent={unsigned(frame.width),unsigned(frame.height),1};
        ii.mipLevels=ii.arrayLayers=1;
        ii.samples=VK_SAMPLE_COUNT_1_BIT;
        ii.tiling=VK_IMAGE_TILING_OPTIMAL;
        ii.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        check(vkCreateImage(device,&ii,nullptr,&surface.image),"vkCreateImage");
        vkGetImageMemoryRequirements(device,surface.image,&req);
        allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,surface.local);
        check(vkBindImageMemory(device,surface.image,surface.local,0),"vkBindImageMemory");
        static_assert(sizeof(surface.image)==sizeof(surface.descriptor.m_nImage));
        std::memcpy(&surface.descriptor.m_nImage,&surface.image,sizeof(surface.image));
        surface.descriptor.m_pDevice=device; surface.descriptor.m_pPhysicalDevice=physical;
        surface.descriptor.m_pInstance=instance; surface.descriptor.m_pQueue=queue;
        surface.descriptor.m_nQueueFamilyIndex=family;
        surface.descriptor.m_nWidth=ii.extent.width;surface.descriptor.m_nHeight=ii.extent.height;
        surface.descriptor.m_nFormat=ii.format;surface.descriptor.m_nSampleCount=1;

        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,nullptr,pool,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1};
        check(vkAllocateCommandBuffers(device,&ai,&surface.cmd),"vkAllocateCommandBuffers");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,nullptr,0,nullptr};
        check(vkBeginCommandBuffer(surface.cmd,&begin),"vkBeginCommandBuffer");
        VkImageMemoryBarrier barrier{};
        barrier.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.image=surface.image;
        barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        // Discard the previous contents only after OpenVR's preceding read.
        barrier.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(surface.cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,
                             0,nullptr,0,nullptr,1,&barrier);
        VkBufferImageCopy copy{};
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageExtent=ii.extent;
        vkCmdCopyBufferToImage(surface.cmd,surface.staging,surface.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
        barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(surface.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,
                             0,nullptr,0,nullptr,1,&barrier);
        check(vkEndCommandBuffer(surface.cmd),"vkEndCommandBuffer");
    }
    void upload(Target target,vr::IVROverlay& api,vr::VROverlayHandle_t tab,const foc::Image& frame) {
        auto& surface=surfaces[unsigned(target)];
        if(!surface.cmd) prepare(surface,frame);
        if(unsigned(frame.width)!=surface.descriptor.m_nWidth || unsigned(frame.height)!=surface.descriptor.m_nHeight)
            throw std::runtime_error("Unexpected overlay size");
        std::memcpy(surface.pixels,frame.rgba.data(),frame.rgba.size());
        VkSubmitInfo submit{};
        submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount=1;submit.pCommandBuffers=&surface.cmd;
        check(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE),"vkQueueSubmit");
        check(vkQueueWaitIdle(queue),"vkQueueWaitIdle");
        const vr::Texture_t texture{&surface.descriptor,vr::TextureType_Vulkan,vr::ColorSpace_Gamma};
        if(auto error=api.SetOverlayTexture(tab,&texture))throw std::runtime_error(api.GetOverlayErrorNameFromEnum(error));
    }
};
#else
struct OverlayTextures::Gpu {};
#endif

OverlayTextures::OverlayTextures(const char* name):appName(name){}
OverlayTextures::~OverlayTextures()=default;

void OverlayTextures::reopen(Target target,vr::IVROverlay& api,vr::VROverlayHandle_t handle) {
    auto& previous=panels[unsigned(target)].previous;
    std::uint32_t width=0,height=0;
    if(api.GetOverlayTextureSize(handle,&width,&height) || !width || !height) previous.clear();
}

vr::EVROverlayError OverlayTextures::submit(Target target,vr::IVROverlay& api,
                                            vr::VROverlayHandle_t handle,const foc::Image& frame) {
    auto& panel=panels[unsigned(target)];
    auto& previous=panel.previous;
    if(previous==frame.rgba) return vr::VROverlayError_None;
#ifdef FRAMEOREC_VULKAN
    if(!panel.compatibility) {
        const auto label=target==Target::wrist?"wrist":"dashboard";
        try {
            if(!gpu) {
                auto context=std::make_unique<Gpu>();
                context->init(appName.c_str());
                gpu=std::move(context);
            }
            const bool first=!gpu->surfaces[unsigned(target)].cmd;
            gpu->upload(target,api,handle,frame);
            if(first)std::cout<<appName<<" "<<label<<": persistent Vulkan texture"<<std::endl;
            previous=frame.rgba;
            return vr::VROverlayError_None;
        } catch(const std::exception& e) {
            std::cerr<<appName<<" "<<label<<": "<<e.what()<<", using raw overlay\n";
            panel.compatibility=true;
        }
    }
#endif
    // Keep a stable mutable buffer for the OpenVR byte-stream fallback.
    previous=frame.rgba;
    const auto error=api.SetOverlayRaw(handle,previous.data(),frame.width,frame.height,4);
    if(error)previous.clear();
    return error;
}
}
