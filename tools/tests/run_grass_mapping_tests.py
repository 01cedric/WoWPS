#!/usr/bin/env python3
"""Run the production persistent grass mapping helper with allocation faults."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/rendering/grass_renderer.cpp').read_text()
start = source.index('bool createMappedBuffer(')
body = source[start:source.index('\n} // namespace', start)]
fixture = r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
using VmaAllocator=unsigned;using VkDeviceSize=unsigned;using VkBufferUsageFlags=unsigned;
using VkBuffer=unsigned;using VmaAllocation=void*;
constexpr unsigned VK_NULL_HANDLE=0;
constexpr int VK_SUCCESS=0,VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO=1;
constexpr int VMA_MEMORY_USAGE_CPU_TO_GPU=2,VMA_ALLOCATION_CREATE_MAPPED_BIT=4;
struct VkBufferCreateInfo { int sType;unsigned size=0,usage=0; };
struct VmaAllocationCreateInfo { int usage=0,flags=0; };
struct VmaAllocationInfo { void* pMappedData=nullptr; };
int mode=0,destroyed=0;char allocation,memory;
int vmaCreateBuffer(unsigned,const VkBufferCreateInfo* b,const VmaAllocationCreateInfo* a,
                    unsigned* buffer,void** alloc,VmaAllocationInfo* info){
 assert(b->size==64&&a->flags==VMA_ALLOCATION_CREATE_MAPPED_BIT);
 if(mode==1)return -1;
 *buffer=mode==3?0:7;*alloc=mode==4?nullptr:&allocation;
 info->pMappedData=mode==2?nullptr:&memory;return 0;
}
void vmaDestroyBuffer(unsigned,unsigned,void*){++destroyed;}
// 4.1504 production code calls the tracked/counted wrappers (vk_utils.hpp, render_frame_counters.hpp)
#define trackedVmaCreateBuffer vmaCreateBuffer
#define trackedVmaDestroyBuffer vmaDestroyBuffer
''' + body + r'''
int main(){
 for(mode=0;mode<=4;++mode){
  destroyed=0;unsigned buffer=0;void* alloc=nullptr;void* mapped=nullptr;
  bool ok=createMappedBuffer(1,64,8,buffer,alloc,mapped);
  assert(ok==(mode==0));
  if(ok){assert(buffer==7&&alloc==&allocation&&mapped==&memory);}
  else{assert(!buffer&&!alloc&&!mapped);}
  assert(destroyed==(mode>=2?1:0));
 }
 puts("PASS production grass mapping: success, allocation failure, null mapping/buffer/allocation; failed allocation not published");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-grass-mapping-') as temporary:
    directory = Path(temporary)
    cpp, executable = directory / 'test.cpp', directory / 'test'
    cpp.write_text(fixture)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra',
                    '-fsanitize=address,undefined', '-g', str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
