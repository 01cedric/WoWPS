#include "addons/local_framexml_lua.hpp"
#include "addons/local_merchant_framexml_lua.hpp"
#include "addons/local_services_framexml_lua.hpp"
#include "addons/local_stable_framexml_lua.hpp"
#include <cstdio>
#include "addons/panel_back.hpp"
#include "ui/local_game_menu_lua.hpp"
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
int main(int argc,char**argv){
    if(argc!=2&&argc!=3)return 2;
    auto* L=luaL_newstate();luaL_openlibs(L);
    const char* setup="Quit=function()return 'online-quit' end;UnitName=function()return 'Online' end; UseContainerItem=function()return 'online-use' end; CastSpellByName=function()return 'online-cast' end;GetContainerNumSlots=function()return 7 end;GetNextStableSlotCost=function()return 999 end;BuyStableSlot=function()return 'online-buy' end;ClosePetStables=function()return 'online-close' end;GetStablePetInfo=function()return 'online-icon' end;GetNumStableSlots=function()return 2 end;GetNumStablePets=function()return 1 end;IsAtStableMaster=function()return true end";
    if(luaL_dostring(L,setup)||luaL_dostring(L,wowee::addons::kLocalFrameXmlLua)||luaL_dostring(L,wowee::addons::kLocalMerchantFrameXmlLua)||luaL_dostring(L,wowee::addons::kLocalServicesFrameXmlLua)||luaL_dostring(L,wowee::addons::kLocalStableFrameXmlLua)||luaL_dofile(L,argv[1])||(argc==3&&luaL_dofile(L,argv[2]))){
        std::fprintf(stderr,"FAIL services Lua: %s\n",lua_tostring(L,-1));lua_close(L);return 1;
    }
    auto run=[&](const std::string& chunk){
        if(luaL_dostring(L,chunk.c_str())) {
            std::fprintf(stderr,"FAIL panel or spellbook %s\n",lua_tostring(L,-1));
            return false;
        }
        return true;
    };
    using wowee::addons::panelBackScript;
    const bool ok=run(R"lua(
__WoWPSLocal={spells={{id=12,name='One',rank='I'},{id=19,name='Two',rank='II'}},
 spellTabs={{name='General',count=1},{name='Class',count=1}}}
local n,_,off,count,hi,hicount=GetSpellTabInfo(2)
assert(GetNumSpellTabs()==2 and n=='Class' and off==1 and count==1 and hi==1 and hicount==1)
local kind,id=GetSpellBookItemInfo(hi+1,'spell')
local label,rank=GetSpellBookItemName(hi+1,'spell')
assert(kind=='SPELL' and id==19 and label==GetSpellName(2,'spell') and rank=='II')
assert(GetSpellBookItemName(3,'spell')==nil)
function mock() return {shown=true,IsShown=function(f)return f.shown end,
 Hide=function(f) f.shown=false end} end
local function frame()
    local f=mock()
    f.Show=function(self) self.shown=true end
    f.SetPoint=function() end
    f.SetText=function(self,v) self.text=v end
    return f
end
local label=frame()
UIParent={CreateFontString=function() return label end}
LFDDungeonReadyPopup=frame()
LFDDungeonReadyDialog=frame()
LFDDungeonReadyDialog:Hide()
LFDDungeonReadyPopup:Hide()
local calls=0
function GetLFGProposal() return true,6,262,'Random Heroic','','TANK',false end
function StaticPopupSpecial_Show(f) calls=calls+1 f:Show() end
function StaticPopupSpecial_Hide(f) f:Hide() end
function LFDDungeonReadyPopup_Update() LFDDungeonReadyDialog:Show() end
LFDQueueFrameRandomScrollFrameScrollBackground=frame()
LFDQueueFrameRandomScrollFrameChildFrame=frame()
WoWPS_LocalFinderUpdate(123,0)
WoWPS_LocalFinderUpdate(123,0)
assert(calls==1 and LFDDungeonReadyPopup.shown and LFDDungeonReadyDialog.shown)
assert(not LFDQueueFrameRandomScrollFrameScrollBackground.shown and LFDQueueFrameRandomScrollFrameChildFrame.shown)
WoWPS_LocalFinderUpdate(0,30)
assert(not LFDDungeonReadyPopup.shown and label.shown and label.text:match('30 seconds$'))
WoWPS_LocalFinderUpdate(0,1)
assert(label.text:match('1 second$'))
WoWPS_LocalFinderUpdate(0,0)
assert(not label.shown)
declined=0
function RejectProposal() declined=declined+1 end
LFDDungeonReadyDialog:Show()
HelpFrame=mock()
ContainerFrame1=mock()
HideUIPanel=function() end
StaticPopup1=mock()
StaticPopup1.which='TEST'
called=0
StaticPopupDialogs={TEST={OnCancel=function(f,data,reason) assert(reason=='clicked') called=called+1 end}}
)lua") && run(panelBackScript("LFDDungeonReadyDialog")) &&
        run("assert(declined==1)") && run(panelBackScript("StaticPopup1")) &&
        run("assert(not StaticPopup1.shown and called==1 and HelpFrame.shown and ContainerFrame1.shown)") &&
        run(panelBackScript("HelpFrame")) &&
        run("assert(not HelpFrame.shown and ContainerFrame1.shown) StaticPopup1.shown=true StaticPopupDialogs.TEST.noCancelOnEscape=true") &&
        run(panelBackScript("StaticPopup1")) &&
        run("assert(StaticPopup1.shown and called==1) StaticPopupDialogs.TEST.noCancelOnEscape=nil; StaticPopupDialogs.TEST.OnCancel=function(f) f.which='NEXT' end") &&
        run(panelBackScript("StaticPopup1")) &&
        run("assert(StaticPopup1.shown and StaticPopup1.which=='NEXT')");
    const bool pets=run(R"lua(
local calls={}
__WoWPSLocalCommand=function(k,id) calls[#calls+1]=k..':'..id;return true end
__WoWPSLocal={time=22,spells={
 {id=40,name='Ride',mountDisplay=450,mountCreature=77,icon='pony'},
 {id=18,name='Zed',companionEntry=25,cooldown=2},
 {id=19,name='Abe',companionEntry=22},
 {id=20,name='Bolt'}},mountedSpell=40,critter=22,controlledPet=true,hunterPet=true}
assert(GetNumCompanions('MOUNT')==1 and GetNumCompanions('CRITTER')==2)
local entry,name,spell,icon,on=GetCompanionInfo('MOUNT',1)
assert(entry==77 and spell==40 and icon=='pony' and on)
assert(GetCompanionInfo('CRITTER',1)==22 and not GetCompanionInfo('CRITTER',3))
local start,d=GetCompanionCooldown('CRITTER',2);assert(start==22 and d==2)
assert(select(2,HasPetUI()))
CallCompanion('MOUNT',1);DismissCompanion('MOUNT');CallCompanion('CRITTER',2);DismissCompanion('CRITTER')
CallCompanion('INVALID',1);CallCompanion('CRITTER',3)
assert(table.concat(calls,',')=='cast:40,dismount:0,cast:18,cast:19')
local function widget()
 local w={visible=true}
 function w:Hide() self.visible=false end
 function w:Show() self.visible=true end
 function w:IsVisible() return self.visible end
 function w:SetPoint() end
 function w:ClearAllPoints() end
 function w:SetText(t)self.text=t end
 function w:Disable()self.disabled=true end
 function w:Enable()self.disabled=false end
 function w:SetCreature(id)self.model=id end
 return w
end
for _,n in ipairs({'PetPaperDollFrame','PetPaperDollFrameCompanionFrame','PetPaperDollFramePetFrame',
 'CharacterFrameTab2','CharacterFrameTab3','CompanionModelFrame','CompanionSummonButton','CompanionSelectedName',
 'CompanionNextPageButton','CompanionPrevPageButton','PetNameText','PetPaperDollFrameTab1','PetPaperDollFrameTab2','PetPaperDollFrameTab3'}) do _G[n]=widget() end
function PanelTemplates_SelectTab()end
function PanelTemplates_DeselectTab()end
function PetPaperDollFrame_UpdateTabs()end
function PetPaperDollFrame_UpdateIsAvailable()end
function PetPaperDollFrame_SetTab(i)
 PetPaperDollFrame.selectedTab=i
 if i==3 then PetPaperDollFrameCompanionFrame.mode='MOUNT';CompanionModelFrame:SetCreature(77) end
end
local learned=__WoWPSLocal
__WoWPSLocal={spells={}}
WoWPS_LocalPetPanel(2)
assert(PetPaperDollFrame.selectedTab==2 and CompanionSummonButton.disabled and not CompanionModelFrame.visible)
assert(GetNumCompanions('CRITTER')==0 and not HasPetUI())
WoWPS_LocalPetPanel(3)
assert(PetPaperDollFrame.selectedTab==3 and not PetPaperDollFrame.hidden)
__WoWPSLocal=learned;WoWPS_LocalPetPanel(3)
assert(CompanionModelFrame.visible and CompanionModelFrame.model==450 and not CompanionSummonButton.disabled)
local base=#calls
Quit();Logout();ForceQuit();ForceLogout()
assert(#calls==base+4)
for n=1,4 do assert(calls[base+n]=='logout:0') end
__WoWPSLocal=nil
assert(Quit()=='online-quit')
CompanionModelFrame:SetCreature(77);assert(CompanionModelFrame.model==77)
)lua");
    const auto menu=wowee::ui::kToggleLocalGameMenuLua;
    const bool navigation=!luaL_dostring(L,R"lua(
GameMenuFrame={visible=false,IsShown=function(self)return self.visible end}
function ShowUIPanel(f)f.visible=true end
function HideUIPanel(f)f.visible=false end
)lua") && !luaL_dostring(L,menu) && !luaL_dostring(L,"assert(GameMenuFrame:IsShown())")
       && !luaL_dostring(L,menu) && !luaL_dostring(L,"assert(not GameMenuFrame:IsShown())");
    lua_close(L);
    if(!ok||!pets||!navigation)return 1;
    std::puts("PASS local menu toggle, local exit to title, online delegation");
    std::puts("PASS local spellbook slots, support back, popup cancellation, protected and replacement dialogs");
}
