#!/usr/bin/env python3
"""Fault-inject the production fixed-buffer grass upload helper (host seam)."""
from pathlib import Path
import os
import subprocess
import tempfile
from grass_barrier_seam import FIXTURE as barrier_fixture

root = Path(__file__).resolve().parents[2]
source = (root / 'src/rendering/grass_renderer.cpp').read_text()
start = source.index('bool uploadGrassBuffer(')
body = source[start:source.index('\nbool readGrassCounter(', start)]
fixture = r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <functional>
#include <new>
#include <vector>
#include <cstdio>
using VkBuffer=unsigned;using VkCommandBuffer=unsigned;using VmaAllocator=unsigned;
using VkDeviceSize=unsigned;using VkResult=int;
constexpr int VK_SUCCESS=0,VK_BUFFER_USAGE_TRANSFER_SRC_BIT=1,VMA_MEMORY_USAGE_CPU_ONLY=1;
struct AllocatedBuffer { unsigned buffer=0,allocation=0; };
struct VkBufferCopy { unsigned size=0; };
unsigned destroyed=0,copies=0,unmaps=0;int mode=0;char mappedBytes[64];
AllocatedBuffer createBuffer(unsigned,unsigned,unsigned,unsigned){return mode==1?AllocatedBuffer{}:AllocatedBuffer{11,12};}
void destroyBuffer(unsigned,AllocatedBuffer& b){if(b.buffer)++destroyed;b={};}
int vmaMapMemory(unsigned,unsigned,void** out){*out=mode==3?nullptr:mappedBytes;return mode==2?-1:0;}
void vmaUnmapMemory(unsigned,unsigned){++unmaps;}
int vmaFlushAllocation(unsigned,unsigned,unsigned,unsigned){return mode==4?-1:0;}
''' + barrier_fixture + r'''
struct VkContext {
 bool batch=false;std::vector<AllocatedBuffer> staged;
 std::vector<std::function<void()>> deferred;
 unsigned getAllocator(){return 1;}bool isInUploadBatch(){return batch;}
 bool hasDedicatedTransferQueue(){return true;}
 bool waitIdleForResourceChange(const char*){return mode!=8;}
 void deferStagingCleanup(AllocatedBuffer b){if(mode==5)throw std::bad_alloc();staged.push_back(b);}
 template<class F>void deferAfterAllFrameFences(F f){if(mode==5)throw std::bad_alloc();deferred.push_back(f);}
 template<class F>bool immediateSubmit(F f){if(mode==6)return false;f(1);return mode!=7;}
 void finish(){for(auto& b:staged)destroyBuffer(1,b);staged.clear();for(auto& f:deferred)f();deferred.clear();}
};
VkContext* active;
void vkCmdCopyBuffer(unsigned,unsigned source,unsigned target,unsigned,const VkBufferCopy* region){
 assert(source==11&&target==22&&region->size==4);
 assert(active->batch?!active->staged.empty():!active->deferred.empty());
 assert(barrierPhase==1);barrierPhase=2;++copies;
}
''' + body + r'''
int main(){
 for(bool batch:{false,true})for(int failure=0;failure<=8;++failure){
  if(failure==8&&!batch)continue;
  mode=failure;destroyed=copies=unmaps=0;VkContext ctx;ctx.batch=batch;active=&ctx;
  const unsigned payload=0x1234;bool success=false;
  try{success=uploadGrassBuffer(ctx,22,&payload,4);assert(mode!=5);}
  catch(const std::bad_alloc&){assert(mode==5);}
  assert(success==(mode==0));
  assert(copies==unsigned(mode==0||mode==7));
  if(mode==3)assert(unmaps==1);
  if(mode==0||mode==7)assert(destroyed==0);
  ctx.finish();assert(destroyed==unsigned(mode!=1&&mode!=8));assert(barrierPhase==0);
 }
 puts("PASS production grass upload: mapping/null/flush/ownership/cmd/submit failures; batch and nonbatch ownership before copy; exactly-once staging cleanup");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-grass-upload-') as temporary:
    directory = Path(temporary)
    cpp, executable = directory / 'test.cpp', directory / 'test'
    cpp.write_text(fixture)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra',
                    '-Werror', str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True, env={**os.environ, 'WOWEE_VK_ASYNC_UPLOAD_QUEUE': '1'})
