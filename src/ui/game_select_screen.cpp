#include "ui/game_select_screen.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <chrono>
#include "core/version.hpp"
#ifdef WOWEE_PS4
#include "platform/ps4/input_ps4.hpp"
#include "platform/ps4/session_control.hpp"
#include "platform/ps4/audio_backend_ps4.hpp"
#include <SDL2/SDL.h>
#include <orbis/AudioOut.h>
#include <orbis/UserService.h>
#include <imgui_impl_vulkan.h>
#endif
#include <imgui.h>

#include "core/config_paths.hpp"
#include "core/logger.hpp"
#include "network/http_get.hpp"
#include "rendering/vk_context.hpp"
#include "stb_image.h"

#include "pipeline/mpq_asset_source.hpp"
#include "pipeline/blp_loader.hpp"
#include <cstring>
#include <cstdlib>

namespace wowee::ui {
namespace {
using Point=ImVec2;
using Color=ImU32;
constexpr Color gold=IM_COL32(244,199,119,255),cream=IM_COL32(255,241,205,255);
constexpr Color ice=IM_COL32(184,203,225,255);
constexpr float impactTime=.77f;
constexpr const char* lockedText="Not Supported";
constexpr const char* labels[]={"Vanilla","Classic","TBC","TBC Anniversary","WotLK","Forever","Retail"};
static_assert(std::size(labels)==core::kGameVersionCount);
Color tone(Color color,float alpha) {
    return (color&0xffffffu)|(Color(255.f*std::clamp(alpha,0.f,1.f))<<24);
}
void label(ImDrawList* d,float x,float y,float px,float maxWidth,Color c,const char* str,float align=.5f) {
    ImFont* f=ImGui::GetFont();
    px=std::max(12.f,std::round(px));
    auto sz=f->CalcTextSizeA(px,1e6f,0,str);
    if(sz.x>maxWidth) {
        px=std::floor(px*maxWidth/sz.x);
        sz=f->CalcTextSizeA(px,1e6f,0,str);
    }
    Point at{std::round(x-sz.x*align),std::round(y-sz.y*.5f)};
    d->AddText(f,px,{at.x,at.y+1.f},IM_COL32(0,4,12,191),str);
    d->AddText(f,px,at,c,str);
}
void gem(ImDrawList* d,float x,float y,float r,Color color) {
    d->AddQuadFilled({x,y-r},{x+r*.73f,y},{x,y+r},{x-r*.73f,y},color);
}
void ornament(ImDrawList* d,float x,float y,float length,float size) {
    for(float s:{-1.f,1.f}) {
        auto p=[&](float a,float b){return Point{x+s*size*a,y+size*b};};
        d->AddLine(p(9,0),{x+s*length,y},tone(gold,.54f),std::max(1.f,size));
        d->AddBezierCubic(p(6,0),p(21,-18),p(30,8),p(56,-5),gold,1.45f*size);
        d->AddBezierCubic(p(6,0),p(22,18),p(31,-7),p(53,5),tone(gold,.8f),1.3f*size);
        gem(d,x+s*length,y,2.9f*size,gold);
    }
    gem(d,x,y,8*size,gold);
    gem(d,x,y,4*size,IM_COL32(34,88,136,255));
}
struct Tile {float center,width,height,base;};
Tile place(int step,float offset,float w,float h,float zoom) {
    const float delta=std::clamp(float(step)+offset,-3.46f,3.46f);
    float dist=std::abs(delta);
    int a=std::min(3,int(dist));
    auto blend=[&](float x,float y,float z,float v,float u) {
        const float values[]={x,y,z,v,u};
        return values[a]+(values[a+1]-values[a])*(dist-a);
    };
    float height=h*blend(.302f*zoom,.255f,.22f,.191f,.163f);
    return {w*(.5f+(delta<0?-1:1)*blend(0,.184f,.325f,.437f,.47f)),
            w*blend(.203f*zoom,.145f,.117f,.09f,.05f),height,h*.484f+.5f*height};
}
void texture(ImDrawList* d,const rendering::ImGuiTexture& image,Point tl,Point br,Color tint=IM_COL32_WHITE) {
    if(image.descriptorSet)d->AddImage(reinterpret_cast<ImTextureID>(image.descriptorSet),tl,br,{0,0},{1,1},tint);
}
void background(ImDrawList* d,const rendering::ImGuiTexture& image,Point tl,Point br) {
    const auto ink=IM_COL32(1,11,31,255);
    d->AddRectFilled(tl,br,ink);
    texture(d,image,tl,br);
    Color top=IM_COL32(0,9,27,128),bottom=IM_COL32(0,6,20,241),middle=IM_COL32(0,13,38,30);
    const float mid=tl.y+.35f*(br.y-tl.y);
    d->AddRectFilledMultiColor(tl,{br.x,mid},top,top,middle,middle);
    d->AddRectFilledMultiColor({tl.x,mid},br,middle,middle,bottom,bottom);
}
void buttonGlyph(ImDrawList* d,float x,float y,float r,Color c) {
    d->AddCircle({x,y},r,c,36,std::max(1.f,r*.105f));
    for(float s:{-1.f,1.f})d->AddLine({x-r*.4f,y-s*r*.4f},{x+r*.4f,y+s*r*.4f},c,r*.15f);
}
} // namespace

namespace {
void loadSkin(rendering::VkContext& ctx,rendering::ImGuiTexture& emblem,rendering::ImGuiTexture& backdrop) {
    std::ifstream f(core::resolveRelativeAssetPath("assets/WoWPS.png"),std::ios::binary|std::ios::ate);
    if(!f || f.tellg()<=0 || f.tellg()>4*1024*1024)return;
    std::vector<uint8_t> bytes(static_cast<size_t>(f.tellg()));
    f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))return;
    int w=0,h=0,n=0;
    std::unique_ptr<unsigned char,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(),int(bytes.size()),&w,&h,&n,4),stbi_image_free);
    if(!pixels || w!=512 || h!=512)return;
    pipeline::BLPImage logo;
    logo.width=w;logo.height=h;logo.data.assign(pixels.get(),pixels.get()+w*h*4);
    // Feather just the navy square outside the ring and wordmark.
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        float frame=std::max(std::abs(x-256.f)-176.f,std::abs(y-406.f)-55.f);
        float ring=std::hypot(x-254.f,y-239.f)-216.f;
        logo.data[4*(y*w+x)+3]=uint8_t(255.f*std::clamp(1.f-std::min(frame,ring)/12.f,0.f,1.f));
    }
    // Sample only the blue stone inside the original emblem. Mirrored
    // sampling at two different angles avoids seams between repeated tiles.
    pipeline::BLPImage sky;
    constexpr int W=960,H=540;
    sky.width=W;sky.height=H;sky.data.resize(W*H*4);
    auto wave=[](int i,int span) {
        int m=std::abs(i)%(2*span);
        return m>span?2*span-m:m;
    };
    for(int y=0;y<H;++y)for(int x=0;x<W;++x) {
        int u=x-W/2,v=y-H/3;
        int a=4*((177+wave(y+x/3,90))*w+88+wave(x-y/3,22));
        int b=4*((86+wave(y/2+x/5,19))*w+212+wave(x/2-y/4,84));
        int c=4*((176+wave(x/3+y/5,90))*w+88+wave(y/3-x/7,21));
        float light=std::clamp(1.09f-u*u*.0000033f-v*v*.0000065f,.20f,1.f);
        auto* out=sky.data.data()+4*(y*W+x);
        for(int k=0;k<3;++k)out[k]=uint8_t((.37f*logo.data[a+k]+.30f*logo.data[b+k]+.33f*logo.data[c+k])*light);
        out[3]=255;
    }
    emblem=rendering::makeImGuiTexture(ctx,logo);
    backdrop=rendering::makeImGuiTexture(ctx,sky);
}

