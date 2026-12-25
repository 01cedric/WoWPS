#include "ui/pad_lanes.hpp"
#include "ui/local_game_menu_lua.hpp"
#include "addons/local_framexml.hpp"
#include "addons/lua_engine.hpp"
#include "addons/lua_api_registrations.hpp"
#include "addons/consoleport_bridge.hpp"
#include "game/local_realm.hpp"
#include "game/local_services.hpp"
#include "core/logger.hpp"
#include "core/config_paths.hpp"
#include "ui/pad_binding_wheel.hpp"
#include <fstream>
#include <sstream>
#include <vector>
#ifdef WOWEE_PS4
#include <orbis/Pad.h>
#endif
#include "ui/keybinding_manager.hpp"
#include "ui/framexml_pad_navigation.hpp"
#include "addons/panel_back.hpp"
#include "ui/framexml_pad_tree_dump.hpp"
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include "ui/framexml_takeover.hpp"
#include <imgui.h>
#include <cmath>
#include <algorithm>
#include <limits>
#include <utility>
extern "C" {
#include <lua.h>
}
#ifdef WOWEE_PS4
#include "platform/ps4/input_ps4.hpp"
#endif
namespace wowee::addons {
namespace {
/// Cursor ownership comes from its payload, not its artwork: a macro or a
/// spell with a missing icon still needs cancellation and a destination slot.
bool carrying(LuaEngine* engine) {
    auto* L=engine?engine->getState():nullptr;
    if(!L)return false;
    const int stack=lua_gettop(L);
    lua_getglobal(L,"GetCursorInfo");
    const bool held=lua_isfunction(L,-1) && lua_pcall(L,0,1,0)==0 && !lua_isnil(L,-1);
    lua_settop(L,stack);
    return held;
}
/// ...and whether that something is an item out of a bag or off the paperdoll,
/// which is the only kind that is destroyed rather than merely dropped.
bool carryingBagItem() { uint8_t bag=0,slot=0; return ui::frameXmlCursorWireSlot(bag,slot); }
bool shown(ui::WidgetTree& tree, const ui::Widget* w) {
    return ui::padWidgetShown(tree,w);
}
const ui::Widget* panel(ui::WidgetTree& tree) {
    const ui::Widget* result=nullptr;
    for(auto name:ui::kPadPanels) {
        auto* w=tree.findByName(std::string(name));if(!w || !w->visible || !shown(tree,w))continue;
        // The ready dialog is a child of a special popup. A previously
        // raised queue panel must not receive the confirmation instead.
        if (w->name=="LFDDungeonReadyDialog") return w;
        if(!result || w->effStrata>result->effStrata ||
            (w->effStrata==result->effStrata &&
             (w->effLevel>result->effLevel ||
              (w->effLevel==result->effLevel && w->creationOrder>result->creationOrder))))result=w;
    }
    return result;
}
/// The original interface's world map, when it is the panel on top.
///
/// By the same ordering the rest of this file uses - strata, then level, then
/// creation order - so a bag opened over the map is on top of it and gets the
/// pad back, exactly as it would over any other panel.
const ui::Widget* worldMapPanel(ui::WidgetTree& tree) {
    const auto* top=panel(tree);
    return top && top->name=="WorldMapFrame" ? top : nullptr;
}
/// Draw the pad's focus outline on a control, on the button's own rect.
void drawPadFocus(const ui::Widget& w,ui::WidgetTree& tree,float uiScale,float displayHeight) {
    // Micro buttons have a tall transparent upper area excluded by FrameXML's
    // HitRectInsets. The pad must outline the same area the mouse can click.
    const float es = w.effScale;
    const float l = std::clamp(w.hitInsetLeft * es, 0.f, w.rectW * .49f);
    const float rInset = std::clamp(w.hitInsetRight * es, 0.f, w.rectW * .49f);
    const float t = std::clamp(w.hitInsetTop * es, 0.f, w.rectH * .9f);
    const float b = std::clamp(w.hitInsetBottom * es, 0.f, w.rectH * .49f);
    float left=w.left+l,bottom=w.bottom+b,width=w.rectW-l-rInset,height=w.rectH-t-b;
    // HitRectInsets describe the clickable area, which still includes blank
    // pixels above the micro icon. Outline its actual normal artwork instead
    // of adding another fixed race/resolution-dependent inset.
    for(auto id:w.children) {
        const auto* art=tree.get(id);
        if(!art || art->buttonArt!=ui::ButtonArt::Normal || !art->textureContent.valid || art->texCoordRotated)continue;
        float x0,x1,y0,y1;const auto& ink=art->textureContent;
        if(!ui::contentAxis(art->texCoord[0],art->texCoord[1],ink.left,ink.right,x0,x1) ||
           !ui::contentAxis(art->texCoord[2],art->texCoord[3],ink.top,ink.bottom,y0,y1))continue;
        const float right=std::min(left+width,art->left+x1*art->rectW);
        const float top=std::min(bottom+height,art->bottom+(1-y0)*art->rectH);
        left=std::max(left,art->left+x0*art->rectW);
        bottom=std::max(bottom,art->bottom+(1-y1)*art->rectH);
        width=std::max(0.f,right-left);height=std::max(0.f,top-bottom);
        break;
    }
    const auto r=padFocusRect(left,bottom,width,height,uiScale,displayHeight);
    ImGui::GetForegroundDrawList()->AddRect(ImVec2(r.x0,r.y0),ImVec2(r.x1,r.y1),
        IM_COL32(255,215,100,255),2,0,kPadFocusThickness);
}
}
void LocalFrameXml::publishPadCursor() {
    if(!engine_){ui::frameXmlClearPadCursorAnchor();return;}
    auto& tree=engine_->widgets();
    // The bar lane wins where both have a selection: it is the explicit one -
    // chosen with a shoulder press and kept across frames - while the panel
    // lane's focus is whatever the D-pad last landed on.
    const ui::Widget* w=tree.get(padFocus_.widget);
    if(!w || !w->visible)w=tree.get(focus_);
    if(!w || !w->visible){ui::frameXmlClearPadCursorAnchor();return;}
    const float scale=tree.uiScale();
    ui::frameXmlSetPadCursorAnchor((w->left+w->rectW*.5f)*scale,
        ImGui::GetIO().DisplaySize.y-(w->bottom+w->rectH*.5f)*scale);
}
bool LocalFrameXml::activatePadControl(uint32_t id) {
    if(!ready())return false;
    auto& tree=engine_->widgets();const auto* w=tree.get(id);
    if(!ui::padControlPoint(tree,w,ImGui::GetIO().DisplaySize.x/tree.uiScale(),
        ImGui::GetIO().DisplaySize.y/tree.uiScale()))return false;
    if(w->name.starts_with("BankFrameItem") || w->name.starts_with("ContainerFrame")) {
        if(engine_->executeString("__WoWPSBankPadHandled = WoWPS_LocalBankActivate and WoWPS_LocalBankActivate('"+w->name+"') or false")) {
            auto* L=engine_->getState();lua_getglobal(L,"__WoWPSBankPadHandled");bool handled=lua_toboolean(L,-1)!=0;lua_pop(L,1);if(handled)return true;
        }
        w=tree.get(id);if(!w)return true;
    }
    // Square buys through retail's confirmation handler, and sells the chosen
    // bag stack while a merchant is open. Other panels retain mouse semantics.
    if(w->name.starts_with("MerchantItem") || w->name.starts_with("ContainerFrame")) {
        const std::string name=w->name;
        if(engine_->executeString("__WoWPSMerchantPadHandled = WoWPS_LocalMerchantActivate and WoWPS_LocalMerchantActivate('"+name+"') or false")) {
            auto* L=engine_->getState();lua_getglobal(L,"__WoWPSMerchantPadHandled");
            const bool handled=lua_toboolean(L,-1)!=0;lua_pop(L,1);
            if(handled)return true;
        }
        // A callback can rebuild the widget tree. Reacquire before geometry.
        w=tree.get(id);if(!w || !w->visible || !w->enabled)return true;
    }
    const float screenH=ImGui::GetIO().DisplaySize.y;
    const auto point=ui::padControlPoint(tree,w,ImGui::GetIO().DisplaySize.x/tree.uiScale(),screenH/tree.uiScale());
    if(!point)return true;
    const float x=point->x*tree.uiScale(),y=screenH-point->y*tree.uiScale();
    // CharacterMicroButton toggles on OnMouseUp, not OnClick. Use the same
    // complete press/release path as a mouse so IsMouseOver, checked state,
    // PreClick/PostClick and mouse-only handlers agree for every control.
    engine_->dispatchMouse(x,y,screenH,{false,false,false});
    if(!ready())return true;
    engine_->dispatchMouse(x,y,screenH,{true,false,false});
    if(ready())engine_->dispatchMouse(x,y,screenH,{false,false,false});
    return true;
}
bool LocalFrameXml::padPickup(const std::string& name) {
    if(!engine_)return false;
    const auto target=padPickupTargetForName(name);
    if(target.kind==PadPickupTarget::Kind::None)return false;
    // The slot numbers come from the widget, never from its name: a
    // ContainerFrame is bound to whichever bag it was opened for and an action
    // button to whichever page the bar is showing, and both change under a name
    // that does not. The name only says which of the three calls owns the press.
    const std::string lookup="local b=_G['"+name+"']; if not b then return end ";
    switch(target.kind){
    case PadPickupTarget::Kind::Container:
        return engine_->executeString(lookup+
            "local parent=b.GetParent and b:GetParent(); "
            "local bag=b.bag or (parent and parent.GetID and parent:GetID()); "
            "local slot=b.slot or (b.GetID and b:GetID()); "
            "if bag and slot and PickupContainerItem then PickupContainerItem(bag,slot) end");
    case PadPickupTarget::Kind::Spellbook:
        // The book slot is not the button number: the frame pages, and
        // SpellBook_GetSpellID is the interface's own translation of the two.
        return engine_->executeString(lookup+
            "local id=(SpellBook_GetSpellID and SpellBook_GetSpellID(b:GetID())) or b:GetID(); "
            "local book=(SpellBookFrame and SpellBookFrame.bookType) or BOOKTYPE_SPELL or 'spell'; "
            "if PickupSpellBookItem then PickupSpellBookItem(id,book) end");
    case PadPickupTarget::Kind::Action:
        return engine_->executeString(lookup+
            "local slot=b.action or (b.GetAttribute and b:GetAttribute('action')) or b:GetID(); "
            "if type(slot)=='number' then if GetCursorInfo and GetCursorInfo() then if PlaceAction then PlaceAction(slot) end elseif PickupAction then PickupAction(slot) end end");
    case PadPickupTarget::Kind::None:break;
    }
    return false;
}
/// Cross with something on the cursor and nowhere here to put it.
///
/// Out of the window that owns it is how a carried thing is let go of, and what
/// that means depends on what is being carried. A bag item is destroyed, so the
/// interface's own confirmation is raised first and the cursor keeps the item
/// until the answer comes back - the popup's Accept is what deletes it. Anything
/// else came off a bar or out of the spellbook, where the slot held a reference
/// rather than the thing itself, so letting go is all there is to do and the
/// real client asks nothing.
bool LocalFrameXml::padDropCarried() {
    if(!engine_ || !carrying(engine_))return false;
    if(engine_->executeString("__WoWPSLocalDrop = WoWPS_LocalSocialDrop and WoWPS_LocalSocialDrop() or false")){
        auto* L=engine_->getState();lua_getglobal(L,"__WoWPSLocalDrop");const bool handled=lua_toboolean(L,-1)!=0;lua_pop(L,1);if(handled)return true;
    }
    if(carryingBagItem()){
        LOG_INFO("[PAD_UI] Cross released a bag item outside a slot; asking before destroying it");
        engine_->fireEvent("WOWEE_DELETE_ITEM_CONFIRM");
    }else{
        LOG_INFO("[PAD_UI] Cross dropped the carried action outside a slot");
        ui::frameXmlPutCursorDown();
    }
    return true;
}
bool LocalFrameXml::worldMapOwnsPad() const {
    return ready() && worldMapPanel(engine_->widgets())!=nullptr;
}

/// The map's own button.
///
/// Read from the raw pad rather than bound to a scancode in kBindings, for the
/// half that matters: while a menu owns the pad the binding table is skipped
/// entirely, so a table row could open the map and could never close it again.
/// The table still carries the button, as the one place the mapping is written
/// down - Action::WorldMap, doing nothing on its own and saying who does.
bool LocalFrameXml::padWorldMapToggle() {
#ifdef WOWEE_PS4
    if(!ready() || platform::ps4::keyboardCapturesInput() || platform::ps4::inputTextFocus())return false;
    const auto& pad=platform::ps4::padState();
    if(!pad.connected || ImGui::GetIO().WantTextInput)return false;
    if(!(pad.pressed&kPadWorldMapButton))return false;
    auto& tree=engine_->widgets();
    const auto* top=panel(tree);
    // A dialog waiting for an answer keeps the pad: raising the map over a
    // delete confirmation would leave the question underneath it with the Yes
    // no longer reachable.
    if(top && (ui::padModalPanel(top->name)))return false;
    const auto* map=tree.findByName("WorldMapFrame");
    const bool open=map && map->visible;
    LOG_INFO("[PAD_UI] World map ",open?"closed":"opened"," from the pad");
    engine_->executeString(open
        ? "if WorldMapFrame then if HideUIPanel then HideUIPanel(WorldMapFrame) "
          "else WorldMapFrame:Hide() end end"
        // Where the player is, and then the map. The map remembers whatever
        // zone it was last left on, so without this it opens on somewhere
        // else's coastline - which is not an answer to "where am I". The
        // interface's own minimap button does exactly this pair.
        : "if SetMapToCurrentZone then SetMapToCurrentZone() end "
          "if ToggleWorldMap then ToggleWorldMap() elseif WorldMapFrame then "
          "if ShowUIPanel then ShowUIPanel(WorldMapFrame) else WorldMapFrame:Show() end end");
    return true;
#else
    return false;
#endif
}

/// One frame of the map, while it is the panel on top.
///
/// The map is read with a pointer, not with a focus ring: what a press means
/// depends on where on the picture it lands, and no D-pad walk over the two
/// buttons the frame owns can express "this zone". So the pad's cursor is the
/// pointer - the pad layer already moves it with the right stick once a menu
/// owns the pad, because mouse-look is off then - and this is what carries it
/// to the interface. Everything the map does with it is the authored
/// WorldMapFrame code: WorldMapFrame_OnUpdate highlights the zone under
/// GetCursorPosition and names it in the area label, and WorldMapButton's own
/// OnClick is what drills into it.
bool LocalFrameXml::padWorldMapFrame() {
#ifdef WOWEE_PS4
    // A field with the keyboard hands the map back to the ordinary panel lane
    // rather than swallowing the presses that belong to the box.
    if(!worldMapOwnsPad() || platform::ps4::keyboardCapturesInput() ||
       platform::ps4::inputTextFocus())return false;
    const auto& io=ImGui::GetIO();
    auto& tree=engine_->widgets();
    const auto* map=worldMapPanel(tree);
    const auto rootId=map->id;
    const bool rootChanged=navigationRoot_!=rootId;
    navigationRoot_=rootId;
    // No control has the pad's focus while the map does, so nothing draws an
    // outline and the carried-icon anchor has nothing to follow.
    focus_=0;padFocus_.clear();
    if(!ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown))padCrossHandled_=false;
    // Every other in-game control is off while the map is up, and this is what
    // says so. The panel lane says the same thing for every other window, but
    // it is not running: this lane answers first and it answers every frame.
    platform::ps4::setInputMenuNavigation(platform::ps4::MenuOwner::FrameXml,true);
    if(ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false) ||
       ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceRight);
        ui::noteInterfaceConsumedKey(ImGuiKey_Escape);
        engine_->dispatchMouse(-1,-1,io.DisplaySize.y,{false,false,false});
        if(!ready())return true;
        engine_->releaseMouseHover();
        if(ready())engine_->executeString(
            "if WorldMapFrame then if HideUIPanel then HideUIPanel(WorldMapFrame) "
            "else WorldMapFrame:Hide() end end");
        return true;
    }
    // The frame the map appeared on: the cursor was somewhere else entirely
    // and a press left over from opening it must not land on a zone.
    if(rootChanged){engine_->dispatchMouse(-1,-1,io.DisplaySize.y,{false,false,false});return true;}
    if(!ImGui::IsMousePosValid(&io.MousePos))return true;
    const bool cross=!padCrossHandled_ && ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown);
    if(cross)ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceDown);
    engine_->dispatchMouse(io.MousePos.x,io.MousePos.y,io.DisplaySize.y,{cross,false,false});
    return true;
