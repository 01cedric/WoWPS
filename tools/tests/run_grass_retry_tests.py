#!/usr/bin/env python3
"""Execute production grass publication branches with failed-upload seams."""
from pathlib import Path
import os
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
s = (root / 'src/rendering/renderer.cpp').read_text()
a = s.index('    if (grassProfiles_.size() != grassUploadedProfileCount_)')
b = s.index('    const double generateMs', a)
profiles = s[a:b]
a = s.index('    const size_t uploadCount = std::min<size_t>(blades.size()')
b = s.index('    const double totalMs', a)
publication = s[a:b]
a = s.index('    bool needBegin;', s.index('void Renderer::updateGrassPopulation()'))
b = s.index('    // One chunk decoded at a time.', a)
gate = s[a:b]
assert 'grassBuilder_.active() || grassUploadPending_' in s
assert '!grassBuilder_.active() && !grassUploadPending_' in s
assert 'if (done) grassUploadPending_ = true;' in s
code = r'''
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>
namespace glm {
 struct vec2 {float x=0,y=0;vec2()=default;vec2(float a,float b):x(a),y(b){};};
 float dot(vec2 a,vec2 b){return a.x*b.x+a.y*b.y;}
}
struct GrassRenderer { static constexpr unsigned kMaxBlades=4; };
struct Gpu {
 bool failProfiles=false,failPopulation=false;unsigned profiles=0,populations=0,lastCount=0;
 bool setProfiles(const std::vector<int>&){++profiles;return !failProfiles;}
 bool setPopulation(const int*,size_t n){++populations;lastCount=n;return !failPopulation;}
};
struct Renderer {
 Gpu gpu;Gpu* grassRenderer_=&gpu;
 std::vector<int> grassProfiles_{1,2},blades{10,20,30,40,50};
 size_t grassUploadedProfileCount_=0,grassLastCount_=0;
 bool grassUploadPending_=true,grassWindowValid_=false;
 glm::vec2 grassWindowCenter_{0,0},grassBuildCenter_{77,0};
 unsigned grassRebuilds_=0,begins=0;
 struct Builder {bool running=false;bool active()const{return running;}} grassBuilder_;
 void frame(glm::vec2 center){const float rebuildStepSq=24*24;
''' + gate + r'''
  if(needBegin){++begins;grassBuildCenter_=center;grassUploadPending_=true;}
  publish();
 }
 void publish(){
''' + profiles + publication + r'''
 }
};
int main(){
 Renderer r;r.gpu.failProfiles=true;r.publish();
 assert(r.grassUploadPending_&&!r.grassWindowValid_&&!r.grassUploadedProfileCount_);
 assert(r.gpu.profiles==1&&!r.gpu.populations&&!r.grassRebuilds_);
 r.publish();assert(r.gpu.profiles==2&&!r.gpu.populations);
 r.gpu.failProfiles=false;r.gpu.failPopulation=true;r.publish();
 assert(r.grassUploadedProfileCount_==2&&r.grassUploadPending_&&!r.grassWindowValid_);
 assert(r.gpu.profiles==3&&r.gpu.populations==1&&!r.grassRebuilds_);
 r.publish();assert(r.gpu.profiles==3&&r.gpu.populations==2);
 r.gpu.failPopulation=false;r.publish();
 assert(!r.grassUploadPending_&&r.grassWindowValid_&&r.grassRebuilds_==1);
 assert(r.grassWindowCenter_.x==77&&r.grassLastCount_==4&&r.gpu.lastCount==4);
 assert(r.blades==std::vector<int>({10,20,30,40,50}));
 Renderer frames;frames.gpu.failPopulation=true;
 frames.frame({77,0});frames.frame({77,0});
 assert(!frames.begins&&frames.gpu.populations==2&&frames.grassUploadPending_);
 frames.gpu.failPopulation=false;frames.frame({77,0});
 assert(!frames.begins&&frames.gpu.populations==3&&!frames.grassUploadPending_);
 frames.frame({77,0});assert(frames.gpu.populations==3);
 frames.grassUploadPending_=true;frames.gpu.failPopulation=true;
 frames.frame({100,0});assert(!frames.begins&&frames.grassUploadPending_);
 frames.frame({101,0});assert(frames.begins==1&&frames.grassBuildCenter_.x==101);
 frames.grassBuilder_.running=true;frames.grassUploadPending_=false;
 frames.frame({101,0});assert(frames.begins==1);
 puts("PASS production grass frame gate: retained retries at same center, valid-window idle, 24-unit restart of pending/active results");
 puts("PASS production grass retry/publication: unchanged profile retries, profile-before-population, retained result, failed upload never validates window, admitted count");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-grass-retry-') as tmp:
    p=Path(tmp);cpp=p/'test.cpp';exe=p/'test';cpp.write_text(code)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-Wall','-Wextra','-Werror',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