struct MenuData {bool found=false,ready=false;std::vector<uint8_t> font;};
MenuData inspectWotlk(const std::string& root) {
    MenuData result;
    for(const auto& dir:{root+"/gamefiles/wotlk/Data",root+"/Data",root}) {
        if(core::probeClientStorage(dir)==core::ClientStorage::MPQ)result.found=true;
        auto source=pipeline::MpqAssetSource::open(dir);
        if(!source)continue;
        result.found=true;
        if(source->expansion()!="wotlk")break;
        result.ready=source->hasFile("dbfilesclient/spell.dbc") &&
            source->hasFile("dbfilesclient/map.dbc") && source->hasFile("dbfilesclient/chrraces.dbc") &&
            source->hasFile("dbfilesclient/chrclasses.dbc");
        if(source->hasFile("fonts/frizqt__.ttf"))
            result.font=source->readFileBounded("fonts/frizqt__.ttf",4u<<20);
        break;
    }
    return result;
}
} // namespace

GameSelectScreen::GameSelectScreen(rendering::VkContext& ctx, const std::string& configPath) : ctx_(ctx) {
    try {
        const char* root=std::getenv("WOW_DATA_PATH");
        auto data=inspectWotlk(root?root:"/data/wow_ps");
        dataFound_=data.found;
        wotlkReady_=data.ready;
        LOG_INFO("[MENU] WotLK data found=",dataFound_," ready=",wotlkReady_);
        if(data.font.size()>12 && data.font[0]==0 && data.font[1]==1) {
            auto& io=ImGui::GetIO();
            if(auto* owned=ImGui::MemAlloc(data.font.size())) {
                std::memcpy(owned,data.font.data(),data.font.size());
                if(auto* face=io.Fonts->AddFontFromMemoryTTF(owned,int(data.font.size()),26.f))
                    io.FontDefault=face;
            }
        }
    } catch(const std::exception& e) { LOG_WARNING("[MENU] WotLK data check failed: ",e.what()); }
    const std::string resolvedConfig = core::resolveRelativeAssetPath(configPath);
    std::ifstream in(resolvedConfig);  // config only; covers themselves never touch disk
    if (!in) LOG_WARNING("Game select: cover config not readable: ", resolvedConfig);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq), val = line.substr(eq + 1);
        while (!val.empty() && (val.back() == '\r' || val.back() == ' ')) val.pop_back();
        while (!val.empty() && val.front() == ' ') val.erase(val.begin());
        for (size_t i = 0; i < core::kGameVersionCount; ++i)
            if (key == core::kGameVersions[i].id) covers_[i].url = val;
    }
    for (size_t i = 0; i < core::kGameVersionCount; ++i)
        if (core::kGameVersions[i].implemented) { focus_ = static_cast<int>(i); break; }
    try {
        worker_ = std::thread([this] {
            try { workerMain(); }
            catch (...) { LOG_WARNING("Cover loading stopped, continuing offline"); }
            workerDone_.store(true,std::memory_order_release);
        });
    } catch (...) {
        workerDone_.store(true,std::memory_order_release);
        LOG_WARNING("No cover worker, continuing offline");
    }
    try { loadSkin(ctx_,emblem_,backdrop_); }
    catch(...){ LOG_WARNING("[MENU] App emblem unavailable"); }
}

