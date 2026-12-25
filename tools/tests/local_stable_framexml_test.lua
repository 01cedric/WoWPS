-- Actual production shim in vendored Lua5.1; authored widgets/owner tables.
assert(GetNextStableSlotCost()==999 and BuyStableSlot()=='online-buy' and ClosePetStables()=='online-close')
local calls={}
__WoWPSLocalCommand=function(name,id,count)calls[#calls+1]={name,id,count};return true end
local function widget()return {shown=false,enabled=false,Show=function(s)s.shown=true end,
    Hide=function(s)s.shown=false end,Enable=function(s)s.enabled=true end,Disable=function(s)s.enabled=false end}end
PetStablePurchaseButton=widget();PetStableCostMoneyFrame=widget();PetStableCostLabel=widget();PetStableSlotText=widget()
-- Model the native PetStable_Update money consumer and its zero-cost Enable.
local updates=0;local displayed
PetStable_Update=function()
    updates=updates+1;displayed=GetNextStableSlotCost();assert(type(displayed)=='number')
    PetStablePurchaseButton:Show();PetStablePurchaseButton:Enable()
    PetStableCostMoneyFrame:Show();PetStableCostLabel:Show();PetStableSlotText:Show()
end
__WoWPSLocal={money=500,stable={open=true,slots=1,priceKnown=true,price=150,pets={
    {petNumber=1,name='Active',level=80,active=true},
    {petNumber=2,name=string.rep('S',65535),level=79,active=false},
    {petNumber=3,name='Stored second',level=78,active=false}}}}
local s=__WoWPSLocal.stable
assert(IsAtStableMaster() and GetNumStableSlots()==1 and GetNumStablePets()==2)
local icon,name,level,family,talent=GetStablePetInfo(0)
assert(icon and name=='Active' and level==80 and family=='' and talent=='')
icon,name,level=GetStablePetInfo(1);assert(icon and #name==65535 and level==79)
icon,name=GetStablePetInfo(2);assert(icon and name=='Stored second')
for _,slot in ipairs({-1,5,.5,'bad',math.huge,0/0})do assert(GetStablePetInfo(slot)==nil)end
assert(GetStablePetInfo(3)==nil and GetStablePetInfo(nil)==nil)
WoWPS_LocalStableUpdate();assert(updates==1 and displayed==150 and PetStableCostMoneyFrame.shown)
assert(BuyStableSlot() and #calls==1 and calls[1][1]=='stable_buy')
__WoWPSLocal.money=149;assert(BuyStableSlot()==false and #calls==1)
__WoWPSLocal.money=150;assert(BuyStableSlot() and #calls==2)
s.price=0;__WoWPSLocal.money=0
WoWPS_LocalStableUpdate();assert(displayed==0 and PetStableCostMoneyFrame.shown and PetStablePurchaseButton.enabled)
assert(BuyStableSlot() and #calls==3)
s.priceKnown=false;s.price=nil
WoWPS_LocalStableUpdate();assert(displayed==0 and not PetStableCostMoneyFrame.shown and
    not PetStablePurchaseButton.shown and not PetStablePurchaseButton.enabled)
assert(BuyStableSlot()==false and #calls==3)
s.priceKnown=true;s.price=0;s.slots=4
WoWPS_LocalStableUpdate();assert(not PetStablePurchaseButton.shown and BuyStableSlot()==false and #calls==3)
s.open=false;s.slots=1
assert(not IsAtStableMaster() and GetNumStableSlots()==0 and GetNumStablePets()==0 and GetStablePetInfo(0)==nil)
assert(BuyStableSlot()==false and ClosePetStables() and calls[4][1]=='stable_close')
__WoWPSLocal=nil
assert(GetNextStableSlotCost()==999 and GetNumStableSlots()==2 and GetNumStablePets()==1 and
    IsAtStableMaster() and GetStablePetInfo(0)=='online-icon' and BuyStableSlot()=='online-buy' and ClosePetStables()=='online-close')
print('PASS actual local stable Lua shim: source-priority rows/long names, paid/free/missing/max4/insufficient/closed purchase gates, missing prices hidden after native numeric-consumer update, exact commands and connected fallbacks; authored UI harness, not installed window or C++ bridge runtime acceptance')
