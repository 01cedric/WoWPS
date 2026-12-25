#!/usr/bin/env python3
"""Combine production grass upload, immediateSubmit and batch finish in a host seam."""
import ast
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
from grass_barrier_seam import FIXTURE as barrier_fixture

root = Path(__file__).resolve().parents[2]
# Reuse the existing Vulkan seam as source data, without executing its runner.
tree = ast.parse((root/'tools/tests/upload_interruption_test.py').read_text())
prefix = next(ast.literal_eval(node.value) for node in tree.body
              if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'prefix' for t in node.targets))
prefix = prefix.replace('struct Buffer{uint64_t buffer;', 'struct Buffer{uint64_t buffer;uint64_t allocation=12;')
prefix = prefix.replace('struct VkContext {', r'''
using VkBuffer=uint64_t;using VkCommandBuffer=uint64_t;using VmaAllocator=uint64_t;
using AllocatedBuffer=Buffer;
constexpr int VK_BUFFER_USAGE_TRANSFER_SRC_BIT=1,VMA_MEMORY_USAGE_CPU_ONLY=1;
''' + barrier_fixture + r'''
struct VkBufferCopy{uint64_t size=0;};
static unsigned copies=0;static bool failCommand=false;static char pixels[16];
AllocatedBuffer createBuffer(uint64_t,uint64_t,unsigned,unsigned){return {11};}
int vmaMapMemory(uint64_t,uint64_t,void** out){*out=pixels;return 0;}
int vmaFlushAllocation(uint64_t,uint64_t,uint64_t,uint64_t){return 0;}
void vmaUnmapMemory(uint64_t,uint64_t){}
void vkCmdCopyBuffer(uint64_t cmd,uint64_t src,uint64_t dst,unsigned,const VkBufferCopy* region){
 assert(cmd==42&&src==11&&dst==22&&region->size==4);
 assert(barrierPhase==1);barrierPhase=2;++copies;
}
struct VkContext {''')
prefix = prefix.replace('    void seed(){', r'''
    uint64_t getAllocator(){return allocator;}
    bool isInUploadBatch(){return inUploadBatch_;}
    bool hasDedicatedTransferQueue(){return hasDedicatedTransfer_;}
    bool waitIdleForResourceChange(const char*){return true;}
    void deferStagingCleanup(Buffer staging){batchStagingBuffers_.push_back(staging);}
    template<class F>void deferAfterAllFrameFences(F){assert(false);}
    void ensureBatchCmd(){batchCmd_=failCommand?0:42;}
    uint64_t beginSingleTimeCommands(){assert(false);return 0;}
    bool endSingleTimeCommands(uint64_t){assert(false);return false;}
    bool immediateSubmit(std::function<void(VkCommandBuffer)>&&);
    void seed(){''')
ctx = (root/'src/rendering/vk_context.cpp').read_text()
methods = ctx[ctx.index('bool VkContext::immediateSubmit('):ctx.index('void VkContext::beginUploadBatch()')]
methods += ctx[ctx.index('void VkContext::beginUploadBatch()'):ctx.index('/// Opens the batch')]
methods += ctx[ctx.index('void VkContext::finishInterruptedUploadBatch()'):ctx.index('void VkContext::pollUploadBatches()')]
grass = (root/'src/rendering/grass_renderer.cpp').read_text()
helper = grass[grass.index('bool uploadGrassBuffer('):grass.index('\nbool readGrassCounter(')]
cases = r'''
int main(){
 const unsigned data=42;
 for(bool mixed:{false,true}){
  VkContext c;c.beginUploadBatch();c.beginUploadBatch();
  if(mixed)c.batchRawStaging_.push_back({21,31});
  unsigned before=submitted;
  assert(uploadGrassBuffer(c,22,&data,4));
  assert(c.batchStagingBuffers_.size()==1&&c.batchCmd_==42);
  c.finishUploadBatch(false);assert(submitted==before);
  c.finishUploadBatch(false);assert(submitted==before+1);
  assert(c.inFlightBatches_.size()==1&&c.inFlightBatches_[0].stagingBuffers[0].buffer==11);
  assert(c.inFlightBatches_[0].rawStaging.size()==unsigned(mixed));
 }
 VkContext missing;missing.beginUploadBatch();failCommand=true;
 unsigned before=copies;assert(!uploadGrassBuffer(missing,22,&data,4));
 assert(copies==before&&missing.batchStagingBuffers_.empty());
 missing.finishUploadBatch(false);failCommand=false;
 VkContext oom;oom.beginUploadBatch();before=copies;failAfter=0;
 bool threw=false;try{uploadGrassBuffer(oom,22,&data,4);}catch(const std::bad_alloc&){threw=true;}
 failAfter=-1;assert(threw&&copies==before&&oom.batchStagingBuffers_.empty());
 oom.finishInterruptedUploadBatch();
 puts("PASS combined production grass/batch path: grass-only and mixed nested batches submit once with retained staging; missing command and ownership OOM record no copy");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-grass-batch-') as temporary:
    directory=Path(temporary);cpp=directory/'test.cpp';exe=directory/'test'
    cpp.write_text('#include <cstring>\n#include <functional>\n'+prefix+methods+helper+cases)
    subprocess.run(shlex.split(os.environ.get('CXX','g++'))+['-std=c++20','-O1','-g','-fsanitize=address,undefined',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
