#pragma once
#include "game/local_item_durability.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_bags.hpp"
#include <vector>
#include <array>
#include <algorithm>
namespace wowee::game {
// The vector remains dense for existing game rules. Physical cells are
// independent, so erasing vector entries does not relocate other stacks.
// a cell is the backpack's 0-15 or a bag's (local_bags.hpp); a stack whose cell is gone or taken is
// given the first free cell that takes it in Player::CanStoreItem's order (255: none left).
inline std::vector<uint8_t> localInventoryLayout(const LocalRealmPlayer& p) {
    std::vector<uint8_t> slots(p.inventory.size(),255);std::array<bool,LocalGameplay::MaxInventory> used{};
    for(size_t i=0;i<std::min(p.inventory.size(),LocalGameplay::MaxInventory);++i){
        const auto slot=p.inventory[i].bagSlot;
        if(slot<LocalGameplay::MaxInventory && !used[slot] && localCellAccepts(p,slot,p.inventory[i].itemId)){slots[i]=slot;used[slot]=true;}
    }
    for(size_t i=0;i<std::min(p.inventory.size(),LocalGameplay::MaxInventory);++i)if(slots[i]==255)
        localForEachStoreCell(p,p.inventory[i].itemId,[&](uint8_t cell){if(used[cell])return false;slots[i]=cell;used[cell]=true;return true;});
    return slots;
}
inline void normalizeLocalInventory(LocalRealmPlayer& p) {
    const auto slots=localInventoryLayout(p);
    for(size_t i=0;i<std::min(p.inventory.size(),slots.size());++i)p.inventory[i].bagSlot=slots[i];
    // Item::Create: an item of an item_template with MaxDurability holds all of it (a record saved before durability
    // was kept arrives with 0/0 and is whole).
    for(auto& s:p.inventory)if(s.itemId&&!s.instance.maxDurability)
        if(const uint32_t max=localItemMaxDurability(s.itemId)){s.instance.maxDurability=max;s.instance.curDurability=max;}
}
inline size_t localInventoryIndex(const LocalRealmPlayer& p,uint32_t slot) {
    if(slot>=LocalGameplay::MaxInventory)return p.inventory.size();
    const auto slots=localInventoryLayout(p);
    for(size_t i=0;i<std::min(p.inventory.size(),slots.size());++i)if(slots[i]==slot)return i;
    return p.inventory.size();
}
inline bool validLocalInventoryLayout(const LocalRealmPlayer& p) {
    std::array<bool,LocalGameplay::MaxInventory> seen{};if(p.inventory.size()>seen.size())return false;
    for(const auto& s:p.inventory){if(s.bagSlot>=seen.size() || seen[s.bagSlot] || !localCellAccepts(p,s.bagSlot,s.itemId))return false;seen[s.bagSlot]=true;}
    return true;
}
// the free cells that would take a new stack of the item.
inline uint32_t localInventoryFreeCells(const LocalRealmPlayer& p,uint32_t itemId) {
    std::array<bool,LocalGameplay::MaxInventory> used{};
    for(const auto& s:p.inventory)if(s.bagSlot<used.size())used[s.bagSlot]=true;
    uint32_t free=0;localForEachStoreCell(p,itemId,[&](uint8_t cell){if(!used[cell])++free;return false;});
    // Stacks without a cell yet (255) take the free ones first.
    const auto unplaced=uint32_t(std::count_if(p.inventory.begin(),p.inventory.end(),[](const auto& s){return s.bagSlot>=LocalGameplay::MaxInventory;}));
    return free>unplaced?free-unplaced:0;
}
inline bool validLocalItemInstance(const LocalItemStack& s) {
    if(bool(s.itemId)!=bool(s.count))return false;
    if(!s.itemId)return s.instance==LocalItemInstanceState{};
    const auto& i=s.instance;
    if(i.maxDurability && i.curDurability>i.maxDurability)return false;
    if(!i.maxDurability && i.curDurability)return false;
    return true;
}
inline bool sameLocalItemInstance(const LocalItemStack& a,const LocalItemStack& b) {
    return a.itemId==b.itemId && a.instance==b.instance;
}
inline void clearLocalItemKeepSlot(LocalItemStack& s) {
    const auto slot=s.bagSlot;s={};s.bagSlot=slot;
}
inline bool addLocalInventoryStack(LocalRealmPlayer& player,LocalItemStack incoming,const LocalWorldContent& content) {
    if(!validLocalItemInstance(incoming) || !incoming.itemId || !incoming.count)return false;
    const auto* def=content.item(incoming.itemId);if(!def)return false;
    const uint16_t limit=std::max<uint16_t>(1,def->stack);if(incoming.count>limit)return false;
    auto candidate=player;normalizeLocalInventory(candidate);
    uint16_t left=incoming.count;
    for(auto& stack:candidate.inventory){
        if(!sameLocalItemInstance(stack,incoming) || stack.count>=limit)continue;
        const uint16_t n=std::min<uint16_t>(left,uint16_t(limit-stack.count));stack.count+=n;left-=n;if(!left)break;
    }
    while(left){
        if(!localInventoryFreeCells(candidate,incoming.itemId))return false; // 4.1004 a free cell that takes it
        LocalItemStack copy=incoming;copy.count=std::min<uint16_t>(left,limit);copy.bagSlot=255;candidate.inventory.push_back(copy);left-=copy.count;
        normalizeLocalInventory(candidate);
    }
    normalizeLocalInventory(candidate);player=std::move(candidate);return true;
}
// Move a selected quantity between two concrete cells. Caller owns candidates
// and applies gameplay/service/equipment permissions before committing them.
inline bool moveLocalInventoryStack(LocalItemStack& source,LocalItemStack& destination,
        uint16_t amount,const LocalWorldContent& content) {
    const auto* a=content.item(source.itemId);if(!a || !amount || amount>source.count || source.count>a->stack || !validLocalItemInstance(source) || !validLocalItemInstance(destination))return false;
    if(!destination.itemId){
        if(destination.count)return false;const auto destinationSlot=destination.bagSlot;destination=source;destination.bagSlot=destinationSlot;destination.count=amount;source.count-=amount;
    } else if(sameLocalItemInstance(destination,source)){
        if(!destination.count || destination.count>a->stack || amount>a->stack-destination.count)return false;
        destination.count+=amount;source.count-=amount;
    } else {
        const auto* b=content.item(destination.itemId);if(amount!=source.count || !b || !destination.count || destination.count>b->stack)return false;
        const auto sourceSlot=source.bagSlot,destinationSlot=destination.bagSlot;std::swap(source,destination);source.bagSlot=sourceSlot;destination.bagSlot=destinationSlot;
        return true;
    }
    if(!source.count)clearLocalItemKeepSlot(source);return true;
}
}