GameSelectScreen::~GameSelectScreen() { releaseAll(); }

void GameSelectScreen::workerMain() {
    std::vector<size_t> order;
    for (size_t i = 0; i < core::kGameVersionCount; ++i)
        if (core::kGameVersions[i].implemented) order.push_back(i);
    for (size_t i = 0; i < core::kGameVersionCount; ++i)
        if (!core::kGameVersions[i].implemented) order.push_back(i);
    network::HttpSession session(abort_);
    std::string cachedUrl;
    std::vector<uint8_t> body;
    for (size_t i : order) {
        if (abort_.load()) break;
        const auto& url=covers_[i].url;
        if (url.empty()) continue;
        const auto* id=core::kGameVersions[i].id;
        if (url!=cachedUrl) {
            cachedUrl.clear();
            bool ok=session.get(url,body,2u<<20);
            const auto thumb=url.find("/600px-");
            if (!ok && !abort_.load() && thumb!=std::string::npos) {
                auto smaller=url;
                smaller.replace(thumb+1,3,"300");
                ok=session.get(smaller,body,2u<<20);
            }
            if(!ok) {
                if(!abort_.load())LOG_WARNING("[LOGO] ",id," logo unavailable");
                continue;
            }
            cachedUrl=url;
        }
        if (abort_.load())break;
        int w=0,h=0,n=0;
        if (body.size()<8 || !stbi_info_from_memory(body.data(),int(body.size()),&w,&h,&n)
            || w<1 || h<1 || w>2048 || h>2048 || int64_t(w)*h>1024*1024) {
            LOG_WARNING("[LOGO] ",id," invalid image or unsafe dimensions");
            continue;
        }
        std::unique_ptr<unsigned char,decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(body.data(),int(body.size()),&w,&h,&n,4),stbi_image_free);
        if (!pixels || abort_.load())continue;
        std::vector<uint8_t> rgba(pixels.get(),pixels.get()+size_t(w)*h*4);
        if(!canStart(i)) {
            for(size_t at=0;at<rgba.size();at+=4){
                const auto luma=uint8_t((54u*rgba[at]+183u*rgba[at+1]+19u*rgba[at+2]+128u)>>8);
                rgba[at]=rgba[at+1]=rgba[at+2]=luma;
            }
        }
        LOG_INFO("[LOGO] ",id," decoded ",w,"x",h);
        std::lock_guard<std::mutex> lk(mutex_);
        auto& dst=covers_[i];
        dst.rgba=std::move(rgba);dst.w=w;dst.h=h;dst.ready=true;
    }
}