#else
    return false;
#endif
}

#ifdef WOWEE_PS4
namespace {
// The binding layer's hands on the pad layer (lua_api_registrations.hpp).
void holdClientKey(const std::string& wowKey, bool down) {
    const int sc = consoleport::scancodeForWowKey(wowKey);
    if (sc > 0) platform::ps4::setInputBindingHold(static_cast<SDL_Scancode>(sc), down);
}
void setClientMouselook(bool on) { platform::ps4::setInputMouselook(on); }
bool clientMouselooking() { return platform::ps4::inputMouselook(); }
}  // namespace
#endif

bool LocalFrameXml::padBindingWheel() {
#ifdef WOWEE_PS4
    if(!padWheelLoaded_){
        // The user's layout replaces the default one (ui/pad_binding_wheel.hpp); read once.
        padWheelLoaded_=true;
        const std::string path=core::getConfigRoot()+"/"+ui::kPadWheelConfigFile;
        std::ifstream in(path);
        if(in){
            std::stringstream text;text<<in.rdbuf();
            std::vector<std::string> errors;
            auto layout=ui::parsePadWheelLayout(text.str(),&errors);
            for(const auto& e:errors)LOG_WARNING("[PAD_WHEEL] ",path," ",e);
            if(layout.empty())LOG_WARNING("[PAD_WHEEL] ",path," gives no slot; the default layout stays");
            else LOG_INFO("[PAD_WHEEL] layout from ",path,": ",layout.size()," pages");
            padWheel_.setLayout(std::move(layout));
        }
    }
    const auto& pad=platform::ps4::padState();
    const bool wasOpen=padWheel_.open();
    const bool chord=pad.connected && platform::ps4::padBindingWheelChord(pad.buttons);
    const int step=((pad.pressed&ORBIS_PAD_BUTTON_R1)?1:0)-((pad.pressed&ORBIS_PAD_BUTTON_L1)?1:0);
    static constexpr uint32_t kSlotButtons[ui::kPadWheelSlots]={
        ORBIS_PAD_BUTTON_UP,ORBIS_PAD_BUTTON_RIGHT,ORBIS_PAD_BUTTON_DOWN,ORBIS_PAD_BUTTON_LEFT,
        ORBIS_PAD_BUTTON_TRIANGLE,ORBIS_PAD_BUTTON_CIRCLE,ORBIS_PAD_BUTTON_CROSS,ORBIS_PAD_BUTTON_SQUARE};
    int slot=-1;
    for(int i=0;i<ui::kPadWheelSlots && chord;++i)if(pad.pressed&kSlotButtons[i]){slot=i;break;}
    const std::string command=padWheel_.frame(chord,step,slot);
    if(!padWheel_.open())return false;
    // The first trigger's press stepped the menu lane a frame ago; the wheel is not that lane.
    if(!wasOpen)padFocus_.clear();
    if(!command.empty()){
        // The stock Bindings.xml script, as the command's key would run it. Names are [A-Z0-9_].
        engine_->executeString("if RunBinding then RunBinding('"+command+"') end");
        LOG_INFO("[PAD_WHEEL] ",padWheel_.currentPage().title," ",ui::kPadWheelSlotNames[slot]," -> ",command);
    }
    for(const auto key:{ImGuiKey_GamepadDpadUp,ImGuiKey_GamepadDpadDown,ImGuiKey_GamepadDpadLeft,
                        ImGuiKey_GamepadDpadRight,ImGuiKey_GamepadFaceUp,ImGuiKey_GamepadFaceDown,
                        ImGuiKey_GamepadFaceLeft,ImGuiKey_GamepadFaceRight,ImGuiKey_GamepadL1,
                        ImGuiKey_GamepadR1,ImGuiKey_GamepadL2,ImGuiKey_GamepadR2})
        ui::noteInterfaceConsumedKey(key);
    // Drawn over everything: the page, and each slot's button and command.
    const auto& io=ImGui::GetIO();
    auto* draw=ImGui::GetForegroundDrawList();
    const ImVec2 centre(io.DisplaySize.x*0.5f,io.DisplaySize.y*0.5f);
    const float radius=io.DisplaySize.y*0.22f;
    draw->AddCircleFilled(centre,radius*1.25f,IM_COL32(10,10,14,200),48);
    draw->AddCircle(centre,radius*1.25f,IM_COL32(255,215,100,255),48,2.0f);
    const auto& page=padWheel_.currentPage();
    const std::string head=page.title+"  ("+std::to_string(padWheel_.page()+1)+"/"+
        std::to_string(padWheel_.layout().size())+")";
    const std::string hint="L1 / R1: page";
    const auto centred=[&](const ImVec2& at,const std::string& text,ImU32 colour){
        const ImVec2 size=ImGui::CalcTextSize(text.c_str());
        draw->AddText(ImVec2(at.x-size.x*0.5f,at.y-size.y*0.5f),colour,text.c_str());
    };
    centred(ImVec2(centre.x,centre.y-8.0f),head,IM_COL32(255,215,100,255));
    centred(ImVec2(centre.x,centre.y+10.0f),hint,IM_COL32(200,200,200,255));
    static constexpr const char* kSlotLabels[ui::kPadWheelSlots]={
        "Up","Right","Down","Left","Triangle","Circle","Cross","Square"};
    for(int i=0;i<ui::kPadWheelSlots;++i){
        float dx=0,dy=0;ui::padWheelSlotDirection(i,dx,dy);
        const ImVec2 at(centre.x+dx*radius,centre.y+dy*radius);
        const std::string& cmd=page.commands[static_cast<size_t>(i)];
        const bool lit=(pad.buttons&kSlotButtons[i])!=0;
        centred(ImVec2(at.x,at.y-8.0f),kSlotLabels[i],IM_COL32(160,160,160,255));
        centred(ImVec2(at.x,at.y+8.0f),cmd.empty()?std::string("-"):cmd,
                lit?IM_COL32(255,255,255,255):IM_COL32(255,215,100,255));
    }
    return true;
#else
    return false;
#endif
}

