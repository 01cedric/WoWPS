"""Shared recording seam: assert actual destination dependencies bracket copy."""
FIXTURE = r'''
#include <cstdlib>
constexpr unsigned VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2=70,VK_STRUCTURE_TYPE_DEPENDENCY_INFO=71;
constexpr unsigned VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT=16,VK_PIPELINE_STAGE_2_TRANSFER_BIT=32;
constexpr unsigned VK_ACCESS_2_MEMORY_READ_BIT=1,VK_ACCESS_2_MEMORY_WRITE_BIT=2,VK_ACCESS_2_TRANSFER_WRITE_BIT=4;
constexpr unsigned VK_QUEUE_FAMILY_IGNORED=~0u;
struct VkBufferMemoryBarrier2 {
 unsigned sType,srcStageMask=0,srcAccessMask=0,dstStageMask=0,dstAccessMask=0;
 unsigned srcQueueFamilyIndex=0,dstQueueFamilyIndex=0;
 VkBuffer buffer=0;VkDeviceSize offset=0,size=0;
};
struct VkDependencyInfo { unsigned sType,bufferMemoryBarrierCount=0;const VkBufferMemoryBarrier2* pBufferMemoryBarriers=nullptr; };
static unsigned barrierPhase=0;
void cmdPipelineBarrier2(VkCommandBuffer,const VkDependencyInfo& dependency){
 assert(dependency.bufferMemoryBarrierCount==1);
 const auto& b=*dependency.pBufferMemoryBarriers;
 assert(b.buffer==22&&b.offset==0&&b.size==4);
 assert(b.srcQueueFamilyIndex==VK_QUEUE_FAMILY_IGNORED&&b.dstQueueFamilyIndex==VK_QUEUE_FAMILY_IGNORED);
 if(barrierPhase==0){
  assert(b.srcStageMask==VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
  assert(b.srcAccessMask==(VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT));
  assert(b.dstStageMask==VK_PIPELINE_STAGE_2_TRANSFER_BIT&&b.dstAccessMask==VK_ACCESS_2_TRANSFER_WRITE_BIT);
  barrierPhase=1;
 }else{
  assert(barrierPhase==2);
  assert(b.srcStageMask==VK_PIPELINE_STAGE_2_TRANSFER_BIT&&b.srcAccessMask==VK_ACCESS_2_TRANSFER_WRITE_BIT);
  assert(b.dstStageMask==VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT&&b.dstAccessMask==VK_ACCESS_2_MEMORY_READ_BIT);
  barrierPhase=0;
 }
}
'''