void GameSelectScreen::pollUploads() {
    if (logosReady_) return;
    // Take the completion snapshot before scanning the queue. The last
    // decoded image can be published while a frame is still uploading.
    const bool done=workerDone_.load(std::memory_order_acquire);
    for (auto& c : covers_) {
        std::vector<uint8_t> rgba; int w = 0, h = 0;
        {
            std::lock_guard<std::mutex> lk(mutex_);
            if (!c.ready) continue;
            rgba.swap(c.rgba); w = c.w; h = c.h; c.ready = false;
        }
        pipeline::BLPImage img;
        img.width = w; img.height = h; img.data = std::move(rgba);
        try {
            c.tex=rendering::makeImGuiTexture(ctx_,img);
        } catch (const std::bad_alloc&) {
            LOG_WARNING("[LOGO] Texture allocation failed, keeping edition title");
        }
        return; // At most one new texture per frame.
    }
    logosReady_=done;
}

void GameSelectScreen::releaseAll() {
    if (released_) return;
    released_ = true;
    network::cancelHttpGet(abort_);
    if (worker_.joinable()) worker_.join();   // no fetch thread touches covers_ after this
    emblem_.destroy(ctx_.getDevice(),ctx_.getAllocator());
    backdrop_.destroy(ctx_.getDevice(),ctx_.getAllocator());
    for (auto& c : covers_) {
        std::vector<uint8_t>().swap(c.rgba);
        c.tex.destroy(ctx_.getDevice(), ctx_.getAllocator());
    }
}

bool GameSelectScreen::canStart(size_t i) const {
    return i<core::kGameVersionCount && core::kGameVersions[i].implemented && wotlkReady_;
}
void GameSelectScreen::drawCase(size_t i,int step,float offset,bool focused) {
    auto* d=ImGui::GetWindowDrawList();
    const auto screen=ImGui::GetIO().DisplaySize;
    const float s=screen.y/1080.f;
    const auto t=place(step,offset,screen.x,screen.y,zoom_);
    const float x=t.center,w=t.width,h=t.height,y=t.base-h;
    const Point tl{x-w*.5f,y},br{x+w*.5f,t.base};
    const bool ready=canStart(i);
    const auto edge=focused?gold:IM_COL32(113,147,178,116);
    d->AddRectFilled({tl.x-3*s,tl.y+6*s},{br.x+3*s,br.y+9*s},IM_COL32(0,6,19,132),8*s);
    if(focused)for(int j=1;j<=5;++j)d->AddRect(tl,br,tone(gold,.032f),6*s,0,5.f*j*s);
    d->AddRectFilled(tl,br,ready?IM_COL32(9,46,88,255):IM_COL32(14,27,47,255),6*s);
    texture(d,backdrop_,{tl.x+3*s,tl.y+3*s},{br.x-3*s,br.y-3*s},IM_COL32(255,255,255,ready?193:62));
    const auto ink=IM_COL32(1,9,22,234);
    d->AddRectFilledMultiColor({tl.x,y+h*.46f},br,tone(ink,0),tone(ink,0),ink,ink);
    d->AddRect(tl,br,edge,6*s,0,std::max(1.f,(focused?2.6f:1.4f)*s));
    if(focused) {
        d->AddRect({tl.x+6*s,tl.y+6*s},{br.x-6*s,br.y-6*s},tone(gold,.42f),3*s,0,s);
        gem(d,x,tl.y,7*s,gold);
        gem(d,x,br.y,7*s,gold);
    }
    const auto& logo=covers_[i];
    const float approach=std::clamp((opening_-.36f)/(impactTime-.36f),0.f,1.f);
    const float settle=std::clamp((opening_-impactTime)/(1.f-impactTime),0.f,1.f);
    const float bounce=std::sin(3.14159265f*settle)*(1.f-settle);
    const float rise=1.f-approach*approach;
    const float cy=y+h*(.426f-.175f*rise+.033f*bounce);
    if(logo.tex.descriptorSet && logo.w>0 && logo.h>0){
        const float k=std::min(w*.90f/float(logo.w),h*.64f/float(logo.h))*
            (1.f+.39f*rise-.105f*bounce);
        const float dx=logo.w*k*.5f,dy=logo.h*k*.5f;
        const float alpha=std::min(1.f,approach*2.35f);
        const int opacity=int(alpha*(ready?255:focused?183:139));
        d->PushClipRect(tl,br,true);
        texture(d,logo.tex,{x-dx,cy-dy},{x+dx,cy+dy},IM_COL32(255,255,255,opacity));
        d->PopClipRect();
        if(opening_>=impactTime && opening_<1.f)
            d->AddRect(tl,br,tone(ready?cream:ice,.54f*(1.f-settle)),6*s,0,3.f*s);
        label(d,x,y+h*.863f,screen.y*(focused?.022f:.0178f),w*.86f,ready?cream:ice,labels[i]);
    }else{
        // An offline tile is just a label. No substitute game artwork.
        label(d,x,y+h*.49f,screen.y*(focused?.032f:.022f),w*.84f,ready?cream:ice,labels[i]);
    }
}

