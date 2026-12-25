#!/usr/bin/env python3
"""Fault injection of the production grass diagnostic readback helper."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/rendering/grass_renderer.cpp').read_text()
body = source[source.index('bool readGrassCounter('):source.index('bool createMappedBuffer(')]
fixture = r'''
#include <cassert>
#include <cstring>
#include <functional>
#include <vector>
#include <new>
#include <cstdio>
using VkBuffer=unsigned;using VkCommandBuffer=unsigned;
constexpr int VK_SUCCESS=0,VK_BUFFER_USAGE_TRANSFER_DST_BIT=1,VMA_MEMORY_USAGE_GPU_TO_CPU=2;
constexpr unsigned VK_STRUCTURE_TYPE_MEMORY_BARRIER_2=3,VK_STRUCTURE_TYPE_DEPENDENCY_INFO=4;
constexpr unsigned VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT=1,VK_PIPELINE_STAGE_2_TRANSFER_BIT=2,VK_PIPELINE_STAGE_2_HOST_BIT=4;
constexpr unsigned VK_ACCESS_2_MEMORY_WRITE_BIT=1,VK_ACCESS_2_TRANSFER_READ_BIT=2,VK_ACCESS_2_TRANSFER_WRITE_BIT=4,VK_ACCESS_2_HOST_READ_BIT=8;
struct VkDrawIndexedIndirectCommand{unsigned instanceCount=0;};
struct VkMemoryBarrier2{unsigned sType,srcStageMask=0,srcAccessMask=0,dstStageMask=0,dstAccessMask=0;};
struct VkDependencyInfo{unsigned sType,memoryBarrierCount=0;const VkMemoryBarrier2* pMemoryBarriers=nullptr;};
struct VkBufferCopy{unsigned size=0;};
struct AllocatedBuffer{unsigned buffer=0,allocation=0;};
int mode=0;unsigned destroyed=0,maps=0,invalidates=0,unmaps=0,phase=0;
VkDrawIndexedIndirectCommand pixels{42};
AllocatedBuffer createBuffer(unsigned,unsigned,unsigned,unsigned){return mode==1?AllocatedBuffer{}:AllocatedBuffer{11,12};}
void destroyBuffer(unsigned,AllocatedBuffer& b){if(b.buffer)++destroyed;b={};}
int vmaMapMemory(unsigned,unsigned,void** p){++maps;*p=mode==4?nullptr:&pixels;return mode==3?-1:0;}
int vmaInvalidateAllocation(unsigned,unsigned,unsigned,unsigned){++invalidates;return mode==5?-1:0;}
void vmaUnmapMemory(unsigned,unsigned){++unmaps;}
struct VkContext{
 bool batch=false;std::vector<std::function<void()>> deferred;
 bool isInUploadBatch(){return batch;}unsigned getAllocator(){return 1;}
 template<class F>void deferAfterAllFrameFences(F f){if(mode==6)throw std::bad_alloc();deferred.push_back(f);}
 template<class F>bool immediateSubmit(F f){if(mode==7)return false;f(1);return mode!=2;}
 void finish(){for(auto& f:deferred)f();deferred.clear();}
};
void cmdPipelineBarrier2(unsigned,const VkDependencyInfo& d){
 assert(d.memoryBarrierCount==1);const auto& b=*d.pMemoryBarriers;
 if(phase==0){assert(b.srcStageMask==1&&b.srcAccessMask==1&&b.dstStageMask==2&&b.dstAccessMask==2);phase=1;}
 else{assert(phase==2&&b.srcStageMask==2&&b.srcAccessMask==4&&b.dstStageMask==4&&b.dstAccessMask==8);phase=0;}
}
void vkCmdCopyBuffer(unsigned,unsigned source,unsigned destination,unsigned,const VkBufferCopy* r){
 assert(phase==1&&source==22&&destination==11&&r->size==sizeof(pixels));phase=2;
}
''' + body + r'''
int main(){
 for(mode=0;mode<=7;++mode){
  destroyed=maps=invalidates=unmaps=phase=0;VkContext c;VkDrawIndexedIndirectCommand out{99};
  bool ok=false;try{ok=readGrassCounter(c,22,out);assert(mode!=6);}catch(const std::bad_alloc&){assert(mode==6);}
  assert(ok==(mode==0));assert(out.instanceCount==(ok?42u:99u));
  if(mode==2||mode==7)assert(maps==0);
  if(mode==4)assert(unmaps==1&&invalidates==0);
  if(mode==5)assert(invalidates==1&&unmaps==1);
  c.finish();assert(destroyed==unsigned(mode!=1)&&phase==0);
 }
 VkContext c;c.batch=true;VkDrawIndexedIndirectCommand out{99};
 assert(!readGrassCounter(c,22,out)&&c.deferred.empty()&&out.instanceCount==99);
 puts("PASS production readback: completion/map/null/invalidate/ownership faults, unchanged output on failure, deferred exactly-once cleanup, batch refusal and GPU-host barriers");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-grass-readback-') as temporary:
    directory = Path(temporary)
    cpp, executable = directory / 'test.cpp', directory / 'test'
    cpp.write_text(fixture)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-fsanitize=address,undefined',
                    '-g', str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
