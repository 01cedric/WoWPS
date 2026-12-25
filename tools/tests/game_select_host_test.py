"""Raw pad replay through production drawCase/render and ImGui, no network or Vulkan device."""
import os
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[2]
ui=(root/'src/ui/game_select_screen.cpp').read_text()
declaration=(root/'include/ui/game_select_screen.hpp').read_text()
declaration=declaration.replace('#include "rendering/imgui_texture.hpp"','')
assert 'Single Player  /  LAN  /  Realms' in ui
source=r'''
#include <imgui.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdint>
#define WOWEE_PS4 1
enum { ORBIS_PAD_BUTTON_LEFT=1, ORBIS_PAD_BUTTON_RIGHT=2, ORBIS_PAD_BUTTON_CROSS=4, ORBIS_PAD_BUTTON_CIRCLE=8 };
#include "core/version.hpp"
namespace wowee::platform::ps4 {
struct Pad { float lx; unsigned buttons,pressed; };
Pad pad{};
const Pad& padState(){return pad;}
}
namespace wowee::rendering {
struct ImGuiTexture { void* descriptorSet=nullptr; };
class VkContext {};
}
'''
source+=declaration.replace('#pragma once','').replace('private:', 'public:')+'\n'
source+=ui[ui.index('namespace wowee::ui {'):ui.index('namespace {\nvoid loadSkin')]
source+=r'''
GameSelectScreen::GameSelectScreen(rendering::VkContext& ctx,const std::string&) : ctx_(ctx) {
    wotlkReady_=true;
    for(size_t i=0;i<core::kGameVersionCount;++i)
        if(core::kGameVersions[i].implemented) { focus_=int(i); break; }
}
GameSelectScreen::~GameSelectScreen() = default;
'''
source+=ui[ui.index('bool GameSelectScreen::canStart'):ui.index('#ifdef WOWEE_PS4\nnamespace {\nclass MenuSound')]
source+=r'''
}
int main() {
    using namespace wowee;
    rendering::VkContext ctx;
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    ImFontConfig config{};config.SizePixels=26;
    io.Fonts->AddFontDefaultVector(&config);
    unsigned char* pixels=nullptr; int w=0,h=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    assert(pixels && w>0 && h>0);
    io.Fonts->SetTexID(ImTextureID(1));
    for (int height : {720,1080}) {
        io.DisplaySize = {float(height*16/9),float(height)};
        ui::GameSelectScreen menu(ctx,"");
        auto frame=[&](float stick, unsigned held, unsigned pressed) {
            platform::ps4::pad = {stick,held,pressed};
            ImGui::NewFrame();
            bool chosen=menu.render();
            ImGui::Render();
            const auto* data=ImGui::GetDrawData();
            assert(data && data->TotalVtxCount>100 && data->TotalIdxCount>100 && data->TotalVtxCount<65535);
            for(auto* list:data->CmdLists) for(auto& v:list->VtxBuffer) {
                assert(std::isfinite(v.pos.x) && std::isfinite(v.pos.y));
                assert(v.pos.x>=-2 && v.pos.x<=io.DisplaySize.x+2);
                assert(v.pos.y>=-2 && v.pos.y<=io.DisplaySize.y+2);
            }
            return chosen;
        };
        auto press=[&](unsigned button) {
            return frame(0,button,button);
        };
        constexpr unsigned confirm=ORBIS_PAD_BUTTON_CROSS;
        constexpr unsigned cancel=ORBIS_PAD_BUTTON_CIRCLE;
        for(int n=0;n<10;++n) {
            assert(!frame(.9f,confirm,confirm) && !menu.popupOpen_ && !menu.abort_.load());
            assert(menu.opening_==0 && menu.focus_==4);
        }
        // Replay a full set of uploaded images as well as the offline menu.
        if(height==1080)for(auto& tile:menu.covers_) {
            tile.tex.descriptorSet=reinterpret_cast<void*>(uintptr_t(2));
            tile.w=600;tile.h=301;
        }
        menu.logosReady_=true;
        float heightBefore=0.f;
        for(int n=0;n<50;++n) {
            assert(!frame(0,0,0) && !menu.popupOpen_);
            if(menu.opening_>=1) continue;
            float visible=0.f;
            unsigned images=0;
            for(auto* list:ImGui::GetDrawData()->CmdLists) for(auto& cmd:list->CmdBuffer) {
                const auto box=cmd.ClipRect;
                if(cmd.GetTexID()==ImTextureID(2))++images;
                if(box.z-box.x>io.DisplaySize.x*.95f &&
                   std::abs(.5f*(box.y+box.w)-height*.484f)<1.f)visible=box.w-box.y;
            }
            if(height==1080 && menu.opening_>=.54f)assert(images==7);
            if(menu.opening_>=.53f)continue;
            assert(visible>=heightBefore && visible<=height*.341f);
            heightBefore=visible;
        }
        assert(menu.opening_==1.f && heightBefore>height*.32f);
        std::printf("PASS %dp synchronized center-out reveal with no early input\n",height);
        assert(menu.focus_==4 && menu.canStart(4));
        for(int i=1;i<=7;++i) {
            assert(!press(ORBIS_PAD_BUTTON_RIGHT));
            int target=(4+i)%7;
            assert(menu.focus_==target && !menu.popupOpen_);
            assert(!frame(0,0,0));
            const bool unlocked=target==4;
            assert(press(confirm)==unlocked);
            assert(menu.popupOpen_!=unlocked);
            if(!unlocked) {
                assert(!frame(-.9f,0,0) && menu.focus_==target && menu.popupOpen_);
                assert(!press(cancel) && !menu.popupOpen_);
            }
        }
        assert(!frame(-.9f,0,0) && !menu.popupOpen_);
        assert(!press(confirm) && menu.popupOpen_);
        assert(!press(confirm) && !menu.popupOpen_);
        assert(!frame(.9f,0,0) && press(confirm));
        assert(!press(ORBIS_PAD_BUTTON_LEFT) && !menu.popupOpen_);
        assert(!frame(0,0,0) && !press(confirm) && menu.popupOpen_);
        assert(!press(cancel) && !menu.popupOpen_);
        assert(!press(ORBIS_PAD_BUTTON_RIGHT) && press(confirm));
        menu.wotlkReady_=false;
        for(bool found:{false,true}) {
            menu.dataFound_=found;
            assert(!frame(0,0,0) && !menu.popupOpen_ && !menu.canStart(4));
            assert(!press(confirm) && menu.popupOpen_);
            assert(!frame(0,ORBIS_PAD_BUTTON_CROSS,0) && menu.popupOpen_);
            assert(!press(cancel) && !menu.popupOpen_);
        }
        menu.logosReady_=false;menu.opening_=0.f;menu.waiting_=7.f;menu.wotlkReady_=true;
        assert(!press(confirm) && !menu.abort_.load() && !menu.popupOpen_ && !menu.logosReady_);
        menu.waiting_=29.999f;
        assert(!frame(0,0,0) && menu.abort_.load() && !menu.logosReady_ && menu.opening_==0);
        assert(!std::strcmp(ui::lockedText,"Not Supported"));
        std::printf("PASS %dp gamepad, all 7 editions, popup only on X, navigation, dismissal, missing or incomplete MPQs, bounds\n",height);
    }
    ImGui::DestroyContext();
}
'''
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    generated=tmp/'core'/'version.hpp'
    generated.parent.mkdir()
    subprocess.run(['cmake','-DSRC_DIR='+str(root),'-DIN_FILE='+str(root/'include/core/version.hpp.in'),
        '-DOUT_FILE='+str(generated),'-P',str(root/'cmake/GitVersion.cmake')], check=True)
    assert 'kMenuVersion = "WoWPS 3.0"' in generated.read_text()
    assert 'core::kMenuVersion' in ui and 'core::kMenuVersion' in (root/'src/ui/auth_screen.cpp').read_text()
    print('PASS WoWPS 3.0 generated version for edition and login screens')
    (tmp/'replay.cpp').write_text(source)
    imgui=root/'extern/imgui'
    subprocess.run([os.getenv('CXX','c++'),'-std=c++20','-O0','-I'+str(tmp),'-pthread','-I'+str(root/'include'),
        '-I'+str(imgui),str(tmp/'replay.cpp'),str(root/'src/core/game_versions.cpp'),
        *[str(imgui/(name+'.cpp')) for name in ['imgui','imgui_widgets','imgui_tables','imgui_draw']],
        '-o',str(tmp/'replay')],check=True)
    subprocess.run([str(tmp/'replay')],check=True)
