// Offline differential test for two production terrain fragment binaries.
// Host only. Requires Vulkan 1.3 dynamic rendering and CPU-readable buffers.
// The two draws share synthetic input bytes and have different descriptor views.
#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>
#define VK(call) do { VkResult r=(call); if (r!=VK_SUCCESS) {fprintf(stderr,"%s: %d\n",#call,r);std::abort();} } while(0)
constexpr unsigned W=319,H=237,N=W*H*4;
struct Buffer { VkBuffer handle; VkDeviceMemory mem; void* ptr; };
struct Image { VkImage handle; VkDeviceMemory mem; VkImageView view; };
using Bytes=std::array<unsigned char,N>;
int main(int argc, char** argv) {
    if(argc!=4)return 2;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion=VK_API_VERSION_1_3;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo=&app;
    VkInstance instance;
    VK(vkCreateInstance(&ic,nullptr,&instance));
    uint32_t n=1;
    VkPhysicalDevice gpu;
    auto result=vkEnumeratePhysicalDevices(instance,&n,&gpu);
    if(!n || (result!=VK_SUCCESS && result!=VK_INCOMPLETE)) return 3;
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu,&props);
    printf("Vulkan device %s\n",props.deviceName);
    uint32_t families=0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&families,nullptr);
    std::vector<VkQueueFamilyProperties> queueProps(families);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&families,queueProps.data());
    uint32_t family=0;
    while(family<families && !(queueProps[family].queueFlags & VK_QUEUE_GRAPHICS_BIT))++family;
    if(family==families)return 4;
    float priority=1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex=family;qi.queueCount=1;qi.pQueuePriorities=&priority;
    VkPhysicalDeviceDynamicRenderingFeatures dr{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
    dr.dynamicRendering=VK_TRUE;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,&dr};
    di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;
    VkDevice dev;
    VK(vkCreateDevice(gpu,&di,nullptr,&dev));
    VkQueue queue;vkGetDeviceQueue(dev,family,0,&queue);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(gpu,&mp);
    auto allocate=[&](VkMemoryRequirements req,VkMemoryPropertyFlags flags){
        uint32_t i=0;
        while(i<mp.memoryTypeCount && (!(req.memoryTypeBits & (1u<<i)) ||
            (mp.memoryTypes[i].propertyFlags & flags)!=flags))++i;
        if(i==mp.memoryTypeCount)std::abort();
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,req.size,i};
        VkDeviceMemory mem;
        VK(vkAllocateMemory(dev,&ai,nullptr,&mem));
        return mem;
    };
    auto buffer=[&](unsigned bytes,VkBufferUsageFlags usage){
        Buffer b{};
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size=bytes;ci.usage=usage;
        VK(vkCreateBuffer(dev,&ci,nullptr,&b.handle));
        VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,b.handle,&req);
        b.mem=allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        VK(vkBindBufferMemory(dev,b.handle,b.mem,0));VK(vkMapMemory(dev,b.mem,0,bytes,0,&b.ptr));
        memset(b.ptr,0,bytes);
        return b;
    };
    const auto frame=buffer(4096,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    auto* values=static_cast<float*>(frame.ptr);
    values[50]=-1.f;
    for(int j=0;j<3;++j){values[52+j]=.6f;values[56+j]=.33f;}
    values[68]=140;values[69]=200;
    const auto params=buffer(16,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    const auto staging=buffer(64*64*4*6,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    const auto readback=buffer(N,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    auto* data=static_cast<unsigned char*>(staging.ptr);
    for(int i=0;i<6*4096;++i) {
        int t=i/4096,x=i%64,y=(i/64)%64;
        data[i*4]=(x*13+y*3+t*45)%256;
        data[i*4+1]=(x*3+y*17+t*91)%256;
        data[i*4+2]=(x*27+y*41+t*27)%256;
        data[i*4+3]=255;
    }
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.queueFamilyIndex=family;pci.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkCommandPool pool;VK(vkCreateCommandPool(dev,&pci,nullptr,&pool));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,nullptr,pool,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1};
    VkCommandBuffer cmd; VK(vkAllocateCommandBuffers(dev,&ca,&cmd));
    auto begin=[&]{
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        VK(vkBeginCommandBuffer(cmd,&bi));
    };
    auto submit=[&]{
        VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cmd;
        VK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));VK(vkQueueWaitIdle(queue));
    };
    constexpr VkFormat color=VK_FORMAT_R8G8B8A8_UNORM;
    VkImageSubresourceRange rgb{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    auto view=[&](VkImage image,bool depth,VkComponentSwizzle red){
        VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        ci.viewType=VK_IMAGE_VIEW_TYPE_2D;ci.image=image;
        ci.format=depth?VK_FORMAT_D32_SFLOAT:color;
        ci.subresourceRange=rgb;
        if(depth)ci.subresourceRange.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;
        ci.components.r=red;
        VkImageView v;VK(vkCreateImageView(dev,&ci,nullptr,&v));return v;
    };
    auto barrier=[&](VkImage image,bool depth,VkImageLayout from,VkImageLayout to){
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout=from;b.newLayout=to;b.image=image;b.subresourceRange=rgb;
        if(depth)b.subresourceRange.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.srcAccessMask=from==VK_IMAGE_LAYOUT_UNDEFINED?0:VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,
                             0,nullptr,0,nullptr,1,&b);
    };
    begin();
    Image images[8]{};
    for(unsigned i=0;i<8;++i){
        bool depth=i==6,output=i==7;
        auto& img=images[i];
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType=VK_IMAGE_TYPE_2D;ci.format=depth?VK_FORMAT_D32_SFLOAT:color;
        ci.extent=output?VkExtent3D{W,H,1}:VkExtent3D{64,64,1};
        ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
        ci.usage=output?VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT:
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        VK(vkCreateImage(dev,&ci,nullptr,&img.handle));
        VkMemoryRequirements req;vkGetImageMemoryRequirements(dev,img.handle,&req);
        img.mem=allocate(req,0);VK(vkBindImageMemory(dev,img.handle,img.mem,0));
        img.view=view(img.handle,depth,VK_COMPONENT_SWIZZLE_IDENTITY);
        if(output)continue;
        barrier(img.handle,depth,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        if(depth){
            auto range=rgb;range.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;
            VkClearDepthStencilValue v{1,0};
            vkCmdClearDepthStencilImage(cmd,img.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&v,1,&range);
        } else {
            VkBufferImageCopy copy{};copy.bufferOffset=i*64*64*4;
            copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent=ci.extent;
            vkCmdCopyBufferToImage(cmd,staging.handle,img.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
        }
        barrier(img.handle,depth,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    submit();
    VkImageView green=view(images[4].handle,false,VK_COMPONENT_SWIZZLE_G);
    VkImageView blue=view(images[4].handle,false,VK_COMPONENT_SWIZZLE_B);
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.minFilter=sci.magFilter=VK_FILTER_LINEAR;
    sci.addressModeU=sci.addressModeV=sci.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler sampler,shadow;
    VK(vkCreateSampler(dev,&sci,nullptr,&sampler));
    sci.compareEnable=VK_TRUE;sci.compareOp=VK_COMPARE_OP_LESS;sci.minFilter=sci.magFilter=VK_FILTER_NEAREST;
    VK(vkCreateSampler(dev,&sci,nullptr,&shadow));
    VkDescriptorSetLayout layouts[2];
    VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,2},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,9}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,nullptr,0,2,2,sizes};
    VkDescriptorPool dp;VK(vkCreateDescriptorPool(dev,&dpci,nullptr,&dp));
    for(unsigned set=0;set<2;++set){
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        for(unsigned i=0;i<(set?9:2);++i)
            bindings.push_back({i,sizes[i==(set?7:0)?0:1].type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr});
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount=bindings.size();ci.pBindings=bindings.data();
        VK(vkCreateDescriptorSetLayout(dev,&ci,nullptr,&layouts[set]));
    }
    VkDescriptorSetAllocateInfo sai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,nullptr,dp,2,layouts};
    VkDescriptorSet sets[2];VK(vkAllocateDescriptorSets(dev,&sai,sets));
    auto bind=[&](unsigned set,unsigned slot,VkImageView v=VK_NULL_HANDLE){
        VkDescriptorImageInfo ii{set?sampler:shadow,v,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorBufferInfo bi{set?params.handle:frame.handle,0,set?16u:4096u};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet=sets[set];w.dstBinding=slot;w.descriptorCount=1;w.descriptorType=sizes[v?1:0].type;
        w.pBufferInfo=&bi;w.pImageInfo=&ii;
        vkUpdateDescriptorSets(dev,1,&w,0,nullptr);
    };
    bind(0,0);bind(0,1,images[6].view);bind(1,7);bind(1,8,images[5].view);
    for(unsigned i=0;i<=4;++i)bind(1,i,images[i].view);
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,nullptr,0,2,layouts};
    VkPipelineLayout layout;VK(vkCreatePipelineLayout(dev,&plci,nullptr,&layout));
    VkPipeline pipelines[2];
    for(unsigned test=0;test<2;++test){
        VkPipelineShaderStageCreateInfo stages[2]{};
        for(int i=0;i<2;++i){
            std::ifstream file(argv[i?2+test:1],std::ios::ate|std::ios::binary);
            if(!file || file.tellg()<=0 || file.tellg()%4)return 5;
            std::vector<uint32_t> words(file.tellg()/4);
            file.seekg(0);file.read(reinterpret_cast<char*>(words.data()),words.size()*4);
            VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            ci.codeSize=words.size()*4;ci.pCode=words.data();
            auto& s=stages[i];s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            s.stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;s.pName="main";
            VK(vkCreateShaderModule(dev,&ci,nullptr,&s.module));
        }
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport vp{0,0,W,H,0,1};VkRect2D rect{{0,0},{W,H}};
        VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,nullptr,0,1,&vp,1,&rect};
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth=1;rs.polygonMode=VK_POLYGON_MODE_FILL;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState attachment{};attachment.colorWriteMask=15;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1;cb.pAttachments=&attachment;
        VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        ri.colorAttachmentCount=1;ri.pColorAttachmentFormats=&color;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,&ri};
        ci.stageCount=2;ci.pStages=stages;ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;
        ci.pViewportState=&vs;ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;ci.pColorBlendState=&cb;ci.layout=layout;
        VK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipelines[test]));
        for(auto& stage:stages)vkDestroyShaderModule(dev,stage.module,nullptr);
    }
    auto draw=[&](int test,int layers,bool packed,Bytes& pixels){
        const bool useRgb=test && packed;
        // Poison the fallback views in RGB mode. Reading them must change the test.
        bind(1,5,useRgb?images[0].view:green);bind(1,6,useRgb?images[1].view:blue);
        int32_t ubo[4]={test?int(useRgb):layers,layers>=1,layers>=2,layers>=3};
        memcpy(params.ptr,ubo,16);
        begin();
        barrier(images[7].handle,false,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo colorAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachment.imageView=images[7].view;colorAttachment.imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;colorAttachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
        info.renderArea.extent={W,H};info.layerCount=1;info.colorAttachmentCount=1;info.pColorAttachments=&colorAttachment;
        vkCmdBeginRendering(cmd,&info);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelines[test]);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,2,sets,0,nullptr);
        vkCmdDraw(cmd,3,1,0,0);
        vkCmdEndRendering(cmd);
        barrier(images[7].handle,false,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={W,H,1};
        vkCmdCopyImageToBuffer(cmd,images[7].handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback.handle,1,&copy);
        VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
        auto start=std::chrono::steady_clock::now();
        submit();
        auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        memcpy(pixels.data(),readback.ptr,N);
        return ms;
    };
    Bytes old{},current{},previous{};
    bool ok=true;
    for(int i=0;i<6;++i){
        int layers=i>=4?i-2:i;
        bool packed=i>=4;
        draw(0,layers,packed,old);draw(1,layers,packed,current);
        if(previous==current || old[3]!=255 || *std::min_element(old.begin(),old.end())==255)ok=false;
        previous=current;
        int worst=0,different=0;
        for(unsigned j=0;j<N;++j) {
            worst=std::max(worst,std::abs(int(old[j])-int(current[j])));
            different+=old[j]!=current[j];
        }
        printf("layers=%d packed=%d maxByteDelta=%d changedChannels=%d/%u\n",layers,packed,worst,different,N);
        if(worst>1)ok=false;
        if(packed){
            std::vector<double> times[2];
            for(int round=0;round<41;++round)for(int side=0;side<2;++side){
                int mode=(round+side)%2;
                times[mode].push_back(draw(mode,layers,packed,current));
            }
            for(auto& list:times)std::sort(list.begin(),list.end());
            printf("Host submit+wait incl. readback median of 41: %.3f -> %.3f ms\n",times[0][20],times[1][20]);
        }
    }
    vkDestroyCommandPool(dev,pool,nullptr);
    for(auto pipeline:pipelines)vkDestroyPipeline(dev,pipeline,nullptr);
    vkDestroyPipelineLayout(dev,layout,nullptr);
    vkDestroyDescriptorPool(dev,dp,nullptr);
    for(auto l:layouts)vkDestroyDescriptorSetLayout(dev,l,nullptr);
    for(auto s:{sampler,shadow})vkDestroySampler(dev,s,nullptr);
    for(auto v:{green,blue})vkDestroyImageView(dev,v,nullptr);
    for(auto& img:images){
        vkDestroyImageView(dev,img.view,nullptr);vkDestroyImage(dev,img.handle,nullptr);vkFreeMemory(dev,img.mem,nullptr);
    }
    for(auto b:{frame,params,staging,readback}){
        vkUnmapMemory(dev,b.mem);vkDestroyBuffer(dev,b.handle,nullptr);vkFreeMemory(dev,b.mem,nullptr);
    }
    vkDestroyDevice(dev,nullptr);vkDestroyInstance(instance,nullptr);
    puts(ok?"PASS differential terrain rendering":"FAIL differential terrain rendering");
    return ok?0:1;
}
