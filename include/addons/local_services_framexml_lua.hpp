#pragma once
namespace wowee::addons {
inline constexpr const char* kLocalServicesFrameXmlLua=R"lua(
-- Only touch the scroll bar's translucent backing. Its scroll child owns
-- the original reward text, icons, tooltips and currency controls.
local lastOffer, lastSecond, returnLabel = 0, 0
function WoWPS_LocalFinderUpdate(offer,seconds)
    local bg=rawget(_G,'LFDQueueFrameRandomScrollFrameScrollBackground')
    if bg and bg:IsShown() then bg:Hide() end

    local popup=rawget(_G,'LFDDungeonReadyPopup')
    local dialog=rawget(_G,'LFDDungeonReadyDialog')
    if offer>0 and popup and dialog then
        local exists,_,id,name,_,_,answered=GetLFGProposal()
        if exists and not answered then
            if not popup:IsShown() or not dialog:IsShown() then
                local update=rawget(_G,'LFDDungeonReadyPopup_Update')
                if update then pcall(update) end
                if not dialog:IsShown() then
                    local status=rawget(_G,'LFDDungeonReadyStatus')
                    if status then status:Hide() end
                    if dialog.label and name and name~='' then dialog.label:SetText(name) end
                    dialog:Show()
                end
                if not popup:IsShown() then
                    popup.dungeonID=id
                    local show=rawget(_G,'StaticPopupSpecial_Show')
                    if show then pcall(show,popup) end
                    if not popup:IsShown() then popup:Show() end
                end
            end
            if lastOffer~=offer then
                if popup.Raise then popup:Raise() end
                lastOffer=offer
            end
        end
    elseif lastOffer~=0 then
        lastOffer=0
        if popup and popup:IsShown() then
            local hide=rawget(_G,'StaticPopupSpecial_Hide')
            if hide then pcall(hide,popup) end
            if popup:IsShown() then popup:Hide() end
        end
    end