bool LocalFrameXml::refreshConsolePort() {
    // ConsolePort, loaded and running: then the pad is a PC mapper's pad and
    // the addon's own cursor and bars own it, exactly as on a PC.
    consolePortActive_=false;
    if(ready()) if(auto* L=engine_->getState()) {
        lua_getglobal(L,"ConsolePort");
        const bool present=!lua_isnil(L,-1);
        lua_pop(L,1);
        if(present) consolePortActive_=engine_->evaluateBoolean("IsAddOnLoaded('ConsolePort') and true or false");
    }
#ifdef WOWEE_PS4
    auto& hooks = clientInputHooks();
    hooks.holdKey = holdClientKey;
    hooks.setMouselook = setClientMouselook;
    hooks.mouselooking = clientMouselooking;
    platform::ps4::setInputExternalMapper(consolePortActive_);
#endif
    if (consolePortActive_) { padFocus_.clear(); focus_ = 0; navigationRoot_ = 0; }
    return consolePortActive_;
}

bool LocalFrameXml::navigateBars() {
#ifdef WOWEE_PS4
    if (refreshConsolePort()) {
        platform::ps4::setInputActionBars(false);
        ui::frameXmlClearPadCursorAnchor();
        return false;
    }
    // Wherever this leaves the selection, that is where the carried icon is
    // drawn. A guard rather than a line before each of the seven returns.
    struct Anchor{LocalFrameXml* self;~Anchor(){self->publishPadCursor();}}anchor{this};
    bool vehicleInput=false;
    if(const auto* realm=realm_?realm_():nullptr)
        if(const auto* player=realm->localPlayer())vehicleInput=player->vehicleGuid!=0;
    // The native vehicle bar also consumes raw chords before FrameXML loads.
    // In particular R2+Cross must not synthesize the legacy key4/exit action.
    platform::ps4::setInputActionBars(ready() || vehicleInput);
    if(!ready() || platform::ps4::keyboardCapturesInput() || platform::ps4::inputTextFocus())return false;
    // A released spirit's Square is a corpse-reclaim request before any
    // action bar, spell cursor, mailbox, NPC or combat interaction. Mark both
    // raw and mapped actions consumed so the overlay cannot send it twice.
    if(auto* realm=realm_?realm_():nullptr) {
        if(const auto* player=realm->localPlayer();player && player->dead) {
            padFocus_.clear();
            const auto& deathPad=platform::ps4::padState();
            if((player->ghost || (!player->resurrectGuid && !realm->canSelfRes())) &&
               deathPad.connected &&
               (deathPad.pressed&ORBIS_PAD_BUTTON_SQUARE) &&
               !(deathPad.pressed&ORBIS_PAD_BUTTON_TRIANGLE)) {
                if(player->ghost) realm->reclaimCorpse();
                else realm->respawn();
                ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceLeft);
                ui::noteInterfaceConsumedKey(ImGuiKey_1);
                return true;
            }
            // Menus/world map remain usable, but stale bar focus cannot cast.
            if(padWorldMapToggle() || padWorldMapFrame())return true;
            return false;
        }
    }
    // Circle cancels a carried reference before closing a panel. Bag contents
    // stay owned by inventory; cancelling never destroys the item.
    if(carrying(engine_) && (platform::ps4::padState().pressed&ORBIS_PAD_BUTTON_CIRCLE)) {
        engine_->executeString("if ClearCursor then ClearCursor() end");
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceRight);
        ui::noteInterfaceConsumedKey(ImGuiKey_Escape);
        padFocus_.clear();return true;
    }
    // Before the bars, and before the panel lane the caller runs after this
    // one: the map's button has to work from wherever the player is, and while
    // the map is up nothing else may read the pad.
    if(padWorldMapToggle())return true;
    if(padWorldMapFrame())return true;
    if(padBindingWheel())return true;
    const auto& io=ImGui::GetIO();const auto& pad=platform::ps4::padState();
    if(!pad.connected || io.WantTextInput)return false;
    auto& tree=engine_->widgets();
    const auto visible=[&](const ui::Widget* w){return w && w->visible && w->alpha>.001f &&
        w->rectW>0 && w->rectH>0 && shown(tree,w);};
    const auto* top=panel(tree);
    const bool modal=top && (ui::padModalPanel(top->name));
    if(modal || (top && top->name=="LootFrame")){padFocus_.clear();return false;}
    if (top && top->name=="CharacterFrame" && !carrying(engine_) &&
        (pad.pressed & (ORBIS_PAD_BUTTON_TRIANGLE | ORBIS_PAD_BUTTON_SQUARE))) {
        const bool mounts=(pad.pressed & ORBIS_PAD_BUTTON_TRIANGLE)!=0;
        padFocus_.clear();focus_=0;
        ui::noteInterfaceConsumedKey(mounts?ImGuiKey_GamepadFaceUp:ImGuiKey_GamepadFaceLeft);
        engine_->executeString(mounts?"WoWPS_LocalPetPanel(3)":"WoWPS_LocalPetPanel(2)");
        return true;
    }
    // The vehicle input bridge selects the original VehicleMenuBar buttons
    // (or its fallback) and owns shoulders/contextual Square in the world.
    // Open panels keep their existing navigation and close bindings.
    if(!top)if(const auto* realm=realm_?realm_():nullptr)
        if(const auto* player=realm->localPlayer();player && player->vehicleGuid){padFocus_.clear();return false;}
    // Triangle target selection releases the bar cursor. While a world unit is
    // targeted the shoulders cannot steal Square back from talk/attack.
    const uint64_t targetGuid=target_?target_():0;
    // Back releases a bar selection without changing the unit. A friendly
    // target must keep its talk action even after this press.
    if(!top && targetGuid && (pad.pressed&ORBIS_PAD_BUTTON_CIRCLE)) {
        padFocus_.clear();
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceRight);
    }
    bool nonCombatTarget=false;
    if(targetGuid) if(const auto* realm=realm_?realm_():nullptr)
        for(const auto& npc:realm->npcs())if(npc.guid==targetGuid){nonCombatTarget=!npc.hostile || npc.dead;break;}
    const bool holding=carrying(engine_);
    const int bumpers=((pad.pressed&ORBIS_PAD_BUTTON_R1)?1:0)-((pad.pressed&ORBIS_PAD_BUTTON_L1)?1:0);
    const int triggers=((pad.pressed&ORBIS_PAD_BUTTON_R2)?1:0)-((pad.pressed&ORBIS_PAD_BUTTON_L2)?1:0);
    const bool menuLane=padFocus_.lane==ui::LocalPadFocus::Lane::Menus;
    if(!holding && (pad.pressed&ORBIS_PAD_BUTTON_TRIANGLE)) { padFocus_.clear();return false; }
    // Explicit shoulder navigation wins over a nearby service. Only clear stale
    // spell focus, never the menu icon the player is currently navigating.
    if(!top && !holding && !menuLane && !bumpers && !triggers && (!targetGuid || nonCombatTarget) &&
       padFocus_.lane==ui::LocalPadFocus::Lane::Actions) {
        if(const auto* realm=realm_?realm_():nullptr)
            if(const auto* player=realm->localPlayer();player && (nonCombatTarget || realm->nearbyGameObject() ||
               realm->nearbySpellcasterObject() || game::nearbyLocalMailbox(realm->content(),*player))) {
                padFocus_.clear();return false;
            }
    }
    const bool dpad=(pad.pressed&(ORBIS_PAD_BUTTON_UP|ORBIS_PAD_BUTTON_DOWN|ORBIS_PAD_BUTTON_LEFT|ORBIS_PAD_BUTTON_RIGHT))!=0;
    if(top && dpad){
        // From icon focus into the opened panel - but while carrying, the two
        // are one navigation space rather than two lanes: the panel lane below
        // treats the bars as eligible too, so handing it the button the bar
        // selection was on lets the D-pad walk off the bar and back onto it. A
        // spell lifted in the spellbook could otherwise never reach a slot.
        if(holding && padFocus_.lane==ui::LocalPadFocus::Lane::Actions)focus_=padFocus_.widget;
        padFocus_.clear();
    }
    // In the world the shoulders navigate menu icons. Keep the combat and
    // drag bindings, and leave panel scrolling to the focused widget.
    const bool worldMenus=!holding && (!top || (menuLane && !dpad)) &&
        (menuLane || !targetGuid || nonCombatTarget);
    const int actions=worldMenus?triggers:((top && !holding)?0:bumpers);
    const int menus=worldMenus?bumpers:triggers;
    if(top && top->id!=navigationRoot_ && !actions && !menus && !holding &&
       padFocus_.lane==ui::LocalPadFocus::Lane::Actions)padFocus_.clear();
    bool consumed=false;
    if(actions || menus){
        std::vector<uint32_t> ids;
        if(menus){
            // Walked in the order they are on screen, not the order they are
            // named. The bag bar is authored right to left -
            // MainMenuBarBackpackButton is its right-hand end and
            // CharacterBag0Slot..3 hang leftwards off it - so stepping the list
            // as written sent R2 leftwards across the bags and L2 rightwards,
            // the opposite of the triggers, from the backpack onward. Sorting
            // by position says "R2 moves right" once, for the micro buttons
            // too, and keeps saying it if an addon rearranges the bar.
            std::vector<std::pair<float,uint32_t>> row;
            for(const auto name:ui::kPadMenuLaneButtons)   // 4.1896 ui/pad_lanes.hpp
                if(const auto* w=tree.findByName(std::string(name));visible(w))row.emplace_back(w->left,w->id);
            std::stable_sort(row.begin(),row.end(),
                [](const auto& a,const auto& b){return a.first<b.first;});
            for(const auto& entry:row)ids.push_back(entry.second);
        }else{
            for(const auto prefix:ui::kPadActionLanePrefixes)for(int i=1;i<=12;++i){   // 4.1896 ui/pad_lanes.hpp
                const auto name=std::string(prefix)+std::to_string(i);
                if(const auto* w=tree.findByName(name);visible(w))ids.push_back(w->id);
            }
        }
        if(!ids.empty())padFocus_.select(menus?ui::LocalPadFocus::Lane::Menus:ui::LocalPadFocus::Lane::Actions,
            ui::LocalPadFocus::step(ids,padFocus_.widget,menus?menus:actions));
        if(bumpers){ui::noteInterfaceConsumedKey(ImGuiKey_GamepadL1);ui::noteInterfaceConsumedKey(ImGuiKey_GamepadR1);}
        if(triggers){ui::noteInterfaceConsumedKey(ImGuiKey_GamepadL2);ui::noteInterfaceConsumedKey(ImGuiKey_GamepadR2);}
        consumed=true;
    }
    const auto* selected=tree.get(padFocus_.widget);
    if(!visible(selected)){padFocus_.clear();return consumed;}
    drawPadFocus(*selected,tree,tree.uiScale(),io.DisplaySize.y);
    if(menuLane && padFocus_.lane==ui::LocalPadFocus::Lane::Menus && !menus && !actions &&
       (pad.pressed&ORBIS_PAD_BUTTON_CROSS) && !(pad.buttons&ORBIS_PAD_BUTTON_TRIANGLE)) {
        padCrossHandled_=true;
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceDown);
        activatePadControl(selected->id);
        return true;
    }
    if((pad.pressed&ORBIS_PAD_BUTTON_CROSS) && !(pad.pressed&ORBIS_PAD_BUTTON_TRIANGLE) &&
       padFocus_.lane==ui::LocalPadFocus::Lane::Actions && !actions && !menus){
        // Cross is pick up / put down on the bars as it is inside a panel.
        // Empty cursor picks up; carrying replaces this slot and clears the cursor.
        //
        // Never on the frame the lane was entered. Cross is a world button too,
        // and a shoulder and a face button pressed together is a thing hands do;
        // taking an action off the bar on that combination would be a gesture
        // nobody made. The lane must be selected, and then held for a frame.
        const auto id=selected->id;const auto name=selected->name;
        padPickup(name);
        padCrossHandled_=true;
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceDown);
        LOG_INFO("[PAD_UI] Cross pick up/put down on bar widget=",id);
        return true;
    }
    if((pad.pressed&ORBIS_PAD_BUTTON_SQUARE) && !(pad.pressed&ORBIS_PAD_BUTTON_TRIANGLE)){
        // Only the explicitly selected bar owns this activation. D-pad
        // navigation, or a newly opened quest, clears that ownership above.
        const auto id=selected->id;
        if(selected->enabled){
            // Invoke the real button, including its authored bag/panel toggle
            // and action-slot mapping, not a second native menu implementation.
            const std::string lookup="local b=_G['"+selected->name+"']; ";
            if(padFocus_.lane==ui::LocalPadFocus::Lane::Actions)
                engine_->executeString(lookup+"if b then local slot=b.action or (b.GetAttribute and b:GetAttribute('action')) or b:GetID(); if type(slot)=='number' and UseAction then UseAction(slot) end end");
            else activatePadControl(id);
            LOG_INFO("[PAD_UI] Square activated widget=",id);
        }
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceLeft);
        return true;
    }
    return consumed;
