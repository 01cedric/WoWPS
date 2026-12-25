#include "game/local_spawn_floor.hpp"
#include "game/seed_spellbook.hpp"
#include "rendering/shadow_fit.hpp"
#include "ui/region_sizing.hpp"
#include "ui/framexml_pad_navigation.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace wowee;
int main() {
    using namespace game;
    assert(buriedOutdoorSpawn(-3,1,{},false,false));
    assert(buriedOutdoorSpawn(-40,5,-17,false,false));
    assert(!buriedOutdoorSpawn(-3,1,-3,false,false));
    assert(!buriedOutdoorSpawn(-3,1,{},false,true));
    assert(!buriedOutdoorSpawn(-3,1,{},true,false));
    assert(!buriedOutdoorSpawn(1,{}, {},false,false));
    assert(!buriedOutdoorSpawn(5,1,{},false,false));
    assert(!buriedOutdoorSpawn(0,1,{},false,false));
    assert(isLevelCapPreset(0,1,1,80,"AldricWar80"));
    assert(isLevelCapPreset(8,2,9,80,"GorvakLoc80"));
    assert(!isLevelCapPreset(8,2,9,8,"GorvakLoc80"));
    assert(!isLevelCapPreset(8,2,1,80,"GorvakLoc80"));
    assert(!isLevelCapPreset(8,2,9,80,"Another"));
    std::vector<uint32_t> learned{11,29}, baseline{11,12,17,40,41,77,88};
    for(int i=0;i<2;++i)
        restorePresetBook(learned,baseline,4,[](auto id){return id/10;},[](auto id){return id!=40;});
    assert((learned==std::vector<uint32_t>{11,29,41,77}));
    using namespace rendering;
    glm::vec3 eye(1613,-4393,12);
    unsigned checked=0;
    for (float fov : {45.f,60.f,70.f,80.f,90.f,110.f})
    for (float aspect : {1.f,1.33f,16.f/9.f,2.35f})
    for (float range : {40.f,160.f,300.f,500.f}) {
        float angle=glm::radians(fov);
        auto fit=fitRadialShadow(eye,{0,1,0},angle,aspect,.1f,range);
        float spread=std::tan(.5f*angle);
        for(int y=-8;y<=8;++y)for(int x=-8;x<=8;++x)for(int d=0;d<=12;++d) {
            auto dir=glm::normalize(glm::vec3(x*spread*aspect/8,1,y*spread/8));
            assert(glm::length(eye+dir*(range*d/12.f)-fit.center)<=fit.radius+.002f);
            ++checked;
        }
        if (aspect==16.f/9.f && fov==70 && range==300)
            std::printf("300 yd at 70 deg: old radius %.2f, radial %.2f\n",
                fitShadowFrustum(eye,{0,1,0},angle,aspect,.1f,range).radius,fit.radius);
    }
    using namespace ui;
    assert(padInitialPriority("SpellBookFrame","SpellButton1") < padInitialPriority("SpellBookFrame","SpellBookCloseButton"));
    assert(padInitialPriority("PlayerTalentFrame","PlayerTalentFrameTalent1") < padInitialPriority("PlayerTalentFrame","PlayerTalentFrameCloseButton"));
    assert(padInitialPriority("ContainerFrame1","ContainerFrame1ItemButton1") < padInitialPriority("ContainerFrame1","ContainerFrame1MoneyFrameCopperButton"));
    WidgetTree overlay;
    const auto modal=overlay.create(WidgetKind::Frame,overlay.uiParentId(),"Modal");
    const auto button=overlay.create(WidgetKind::Frame,modal,"Cancel");
    overlay.setWidth(modal,90);overlay.setHeight(modal,90);
    overlay.addPoint(modal,{"CENTER",overlay.uiParentId(),"CENTER",0,0});
    overlay.setWidth(button,40);overlay.setHeight(button,40);
    overlay.addPoint(button,{"CENTER",modal,"CENTER",0,0});
    overlay.get(button)->mouseEnabled=true;
    overlay.get(button)->hasBackdrop=true;
    overlay.layout(800,600);
    auto drawn=[&](){for(auto* w:overlay.drawOrder())if(w->id==button)return true;return false;};
    assert(drawn() && overlay.hitTest(400/overlay.uiScale(),300/overlay.uiScale())==button);
    overlay.get(modal)->alpha=0;
    overlay.layout(800,600);
    assert(!drawn() && overlay.hitTest(400/overlay.uiScale(),300/overlay.uiScale())!=button);
    overlay.get(modal)->alpha=1;
    overlay.layout(800,600);
    assert(drawn() && overlay.hitTest(400/overlay.uiScale(),300/overlay.uiScale())==button);
    WidgetTree t;
    uint32_t example=0;
    for(int i=0;i<500;++i) {
        auto frame=t.create(WidgetKind::Frame,t.uiParentId(),"");
        t.get(frame)->shown=i<13;
        if(i==15) example=frame;
        for(int j=0;j<53;++j) {
            auto child=t.create(j%2? WidgetKind::Texture:WidgetKind::FontString,frame,"");
            auto* w=t.get(child);w->shown=true;w->width=32.f;w->height=32.f;
        }
    }
    auto walk=[&](bool full){
        unsigned n=0;
        sizeActiveRegions(t,full,[&](Widget& w){
            if(w.kind!=WidgetKind::Frame && w.width==32.f && w.height==32.f)++n;
        });
        return n;
    };
    assert(walk(true)==26500 && walk(false)==689);
    t.get(example)->shown=true;assert(walk(false)==742);
    t.get(example)->shown=false;assert(walk(false)==689);
    for(bool full:{true,false}) {
        auto start=std::chrono::steady_clock::now();unsigned count=0;
        for(int i=0;i<200;++i) count+=walk(full);
        double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        std::printf("Host region traversal: %u visits per pass, %.2f us per pass\n", count/200,us/200);
    }
    std::printf("PASS saved floor, preset isolation, rank preservation, %u shadow receivers, focus and panel visibility\n",checked);
}