bool GameSelectScreen::render() {
    if(released_)return false;
#ifndef WOWEE_PS4
    pollUploads();
#endif
    ImGuiIO& io=ImGui::GetIO();
    const float w=io.DisplaySize.x,h=io.DisplaySize.y;
    if(w<1 || h<1)return false;
    constexpr int n=int(core::kGameVersionCount);
    static_assert(n==7);
    const float scale=h/1080.f,cx=w*.5f;
#ifdef WOWEE_PS4
    const auto& pad=platform::ps4::padState();
    int dir=pad_.step(pad.lx,(pad.buttons&ORBIS_PAD_BUTTON_LEFT)!=0,(pad.buttons&ORBIS_PAD_BUTTON_RIGHT)!=0,io.DeltaTime);
    bool chosen=(pad.pressed&ORBIS_PAD_BUTTON_CROSS)!=0;
    const bool back=(pad.pressed&ORBIS_PAD_BUTTON_CIRCLE)!=0;
#else
    int dir=pad_.step(0.f,
        ImGui::IsKeyDown(ImGuiKey_LeftArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadLeft)||ImGui::IsKeyDown(ImGuiKey_GamepadLStickLeft),
        ImGui::IsKeyDown(ImGuiKey_RightArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadRight)||ImGui::IsKeyDown(ImGuiKey_GamepadLStickRight),
        io.DeltaTime);
    bool chosen=ImGui::IsKeyPressed(ImGuiKey_Enter,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown,false);
    const bool back=ImGui::IsKeyPressed(ImGuiKey_Escape,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false);
    if(!popupOpen_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        for(int k=-3;k<=3;++k) {
            auto tile=place(k,offset_,w,h,zoom_);
            if(std::abs(io.MousePos.x-tile.center)<tile.width*.5f && io.MousePos.y>tile.base-tile.height && io.MousePos.y<tile.base){
                dir=k;chosen=ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);break;
            }
        }
    }