#else
    return false;
#endif
}

bool LocalFrameXml::toggleGameMenu() {
    if (!ready()) return false;
    return engine_->executeString(ui::kToggleLocalGameMenuLua);
}

bool LocalFrameXml::panelOpen() const {return ready() && panel(engine_->widgets());}
bool LocalFrameXml::navigate() {
    // Same guard as the bar lane: every exit leaves the carried icon where the
    // focus ended up, and there are a dozen of them.
    struct Anchor{LocalFrameXml* self;~Anchor(){self->publishPadCursor();}}anchor{this};
    // Unconditionally, and before any early return: a press spent on a pickup
    // stays claimed only for as long as the button is held, and the frame that
    // released it may well be one where nothing is focused at all.
#ifdef WOWEE_PS4
    const auto& physical = platform::ps4::padState();
    const bool heldCross = physical.connected ? (physical.buttons & ORBIS_PAD_BUTTON_CROSS) != 0 :
        ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown);
    const bool newCross = physical.connected ? (physical.pressed & ORBIS_PAD_BUTTON_CROSS) != 0 :
        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown,false);
    const bool backPressed = physical.connected ? (physical.pressed & ORBIS_PAD_BUTTON_CIRCLE) != 0 :
        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false) || ImGui::IsKeyPressed(ImGuiKey_Escape,false);
