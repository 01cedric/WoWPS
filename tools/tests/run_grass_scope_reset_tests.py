#!/usr/bin/env python3
"""Execute production grass reset and check its map-transfer placement.

Host seam only: does not certify Vulkan execution or PS4 presentation.
"""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/rendering/renderer.cpp').read_text()
start = source.index('void Renderer::resetGrassPopulation()')
end = source.index('\nvoid Renderer::setGrassScales', start)
body = source[start:end]
transfer = (root / 'src/core/world_loader.cpp').read_text()
start = transfer.index('void WorldLoader::loadOnlineWorldTerrain(')
transfer = transfer[start:]
assert transfer.index('waitIdleAndDrainCleanup("map transfer: producers stopped")') < transfer.index('resetGrassPopulation()')
assert transfer.index('resetGrassPopulation()') < transfer.index('entitySpawner_->resetAllState()')
for setter, following in [('setGrassEnabled', 'resetGrassPopulation'),
                          ('setGrassScales', 'setGrassDistance'),
                          ('setGrassDistance', 'grassProfileFor')]:
    section = source.split('void Renderer::' + setter, 1)[1]
    section = section.split('Renderer::' + following, 1)[0] if setter != 'setGrassEnabled' else section.split('\nvoid Renderer::resetGrassPopulation', 1)[0]
    assert 'resetGrassPopulation();' in section

fixture = r'''
#include <cassert>
#include <cstdio>
namespace pipeline { struct GrassPopulationBuilder { int generated=0; }; }
struct Grass { unsigned count=42, clears=0;
 bool setPopulation(const void* data, unsigned countIn) {
  assert(!data && !countIn); count=countIn; ++clears; return true;
 }
};
struct Renderer {
 Grass* grassRenderer_=nullptr;
 pipeline::GrassPopulationBuilder grassBuilder_{71};
 bool grassWindowValid_=true;
 bool grassUploadPending_=true;
 unsigned grassUploadedProfileCount_=17;
 void resetGrassPopulation();
};
''' + body + r'''
int main() {
 Renderer r; r.resetGrassPopulation();
 assert(!r.grassWindowValid_ && !r.grassBuilder_.generated);
 assert(!r.grassUploadPending_ && !r.grassUploadedProfileCount_);
 Grass gpu; r.grassRenderer_=&gpu;
 for(unsigned transfer=0; transfer<100; ++transfer) {
  r.grassBuilder_.generated=71; r.grassWindowValid_=true; gpu.count=42;
  r.grassUploadPending_=true; r.grassUploadedProfileCount_=17;
  r.resetGrassPopulation();
  assert(!r.grassWindowValid_ && !r.grassBuilder_.generated && !gpu.count);
  assert(!r.grassUploadPending_ && !r.grassUploadedProfileCount_);
 }
 assert(gpu.clears==100);
 puts("PASS production grass reset: no renderer, repeated same-coordinate transfers, builder/window/population invalidation; transfer and settings wiring checked");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-grass-scope-') as temporary:
    directory = Path(temporary)
    cpp, executable = directory / 'test.cpp', directory / 'test'
    cpp.write_text(fixture)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra',
                    '-Werror', str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