#endif
    const float dt=std::clamp(io.DeltaTime,0.f,.1f);
    if(!logosReady_) {
        waiting_+=dt;
        // Cancel a stalled batch, but still drain its completed uploads.
        if(waiting_>=30.f)abort_.store(true);
    }
    if(opening_<1.f) {
        if(logosReady_)opening_=std::min(1.f,opening_+dt/.69f);
        dir=0;
        chosen=false;
    }
    if(popupOpen_) {
        if(chosen||back)popupOpen_=false;
        dir=0;chosen=false;
    }
    if(dir){
        focus_=GameSelectInput::advance(focus_,dir);
        offset_=std::abs(dir)==1?std::clamp(offset_+float(dir),-1.f,1.f):0;
    }
    offset_*=std::exp(-18.f*std::clamp(io.DeltaTime,0.f,.1f));
    if(std::abs(offset_)<.002f)offset_=0;
    const bool ready=canStart(size_t(focus_));
    if(chosen&&!ready)popupOpen_=true;
    const auto& current=core::kGameVersions[focus_];
    const auto* status=!current.implemented?lockedText:
        ready?"3.3.5a   /   Build 12340   /   Single Player  /  LAN  /  Realms":
        dataFound_?"Incomplete Game Files":"Missing Game Files";

    ImGui::SetNextWindowPos({0,0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##gameselect",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground);
    auto* d=ImGui::GetWindowDrawList();
    background(d,backdrop_,{0,0},{w,h});
    label(d,.047f*w,.076f*h,.021f*h,.22f*w,ice,"Select Edition",0);
    label(d,.953f*w,.076f*h,.021f*h,.23f*w,ice,core::kMenuVersion,1);
    const float half=.151f*h;
    texture(d,emblem_,{cx-half,.011f*h},{cx+half,.011f*h+2*half});
    if(!emblem_.descriptorSet)label(d,cx,.154f*h,.056f*h,.5f*w,cream,"WoWPS");
    for(float side:{-1.f,1.f}){
        const float y=h*.155f,inner=cx+side*h*.149f;
        d->AddLine({inner,y},{cx+side*w*.285f,y},tone(gold,.48f),scale);
        gem(d,inner,y,5.f*scale,gold);
    }
    const float center=h*.484f;
    const float slide=std::min(1.f,opening_/.53f);
    const float eased=slide*slide*(3.f-2.f*slide);
    const float aperture=h*.17f*eased;
    auto beam=[&](float y,float span,float alpha) {
        const float r=std::max(2.f,scale*8.f);
        const auto fade=tone(gold,0),light=tone(gold,.24f*alpha);
        d->AddRectFilledMultiColor({cx-span,y-r},{cx+span,y},fade,fade,light,light);
        d->AddRectFilledMultiColor({cx-span,y},{cx+span,y+r},light,light,fade,fade);
        d->AddLine({cx-span,y},{cx+span,y},tone(cream,.93f*alpha),std::max(1.f,scale*1.6f));
    };
    if(opening_==0.f) {
        const float pulse=.5f-.5f*std::cos(waiting_*5.f);
        beam(center,w*(.033f+.043f*pulse),.48f+.38f*pulse);
        ImGui::End();
        return false;
    }
    if(slide<1.f) d->PushClipRect({0,center-aperture},{w,center+aperture},true);
    for(int k=3;k>=1;--k)for(int sign:{-1,1}){
        int j=k*sign;
        drawCase(size_t((focus_+n+j)%n),j,offset_,false);
    }
    drawCase(size_t(focus_),0,offset_,true);
    if(slide<1.f) {
        d->PopClipRect();
        const float span=w*(.08f+.403f*std::min(1.f,opening_*5.f));
        beam(center-aperture,span,1.f-eased);
        beam(center+aperture,span,1.f-eased);
    }
    if(opening_<=impactTime) { ImGui::End();return false; }
    if(opening_<1.f) {
        const float show=(opening_-impactTime)/(1.f-impactTime);
        d->PushClipRect({0,.66f*h},{w,h*(.66f+.34f*show)},true);
    }
    for(int k=0;k<n;++k)gem(d,cx+(k-3)*w*.012f,h*.679f,(k==focus_?5.8f:3.8f)*scale,k==focus_?gold:tone(ice,.54f));
    label(d,cx,h*.748f,h*.046f,w*.83f,cream,current.title);
    label(d,cx,h*.807f,h*.0235f,w*.77f,ice,status);
    d->AddLine({w*.047f,h*.863f},{w*.953f,h*.863f},tone(gold,.32f),scale);
    const float bar=.925f*h;
    label(d,.047f*w,bar,h*.021f,w*.34f,ice,"Left Stick  /  D-Pad",0);
    char count[]="01 / 07";count[1]=char('1'+focus_);
    label(d,.953f*w,bar,h*.021f,.154f*w,ice,count,1);
    buttonGlyph(d,cx-46*scale,bar,15*scale,ready?gold:ice);
    label(d,cx+20*scale,bar,h*.0255f,w*.19f,ready?gold:ice,ready?"Start":"Details");
    if(opening_<1.f)d->PopClipRect();
    if(popupOpen_){
        d->AddRectFilled({0,0},{w,h},IM_COL32(0,5,17,175));
        const float bw=w*(current.implemented?.57f:.405f),bh=h*(current.implemented?.366f:.31f);
        Point a{cx-bw*.5f,(h-bh)*.5f},b{cx+bw*.5f,(h+bh)*.5f};
        background(d,backdrop_,a,b);
        d->AddRect(a,b,gold,3*scale,0,2.f*scale);
        d->AddRect({a.x+7*scale,a.y+7*scale},{b.x-7*scale,b.y-7*scale},tone(gold,.51f),1,0,scale);
        ornament(d,cx,a.y,.23f*bw,scale);
        ornament(d,cx,b.y,.23f*bw,scale);
        label(d,cx,a.y+bh*.20f,h*.026f,bw*.85f,ice,current.title);
        label(d,cx,a.y+bh*.436f,h*.041f,bw*.88f,cream,status);
        if(current.implemented) {
            label(d,cx,a.y+bh*.59f,h*.021f,bw*.86f,ice,"WotLK 3.3.5a requires readable MPQs and a locale folder.");
            label(d,cx,a.y+bh*.683f,h*.0205f,bw*.86f,ice,"/data/wow_ps/gamefiles/wotlk/Data");
        }
        const float line=a.y+bh*(current.implemented?.84f:.751f);
        buttonGlyph(d,cx-42*scale,line,14.f*scale,gold);
        label(d,cx+16*scale,line,h*.024f,bw*.42f,gold,"Close");
    }
    ImGui::End();
    if(chosen && ready){
        core::setChosenGameVersion(current.id);
        return true;
    }
    return false;
}

#ifdef WOWEE_PS4
namespace {
class MenuSound {
public:
    enum Cue { Impact, Move, Press, Count };
    MenuSound() {
        try { thread_=std::thread([this]{
            try { run(); } catch(...) { LOG_WARNING("[MENU] Interface audio unavailable"); }
        }); } catch(...) { LOG_WARNING("[MENU] Unable to start interface audio"); }
    }
    ~MenuSound() {
        stopping_.store(true);
        if(thread_.joinable()) thread_.join();
    }
    void play(Cue cue) { pending_.fetch_or(1u<<cue); }
private:
    static constexpr int grain=256, frames=12288;
    std::atomic<unsigned> pending_{0};
    std::atomic<bool> stopping_{false};
    std::thread thread_;
    void run() {
        // Fixed bank of three mono, 48 kHz PCM16 cues. No game assets or mixer needed.
        std::ifstream file(core::resolveRelativeAssetPath("assets/menu.wav"),std::ios::binary);
        unsigned char header[44]{};
        if(!file.read(reinterpret_cast<char*>(header),44) ||
           std::memcmp(header,"RIFF",4) || std::memcmp(header+8,"WAVEfmt ",8) ||
           std::memcmp(header+36,"data",4))return;
        auto field=[&](int at) {uint32_t v;std::memcpy(&v,header+at,4);return v;};
        if(field(16)!=16 || field(20)!=0x10001 || field(24)!=48000 || field(32)!=0x100002 ||
           field(40)!=Count*frames*sizeof(int16_t))return;
        std::vector<int16_t> bank(Count*frames);
        if(!file.read(reinterpret_cast<char*>(bank.data()),bank.size()*sizeof(int16_t)))return;
        file.close();
        const int rc=platform::ps4::ensureAudioOutInitialized();
        if(rc<0) { LOG_WARNING("[MENU] AudioOut initialization failed, code=",rc);return; }
        int port=sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM,ORBIS_AUDIO_OUT_PORT_TYPE_MAIN,
                                 0,grain,48000,ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
        if(port<0) { LOG_WARNING("[MENU] No audio output, code=",port);return; }
        struct Port {
            int handle;
            ~Port() {
                sceAudioOutOutput(handle,nullptr);
                const int status=sceAudioOutClose(handle);
                if(status<0)LOG_WARNING("[MENU] Audio port close failed, code=",status);
                else LOG_INFO("[MENU] Audio port released");
            }
        } output{port};
        constexpr int lengths[]={frames,frames,7168};
        int cursor[]={frames,frames,frames};
        alignas(16) int16_t stereo[grain*2]{};
        for(;;) {
            const bool stop=stopping_.load();
            const unsigned queued=pending_.exchange(0);
            bool active=false;
            for(int i=0;i<Count;++i) {
                if(queued&(1u<<i))cursor[i]=0;
                active|=cursor[i]<lengths[i];
            }
            if(!active) {
                if(stop)break;
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
                continue;
            }
            for(int j=0;j<grain;++j) {
                int sample=0;
                for(int i=0;i<Count;++i)if(cursor[i]<lengths[i])sample+=bank[i*frames+cursor[i]++];
                stereo[2*j]=stereo[2*j+1]=int16_t(std::clamp(sample,-32768,32767));
            }
            if(sceAudioOutOutput(port,stereo)<0)break;
        }
    }
};
} // namespace
bool GameSelectScreen::choose(rendering::VkContext& ctx) {
    using namespace platform::ps4;
    using Clock = std::chrono::steady_clock;
    if(!padConnected())LOG_WARNING("Waiting for a controller at edition selection");
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    const auto extent = ctx.getSwapchainExtent();
    io.DisplaySize = ImVec2(float(extent.width), float(extent.height));
    ImFontConfig font{};
    font.SizePixels = 26.f;
    io.Fonts->AddFontDefaultVector(&font);
    ImGui_ImplVulkan_InitInfo init{};
    init.ApiVersion = VK_API_VERSION_1_0;
    init.Instance = ctx.getInstance();
    init.PhysicalDevice = ctx.getPhysicalDevice();
    init.Device = ctx.getDevice();
    init.QueueFamily = ctx.getGraphicsQueueFamily();
    init.Queue = ctx.getGraphicsQueue();
    init.DescriptorPool = ctx.getImGuiDescriptorPool();
    init.MinImageCount = 2;
    init.ImageCount = ctx.getSwapchainImageCount();
    init.PipelineInfoMain.RenderPass = ctx.getOverlayClearRenderPass();
    init.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    bool selected = false;
    if (init.PipelineInfoMain.RenderPass && init.DescriptorPool && ImGui_ImplVulkan_Init(&init)) {
        GameSelectScreen menu(ctx, "assets/game_covers.conf");
        MenuSound sound;
        auto previous = Clock::now();
        bool quit = false;
        while (!quit) {
            pumpSystemEvents();
            pumpInput();
            const auto& pad = padState();
            if (session.poll(pad.connected, (pad.buttons & ORBIS_PAD_BUTTON_OPTIONS) != 0, true))
                quit = true;
            SDL_Event event{};
            while (SDL_PollEvent(&event))
                if (event.type == SDL_QUIT) {
                    session.action = SessionAction::Exit;
                    quit = true;
                }
            if (quit) { selected = false; break; }
            // Consume the release too, so X cannot click through into login.
            if (selected && !(padState().buttons & ORBIS_PAD_BUTTON_CROSS)) break;
            auto now = Clock::now();
            io.DeltaTime = std::clamp(std::chrono::duration<float>(now-previous).count(),.001f,.1f);
            previous = now;
            menu.pollUploads();
            uint32_t index = 0;
            auto cmd = ctx.beginFrame(index);
            if (!cmd) { selected = false; break; }
            const auto& targets = ctx.getOverlayFramebuffers();
            if (index >= targets.size() || !targets[index]) {
                ctx.endFrame(cmd,index);
                selected = false;
                break;
            }
            ImGui_ImplVulkan_NewFrame();
            ImGui::NewFrame();
            const float wasOpen=menu.opening_;
            const int wasFocused=menu.focus_;
            const bool wasPopup=menu.popupOpen_;
            const bool start=menu.render();
            if(!selected) {
                if(wasOpen<impactTime && menu.opening_>=impactTime && std::any_of(menu.covers_.begin(),
                    menu.covers_.end(),[](const auto& c){return c.tex.descriptorSet!=nullptr;}))
                    sound.play(MenuSound::Impact);
                if(start || wasPopup!=menu.popupOpen_)sound.play(MenuSound::Press);
                else if(wasFocused!=menu.focus_)sound.play(MenuSound::Move);
                if(start){selected=true;menu.abort_.store(true);}
            }
            ImGui::Render();
            VkClearValue clear{};
            clear.color = {{0,0,0,1}};
            VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            pass.renderPass = init.PipelineInfoMain.RenderPass;
            pass.framebuffer = targets[index];
            pass.renderArea.extent = extent;
            pass.clearValueCount = 1;
            pass.pClearValues = &clear;
            vkCmdBeginRenderPass(cmd,&pass,VK_SUBPASS_CONTENTS_INLINE);
            ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),cmd);
            vkCmdEndRenderPass(cmd);
            ctx.endFrame(cmd,index);
        }
        if (!ctx.waitIdleAndDrainCleanup("edition selection")) selected=false;
        menu.releaseAll();
        ImGui_ImplVulkan_Shutdown();
    }
    ImGui::DestroyContext();
    if (!selected && session.action != SessionAction::Exit) LOG_WARNING("Edition selection was interrupted");
    return selected;
}
#endif

}  // namespace wowee::ui
