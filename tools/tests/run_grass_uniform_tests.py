#!/usr/bin/env python3
"""Execute production uniform publication and draw guards in a host seam."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/rendering/grass_renderer.cpp').read_text()
dispatch = source[source.index('void GrassRenderer::dispatchCull('):source.index('bool GrassRenderer::setProfiles(')]
initial = dispatch[dispatch.index('    if (frameIndex < kFrames)'):dispatch.index('\n\n    // WOWEE_GRASS_DEBUG')]
write = dispatch[dispatch.index('        std::memcpy(cullUniformMapped_'):dispatch.index('\n    // Reset the compaction counter.')]
render = source[source.index('void GrassRenderer::render('):source.index('void GrassRenderer::shutdown(')]
guard = render[render.index('    if (!isReady()'):render.index('\n\n    if (!drawReported_)')]
assert dispatch.index('cullReady_[frameIndex] = true;') > dispatch.index('countedCmdDispatch(')
fixture = r'''
#include <cassert>
#include <cstring>
#include <cstdio>
#define LOG_ERROR(...) ((void)0)
constexpr int VK_SUCCESS=0;
bool fail=false;unsigned flushes=0;
int vmaFlushAllocation(unsigned,unsigned allocation,unsigned offset,unsigned size){
 assert(allocation==7&&offset==0&&size==4);++flushes;return fail?-1:0;
}
struct Context{unsigned getAllocator(){return 1;}};
struct Renderer{
 static constexpr unsigned kFrames=2;Context ctx;Context* vkCtx_=&ctx;
 unsigned cullUniformAlloc_[2]={7,7};unsigned memory[2]{};
 void* cullUniformMapped_[2]={&memory[0],&memory[1]};
 bool cullReady_[2]={true,true},ready=true;unsigned bladeCount_=1,dispatches=0,draws=0;
 bool isReady(){return ready;}
 void dispatch(unsigned frameIndex){
''' + initial + r'''
 unsigned uniforms=123;
 if(cullUniformMapped_[frameIndex]){
''' + write + r'''
 ++dispatches;cullReady_[frameIndex]=true;
 }
 void render(unsigned frameIndex){
''' + guard + r'''
 ++draws;
 }
};
int main(){
 Renderer r;r.dispatch(0);r.render(0);assert(r.dispatches==1&&r.draws==1&&flushes==1);
 fail=true;r.dispatch(0);r.render(0);assert(!r.cullReady_[0]&&r.draws==1&&r.dispatches==1);
 fail=false;r.dispatch(0);r.render(0);assert(r.draws==2&&r.cullReady_[0]);
 r.cullUniformMapped_[1]=nullptr;r.dispatch(1);r.render(1);assert(!r.cullReady_[1]&&r.draws==2);
 r.ready=false;r.dispatch(0);r.render(0);assert(!r.cullReady_[0]&&r.draws==2);
 r.dispatch(2);r.render(2);assert(r.draws==2);
 puts("PASS production uniform flush and draw guards: failed/null/not-ready cull suppresses stale draw; next successful frame recovers; invalid slot safe");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-grass-uniform-') as temporary:
    directory = Path(temporary)
    cpp, executable = directory / 'test.cpp', directory / 'test'
    cpp.write_text(fixture)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-fsanitize=address,undefined',
                    '-g', str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