#else
    const bool heldCross=ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown);
    const bool newCross=ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown,false);
    const bool backPressed=ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false) || ImGui::IsKeyPressed(ImGuiKey_Escape,false);
#endif
    if (!heldCross || newCross) padCrossHandled_=false;
    // ConsolePort's own interface cursor walks the panels (its CP_L_* keys).
    if(consolePortActive_){
#ifdef WOWEE_PS4
        platform::ps4::setInputMenuNavigation(platform::ps4::MenuOwner::FrameXml,false);
#endif
        return false;
    }
    auto* root=ready()?panel(engine_->widgets()):nullptr;
#ifdef WOWEE_PS4
    platform::ps4::setInputMenuNavigation(platform::ps4::MenuOwner::FrameXml,root!=nullptr);
#endif
    if(!root){focus_=0;navigationRoot_=0;return false;}
#ifdef WOWEE_PS4
    if(platform::ps4::keyboardCapturesInput() || (platform::ps4::inputTextFocus() && !backPressed))return false;
#endif
    const auto rootId=root->id;
    // Read before anything can run Lua: the tree owns a vector and a callback
    // reallocating it leaves this pointer dangling. A modal owns the pad
    // outright - the delete confirmation this file raises is one, and its Yes
    // has to stay reachable rather than being read as another press to let go.
    const bool modalRoot=ui::padModalPanel(root->name);
    const bool rootChanged=navigationRoot_!=rootId;
    navigationRoot_=rootId;
    if(modalRoot || root->name=="LootFrame")padFocus_.clear();
    auto& tree=engine_->widgets();const auto& io=ImGui::GetIO();
    if(rootChanged){
        focus_=0;
        if (root->name.starts_with("ContainerFrame")) {
            for (const auto* part : tree.drawOrder()) {
                if (!part || (part->text!="Cancel" && part->text!="CANCEL")) continue;
                const auto* owner=tree.get(part->parent);
                LOG_INFO("[PAD_UI] bag overlay control=",owner?owner->name:part->name,
                         " pos=",part->left,",",part->bottom);
            }
        }
        // A press opening a dialog belongs to the preceding screen. Keep it
        // consumed through release so holding Cross cannot accept the quest.
        if(heldCross)padCrossHandled_=true;
        engine_->dispatchMouse(-1,-1,io.DisplaySize.y,{false,false,false});
        if(!ready())return true;
    }
    // Carrying makes the action bars part of the open panel's navigation space.
    // They are not descendants of it, so without this the D-pad could never
    // leave the spellbook and a spell picked up there had nowhere to go. Only
    // while carrying: with an empty cursor the bars belong to their own lane,
    // where a shoulder press selects them and Square casts. And never under a
    // modal, which owns the pad outright - see modalRoot.
    const bool holding=carrying(engine_) && !modalRoot;
    const auto controlPoint=[&](const ui::Widget* w){
        return ui::padControlPoint(tree,w,io.DisplaySize.x/tree.uiScale(),io.DisplaySize.y/tree.uiScale());
    };
    const auto eligible=[&](const ui::Widget* w){
        // Reject non-controls before walking ancestors in a large FrameXML tree.
        if(!w || !w->visible || !w->enabled || !w->mouseEnabled || w->alpha<=.001f)return false;
        if(w->objectType!="Button" && w->objectType!="CheckButton" &&
           w->objectType!="Slider" && w->objectType!="EditBox")return false;
        const auto* active=tree.get(rootId);
        return w && active && ui::padPanelAllows(tree,*active,*w,
            holding && padPickupTargetForName(w->name).kind==PadPickupTarget::Kind::Action) && controlPoint(w).has_value();
    };
    // one dump per panel per session of the live tree's eligible controls, for the pad walk test
    // (ui/framexml_pad_tree_dump.hpp); only when WOWEE_PAD_TREE_DUMP_DIR names a directory.
    if(rootChanged){
        static const char* dumpDir=std::getenv("WOWEE_PAD_TREE_DUMP_DIR");
        static std::set<std::string> dumped;
        if(const auto* r=tree.get(rootId);dumpDir && *dumpDir && r && !r->name.empty() && dumped.insert(r->name).second){
            const std::string path=std::string(dumpDir)+"/"+r->name+".padtree";
            if(FILE* f=std::fopen(path.c_str(),"wb")){
                const std::string text=ui::padDumpPanel(tree,rootId,eligible);
                std::fwrite(text.data(),1,text.size(),f);std::fclose(f);
                LOG_INFO("[PAD_UI] dumped ",r->name," to ",path);
            }
        }
    }
    const ui::Widget* focused=tree.get(focus_);
    if(!eligible(focused)){
        // Buttons are containers whose child textures draw. drawOrder omits
        // those containers, so navigation must inspect the widget tree itself.
        focused=ui::padInitialControl(tree,rootId,eligible);
        if(focused && rootChanged)LOG_INFO("[PAD_UI] initial dialog focus=",focused->name);
    }
    int dx=0,dy=0;
    if(ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp))dy=1;
    if(ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown))dy=-1;
    if(ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft))dx=-1;
    if(ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight))dx=1;
    if(focused && focused->objectType=="Slider" && dx){
        auto* slider=tree.get(focused->id);
        const float step=slider->sliderStep>0?slider->sliderStep:(slider->barMax-slider->barMin)/100.f;
        const float value=std::clamp(slider->barValue+dx*step,slider->barMin,slider->barMax);
        const auto sliderId=slider->id;slider->barValue=value;
        engine_->callFrameScriptNumber(sliderId,"OnValueChanged",value);
        if (!ready()) return true;
        focused=tree.get(sliderId);if (!eligible(focused)) focused=nullptr;dx=0;
    }
    // the step is ui::padDirectionalStep (shared with tools/tests/framexml_pad_focus_walk_test.cpp).
    if(focused && (dx || dy))focused=ui::padDirectionalStep(tree,focused,dx,dy,eligible);
    focus_=focused?focused->id:0;
    if(backPressed){
        padFocus_.clear();
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceRight);
        ui::noteInterfaceConsumedKey(ImGuiKey_Escape);
        // Only dismiss the active panel. Closing every bag and quest window
        // at once loses the navigation context behind a modal dialog. Names
        // come exclusively from the fixed panel list above.
        const auto* active=tree.get(rootId);
        if(!modalRoot && focused)if(const auto* owner=ui::padOwningPanel(tree,focused))active=owner;
        const std::string name=active?active->name:std::string{};
        focus_=0;
        engine_->dispatchMouse(-1,-1,io.DisplaySize.y,{false,false,false});
        if (!ready()) return true;
        engine_->releaseMouseHover();
        if (ready() && !name.empty()) {
            if (!engine_->executeString(panelBackScript(name)))
                LOG_WARNING("[PAD_UI] Back failed panel=",name," ",engine_->lastError());
            else LOG_INFO("[PAD_UI] Back panel=",name);
        }
        return true;
    }
