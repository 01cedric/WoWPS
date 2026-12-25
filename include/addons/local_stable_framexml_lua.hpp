#pragma once
namespace wowee::addons {
inline constexpr const char* kLocalStableFrameXmlLua=R"lua(
-- The original 3.3.5 PetStable.lua owns layout and selection. Only the
-- admitted owner snapshot is exposed; absent prices are never a free offer.
local function state() return __WoWPSLocal end
local function stable() local s=state();return s and s.stable end
local function wrap(name,fn)
    local previous=rawget(_G,name)
    _G[name]=function(...) if state() then return fn(...) end
        if type(previous)=='function' then return previous(...) end end
end
local function row(slot)
    local s=stable()
    if not s or not s.open or type(slot)~='number' or slot%1~=0 or slot<0 or slot>4 then return end
    local index=0
    for _,v in ipairs(s.pets or {})do
        if v.active and slot==0 then return v end
        if not v.active then index=index+1;if index==slot then return v end end
    end
end
wrap('GetStablePetInfo',function(slot)
    local v=row(slot);if not v then return end
    return 'Interface\\Icons\\Ability_Hunter_BeastTaming',v.name,v.level,'',''
end)
wrap('GetNumStablePets',function()
    local s=stable();local n=0;if s and s.open then
        for _,v in ipairs(s.pets or {})do if not v.active then n=n+1 end end end
    return n
end)
wrap('GetNumStableSlots',function()local s=stable();return s and s.open and s.slots or 0 end)
wrap('IsAtStableMaster',function()local s=stable();return not not(s and s.open) end)
wrap('GetNextStableSlotCost',function()
    local s=stable();return s and s.open and s.priceKnown and s.price or 0
end)
wrap('BuyStableSlot',function()
    local s=stable();local owner=state()
    if not s or not s.open or not s.priceKnown or s.slots>=4 or owner.money<s.price then return false end
    return __WoWPSLocalCommand('stable_buy',0,0)
end)
wrap('ClosePetStables',function()return __WoWPSLocalCommand('stable_close',0,0)end)
-- 4.1037 PickupStablePet/ClickStablePet: a pet picked up from the active slot (0) and dropped on a stable slot is
-- CMSG_STABLE_PET (the authority takes the first free slot); one from a stable slot dropped on 0 CMSG_UNSTABLE_PET.
local picked
wrap('PickupStablePet',function(slot) if row(slot) then picked=slot end end)
do
    local select=rawget(_G,'ClickStablePet')
    _G.ClickStablePet=function(slot,...)
        if state() and picked~=nil and type(slot)=='number' and picked~=slot then
            local from=picked;picked=nil
            if from==0 and slot>=1 then return __WoWPSLocalCommand('stable_pet',0,0) end
            local v=row(from)
            if from>=1 and slot==0 and v then return __WoWPSLocalCommand('unstable_pet',v.petNumber,0) end
            return
        end
        picked=nil
        if type(select)=='function' then return select(slot,...) end
    end
end
-- MoneyFrame_Update requires a number. Its compatibility0 for unavailable
-- data must not be drawn or make the native purchase button actionable.
function WoWPS_LocalStableGuard()
    local s=stable();if not s then return end
    if not s.open or s.slots>=4 or not s.priceKnown then
        if PetStablePurchaseButton then PetStablePurchaseButton:Disable();PetStablePurchaseButton:Hide() end
        if PetStableCostMoneyFrame then PetStableCostMoneyFrame:Hide() end
        if PetStableCostLabel then PetStableCostLabel:Hide() end
        if PetStableSlotText then PetStableSlotText:Hide() end
    end
end
function WoWPS_LocalStableUpdate()
    if not state() then return end
    -- PetStable.lua may have been demand-loaded after bridge installation.
    if type(PetStable_Update)=='function' then PetStable_Update() end
    WoWPS_LocalStableGuard()
end
)lua";
}
