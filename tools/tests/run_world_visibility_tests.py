#!/usr/bin/env python3
"""Host regression tests for visibility, landing, UI ownership and reward replay."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[2]
def method(name, signature):
    src=(root/name).read_text()
    start=src.index(signature)
    return src[start:src.index('\n}',start)+2]
close=method('src/game/inventory_handler.cpp','void InventoryHandler::closeMailbox()')
fire=method('src/addons/addon_manager.cpp','void AddonManager::fireEvent(')
update=method('src/addons/addon_manager.cpp','void AddonManager::update(')
code=r"""
#include "rendering/world_visibility.hpp"
#include "rendering/foot_support.hpp"
#include "rendering/sun_visibility.hpp"
#include "platform/ps4/context_cross.hpp"
#include "audio/ui_alert_gain.hpp"
#include <cassert>
#include <vector>
#include <string>
#include <functional>
#include <cstdio>
#include <random>
using namespace wowee;
using namespace wowee::rendering;
struct InventoryHandler {
 struct Owner {
  std::function<void(std::string,std::vector<std::string>)> fn;
  auto& addonEventCallbackRef(){return fn;}
 } owner_;
 bool mailboxOpen_=true,showMailCompose_=true;
 int mailboxGuid_=1,selectedMailIndex_=3,clears=0;
 std::vector<int> localMailLootQueue_{1,2};
 void clearMailAttachments(){++clears;}
 void closeMailbox();
};
namespace ui { bool frameXmlActive(){return true;} }
struct AddonManager {
 bool addonsLoaded_=true,originalInterfaceLoaded_=true,broken=false;
 int discarded=0,originalErrorBaseline_=0;
 struct Engine {
  int errors=0;
  void fireEvent(std::string,std::vector<std::string>){++errors;}
  int luaErrorCount(){return errors;}
  void dispatchOnUpdate(float){++errors;}
 } luaEngine_;
 bool missingOriginalInterfaceRoot(){return broken;}
 void failOriginalInterface(const char*){originalInterfaceLoaded_=false;}
 void discardPartialInterface(){++discarded;}
 void fireEvent(const std::string&,const std::vector<std::string>&);
 void update(float);
};
""" +close+'\n'+fire+'\n'+update+r"""
int main(){
 InventoryHandler h;
 int events=0;
 h.owner_.fn=[&](auto name,auto){
  assert(!h.mailboxOpen_ && h.mailboxGuid_==0 && name=="MAIL_CLOSED");
  assert(++events==1); h.closeMailbox();
 };
 h.closeMailbox();h.closeMailbox();
 assert(events==1 && h.clears==1 && h.selectedMailIndex_==-1 && h.localMailLootQueue_.empty());
 AddonManager uiManager;uiManager.fireEvent("MAIL_CLOSED",{});uiManager.update(.03f);
 assert(uiManager.originalInterfaceLoaded_ && !uiManager.discarded && uiManager.luaEngine_.errors==2);
 uiManager.broken=true;uiManager.update(.03f);
 assert(uiManager.discarded==1 && !uiManager.originalInterfaceLoaded_);
 platform::ps4::ContextCross cross;
 cross.nearby=true;cross.sample(true,true,true);assert(cross.claimed && cross.interact);
 cross.nearby=false;cross.sample(true,false,true);assert(cross.claimed && !cross.interact);
 cross.sample(false,false,true);cross.sample(true,true,true);assert(!cross.claimed && !cross.interact);
 cross.focused=true;cross.nearby=true;cross.sample(true,true,true);assert(cross.claimed && !cross.interact);
 cross.sample(false,false,false);cross.sample(true,true,false);assert(!cross.claimed && !cross.interact);
 float v=0;int calls=0;
 auto sound=[&](float a){++calls;v=a;return true;};
 audio::playUiSample("Sound\\Spells\\LEVEL_UP.wav",1.f,sound);assert(v==.35f);
 audio::playUiSample("LevelUp.wav",1.f,sound);assert(calls==1);
 audio::playUiSample("AchievementSound.wav",1.f,sound);assert(v==.30f && calls==2);
 audio::playUiSample("Click.wav",1.f,sound);assert(v==1.f && calls==3);
 for(int fps:{12,15,20,30,60}) {
  float z=30;
  for(int step=0;step<fps;++step){
   FootSweep sw{z,z-42.f/fps,{}};
   sw.test(32.f,1.f,.6f);sw.test(13.8f,.1f,.6f);
   sw.test(12.f,1.f,.6f);sw.test(13.f,1.f,.6f);
   if(sw.hit){assert(*sw.hit==13.f);z=*sw.hit;break;}
   z=sw.to;
  }
  assert(z==13.f);
 }
 assert(!bridgeFootSeam(7.f,7.f,{}));assert(!bridgeFootSeam(7.f,7.f,3.f));
 assert(bridgeFootSeam(7.f,6.95f,7.05f)==7.f);
 FootSweep under{3,2,{}};under.test(6,1,.6f);under.test(-1,1,.6f);assert(!under.hit);
 SunVisibility sun;glm::vec3 dir(0,1,0);
 sun.update({},dir,.08f,[]{return true;});assert(!sun.gain);
 sun.update({},dir,.08f,[]{return false;});assert(sun.gain>0.f && sun.gain<1.f);
 sun.update({1,0,0},dir,.02f,[]{return true;});assert(sun.gain==0.f);
 WorldVisibility mask;
 glm::mat4 m(1.f);m[2][3]=1.f;m[3][3]=0.f;m[2][2]=.9f;
 mask.begin(&mask,m);
 auto block=[&](float left,float right){
  glm::vec4 a(left,-1,.9f,1),b(right,-1,.9f,1),c(left,1,.9f,1),d(right,1,.9f,1);
  mask.triangle(a,b,c);mask.triangle(d,b,c);
 };
 block(-1,-.12f);block(.12f,1);
 assert(mask.hiddenSphere({-1.65f,-1.35f,3.f},.03f));
 assert(!mask.hiddenSphere({-.25f,-.23f,.5f},.03f));
 assert(!mask.hiddenSphere({0,0,3.f},.03f));
 assert(!mask.hiddenSphere({-.9f,0,3.f},1.2f));
 assert(!mask.hiddenSphere({0,0,0},1.f));
 std::mt19937 rng(3199);
 std::uniform_real_distribution<float> d(-1.f,1.f);
 unsigned hidden=0;
 for(int i=0;i<50000;++i){
  glm::vec3 p(d(rng)*8,d(rng)*8,d(rng)*5+4);
  const float r=.12f*(1.f+d(rng));
  if(!mask.hiddenSphere(p,r))continue;
  ++hidden;
  for(int j=0;j<8;++j) {
   const auto q=p+glm::vec3(j&1?r:-r,j&2?r:-r,j&4?r:-r);
   assert(q.z>1.f && std::abs(q.x/q.z)<1.f && std::abs(q.y/q.z)<1.f && std::abs(q.x/q.z)>.12f);
   assert(p.x*q.x>0);
  }
 }
 assert(hidden>1500);
 mask.end();assert(!mask.hiddenSphere({-1.65f,-1.35f,3.f},.03f));
 mask.begin(&mask,m);assert(!mask.cells);
 assert(worldDetailLevel(100.f,.01f,1,15)==0);
 assert(worldDetailLevel(40000.f,.8f,1,5)==2);
 assert(worldDetailLevel(4900.f,.2f,1,15)==3);
 assert(worldDetailLevel(4900.f,7,1,15)==1);
 assert(worldDetailLevel(40000.f,.5f,1,1)==0);
 printf("PASS %u/50000 conservative rejects, doorway, near plane, LOD, sun, 12-60 Hz landings, mail, Lua isolation, Cross, gain\n",hidden);
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'check.cpp';p.write_text(code)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(root/'include'),'-I'+str(root/'extern/glm'),str(p),'-o',str(p.with_suffix(''))],check=True)
    subprocess.run([str(p.with_suffix(''))],check=True)