#ifdef WOWEE_PS4
    const auto& rawPad=platform::ps4::padState();
    if(focused && !rootChanged && !platform::ps4::keyboardCapturesInput() &&
       (rawPad.pressed&ORBIS_PAD_BUTTON_SQUARE) && !(rawPad.pressed&ORBIS_PAD_BUTTON_TRIANGLE) &&
       !ui::interfaceConsumedKey(ImGuiKey_GamepadFaceLeft)){
        const auto id=focused->id;
        activatePadControl(id);
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceLeft);
        LOG_INFO("[PAD_UI] Square panel control=",id);return true;
    }
#endif
    // Cross is the pad's own pick up / put down, ahead of the synthetic mouse
    // at the bottom of this function. Each of the three interface calls behind
    // padPickup already does both halves against the cursor, so the one button
    // lifts a bag stack, drops it into another slot swapping with whatever was
    // there, and puts a spell on a bar. Holding a left mouse button at the
    // control instead produced a drag nobody asked for and cancelled the
    // ordinary click, which is why the contract is explicit here.
    if(focused && !rootChanged && newCross && !padCrossHandled_ &&
       !ui::interfaceConsumedKey(ImGuiKey_GamepadFaceDown)){
        const auto target=padPickupTargetForName(focused->name);
        // Whether this control would take what is being carried: a bag item
        // goes into a bag slot or onto a bar, a spell only onto a bar.
        const bool accepts=target.kind==PadPickupTarget::Kind::Action ||
            (target.kind==PadPickupTarget::Kind::Container && carryingBagItem());
        const auto* activeRoot=ui::padOwningPanel(tree,focused);
        const bool inSlotWindow=activeRoot && padWindowBearsSlots(activeRoot->name);
        bool handled=false;
        if(holding && !accepts && target.kind!=PadPickupTarget::Kind::None){
            // A slot, but not one for this: a spellbook button cannot take an
            // item and a bag square cannot take a spell. The press is spent
            // rather than acted on, so a mis-aim costs nothing - which is what
            // the real client does, and is why it is not a drop.
            LOG_INFO("[PAD_UI] Cross on a slot that cannot take the carried entry; keeping it");
            handled=true;
        }else if(holding && !accepts && !inSlotWindow){
            // Genuinely out of the windows that deal in slots. That is what
            // letting go means - see padDropCarried.
            handled=padDropCarried();
        }else if(!holding && target.kind!=PadPickupTarget::Kind::None){
            const auto id=focused->id;const auto name=focused->name;
            padPickup(name);
            LOG_INFO("[PAD_UI] Cross picked up from control=",id);
            handled=true;
        }else if(accepts){
            const auto id=focused->id;const auto name=focused->name;
            padPickup(name);
            LOG_INFO("[PAD_UI] Cross put down on control=",id);
            handled=true;
        }
        // Anything else - a control that is not a slot, inside a window that
        // has some - keeps the click it always had, so the bag's own close
        // button still closes it while the player is carrying something.
        if(handled){
            padCrossHandled_=true;
            ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceDown);
            return true;
        }
    }
    // Shoulder scrolling uses the same clipped hit-test path as a real wheel.
    if(focused && ((ImGui::IsKeyPressed(ImGuiKey_GamepadL1) && !ui::interfaceConsumedKey(ImGuiKey_GamepadL1)) ||
                  (ImGui::IsKeyPressed(ImGuiKey_GamepadR1) && !ui::interfaceConsumedKey(ImGuiKey_GamepadR1)))) {
        const auto focusedId=focused->id;
        const auto point=controlPoint(focused);
        if(!point)return true;
        engine_->dispatchMouseWheel(point->x*tree.uiScale(),point->y*tree.uiScale(),
                                    ImGui::IsKeyPressed(ImGuiKey_GamepadL1)?1:-1);
        ui::noteInterfaceConsumedKey(ImGuiKey_GamepadL1);ui::noteInterfaceConsumedKey(ImGuiKey_GamepadR1);
        // OnMouseWheel can create/reparent/hide controls. WidgetTree owns a
        // vector, so the pointer from before a Lua callback may be dangling.
        if (!ready()) return true;
        focused=tree.get(focusedId);
        if (!eligible(focused)) {focus_=0;return true;}
    }
    if(!focused)return false;
    const float scale=tree.uiScale();
    drawPadFocus(*focused,tree,scale,io.DisplaySize.y);
    const auto point=controlPoint(focused);
    if(!point){focus_=0;return true;}
    const float centreX=point->x*scale;
    const float centreY=io.DisplaySize.y-point->y*scale;
    // Pointer mode still uses the real cursor; D-pad navigation chooses this control.
    // The press this frame may already have been spent on a pickup, in which
    // case the button must not also be held down here: a synthetic press at the
    // same control is exactly the accidental drag the contract above replaces.