    if seconds==lastSecond then return end
    if seconds>0 then
        if not returnLabel then
            returnLabel=UIParent:CreateFontString(nil,'OVERLAY','GameFontNormalLarge')
            returnLabel:SetPoint('TOP',UIParent,'TOP',0,-128)
        end
        returnLabel:SetText('Dungeon complete. Returning in '..seconds..(seconds==1 and ' second' or ' seconds'))
        returnLabel:Show()
    elseif returnLabel then returnLabel:Hide() end
    lastSecond=seconds
end

local function state() return __WoWPSLocal end
local enchantRecipe -- 4.983 the enchanting recipe waiting for its item target
local function wrap(name,fn)
    local previous=rawget(_G,name)
    _G[name]=function(...) if state() then return fn(previous,...) end
        if type(previous)=='function' then return previous(...) end end
end
local function cmd(name,id,count,...) return __WoWPSLocalCommand(name,id or 0,count or 0,...) end
-- `item(0, cell)` is an inventory cell (1-160, the backpack's then the bags'), `item(-1, i)` a bank slot.
-- 4.1004 an API's (container, slot) of the backpack or a bag becomes (0, cell) through cellOf.
local function item(b,i) local s=state();local bag=b==0 and s.bags or b==-1 and s.bank;return bag and bag[i] or nil end
local function cellOf(b,i)
    if b==-1 then return -1,i end
    -- 4.1006 a bank bag (containers 5-11): bank index 29 + (bag - 5) * 36 + slot - 1.
    if type(b)=='number' and b>=5 and b<=11 and type(i)=='number' and i%1==0 and i>=1 then
        local c=state().bankContainers and state().bankContainers[b-4]
        if c and i<=c.slots then return -1,28+(b-5)*36+i end;return nil
    end
    local cell=WoWPS_BagCell and WoWPS_BagCell(b,i);if cell then return 0,cell end
end
local function isInventory(b) return type(b)=='number' and ((b>=0 and b<=4) or b==-2) end
local function link(v) return v and ('|cffffffff|Hitem:'..v.id..':0:0:0:0:0:0:0|h['..v.name..']|h|r') end
-- A bank pickup reserves no item and changes no owner data. The authority
-- commits the entire move on drop; cancelling can never delete an item.
local cursor
local previousPickup=rawget(_G,'PickupContainerItem')
local function composingMail() return SendMailFrame and SendMailFrame.IsShown and SendMailFrame:IsShown() end
local function bagManagement()
    local s=state();return s and not composingMail() and not (s.merchant and s.merchant.open) and not (s.social and s.social.trade and s.social.trade.state==2)
end
local function clearBankCursor()
    cursor=nil
    if __WoWPSLocalBankCursorIcon then __WoWPSLocalBankCursorIcon('') end
end
local function held()
    local s=state()
    if cursor and cursor.bankBagSlot then -- 4.1006 a bag picked up from a bank bag slot
        local b=s and s.bankContainers and s.bankContainers[cursor.bankBagSlot]
        if not b or b.id~=cursor.id or s.bankOwner~=cursor.owner or not s.bankOpen then clearBankCursor() end
        return cursor
    end
    if cursor and cursor.bagSlot then -- 4.1004 a bag picked up from its bag slot
        local b=s and s.containers and s.containers[cursor.bagSlot]
        if not b or b.id~=cursor.id or s.bankOwner~=cursor.owner then clearBankCursor() end
        return cursor
    end
    if cursor then
        local v=s and item(cursor.bag,cursor.slot)
        if not s or (cursor.bank and (not s.bankOpen or s.bankNpc~=cursor.npc)) or s.bankOwner~=cursor.owner or
           not v or v.id~=cursor.id or v.count~=cursor.sourceCount then clearBankCursor() end
    end
    return cursor
end
local previousClear=ClearCursor
function ClearCursor(...) clearBankCursor();if previousClear then return previousClear(...) end end
wrap('GetCursorInfo',function(old,...)
    local c=held();if c then return 'item',c.id,c.link end
    if old then return old(...) end
end)
wrap('CursorHasItem',function(old,...)if held() then return true end;if old then return old(...) end;return false end)
local function transfer(b,i,count)
    if not state().bankOpen or (b~=0 and b~=-1) then return false end
    local v=item(b,i);if not v then return false end
    if b==-1 then return cmd('bank_withdraw',i,count or v.count,v.id,v.count) end
    return cmd('bank_deposit_from_slot',i,count or v.count,v.id,v.count)
end
local function pickBank(i,count)
    if not state().bankOpen or type(i)~='number' or i%1~=0 or i<1 or i>280 then return false end
    local c=held();local v=item(-1,i)
    if c and (c.bagSlot or c.bankBagSlot) then ClearCursor();return false end
    if c then
        if c.bag==-1 and c.slot==i then ClearCursor();return true end
        local amount=c.count
        if v and v.id==c.id then amount=math.min(amount,(v.maxStack or 65535)-v.count) end
        if amount<=0 then return false end
        local ok=cmd(c.bag==0 and 'bank_deposit_slot' or 'bank_move',c.slot,amount,i,c.id,v and v.id or 0,c.sourceCount,v and v.count or 0)
        if ok then ClearCursor() end
        return ok
    end
    if not v then return false end
    count=count or v.count
    if type(count)~='number' or count%1~=0 or count<1 or count>v.count then return false end
    ClearCursor()
    cursor={bag=-1,slot=i,id=v.id,count=count,sourceCount=v.count,link=link(v),owner=state().bankOwner,npc=state().bankNpc,bank=true}
    if __WoWPSLocalBankCursorIcon then __WoWPSLocalBankCursorIcon(v.icon) end
    return true
end
local function dropInBag()
    local c=held();if not c or c.bag~=-1 then return false end
    local ok=cmd('bank_withdraw',c.slot,c.count,c.id,c.sourceCount)
    if ok then ClearCursor() end
    return ok
end
local function pickBag(i,count)
    if not bagManagement() or type(i)~='number' or i%1~=0 or i<1 or i>192 then return false end
    local c=held()
    if c and c.bagSlot then local k=c.bagSlot;ClearCursor();return cmd('bag_unequip',k-1,i) end -- 4.1004 the bag into this cell
    if c and c.bankBagSlot then local k=c.bankBagSlot;ClearCursor();return cmd('bank_bag_unequip',k-1,i) end -- 4.1006
    if c then
        if c.bag==0 and c.slot==i then ClearCursor();return true end
        local v=item(0,i);local amount=c.count
        if v and v.id==c.id then amount=math.min(amount,(v.maxStack or 65535)-v.count) end
        if amount<=0 then return false end
        local ok=cmd(c.bag==-1 and 'bank_withdraw_slot' or 'bag_move',c.slot,amount,i,c.id,v and v.id or 0,c.sourceCount,v and v.count or 0)
        if ok then ClearCursor() end;return ok
    end
    local v=item(0,i);if not v then return false end
    count=count or v.count
    if type(count)~='number' or count%1~=0 or count<1 or count>v.count then return false end
    ClearCursor()
    cursor={bag=0,slot=i,id=v.id,count=count,sourceCount=v.count,link=link(v),owner=state().bankOwner,npc=state().bankNpc,bank=state().bankOpen}
    if __WoWPSLocalBankCursorIcon then __WoWPSLocalBankCursorIcon(v.icon) end
    return true
end
local function bankBag(b)return type(b)=='number' and b>=5 and b<=11 and state().bankContainers and state().bankContainers[b-4] end
wrap('GetContainerNumSlots',function(old,b)if b==-1 then return 28 end;if type(b)=='number' and b>=5 and b<=11 then local c=bankBag(b);return c and c.slots or 0 end;if old then return old(b) end;return 0 end)
wrap('GetContainerNumFreeSlots',function(old,b)
    if b==-1 then local free=0;for i=1,28 do if not state().bank[i] then free=free+1 end end;return free,0 end
    if type(b)=='number' and b>=5 and b<=11 then local c=bankBag(b);if not c then return 0,0 end
        local free=0;for i=1,c.slots do if not state().bank[28+(b-5)*36+i] then free=free+1 end end;return free,c.family or 0 end
    if old then return old(b) end;return 0,0
end)
wrap('GetBagName',function(old,b)if type(b)=='number' and b>=5 and b<=11 then local c=bankBag(b);return c and c.name or nil end;if old then return old(b) end end)
wrap('GetContainerItemInfo',function(_,b,i)local cb,ci=cellOf(b,i);local v=cb and item(cb,ci);if v then local c=held();return v.icon,v.count,c and c.bag==cb and c.slot==ci or false,1,false,false,link(v) end end)
wrap('GetContainerItemLink',function(_,b,i)local cb,ci=cellOf(b,i);return cb and link(item(cb,ci))end)
wrap('GetContainerItemID',function(_,b,i)local cb,ci=cellOf(b,i);local v=cb and item(cb,ci);return v and v.id end)
wrap('UseContainerItem',function(old,b,i,...)local cb,ci=cellOf(b,i)
    if cb==0 and composingMail() then ClearCursor();return cmd('mail_attach',ci) end;if cb and state().bankOpen then ClearCursor();return transfer(cb,ci) end;if old then return old(b,i,...) end end)
-- 4.976 DeleteCursorItem of a held backpack stack (the confirmation popup's answer): the cell's
-- picked count, checked against the stack the cursor took.
wrap('DeleteCursorItem',function(old,...)
    local c=held()
    if c then
        if c.bag~=0 then ClearCursor();return false end
        local ok=cmd('bag_destroy',c.slot,c.count,c.id,c.sourceCount);ClearCursor();return ok
    end
    if old then return old(...) end
end)
wrap('PickupContainerItem',function(old,b,i)local cb,ci=cellOf(b,i)
    if cb==0 and enchantRecipe then local id=enchantRecipe;enchantRecipe=nil;return cmd('craft_enchant',id,100+ci) end
    if cb==-1 and state().bankOpen then return pickBank(ci) end;if cb==0 and bagManagement() then return pickBag(ci) end;if old then return old(b,i) end end)
wrap('SplitContainerItem',function(old,b,i,count)local cb,ci=cellOf(b,i)
    if cb==-1 and state().bankOpen then ClearCursor();return pickBank(ci,count) end;if cb==0 and bagManagement() then ClearCursor();return pickBag(ci,count) end;if old then return old(b,i,count) end end)
-- 4.1004 the bag bar (inventory slots 20-23): a bag held from a cell goes into the slot (Player::SwapItem), a bag
-- slot's own bag is picked up to be dropped into a cell.
local function bagSlotOf(inv) if type(inv)=='number' and inv>=20 and inv<=23 then return inv-19 end end
local function putInBagSlot(k)
    local c=held();if not c then return false end
    if c.bagSlot then ClearCursor();return false end
    local v=c.bag==0 and item(0,c.slot);if not v or not v.bag then return false end
    ClearCursor();return cmd('bag_equip',c.slot,k-1)
end
wrap('PutItemInBag',function(old,inv)local k=bagSlotOf(inv);if k then return putInBagSlot(k) end
    if state().bankOpen and type(inv)=='number' and inv>=68 and inv<=74 then return bankBagSlotClick(inv-67) end -- 4.1006
    if old then return old(inv) end;return false end)
wrap('PickupBagFromSlot',function(old,inv)
    local k=bagSlotOf(inv);if not k then if held() then ClearCursor();return false end;if old then return old(inv) end;return false end
    if held() then return putInBagSlot(k) end
    local b=state().containers[k];if not b then return false end
    cursor={bagSlot=k,id=b.id,count=1,sourceCount=1,link=link(b),owner=state().bankOwner}
    if __WoWPSLocalBankCursorIcon then __WoWPSLocalBankCursorIcon(b.icon) end
    return true
end)
wrap('ClickSendMailItem',function(old,i,...)local c=held();if c then if c.bag==0 and c.count==c.sourceCount and composingMail() then local ok=cmd('mail_attach',c.slot);if ok then ClearCursor() end;return ok end;return false end;if old then return old(i,...) end end)
wrap('AutoStoreBankItem',function(_,b,i)if held() then return dropInBag() end;local cb,ci=cellOf(b,i);return cb and transfer(cb,ci)end)
wrap('AutoBankItem',function(_,b,i)local cb,ci=cellOf(b,i);return cb and transfer(cb,ci)end)
wrap('CloseBankFrame',function()ClearCursor();return cmd('bank_close')end)
-- 4.1006 the bank's bag slots: how many are bought, the next one's BankBagSlotPrices.dbc price, buying it.
wrap('GetNumBankSlots',function()local n=state().bankBagSlots or 0;return n,n>=7 end)
wrap('GetBankSlotCost',function()return state().bankSlotCost or 0 end)
wrap('PurchaseSlot',function()return cmd('bank_buy_slot')end)
for _,name in ipairs({'GetInventoryItemTexture','GetInventoryItemCount','GetInventoryItemLink','GetInventoryItemID'}) do
    local api=name
    wrap(api,function(old,unit,slot,...)
        if unit=='player' and type(slot)=='number' and slot>=68 and slot<=74 then -- 4.1006 the bank's bag slots
            local v=state().bankContainers and state().bankContainers[slot-67]
            if api=='GetInventoryItemTexture' then return v and v.icon end
            if api=='GetInventoryItemLink' then return link(v) end
            if api=='GetInventoryItemID' then return v and v.id end
            return v and 1 or 0
        end
        if unit=='player' and type(slot)=='number' and slot>=20 and slot<=23 then -- 4.1004 the bag slots
            local v=state().containers[slot-19]
            if api=='GetInventoryItemTexture' then return v and v.icon end
            if api=='GetInventoryItemLink' then return link(v) end
            if api=='GetInventoryItemID' then return v and v.id end
            return v and 1 or 0
        end
        if unit=='player' and type(slot)=='number' and slot>=40 and slot<=67 then
            local v=state().bank[slot-39]
            if api=='GetInventoryItemTexture' then return v and v.icon end
            if api=='GetInventoryItemLink' then return link(v) end
            if api=='GetInventoryItemID' then return v and v.id end
            return v and v.count or 0
        end
        if old then return old(unit,slot,...)end
    end)
end
wrap('BankButtonIDToInvSlotID',function(_,i,isBag)return i+(isBag and 67 or 39) end)
-- 4.1006 a bank bag slot (inventory 68-74): a held bag goes in, an empty-handed click picks its bag up.
local function bankBagSlotClick(k)
    local c=held()
    if c then if c.bag==0 and not c.bagSlot and not c.bankBagSlot then local v=item(0,c.slot);if v and v.bag then ClearCursor();return cmd('bank_bag_equip',c.slot,k-1) end end
        ClearCursor();return false end
    local b=state().bankContainers and state().bankContainers[k];if not b then return false end
    cursor={bankBagSlot=k,id=b.id,count=1,sourceCount=1,link=link(b),owner=state().bankOwner}
    if __WoWPSLocalBankCursorIcon then __WoWPSLocalBankCursorIcon(b.icon) end
    return true
end
wrap('PickupInventoryItem',function(old,i,...)
    if state().bankOpen and type(i)=='number' and i>=68 and i<=74 then return bankBagSlotClick(i-67) end
    if state().bankOpen and type(i)=='number' and i>=40 and i<=67 then return pickBank(i-39) end
    if held() then ClearCursor();return false end
    if old then return old(i,...) end
end)
wrap('UseInventoryItem',function(old,i,...)
    if state().bankOpen and type(i)=='number' and i>=40 and i<=67 then ClearCursor();return transfer(-1,i-39) end
    if held() then ClearCursor();return false end
    if old then return old(i,...) end
end)
wrap('IsInventoryItemLocked',function(old,i,...)
    if type(i)=='number' and i>=40 and i<=67 then local c=held();return c and c.bag==-1 and c.slot==i-39 or false end
    if type(i)=='number' and i>=20 and i<=23 then local c=held();return c and c.bagSlot==i-19 or false end -- 4.1004
    if type(i)=='number' and i>=68 and i<=74 then local c=held();return c and c.bankBagSlot==i-67 or false end -- 4.1006
    if old then return old(i,...) end
end)
-- Switching cursor mode cancels a local bank reservation before the original
-- spell/action API can replace its icon. Dropping bank goods on action bars or
-- equipment does not fabricate an inventory item or issue connected packets.
for _,name in ipairs({'PickupSpell','PickupSpellBookItem','PickupAction','PickupMacro','PickupItem','PickupMerchantItem','PlaceAction','EquipCursorItem'}) do
    local api=name
    wrap(name,function(old,...)
        if api=='PlaceAction' then local c=held();if c and c.bag==0 and not c.bank and c.count==c.sourceCount and type(previousPickup)=='function' then local slot=c.slot;ClearCursor();previousPickup(0,slot);if old then return old(...) end;return false end end
        if held() then ClearCursor();return false end
        if old then return old(...) end
    end)
end
wrap('GetItemCount',function(_,id,includeBank)
    id=tonumber(id) or tonumber(tostring(id):match('item:(%d+)'));local total=0
    for _,v in pairs(state().bags)do if v.id==id then total=total+v.count end end
    if includeBank then for _,v in pairs(state().bank)do if v.id==id then total=total+v.count end end end
    return total
end)
function WoWPS_LocalBankActivate(name)
    if not state() then return false end
    local b=_G[name];if not b then return false end
    if name:match('^BankFrameItem%d+$') and state().bankOpen then pickBank(b:GetID());return true end
    if name:match('^ContainerFrame%d+Item%d+$')then local parent=b:GetParent();if parent and parent:GetID()==0 then
        if composingMail() then cmd('mail_attach',b:GetID());return true end
        if bagManagement() then pickBag(b:GetID());return true end
    end end
    return false
end
-- 2.40: the creature's own gossip options (gossip_menu_option rows the
-- authority admitted) come first, in the page's order; a gossip option goes
-- to the authority, a service option opens the local window for it. The
-- generic service rows below fill in only for a service the page has no
-- option of its own for.
local gossipIcons={[0]='gossip',[1]='vendor',[2]='taxi',[3]='trainer',[4]='gossip',[5]='gossip',[6]='banker',[7]='gossip',[8]='tabard',[9]='battlemaster',[10]='gossip'}
local gossipKinds={[3]='merchant_open',[5]='trainer_open',[8]='set_home',[9]='bank_open',[10]='petition_open',[11]='tabard_open',[13]='auction_open',[14]='stable_open',[16]='talents_reset'}
local function options()
    local s=state();local t={};local m=s.merchant;local covered={}
    for _,o in ipairs(s.gossipOptions or {})do
        if o.type~=4 then
            covered[o.type]=true
            t[#t+1]={o.text,gossipIcons[o.icon] or 'gossip',gossipKinds[o.type] or 'gossip_select',o.id,o}
        end
    end
    if m and (m.vendor or m.repair) and not covered[3] then t[#t+1]={'I would like to browse your goods.','vendor','merchant_open',0}end
    if s.flightMaster then
        if not s.taxiKnown then t[#t+1]={'Discover this flight point.','taxi','taxi_discover',0} end
        for _,f in ipairs(s.flights or {})do t[#t+1]={'Fly to '..f.name..' ('..f.cost..' copper).','taxi','taxi_fly',f.id}end
    end
    if s.banker and not covered[9] then t[#t+1]={'I would like to check my bank.','banker','bank_open',0}end
    if s.classTrainer and not covered[16] then t[#t+1]={'I wish to unlearn my talents.','trainer','talents_reset',0}end
    if s.trainer then
        if not covered[5] then t[#t+1]={'I would like some training.','trainer','trainer_open',0} end
        for _,skill in ipairs(s.professions)do if skill.id==s.trainerSkill then t[#t+1]={'Practice '..skill.name..'.','trainer','craft_open',skill.id}end end
    end
    if s.innkeeper and not covered[8] then t[#t+1]={'Make this inn your home.','innkeeper','set_home',0}end
    if s.petitioner and not covered[10] then t[#t+1]={'I would like to see the charters.','petition','petition_open',0}end
    if s.tabardDesigner and not covered[11] then t[#t+1]={'I want to create a guild crest.','tabard','tabard_open',0}end -- 4.1071
    return t
end
wrap('GetGossipOptions',function()local t={}for _,v in ipairs(options())do t[#t+1]=v[1];t[#t+1]=v[2]end;return unpack(t)end)
wrap('GetNumGossipOptions',function()return #options()end)
-- SelectGossipOption(index, text, confirmed): a priced option asks first
-- (GOSSIP_CONFIRM, answered with confirmed=true by the popup's Accept); a
-- service row of the page still tells the authority which option was taken.
local gossipConfirmation
local talentWipePending
wrap('SelectGossipOption',function(_,i,_text,confirmed)
    local v=options()[i];if not v then gossipConfirmation=nil;return false end
    local o=v[5]
    local s=state()
    if confirmed then
        local pending=gossipConfirmation;gossipConfirmation=nil
        if not pending or not o or pending.owner~=s.bankOwner or pending.npc~=(s.bankNpc or s.npcGuid) or
            pending.menu~=s.gossipMenu or pending.revision~=s.gossipRevision or pending.index~=i or
            pending.id~=o.id or pending.money~=(o.boxMoney or 0) or pending.text~=(o.boxText or '') then return false end
    elseif o and ((o.boxMoney or 0)>0 or (o.boxText or '')~='') then
        gossipConfirmation={owner=s.bankOwner,npc=s.bankNpc or s.npcGuid,menu=s.gossipMenu,revision=s.gossipRevision,
            index=i,id=o.id,money=o.boxMoney or 0,text=o.boxText or ''}
        local ok=cmd('gossip_confirm',o.id)
        if not ok then gossipConfirmation=nil end
        return ok
    else gossipConfirmation=nil end
    if o and v[3]~='gossip_select' and not cmd('gossip_select',o.id) then return false end
    -- 4.1008 the trainer's unlearn option answers MSG_TALENT_WIPE_CONFIRM: CONFIRM_TALENT_WIPE with the
    -- next reset's cost, and the popup's ConfirmTalentWipe resets.
    if v[3]=='talents_reset' then
        talentWipePending={owner=s.bankOwner,npc=s.bankNpc or s.npcGuid}
        if __WoWPSLocalSocialEvent then __WoWPSLocalSocialEvent('CONFIRM_TALENT_WIPE',tostring(s.talentResetCost or 0))end
        return true
    end
    return cmd(v[3],v[4])
end)
wrap('ConfirmTalentWipe',function()
    local s=state();local pending=talentWipePending;talentWipePending=nil
    if not pending or pending.owner~=s.bankOwner or pending.npc~=(s.bankNpc or s.npcGuid) then return end
    cmd('talents_reset',0)
end)
local skillSelection,skillOwner
local function skillRows()
    local s=state();local rows={};for _,p in ipairs(s.professions or {})do rows[#rows+1]=p end
    if (s.ridingSkill or 0)>0 then rows[#rows+1]={id=762,name='Riding',rank=s.ridingSkill,max=s.ridingSkill,primary=false}end
    for _,c in ipairs(s.combatSkills or {})do rows[#rows+1]={id=c.id,name=c.name,rank=c.rank,max=c.max,primary=false}end -- 4.1022
    return rows
end
wrap('UnitOnTaxi',function(_,unit)return unit=='player' and state().onTaxi==true end)
local function skillRow(i)
    if type(i)~='number' or i%1~=0 or i<1 then return nil end
    return skillRows()[i]
end
local function selectedSkill()
    local owner=state().bankOwner
    if owner~=skillOwner then skillOwner=owner;skillSelection=nil end
    local rows=skillRows()
    if skillSelection==nil and rows[1] then skillSelection=rows[1].id end
    for i,s in ipairs(rows)do if s.id==skillSelection then return i end end
    return 0
end
wrap('GetNumSkillLines',function()return #skillRows() end)
wrap('GetSkillLineInfo',function(_,i)
    local s=skillRow(i)
    -- SkillFrame OnLoad performs arithmetic even with no selected skill.
    -- Match the native API's empty row; nil costs suppress training branches
    -- (0 is true in Lua). Preserve the thirteenth description result too.
    if not s then return '',false,true,0,0,0,0,false,nil,nil,0,0,'' end
    return s.name,false,true,s.rank,0,0,s.max,s.primary==true,nil,nil,0,0,''
end)
wrap('GetSelectedSkill',function()return selectedSkill() end)
wrap('SetSelectedSkill',function(_,i)
    skillOwner=state().bankOwner
    local s=skillRow(i);skillSelection=s and s.id or false
end)
wrap('AbandonSkill',function(_,i)
    local s=skillRow(i==nil and selectedSkill() or i)
    if s and s.primary then return cmd('unlearn_profession',s.id)end
end)
wrap('CollapseSkillHeader',function()end);wrap('ExpandSkillHeader',function()end)
local trainerSelection=1
local function service(i)return state().training[i or trainerSelection]end
wrap('GetNumTrainerServices',function()return #state().training end)
wrap('GetTrainerServiceInfo',function(_,i)local s=service(i);if s then return s.name,'',s.available==false and 'unavailable' or 'available',false end end)
wrap('GetTrainerServiceCost',function(_,i)local s=service(i);return s and s.cost or 0 end)
wrap('GetTrainerServiceLevelReq',function(_,i)local s=service(i);return s and s.level or 0 end)
wrap('GetTrainerServiceSkillReq',function(_,i)local s=service(i);if s and s.skill and s.skill>0 then return s.skillName,s.skill,s.skillMet==true end end)
wrap('GetTrainerServiceAbilityReq',function()return nil end)
wrap('GetTrainerServiceDescription',function()return 'Learn this class ability, profession rank or recipe.' end)
wrap('GetTrainerServiceIcon',function()return 'Interface\\Icons\\INV_Misc_Book_09' end)
wrap('GetTrainerSelectionIndex',function()return trainerSelection end)
wrap('SelectTrainerService',function(_,i)trainerSelection=i end)
wrap('BuyTrainerService',function(_,i)local s=service(i);if s and s.available~=false then return cmd(s.action,s.id)end end)
wrap('CloseTrainer',function()return cmd('trainer_close')end)
wrap('GetTrainerGreetingText',function()return state().greeting or ''end)
wrap('IsTradeskillTrainer',function()local s=state();if s.tradeTrainer~=nil then return s.tradeTrainer end;return s.trainer end)
wrap('GetTrainerServiceTypeFilter',function()return 1 end)
wrap('SetTrainerServiceTypeFilter',function()end)
local recipeSelection=1
local function recipe(i)return state().recipes[i or recipeSelection]end
local function openProfession(name)
    for _,s in ipairs(state().professions)do if s.name:lower()==tostring(name):lower() or s.id==tonumber(name)then recipeSelection=1;return cmd('craft_open',s.id)end end
    return false
end
wrap('OpenTradeSkill',function(_,name)return openProfession(name)end)
wrap('CastSpellByName',function(old,name,...)
    if openProfession(name)then return true end
    if old then return old(name,...)end
end)
wrap('GetNumTradeSkills',function()return #state().recipes end)
wrap('GetTradeSkillInfo',function(_,i)local r=recipe(i);if r then return r.name,r.chance==1000 and 'optimal' or r.chance>500 and 'medium' or r.chance>0 and 'easy' or 'trivial',r.available,false,nil,1 end end)
wrap('GetTradeSkillIcon',function(_,i)local r=recipe(i);return r and r.icon end)
wrap('GetTradeSkillItemLink',function(_,i)local r=recipe(i);return r and ('item:'..r.itemId)end)
wrap('GetTradeSkillNumMade',function(_,i)local r=recipe(i);return r and r.made or 0,r and r.made or 0 end)
wrap('GetTradeSkillNumReagents',function(_,i)local r=recipe(i);return r and #r.reagents or 0 end)
wrap('GetTradeSkillReagentInfo',function(_,i,n)local r=recipe(i);local v=r and r.reagents[n];if v then return v.name,v.icon,v.need,v.have end end)
wrap('GetTradeSkillReagentItemLink',function(_,i,n)local r=recipe(i);local v=r and r.reagents[n];return v and ('item:'..v.id)end)
wrap('GetTradeSkillLine',function()for _,s in ipairs(state().professions)do if s.id==state().craftSkill then return s.name,s.rank,s.max end end;return '',0,0 end)
wrap('GetTradeSkillSelectionIndex',function()return recipeSelection end)
wrap('SelectTradeSkill',function(_,i)recipeSelection=i end)
-- 4.983 an enchanting recipe targets one of the caster's worn items (4.984 or a vellum): the cursor waits for the item.
wrap('DoTradeSkill',function(_,i,count)local r=recipe(i);if r and (not r.unavailable or r.unavailable=='') then
    if r.enchant then enchantRecipe=r.id;return true end
    return cmd('craft',r.id,count or 1)end end)
wrap('SpellIsTargeting',function(old,...)if enchantRecipe then return true end;if old then return old(...) end;return false end)
wrap('SpellCanTargetItem',function(old,...)if enchantRecipe then return true end;if old then return old(...) end;return false end)
wrap('SpellStopTargeting',function(old,...)enchantRecipe=nil;if old then return old(...) end end)
function WoWPS_TakeEnchantRecipe()local id=enchantRecipe;enchantRecipe=nil;return id end -- 4.1045 for the trade's slot 7
do
    local previous=rawget(_G,'PickupInventoryItem')
    _G.PickupInventoryItem=function(slot,...)
        if state() and enchantRecipe and type(slot)=='number' and slot>=1 and slot<=19 then
            local id=enchantRecipe;enchantRecipe=nil;return cmd('craft_enchant',id,slot)
        end
        if type(previous)=='function' then return previous(slot,...) end
    end
end
wrap('CloseTradeSkill',function()return cmd('craft_close')end)
wrap('StopTradeSkillRepeat',function()end)
wrap('GetTradeSkillCooldown',function(_,i)local r=recipe(i);if r and r.cooldown and r.cooldown>0 then return r.cooldown end;return nil end) -- 4.1002
wrap('GetTradeSkillTools',function(_,i)local r=recipe(i);local values={};for _,tool in ipairs(r and r.tools or {})do values[#values+1]=tool.name;values[#values+1]=tool.have==true end;return unpack(values) end)
wrap('GetTradeSkillDescription',function(_,i)local r=recipe(i);return r and r.unavailable or '' end)
wrap('IsTradeSkillLinked',function()return false end)
wrap('GetTradeSkillSubClasses',function()return 'All' end)
wrap('GetTradeSkillInvSlots',function()return 'All' end)
wrap('GetTradeSkillSubClassFilter',function()return 0 end)
wrap('GetTradeSkillInvSlotFilter',function()return 0 end)
wrap('SetTradeSkillSubClassFilter',function()end);wrap('SetTradeSkillInvSlotFilter',function()end)
)lua";
}