#ifdef WOWEE_PS4
    if (physical.connected) {
        if (!rootChanged && !padCrossHandled_ && newCross &&
            !ui::interfaceConsumedKey(ImGuiKey_GamepadFaceDown)) {
            padCrossHandled_=true;
            ui::noteInterfaceConsumedKey(ImGuiKey_GamepadFaceDown);
            engine_->dispatchMouse(centreX,centreY,io.DisplaySize.y,{false,false,false});
            if (ready()) engine_->dispatchMouse(centreX,centreY,io.DisplaySize.y,{true,false,false});
            if (ready()) engine_->dispatchMouse(centreX,centreY,io.DisplaySize.y,{false,false,false});
            return true;
        }
        // The mapped ImGui press can arrive a frame after the physical press.
        // Never turn it into a second click in the newly opened window.
        if (rootChanged || heldCross || padCrossHandled_ || ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown) ||
            ImGui::IsKeyReleased(ImGuiKey_GamepadFaceDown)) return true;
    }
#endif
    const bool crossReleased=ImGui::IsKeyReleased(ImGuiKey_GamepadFaceDown);
    const bool crossDown=!padCrossHandled_ && heldCross;
    if(!rootChanged && (crossDown || crossReleased || dx || dy)) {
        engine_->dispatchMouse(centreX,centreY,io.DisplaySize.y,
            {crossDown,false,false});return true;
    }
    // Do not let the generic mouse lane reuse the dialog-opening press.
    return rootChanged || padCrossHandled_;
}
}
