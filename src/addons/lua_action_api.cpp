// lua_action_api.cpp - Action bar, cursor/pickup, keyboard input, key bindings, and pet actions Lua API bindings.
// Extracted from lua_engine.cpp as part of §5.1 (Tame LuaEngine).
#include "audio/ui_sound_manager.hpp"
#include "audio/audio_coordinator.hpp"
#include "game/item_text.hpp"
#include "game/local_realm.hpp"
#include "game/local_action_spell_ranks.hpp"
#include "addons/lua_api_helpers.hpp"
#include "addons/lua_api_registrations.hpp"
// For fireEvent: paging has to reach the frames as well as the addons.
#include "addons/lua_engine.hpp"
#include "game/inventory_slots.hpp"
#include "ui/framexml_takeover.hpp"
#include "ui/keybinding_manager.hpp"
#include "core/config_paths.hpp"
#include "game/account_data_cache.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include "game/pet_action.hpp"
#include "imgui.h"
#include <optional>
#include <SDL2/SDL_keyboard.h>

namespace wowee::addons {

// What the interface is holding.
//
// This is the original interface's cursor, and it is not the only one: this
// client's inventory screen keeps a held item of its own. They do not need
// merging, because whichever interface is drawing the bags is the one the
// player can pick anything up from, and that is the cursor in use - with the
// bags owned, as they are by default, this is it.
//
// What that does mean is that CursorHasItem answers for this cursor alone. An
// addon asking while the player is dragging in this client's own bags is told
// no, which is true of the cursor it can see and not of the player's hand.
// MERCHANT is a fifth kind and it is not an item: what the cursor holds is a
// vendor's list index, not something the player owns. FrameXML's merchant
// window puts one there on every left-click - PickupMerchantItem - and buying
// is what happens when it is dropped into a bag, so without it a left-click at
// a vendor did nothing at all and only right-click bought.
enum class CursorType { NONE, SPELL, ITEM, ACTION, MACRO, MERCHANT, MONEY, GUILDBANK, PETACTION, EQUIPMENTSET };
static CursorType s_cursorType = CursorType::NONE;
static uint32_t   s_cursorId   = 0;    // spellId, itemId, or action slot
static int        s_cursorSlot = 0;    // source slot for placement
/// Which container the cursor's item came out of, and one of the four values
/// game::slots documents: 0 the backpack, 1-4 a worn bag, -1 the paperdoll,
/// kCursorNoSource the action bar. See cursorSourceIsInventory.
static int        s_cursorBag  = -1;
static uint64_t   s_cursorMoney = 0;   // copper, when the cursor carries money
/// How much of a guild bank stack the cursor took, or zero for all of it. The
/// wire carries the split on the *withdrawal*, not on the pickup, so the amount
/// has to wait on the cursor until the drop says where it is going.
static uint32_t   s_cursorSplit = 0;
static void setCursorType(lua_State* L, CursorType type);
/// Where the cursor's item came from, in wire bag/slot space. Declared here
/// because the guild bank pickup above needs it and it is defined further down
/// with the other cursor helpers.
static bool cursorWireSlot(uint8_t& bag, uint8_t& slot);
/// Whether a drop on an inventory slot is a move at all, and puts the cursor
/// down when it is not. See kCursorNoSource: an item off the action bar has
/// nowhere to be moved from, so dropping it in a bag or on the paperdoll does
/// nothing but end the drag, which is what the real client does.
static bool droppedItemFromNowhere(lua_State* L);
/// Sell what the cursor is holding. Defined below, beside the buy it mirrors.
static void soldHeldItem(lua_State* L);
/// A spell out of the local realm's published book, by slot or by id. Declared
/// here because the action bar needs its icon and it is defined further down,
/// beside the pickup that needs its id.
static bool localRealmSpell(lua_State* L, int bookSlot, uint32_t& id, std::string& icon);

uint64_t cursorMoney() {
    return s_cursorType == CursorType::MONEY ? s_cursorMoney : 0;
}

void setCursorMoney(lua_State* L, uint64_t copper) {
    // Through setCursorType rather than by assignment: it is what fires
    // CURSOR_UPDATE and what shows the action bars' empty slots. Setting the
    // type by hand would put money on the cursor with nothing told about it.
    s_cursorMoney = copper;
    if (copper == 0) {
        if (s_cursorType == CursorType::MONEY) setCursorType(L, CursorType::NONE);
        return;
    }
    s_cursorId = 0;
    s_cursorSlot = 0;
    s_cursorBag = -1;
    setCursorType(L, CursorType::MONEY);
}

uint32_t cursorItemId() {
    return s_cursorType == CursorType::ITEM ? s_cursorId : 0;
}

int cursorEquipSlot() {
    // s_cursorBag is -1 only for a pickup off the paperdoll, where s_cursorSlot
    // is the one-based slot the item came out of.
    return (s_cursorType == CursorType::ITEM && s_cursorBag == -1) ? s_cursorSlot : 0;
}

bool cursorItemCameFromInventory() {
    // The same test cursorWireSlot makes before it will name a source, because
    // it is the same question: an item the wire can point at is an item that
    // can be destroyed.
    return s_cursorType == CursorType::ITEM &&
           game::slots::cursorSourceIsInventory(s_cursorBag);
}

/// PickupPetAction(slot) - pick a pet ability up off the pet bar, or put the
/// one the cursor holds down on another pet button.
///
/// 4.1878 the pet bar is the server's (CharmInfo's action bar), so the move is
/// a request: CMSG_PET_SET_ACTION with both positions, the swap AzerothCore
/// PetHandler.cpp HandlePetSetAction applies for a 24-byte packet. Only a swap
/// between two pet buttons is sent; dropping a pet action anywhere else just
/// ends the drag (a removal is refused for command and reaction buttons, and
/// the spell ones are put back by the next SMSG_PET_SPELLS anyway). The local
/// realm keeps its own pet bar, so there it still does nothing.
static int lua_PickupPetAction(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int slot = static_cast<int>(luaL_checknumber(L, 1));
    if (!gh || !gh->hasPet() || gh->localServiceRealm() || slot < 1 || slot > game::GameHandler::PET_ACTION_BAR_SLOTS)
        return 0;
    if (s_cursorType == CursorType::PETACTION) {
        const int from = s_cursorSlot;
        setCursorType(L, CursorType::NONE);
        s_cursorSlot = 0;
        if (from != slot) gh->swapPetActionSlots(from - 1, slot - 1);
        return 0;
    }
    if (s_cursorType != CursorType::NONE || gh->getPetActionSlot(slot - 1) == 0) return 0;
    s_cursorId = gh->getPetActionSlot(slot - 1);
    s_cursorSlot = slot;
    s_cursorBag = -1;
    setCursorType(L, CursorType::PETACTION);
    return 0;
}

/// Change what the cursor is holding, and say so.
///
/// CURSOR_UPDATE is how the interface learns the cursor picked something up or
/// put it down - action buttons redraw their highlight on it, and the
/// equipment and container frames test the cursor from it. Thirteen places set
/// this and none of them said anything, so the cursor changed silently.
///
/// Every one of those thirteen goes through here. Converting some and not
/// others would give a cursor that announces half its changes, which is harder
/// to reason about than one that announces none.
///
/// Only on an actual change: several of these run on every click of an empty
/// slot, setting NONE over NONE, and the interface would redraw for each.
/// Defined below, beside the rest of the cursor state it clears. Declared here
/// because the sites that put the cursor down come first in the file, and each
/// of them used to clear only part of what a pickup sets.
static void clearCursorItem(lua_State* L);

static void setCursorType(lua_State* L, CursorType type) {
    if (s_cursorType == type) return;
    // Putting anything down forgets the guild bank split. It rides on the
    // cursor between the pickup and the drop, and a leftover would be applied
    // to the next withdrawal - a stack the player never asked to divide.
    if (type != CursorType::GUILDBANK) s_cursorSplit = 0;
    const CursorType previous = s_cursorType;
    const bool wasCarrying = (s_cursorType != CursorType::NONE);
    const bool nowCarrying = (type != CursorType::NONE);
    s_cursorType = type;
    lua_getfield(L, LUA_REGISTRYINDEX, "wowee_lua_engine");
    auto* engine = static_cast<LuaEngine*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    if (!engine) return;
    engine->fireEvent("CURSOR_UPDATE", {});
    // Picking something up shows the empty slots of the action bars, so there
    // is somewhere visible to drop it; putting it down hides them again. Every
    // action button registers for both and neither was ever fired, so dragging
    // a spell towards the bar showed no targets at all - the bar looked as
    // though it would not take it.
    //
    // Fired on the change rather than on every set: this function is called
    // with the same type repeatedly and the grid would flicker.
    // putting a guild bank item down (or anything else up) releases its slot's lock.
    if (previous == CursorType::GUILDBANK && type != CursorType::GUILDBANK && guildBankLockedSlot().first) {
        guildBankLockedSlot() = {0, 0};
        engine->fireEvent("GUILDBANK_ITEM_LOCK_CHANGED", {});
    }
    // a pet action shows the pet bar's empty slots instead (PetActionBarFrame's PET_BAR_SHOWGRID / _HIDEGRID).
    if (nowCarrying && !wasCarrying) {
        engine->fireEvent(type == CursorType::PETACTION ? "PET_BAR_SHOWGRID" : "ACTIONBAR_SHOWGRID", {});
    } else if (wasCarrying && !nowCarrying) {
        engine->fireEvent(previous == CursorType::PETACTION ? "PET_BAR_HIDEGRID" : "ACTIONBAR_HIDEGRID", {});
    }
}

enum class VehicleActionRead { Has,Texture,Info,Usable,Range,Cooldown,Use,Count,Text,HasRange };
/// P16 4.1900 the override action bar (SPELL_AURA_OVERRIDE_SPELLS, OverrideSpellData): actions 121-130 are the row's spells,
/// cast as the character's own spells at its target (the authority's script answers them: playerOverrideCast).
static bool overrideAction(lua_State* L,game::GameHandler* gh,int index,VehicleActionRead kind,int& returns) {
    if(!gh||index<0||!gh->localOverrideBarActive())return false;
    const auto spells=gh->localOverrideSpells();
    const uint32_t spell=index<10?spells[size_t(index)]:0;returns=1;
    switch(kind) {
    case VehicleActionRead::Has:lua_pushboolean(L,spell!=0);break;
    case VehicleActionRead::Texture: {
        const auto path=spell?gh->getSpellIconPath(spell):std::string{};
        if(path.empty())lua_pushnil(L);else lua_pushstring(L,path.c_str());break;
    }
    case VehicleActionRead::Info:
        returns=0;if(spell){lua_pushstring(L,"spell");lua_pushnumber(L,spell);lua_pushstring(L,"spell");lua_pushnumber(L,spell);returns=4;}break;
    case VehicleActionRead::Usable:lua_pushboolean(L,spell!=0);lua_pushboolean(L,0);returns=2;break;
    case VehicleActionRead::Range:lua_pushnil(L);break;
    case VehicleActionRead::Cooldown:lua_pushnumber(L,0);lua_pushnumber(L,0);lua_pushnumber(L,1);returns=3;break;
    case VehicleActionRead::Use:if(spell)gh->castSpell(spell,gh->getTargetGuid());returns=0;break;
    case VehicleActionRead::Count:lua_pushnumber(L,0);break;
    case VehicleActionRead::Text:lua_pushnil(L);break;
    case VehicleActionRead::HasRange:lua_pushboolean(L,0);break;
    }
    return true;
}
static bool vehicleAction(lua_State* L,VehicleActionRead kind,int& returns) {
    auto* gh=getGameHandler(L);const auto v=localVehicleView(gh?gh->localServiceRealm():nullptr);
    const int index=localVehicleActionIndex(int(luaL_optnumber(L,1,0)));
    if(!v.active() && index>=0)return overrideAction(L,gh,index,kind,returns);
    if(!v.active() || index<0)return false;
    const auto* a=v.ability(index);returns=1;
    switch(kind) {
    case VehicleActionRead::Has:lua_pushboolean(L,a!=nullptr);break;
    case VehicleActionRead::Texture: {
        const auto path=a?gh->getSpellIconPath(a->spellId):std::string{};
        if(path.empty())lua_pushnil(L);else lua_pushstring(L,path.c_str());break;
    }
    case VehicleActionRead::Info:
        returns=0;if(a){lua_pushstring(L,"spell");lua_pushnumber(L,a->spellId);lua_pushstring(L,"spell");lua_pushnumber(L,a->spellId);returns=4;}break;
    case VehicleActionRead::Usable:
        lua_pushboolean(L,v.usable(index) && (!a || !a->projectileSpeed || gh->localVehicleAimSettled()));
        lua_pushboolean(L,a && v.hull->vehiclePower<a->powerCost);returns=2;break;
    case VehicleActionRead::Range: {
        if(!a || a->repair || a->projectileSpeed>0){lua_pushnil(L);break;}
        const game::LocalRealmNpc* target=nullptr;
        for(const auto& n:v.realm->npcs())if(n.guid==gh->getTargetGuid()){target=&n;break;}
        if(!target){lua_pushnil(L);break;}
        const float x=target->x-v.hull->x,y=target->y-v.hull->y,z=target->z-v.hull->z;
        lua_pushnumber(L,target->mapId==v.hull->mapId && target->instanceId==v.hull->instanceId && x*x+y*y+z*z<=a->range*a->range?1:0);break;
    }
    case VehicleActionRead::Cooldown: {
        const auto remaining=v.cooldown(index),total=v.cooldownTotal(index);
        double now=0;lua_getglobal(L,"GetTime");
        if(lua_isfunction(L,-1)){lua_call(L,0,1);now=lua_tonumber(L,-1);}lua_pop(L,1);
        lua_pushnumber(L,remaining?now-(double(total)-remaining)*.001:0);
        lua_pushnumber(L,remaining?total*.001:0);lua_pushnumber(L,1);returns=3;break;
    }
    case VehicleActionRead::Use:
#ifndef WOWEE_PS4
        // a destination ability waits for the ground point the cursor picks (the targeting circle).
        if(a && game::localVehicleAbilityGroundTargeted(a->hitEntry,a->creditEntry)){gh->beginVehicleGroundTargeting(uint8_t(index),a->spellId);returns=0;break;}
#endif
        if(a && (!a->projectileSpeed || gh->localVehicleAimSettled()))
            v.realm->useVehicleAbility(uint8_t(index),v.target(index,gh->getTargetGuid()));
        returns=0;break;
    case VehicleActionRead::Count:lua_pushnumber(L,0);break;
    case VehicleActionRead::Text:lua_pushnil(L);break;
    case VehicleActionRead::HasRange:lua_pushboolean(L,a && a->damage && !a->projectileSpeed);break;
    }
    return true;
}

static int lua_HasAction(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Has,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) { return luaReturnFalse(L); }
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1; // WoW uses 1-indexed slots
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size())) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, !bar[slot].isEmpty());
    return 1;
}

// an equipment set on the action bar or the cursor, by its id.
static const game::EquipmentSetInfo* equipmentSetById(game::GameHandler* gh, uint32_t setId) {
    if (!gh) return nullptr;
    for (const auto& set : gh->getEquipmentSets()) if (set.setId == setId) return &set;
    return nullptr;
}
static std::string equipmentSetIcon(const game::EquipmentSetInfo* set) {
    return set && !set->iconName.empty() ? "Interface\\Icons\\" + set->iconName : std::string();
}

// GetActionTexture(slot) → texturePath or nil
static int lua_GetActionTexture(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Texture,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) { return luaReturnNil(L); }
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size()) || bar[slot].isEmpty()) {
        lua_pushnil(L);
        return 1;
    }
    const auto& action = bar[slot];
    if (action.type == game::ActionBarSlot::SPELL) {
        std::string icon = gh->getSpellIconPath(action.id);
        if (!icon.empty()) {
            lua_pushstring(L, icon.c_str());
            return 1;
        }
    } else if (action.type == game::ActionBarSlot::ITEM && action.id != 0) {
        const auto* info = gh->getItemInfo(action.id);
        if (info && info->displayInfoId != 0) {
            std::string icon = gh->getItemIconPath(info->displayInfoId);
            if (!icon.empty()) {
                lua_pushstring(L, icon.c_str());
                return 1;
            }
        }
    } else if (action.type == game::ActionBarSlot::EQUIPMENT_SET) {   // 4.1948 the set's own icon
        const std::string icon = equipmentSetIcon(equipmentSetById(gh, action.id));
        if (!icon.empty()) { lua_pushstring(L, icon.c_str()); return 1; }
    }
    lua_pushnil(L);
    return 1;
}

// IsCurrentAction(slot) → boolean
// a spell action is current while it is being cast or queued as the
// next-swing attack (CURRENT_MELEE_SPELL); other actions are not tracked.
static int lua_IsCurrentAction(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    bool current = false;
    if (gh) {
        const auto& bar = gh->getActionBar();
        if (slot >= 0 && slot < static_cast<int>(bar.size()) && !bar[slot].isEmpty() &&
            bar[slot].type == game::ActionBarSlot::SPELL && bar[slot].id)
            current = gh->getCurrentCastSpellId() == bar[slot].id || gh->getQueuedMeleeSpellId() == bar[slot].id;
    }
    lua_pushboolean(L, current ? 1 : 0);
    return 1;
}

// IsUsableAction(slot) → usable, notEnoughMana
static int lua_IsUsableAction(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Usable,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) { lua_pushboolean(L, 0); lua_pushboolean(L, 0); return 2; }
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size()) || bar[slot].isEmpty()) {
        lua_pushboolean(L, 0);
        lua_pushboolean(L, 0);
        return 2;
    }
    const auto& action = bar[slot];
    // Not the cooldown. WoW's answer here is about whether the action *could*
    // be used - known, affordable, the right stance - and a spell waiting on a
    // cooldown is all of those. The wait is shown by the sweep over the icon,
    // which is drawn from GetActionCooldown and nothing to do with this.
    //
    // Folding it in here painted the icon dark grey for the whole of every
    // cooldown, because ActionButton_UpdateUsable has three branches and
    // "not usable, mana is fine" is the one that means unusable.
    bool usable = true;
    bool noMana = false;
    if (action.type == game::ActionBarSlot::SPELL) {
        usable = gh->getKnownSpells().count(action.id) > 0;
        // Check power cost
        if (usable && action.id != 0) {
            auto spellData = gh->getSpellData(action.id);
            if (spellData.manaCost > 0) {
                auto pe = gh->getEntityManager().getEntity(gh->getPlayerGuid());
                if (pe) {
                    auto* unit = dynamic_cast<game::Unit*>(pe.get());
                    if (unit && unit->getPower() < spellData.manaCost) {
                        noMana = true;
                        usable = false;
                    }
                }
            }
        }
    }
    lua_pushboolean(L, usable ? 1 : 0);
    lua_pushboolean(L, noMana ? 1 : 0);
    return 2;
}

// IsActionInRange(slot) → 1 if in range, 0 if out, nil if no range check applicable
static int lua_IsActionInRange(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Range,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) { return luaReturnNil(L); }
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size()) || bar[slot].isEmpty()) {
        lua_pushnil(L);
        return 1;
    }
    const auto& action = bar[slot];
    uint32_t spellId = 0;
    if (action.type == game::ActionBarSlot::SPELL) {
        spellId = action.id;
    } else {
        // Items/macros: no range check for now
        lua_pushnil(L);
        return 1;
    }
    if (spellId == 0) { return luaReturnNil(L); }

    auto data = gh->getSpellData(spellId);
    if (data.maxRange <= 0.0f) {
        // Melee or self-cast spells: no range indicator
        lua_pushnil(L);
        return 1;
    }

    // Need a target to check range against
    uint64_t targetGuid = gh->getTargetGuid();
    if (targetGuid == 0) { return luaReturnNil(L); }
    auto targetEnt = gh->getEntityManager().getEntity(targetGuid);
    auto playerEnt = gh->getEntityManager().getEntity(gh->getPlayerGuid());
    if (!targetEnt || !playerEnt) { return luaReturnNil(L); }

    float dx = playerEnt->getX() - targetEnt->getX();
    float dy = playerEnt->getY() - targetEnt->getY();
    float dz = playerEnt->getZ() - targetEnt->getZ();
    float dist = std::sqrt(dx*dx + dy*dy + dz*dz);
    lua_pushnumber(L, dist <= data.maxRange ? 1 : 0);
    return 1;
}

// GetActionInfo(slot) → actionType, id, subType
static int lua_GetActionInfo(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Info,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) { return 0; }
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size()) || bar[slot].isEmpty()) {
        return 0;
    }
    const auto& action = bar[slot];
    switch (action.type) {
        case game::ActionBarSlot::SPELL:
            lua_pushstring(L, "spell");
            lua_pushnumber(L, action.id);
            lua_pushstring(L, "spell");
            // The fourth value, which for a spell action is the same id.
            // vehiclemenubar reads it to build a link on a modified click -
            // HandleModifiedItemClick(GetSpellLink(spellID)) - so without it
            // shift-clicking a vehicle button linked nothing. Only spells have
            // one; an item or a macro answers nil, as the real client does.
            lua_pushnumber(L, action.id);
            return 4;
        case game::ActionBarSlot::ITEM:
            lua_pushstring(L, "item");
            lua_pushnumber(L, action.id);
            lua_pushstring(L, "item");
            return 3;
        case game::ActionBarSlot::MACRO:
            lua_pushstring(L, "macro");
            lua_pushnumber(L, action.id);
            lua_pushstring(L, "macro");
            return 3;
        case game::ActionBarSlot::EQUIPMENT_SET: {   // 4.1948 "equipmentset" and the set's name
            const auto* set = equipmentSetById(gh, action.id);
            if (!set) return 0;
            lua_pushstring(L, "equipmentset");
            lua_pushstring(L, set->name.c_str());
            return 2;
        }
        default:
            return 0;
    }
}

// GetActionCount(slot) → count (item stack count or 0)
static int lua_GetActionCount(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Count,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) { return luaReturnZero(L); }
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size()) || bar[slot].isEmpty()) {
        lua_pushnumber(L, 0);
        return 1;
    }
    const auto& action = bar[slot];
    if (action.type == game::ActionBarSlot::ITEM && action.id != 0) {
        lua_pushnumber(L, gh->getInventory().countItem(action.id));
    } else {
        lua_pushnumber(L, 0);
    }
    return 1;
}

// GetActionCooldown(slot) → start, duration, enable
static int lua_GetActionCooldown(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Cooldown,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) { lua_pushnumber(L, 0); lua_pushnumber(L, 0); lua_pushnumber(L, 1); return 3; }
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size()) || bar[slot].isEmpty()) {
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 1);
        return 3;
    }
    const auto& action = bar[slot];
    if (action.cooldownRemaining > 0.0f) {
        // WoW returns GetTime()-based start time; approximate
        double now = 0;
        lua_getglobal(L, "GetTime");
        if (lua_isfunction(L, -1)) {
            lua_call(L, 0, 1);
            now = lua_tonumber(L, -1);
            lua_pop(L, 1);
        } else {
            lua_pop(L, 1);
        }
        double start = now - (action.cooldownTotal - action.cooldownRemaining);
        lua_pushnumber(L, start);
        lua_pushnumber(L, action.cooldownTotal);
        lua_pushnumber(L, 1);
    } else if (action.type == game::ActionBarSlot::SPELL && gh->isGCDActive()) {
        // No individual cooldown but GCD is active - show GCD sweep
        float gcdRem = gh->getGCDRemaining();
        float gcdTotal = gh->getGCDTotal();
        double now = 0;
        lua_getglobal(L, "GetTime");
        if (lua_isfunction(L, -1)) { lua_call(L, 0, 1); now = lua_tonumber(L, -1); lua_pop(L, 1); }
        else lua_pop(L, 1);
        double elapsed = gcdTotal - gcdRem;
        lua_pushnumber(L, now - elapsed);
        lua_pushnumber(L, gcdTotal);
        lua_pushnumber(L, 1);
    } else {
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 1);
    }
    return 3;
}

// UseAction(slot, unit, button) - activate action bar slot (1-indexed)
//
// The second argument is a unit, and it was ignored. securetemplates is the
// only caller and it passes what the button's own attributes resolved to:
// nil for an ordinary click, and "player" when the self-cast modifier is
// held - which is the whole of how self-casting works. Dropping it meant
// every action went at the current target, so self-cast did nothing, and a
// unit-frame button carrying its own unit acted on whoever was targeted
// instead.
static int lua_UseAction(lua_State* L) {
    int count=0;if(vehicleAction(L,VehicleActionRead::Use,count))return count;
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    int slot = static_cast<int>(luaL_checknumber(L, 1)) - 1;
    const auto& bar = gh->getActionBar();
    if (slot < 0 || slot >= static_cast<int>(bar.size()) || bar[slot].isEmpty()) return 0;
    const auto& action = bar[slot];
    // The end of the chain a click travels, and the last place it can stop
    // without saying so: an empty slot, a cooldown, or a type nothing acts on
    // all look the same from the button. At debug level, because pressing a
    // button on the action bar is the most ordinary thing a player does and
    // this was a warning on every one of them.
    LOG_DEBUG("UseAction: slot ", slot + 1, " type=", static_cast<int>(action.type),
              " id=", action.id, " ready=", action.isReady() ? 1 : 0);
    if (action.type == game::ActionBarSlot::SPELL && action.isReady()) {
        // A unit that resolves wins; anything else falls back to the target,
        // which is what an ordinary click has always done. An unresolvable
        // unit is not treated as "cast on nobody" - a raid frame naming a
        // member who has gone out of range should still cast at the target
        // rather than silently at nothing.
        uint64_t target = gh->hasTarget() ? gh->getTargetGuid() : 0;
        if (const char* unit = lua_tostring(L, 2); unit && *unit) {
            std::string uid(unit);
            toLowerInPlace(uid);
            if (const uint64_t named = resolveUnitGuid(gh, uid)) target = named;
        }
        // A spell that belongs to an item - a Hearthstone is spell 8690 - has
        // to go as CMSG_USE_ITEM rather than a cast, or the server drops it.
        // This client's own action bar did that and was the only place that
        // did; the bar is FrameXML's now and this is the path its buttons take.
        if (const uint32_t itemForSpell = gh->getItemIdForSpell(action.id)) {
            gh->useItemById(itemForSpell, target);
        } else {
            gh->castSpell(action.id, target);
        }
    } else if (action.type == game::ActionBarSlot::ITEM && action.id != 0) {
        gh->useItemById(action.id);
    } else if (action.type == game::ActionBarSlot::EQUIPMENT_SET) {
        // the stock client does not equip a set button itself: it raises WEAR_EQUIPMENT_SET(name), and
        // EquipmentManager.lua:44 runs EquipmentManager_EquipSet - the locked-item and casting checks, then
        // UseEquipmentSet (CMSG_EQUIPMENT_SET_USE).
        if (const auto* set = equipmentSetById(gh, action.id)) gh->fireAddonEvent("WEAR_EQUIPMENT_SET", {set->name});
    }
    // Macro execution requires GameScreen context; not available from pure Lua API
    return 0;
}

// --- Cursor / Drag-Drop System ---
// Tracks what the player is "holding" on the cursor (spell, item, action).


static int lua_ClearCursor(lua_State* L) {
    // Everything a pickup set, including the icon drawn on the pointer.
    //
    // This cleared the type, the id, the slot and the bag and left the icon,
    // which is a separate piece of state that only clearCursorItem touches. So
    // cancelling a pickup - Escape, a right-click, a click on nothing, all of
    // which reach this - put the item back and left its picture stuck to the
    // cursor for the rest of the session.
    clearCursorItem(L);
    return 0;
}

static void reconcileLocalSpellCursor(lua_State* L,game::GameHandler* gh) {
    if(!gh||s_cursorType!=CursorType::SPELL||!s_cursorId)return;
    const auto* realm=gh->localServiceRealm();const auto* player=realm?realm->localPlayer():nullptr;
    if(!player||!realm->content().talentIndexReady)return;
    const auto replacement=game::localActionSpellRank(realm->content(),player->knownSpells,s_cursorId);
    if(replacement==s_cursorId)return;
    if(!replacement){clearCursorItem(L);return;}
    s_cursorId=replacement;
    const auto* spell=realm->content().spell(replacement);
    wowee::ui::frameXmlSetCursorItem(spell?spell->iconPath:gh->getSpellIconPath(replacement));
    lua_getfield(L,LUA_REGISTRYINDEX,"wowee_lua_engine");auto* engine=static_cast<LuaEngine*>(lua_touserdata(L,-1));lua_pop(L,1);
    if(engine)engine->fireEvent("CURSOR_UPDATE",{});
}

static int lua_GetCursorInfo(lua_State* L) {
    reconcileLocalSpellCursor(L,getGameHandler(L));
    switch (s_cursorType) {
        case CursorType::SPELL:
            lua_pushstring(L, "spell");
            lua_pushnumber(L, 0);          // bookSlotIndex
            lua_pushstring(L, "spell");    // bookType
            lua_pushnumber(L, s_cursorId); // spellId
            return 4;
        case CursorType::ITEM:
        // An item out of the guild bank is an item. Where it came from is this
        // file's business - PickupContainerItem reads the cursor type to know a
        // drop is a withdrawal - and saying so here would only give the
        // interface a kind it has no branch for.
        case CursorType::GUILDBANK:
            lua_pushstring(L, "item");
            lua_pushnumber(L, s_cursorId);
            return 2;
        case CursorType::ACTION:
            lua_pushstring(L, "action");
            lua_pushnumber(L, s_cursorSlot);
            return 2;
        case CursorType::MACRO:
            lua_pushstring(L, "macro");
            lua_pushnumber(L, s_cursorId);
            return 2;
        case CursorType::MONEY:
            // containerframe.lua branches on this exact string to decide that
            // a click in a bag is money being put back.
            lua_pushstring(L, "money");
            lua_pushnumber(L, static_cast<lua_Number>(s_cursorMoney));
            return 2;
        case CursorType::PETACTION:
            lua_pushstring(L, "petaction");
            lua_pushnumber(L, s_cursorSlot);
            return 2;
        case CursorType::EQUIPMENTSET:   // 4.1948 "equipmentset" and the set's name
            if (const auto* set = equipmentSetById(getGameHandler(L), s_cursorId)) {
                lua_pushstring(L, "equipmentset");
                lua_pushstring(L, set->name.c_str());
                return 2;
            }
            return 0;
        case CursorType::MERCHANT:
            // containerframe.lua branches on this exact string to decide
            // whether a click in a bag is a purchase.
            lua_pushstring(L, "merchant");
            lua_pushnumber(L, s_cursorId);   // the vendor's list index
            return 2;
        default:
            return 0;
    }
}

static int lua_CursorHasItem(lua_State* L) {
    // A guild bank item counts. The bank frame's own OnClick tests this before
    // deciding a click is a drop, so answering no for one would have left the
    // item stuck on the cursor with nowhere that would take it.
    lua_pushboolean(L, (s_cursorType == CursorType::ITEM ||
                        s_cursorType == CursorType::GUILDBANK) ? 1 : 0);
    return 1;
}

static int lua_CursorHasSpell(lua_State* L) {
    reconcileLocalSpellCursor(L,getGameHandler(L));
    lua_pushboolean(L, s_cursorType == CursorType::SPELL ? 1 : 0);
    return 1;
}

// PickupAction(slot) - picks up an action from the action bar
/// PickupAction(slot) - take what is in a slot onto the cursor, and put down
/// what the cursor was already holding.
///
/// A swap, which is what the real client does and what the interface expects:
/// ActionButton_OnClick calls this for a click on a button whether or not
/// anything is held.
///
/// The slot used to be left exactly as it was. Picking an action up put a copy
/// on the cursor and the button went on showing it, so dragging something off
/// the bar looked like it had done nothing at all - and because the slot never
/// changed, no ACTIONBAR_SLOT_CHANGED was fired and nothing redrew. The empty
/// half only understood a spell, so an item or a macro dropped on a free slot
/// vanished.
static int lua_PickupAction(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    reconcileLocalSpellCursor(L,gh);
    int slot = static_cast<int>(luaL_checknumber(L, 1));
    if(gh->localBonusPageActive() && localVehicleActionIndex(slot)>=0)return 0;
    const auto& bar = gh->getActionBar();
    if (slot < 1 || slot > static_cast<int>(bar.size())) return 0;

    // Read before anything is written: setActionBarSlot rewrites the entry
    // this would otherwise still be pointing at.
    const auto existing = bar[slot - 1];
    const bool hadAction = !existing.isEmpty();
    const CursorType held = s_cursorType;
    const uint32_t heldId = s_cursorId;

    const auto typeForCursor = [](CursorType c) {
        return c == CursorType::SPELL ? game::ActionBarSlot::SPELL
             : c == CursorType::ITEM  ? game::ActionBarSlot::ITEM
             : c == CursorType::EQUIPMENTSET ? game::ActionBarSlot::EQUIPMENT_SET
                                      : game::ActionBarSlot::MACRO;
    };
    // A set's id may be 0 (AzerothCore numbers them from 0), so it is held whatever the id.
    const bool holding = (heldId != 0 &&
                          (held == CursorType::SPELL || held == CursorType::ITEM ||
                           held == CursorType::MACRO)) || held == CursorType::EQUIPMENTSET;

    if (holding) {
        gh->setActionBarSlot(slot - 1, typeForCursor(held), heldId);
    } else if (hadAction) {
        // Nothing held, so the slot empties. This is the fire that redraws the
        // button: setActionBarSlot raises ACTIONBAR_SLOT_CHANGED for it.
        gh->setActionBarSlot(slot - 1, game::ActionBarSlot::EMPTY, 0);
    }

    if (hadAction) {
        // What was there goes to the cursor, whether this was a swap or a
        // plain pick-up.
        setCursorType(L, (existing.type == game::ActionBarSlot::SPELL) ? CursorType::SPELL :
                       (existing.type == game::ActionBarSlot::ITEM)  ? CursorType::ITEM :
                       (existing.type == game::ActionBarSlot::EQUIPMENT_SET) ? CursorType::EQUIPMENTSET :
                       CursorType::MACRO);
        s_cursorId = existing.id;
        s_cursorSlot = slot;
        // Which button, not which slot of which bag - a fourth numbering, and
        // the reason the source has to say so. An item action carries a real
        // itemId, so without this the cursor was indistinguishable from one
        // lifted off the paperdoll and the button number was spent as an
        // equipment slot. See kCursorNoSource.
        s_cursorBag = game::slots::kCursorNoSource;
        // The shared cursor as well, which is a separate record of the same
        // thing and would otherwise still be naming wherever the *previous*
        // pickup came from: clicking a button while carrying a bag item swaps
        // the two, and the bag slot it left behind stayed on this cursor as
        // the source PutItemInBag would have moved from.
        cursorItemSlot() = {};
        // And on the pointer, or the drag reads as not having started.
        if (existing.type == game::ActionBarSlot::SPELL) {
            // The local realm's own artwork first, for the same reason
            // localRealmSpell exists: SpellIcon.dbc is keyed on the retail
            // spell id and a local catalog need not use one.
            std::string icon;
            uint32_t byId = existing.id;
            if (!localRealmSpell(L, 0, byId, icon) || icon.empty())
                icon = gh->getSpellIconPath(existing.id);
            wowee::ui::frameXmlSetCursorItem(icon);
        } else if (existing.type == game::ActionBarSlot::ITEM) {
            const auto* info = gh->getItemInfo(existing.id);
            wowee::ui::frameXmlSetCursorItem(
                info ? gh->getItemIconPath(info->displayInfoId) : std::string());
        } else if (existing.type == game::ActionBarSlot::EQUIPMENT_SET) {
            wowee::ui::frameXmlSetCursorItem(equipmentSetIcon(equipmentSetById(gh, existing.id)));
        } else {
            wowee::ui::frameXmlSetCursorItem(std::string());
        }
    } else {
        clearCursorItem(L);
    }
    return 0;
}

// PickupEquipmentSetByName(name) - a gear set's button dragged (PaperDollFrame.xml:137): the set rides the cursor to
// an action bar, where PlaceAction makes it a set button (4.1948).
static int lua_PickupEquipmentSetByName(lua_State* L) {
    auto* gh = getGameHandler(L);
    const char* name = luaL_optstring(L, 1, "");
    if (!gh) return 0;
    for (const auto& set : gh->getEquipmentSets()) {
        if (set.name != name) continue;
        clearCursorItem(L);
        s_cursorId = set.setId;
        setCursorType(L, CursorType::EQUIPMENTSET);
        wowee::ui::frameXmlSetCursorItem(equipmentSetIcon(&set));
        return 0;
    }
    return 0;
}

// PlaceAction(slot) - places cursor content into an action bar slot
static int lua_PlaceAction(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    reconcileLocalSpellCursor(L,gh);
    int slot = static_cast<int>(luaL_checknumber(L, 1));
    if(gh->localBonusPageActive() && localVehicleActionIndex(slot)>=0)return 0;
    if (slot < 1 || slot > static_cast<int>(gh->getActionBar().size())) return 0;
    if (s_cursorType == CursorType::SPELL && s_cursorId != 0) {
        gh->setActionBarSlot(slot - 1, game::ActionBarSlot::SPELL, s_cursorId);
    } else if (s_cursorType == CursorType::ITEM && s_cursorId != 0) {
        gh->setActionBarSlot(slot - 1, game::ActionBarSlot::ITEM, s_cursorId);
    } else if (s_cursorType == CursorType::MACRO && s_cursorId != 0) {
        gh->setActionBarSlot(slot - 1, game::ActionBarSlot::MACRO, s_cursorId);
    } else if (s_cursorType == CursorType::EQUIPMENTSET) {   // 4.1948
        gh->setActionBarSlot(slot - 1, game::ActionBarSlot::EQUIPMENT_SET, s_cursorId);
    }
    clearCursorItem(L);
    return 0;
}

/// One spell out of the local realm's book, by the slot the bridge published
/// it at, or by its id when `bookSlot` is zero.
///
/// spellIdForCall answers from GameHandler's spell tabs, and a local realm has
/// none: its spells belong to the realm rather than to a server that sent them.
/// So a spell dragged out of the book in singleplayer resolved to nothing and
/// picked up nothing at all. The snapshot the bridge publishes is the same list
/// the spellbook is drawn from, which is what makes the slot mean the same
/// thing on both sides. Its icon comes with it, because SpellIcon.dbc is keyed
/// on the retail spell id and a local catalog need not use one.
static bool localRealmSpell(lua_State* L, int bookSlot, uint32_t& id, std::string& icon) {
    const int top = lua_gettop(L);
    bool found = false;
    lua_getglobal(L, "__WoWPSLocal");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "spells");
        if (lua_istable(L, -1)) {
            if (bookSlot > 0) {
                lua_rawgeti(L, -1, bookSlot);
            } else {
                // By id: the list is short and this runs once per pickup.
                lua_pushnil(L);
                while (lua_next(L, -2) != 0) {
                    lua_getfield(L, -1, "id");
                    const bool match = static_cast<uint32_t>(lua_tonumber(L, -1)) == id;
                    lua_pop(L, 1);
                    if (match) break;      // leaves key+value, value on top
                    lua_pop(L, 1);
                }
            }
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "id");
                const auto entry = static_cast<uint32_t>(lua_tonumber(L, -1));
                lua_pop(L, 1);
                lua_getfield(L, -1, "icon");
                const char* path = lua_tostring(L, -1);
                if (entry != 0) {
                    id = entry;
                    icon = path ? path : "";
                    found = true;
                }
                lua_pop(L, 1);
            }
        }
    }
    lua_settop(L, top);
    return found;
}

// PickupSpell(bookSlot, bookType) - picks up a spell from the spellbook
static int lua_PickupSpell(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    // Through the shared resolver, so the book is read as well as the slot:
    // dragging a pet spell out of the book picked up whichever of the player's
    // spells sat at that index.
    uint32_t picked = spellIdForCall(L, gh);
    std::string icon;
    if (picked == 0 && lua_isnumber(L, 1)) {
        // Nothing on this server's books - so ask the local realm's, unless
        // the caller named the pet's, which is a list of its own and is empty
        // rather than absent.
        const char* book = lua_tostring(L, 2);
        if (!book || std::string(book) != "pet") {
            localRealmSpell(L, static_cast<int>(lua_tonumber(L, 1)), picked, icon);
        }
    }
    if (picked == 0) return 0;
    setCursorType(L, CursorType::SPELL);
    s_cursorId = picked;
    // On the pointer as well as in the state, the way every other pickup here
    // does it. Dragging a spell out of the book carried nothing visible, so
    // the drag read as not having started.
    if (icon.empty()) icon = gh->getSpellIconPath(s_cursorId);
    wowee::ui::frameXmlSetCursorItem(icon);
    return 0;
}

// PlaceGlyphInSocket(socket) - put the glyph on the cursor into that socket.
//
// Registered here rather than with the other glyph calls because the glyph is
// on the cursor and the cursor lives in this file. There is no socketing opcode
// in 3.3.5: the glyph item is used with the socket written into the glyphIndex
// field CMSG_USE_ITEM already carries, and the server applies the item's spell
// to it. The comment this replaces said socketing "needs a packet this client
// does not send" - the packet was there, one field short of saying where.
static int lua_PlaceGlyphInSocket(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int socket = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (!gh || socket < 1 || socket > game::GameHandler::MAX_GLYPH_SLOTS) return 0;
    uint8_t bag = 0, slot = 0;
    if (!cursorWireSlot(bag, slot)) {
        // 2.89: a glyph armed by using it from the bags rather than held.
        if (gh->pendingGlyphItem()) gh->placePendingGlyph(static_cast<uint32_t>(socket - 1));
        return 0;
    }
    gh->placeGlyphFromBag(bag, slot, static_cast<uint32_t>(socket - 1));
    setCursorType(L, CursorType::NONE);
    return 0;
}

// PickupGuildBankItem(tab, slot) - both halves of a guild bank drag.
//
// The frame calls this from OnDragStart and from OnReceiveDrag, so one function
// picks up and puts down, the way PickupContainerItem does for bags. It was a
// no-op, so nothing could be moved into or out of the guild bank at all -
// while the packet builder for the move sat verified against the server, and
// AutoStoreGuildBankItem beside it has been using half of it for right-clicks.
//
// The tab and slot are FrameXML's, counted from one; the wire counts from zero,
// which is the shift AutoStoreGuildBankItem already applies.
static int lua_PickupGuildBankItem(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int tab = static_cast<int>(luaL_optnumber(L, 1, 0));
    const int slot = static_cast<int>(luaL_optnumber(L, 2, 0));
    if (!gh || tab < 1 || slot < 1) return 0;

    if (droppedItemFromNowhere(L)) return 0;

    // Carrying a bag item, so this is the deposit.
    uint8_t srcBag = 0, srcSlot = 0;
    if (cursorWireSlot(srcBag, srcSlot)) {
        gh->guildBankDepositItem(static_cast<uint8_t>(tab - 1),
                                 static_cast<uint8_t>(slot - 1), srcBag, srcSlot);
        setCursorType(L, CursorType::NONE);
        return 0;
    }
    // Carrying a bank item already: that is a move within the bank, and the
    // request builder says plainly that it does not write that path. Dropping
    // the cursor is better than sending something the server will read as a
    // withdrawal to nowhere.
    if (s_cursorType == CursorType::GUILDBANK) {
        setCursorType(L, CursorType::NONE);
        return 0;
    }

    // Otherwise pick the slot up, if there is anything in it.
    const auto& bank = gh->getGuildBankData();
    for (const auto& it : bank.tabItems) {
        if (it.slotId != slot - 1 || it.itemEntry == 0) continue;
        setCursorType(L, CursorType::GUILDBANK);
        s_cursorId = it.itemEntry;
        s_cursorBag = tab;
        s_cursorSlot = slot;
        // the slot is locked while its item rides the cursor (GetGuildBankItemInfo's third answer).
        guildBankLockedSlot() = {tab, slot};
        gh->fireAddonEvent("GUILDBANK_ITEM_LOCK_CHANGED", {});
        s_cursorSplit = 0;   // the whole stack, unless SplitGuildBankItem says otherwise
        const auto* info = gh->getItemInfo(it.itemEntry);
        wowee::ui::frameXmlSetCursorItem(
            info ? gh->getItemIconPath(info->displayInfoId) : std::string());
        return 0;
    }
    return 0;
}

// SplitGuildBankItem(tab, slot, amount) - take part of a stack.
//
// The stack split dialog calls this instead of PickupGuildBankItem when the
// player asks for fewer than all of them. It is the same pickup with a number
// attached: the wire carries the split on the *withdrawal* rather than on the
// pickup, so the amount rides on the cursor until the drop says where it goes.
static int lua_SplitGuildBankItem(lua_State* L) {
    const int amount = static_cast<int>(luaL_optnumber(L, 3, 0));
    lua_settop(L, 2);
    lua_PickupGuildBankItem(L);
    if (s_cursorType == CursorType::GUILDBANK && amount > 0)
        s_cursorSplit = static_cast<uint32_t>(amount);
    return 0;
}

// PickupCompanion(mode, index) - drag a mount or a critter to the bar.
//
// Registered here rather than beside the other companion calls because the
// cursor lives in this file, and because that is what this is: a pickup.
//
// A companion is summoned by a spell, and this client's action bar holds
// spells, so the cursor carries the summon rather than a companion of its own
// kind. What lands on the bar is the same icon casting the same thing; the
// difference is invisible to everyone but the tooltip, which names the spell.
// Modelling a fourth action type to say "companion" would change nothing a
// player can see.
static int lua_PickupCompanion(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    const char* mode = luaL_optstring(L, 1, "");
    const int index = static_cast<int>(luaL_optnumber(L, 2, 0));
    if (index < 1) return 0;
    const auto& list = gh->getCompanions(std::string(mode) == "MOUNT");
    if (index > static_cast<int>(list.size())) return 0;
    const uint32_t spellId = list[static_cast<size_t>(index) - 1].spellId;
    if (spellId == 0) return 0;
    setCursorType(L, CursorType::SPELL);
    s_cursorId = spellId;
    wowee::ui::frameXmlSetCursorItem(gh->getSpellIconPath(spellId));
    return 0;
}

// PickupSpellBookItem(bookSlot, bookType) - alias for PickupSpell
static int lua_PickupSpellBookItem(lua_State* L) {
    return lua_PickupSpell(L);
}

// PickupContainerItem(bag, slot) - picks up an item from a bag

/// Where the item on the cursor lives, in the numbering the server uses.
///
/// The server addresses one flat space: equipment is slots 0 to 22, the
/// backpack follows at 23, and a bag's contents are addressed by that bag's own
/// equipment slot together with an index inside it. FrameXML counts bags 0 to 4
/// with 1-based slots instead, so the two have to be translated - the same
/// translation this client's own bag window does before sending a swap.
static bool cursorWireSlot(uint8_t& bag, uint8_t& slot) {
    if (s_cursorType != CursorType::ITEM) return false;
    // Nowhere to move it from. This used to fall into the equipped branch
    // below, because everything negative was the paperdoll - see
    // kCursorNoSource for what that cost.
    if (!game::slots::cursorSourceIsInventory(s_cursorBag)) return false;

    // Minus one is two different places. The paperdoll picks an item up with
    // it, and the interface numbers the bank's own slots BANK_CONTAINER, which
    // is also minus one - so an item lifted out of the bank read as a worn one,
    // and the move that followed named an equipment slot: bank slot five went
    // out as equipment slot four. The flag the cursor already carries is the
    // only thing that tells the two apart, and it was not being read.
    if (cursorItemSlot().equipped) {
        bag = 0xFF;
        slot = static_cast<uint8_t>(s_cursorSlot - 1);
        return true;
    }
    // Everything else through the shared pair, which knows the backpack, the
    // keyring, the bank, its bags and the worn bags. Written out here it knew
    // three of them.
    bag = containerWireBag(s_cursorBag);
    slot = containerWireSlot(s_cursorBag, s_cursorSlot);
    return true;
}

/// Put the cursor down.
static void clearCursorItem(lua_State* L) {
    // an item leaving the cursor releases the slot it was lifted from: ITEM_UNLOCKED(invSlot) for a worn one,
    // (bag, slot) for a bag's - the slot ITEM_LOCK_CHANGED announced locked. EquipmentManager.lua:47 clears the
    // SLOT_LOCKED marks its swaps leave on those slots on it; without it the next swap through the same slot waits
    // forever. The stock client raises it when the server's move lands; here the lock is the cursor's.
    const CursorItemSlot held = cursorItemSlot();
    const bool releasesSlot = s_cursorType == CursorType::ITEM && (held.equipped ? held.slot > 0 : held.bag >= 0);
    s_cursorMoney = 0;
    s_cursorSplit = 0;
    s_cursorId = 0;
    s_cursorSlot = 0;
    s_cursorBag = -1;
    wowee::ui::frameXmlSetCursorItem(std::string());
    cursorItemSlot() = {};
    setCursorType(L, CursorType::NONE);
    if (releasesSlot) {
        if (auto* gh = getGameHandler(L))
            gh->fireAddonEvent("ITEM_UNLOCKED", held.equipped
                ? std::vector<std::string>{std::to_string(held.slot)}
                : std::vector<std::string>{std::to_string(held.bag), std::to_string(held.slot)});
    }
}

static bool droppedItemFromNowhere(lua_State* L) {
    if (s_cursorType != CursorType::ITEM) return false;
    if (game::slots::cursorSourceIsInventory(s_cursorBag)) return false;
    clearCursorItem(L);
    return true;
}

void pickupMerchantItem(lua_State* L, int index) {
    // Index zero is not a pickup at all: it means "put what the cursor is
    // holding into the merchant's sell slot", which is how 3.3.5 sells from a
    // bag. ContainerFrameItemButton_OnClick picks the item up and calls this
    // with no argument, and luaL_optnumber turns that into the zero below.
    //
    // This returned here, so a right-click at a vendor lifted the item onto
    // the cursor, asked to sell it, was answered with nothing, and left it
    // stuck to the pointer. ShowContainerSellCursor beside this is the other
    // half of the same path and is a no-op for a reason - it only changes the
    // cursor art - which is what made this one look deliberate too.
    if (index < 1) {
        soldHeldItem(L);
        return;
    }
    setCursorType(L, CursorType::MERCHANT);
    s_cursorId = static_cast<uint32_t>(index);
    s_cursorSlot = 0;
    s_cursorBag = -1;
    // Show it on the pointer, as a bag pickup does. Without this the cursor
    // holds something invisible and the click reads as having done nothing.
    if (auto* gh = getGameHandler(L)) {
        const auto& items = gh->getVendorItems().items;
        if (index <= static_cast<int>(items.size())) {
            ui::frameXmlSetCursorItem(
                gh->getItemIconPath(items[index - 1].displayInfoId));
        }
    }
}

/// Sell whatever the cursor is holding, and put it down either way.
///
/// Bags and the backpack only. An item on the paperdoll can be dragged to a
/// merchant in the real client, but the two sell verbs here are the ones that
/// keep the buyback list, and neither knows an equipment slot - inventing a
/// third path for a case a right-click in a bag cannot reach would be guessing
/// at the bookkeeping rather than restoring behaviour.
static void soldHeldItem(lua_State* L) {
    // A merchant item on the cursor was never taken out of anything, so there
    // is nothing to sell and nothing to put back.
    if (s_cursorType == CursorType::MERCHANT) { clearCursorItem(L); return; }
    if (s_cursorType != CursorType::ITEM) return;
    auto* gh = getGameHandler(L);
    if (!gh) return;
    if (!game::slots::cursorSourceIsInventory(s_cursorBag)) return;

    if (s_cursorBag == 0) {
        gh->sellItemBySlot(s_cursorSlot - 1);
    } else if (s_cursorBag > 0) {
        gh->sellItemInBag(s_cursorBag - 1, s_cursorSlot - 1);
    } else {
        return;   // worn, and held rather than dropped on the floor
    }
    clearCursorItem(L);
}

bool boughtHeldMerchantItem(lua_State* L) {
    if (s_cursorType != CursorType::MERCHANT) return false;
    auto* gh = getGameHandler(L);
    const int index = static_cast<int>(s_cursorId);
    if (gh && index >= 1) {
        const auto& items = gh->getVendorItems().items;
        if (index <= static_cast<int>(items.size())) {
            const auto& vi = items[index - 1];
            gh->buyItem(gh->getVendorGuid(), vi.itemId, vi.slot, 1);
        }
    }
    clearCursorItem(L);
    return true;
}


/// Put the item in a bag slot on the cursor, with everything that goes with it:
/// the icon, the greyed slot, and the record of where it came from.
///
/// Split out of lua_PickupContainerItem so PickupItem can reach it. Writing the
/// cursor twice is how one of them would come to set the icon and the other not.
// the display of the item on the cursor, for its put-down sound.
static uint32_t s_cursorDisplayId = 0;
static void playItemCursorSound(lua_State* L, uint32_t displayId, bool putDown) {
    if (!displayId) return;
    auto* svc = getLuaServices(L);
    auto* ac = svc ? svc->audioCoordinator : nullptr;
    if (auto* sfx = ac ? ac->getUiSoundManager() : nullptr) sfx->playItemGroupSound(displayId, putDown);
}

static void pickupFromContainerSlot(lua_State* L, game::GameHandler* gh,
                                    int bag, int slot) {
    const auto& inv = gh->getInventory();
    // Every container this numbering reaches, not the backpack and the four
    // worn bags alone: the bank's own slots are container -1 and its bags are
    // 5 through 11, and bankframe.lua picks an item up with
    // PickupContainerItem(BANK_CONTAINER, self:GetID()). Missing them, the bank
    // answered "nothing there to pick up" for every square that had something
    // in it.
    const int localCell = gh->isLocalExploration() ? gh->localContainerCell(bag, slot) : -1; // 4.1004 the bags too
    const game::ItemSlot* itemSlot = gh->isLocalExploration() && ((bag>=0 && bag<=4) || bag==-2)
        ? (localCell>=0 ? gh->localBagSlot(localCell) : nullptr) : containerItemSlot(inv, bag, slot);
    if (itemSlot && !itemSlot->empty()) {
        setCursorType(L, CursorType::ITEM);
        s_cursorId = itemSlot->item.itemId;
        s_cursorBag = bag;
        s_cursorSlot = slot;
        uint32_t displayId = itemSlot->item.displayInfoId;
        if (displayId == 0) {
            if (const auto* info = gh->getItemInfo(itemSlot->item.itemId)) {
                displayId = info->displayInfoId;
            }
        }
        wowee::ui::frameXmlSetCursorItem(
            displayId ? gh->getItemIconPath(displayId) : std::string());
        cursorItemSlot() = {bag, slot, false};
        // the item's own pick-up sound (ItemDisplayInfo GroupSoundIndex -> ItemGroupSounds).
        s_cursorDisplayId = displayId;
        playItemCursorSound(L, displayId, false);
        // The slot draws greyed while its item is on the cursor, which is how a
        // bag shows that something has been picked up out of it.
        gh->fireAddonEvent("ITEM_LOCK_CHANGED",
                           {std::to_string(bag), std::to_string(slot)});
        LOG_WARNING("FrameXML pickup: bag ", bag, " slot ", slot,
                    " item ", itemSlot->item.itemId);
    } else {
        LOG_WARNING("FrameXML pickup: bag ", bag, " slot ", slot,
                    " - nothing there to pick up");
    }
}

void pickupSplitFromContainer(lua_State* L, game::GameHandler* gh,
                              int bag, int slot, int count) {
    pickupFromContainerSlot(L, gh, bag, slot);
    // Only if the pickup took: an empty slot leaves the cursor alone, and an
    // amount left on it would ride along with whatever is picked up next.
    if (s_cursorType == CursorType::ITEM && count > 0) {
        s_cursorSplit = static_cast<uint32_t>(count);
    }
}


/// PickupItem(id | "name" | link) - put an item on the cursor by naming it
/// rather than by pointing at a slot.
///
/// A macro's own way to pick something up, and the 'item' branch of
/// securehandlers.lua's cursor dispatcher - every other branch there was bound
/// and this one raised.
///
/// The first matching slot wins. WoW picks the first too, and a stack split
/// across two bags is one item as far as this is concerned.
static int lua_ReturnNothing2(lua_State* L) { (void)L; return 0; }

static int lua_PickupItem(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;

    uint32_t wantId = 0;
    std::string wantName;
    if (lua_isnumber(L, 1)) {
        wantId = static_cast<uint32_t>(lua_tonumber(L, 1));
    } else if (const char* text = lua_tostring(L, 1)) {
        // A link carries the id in it - "|Hitem:6948:0:..." - and is what a
        // shift-click puts in a macro, so it is the common case rather than
        // the exotic one.
        const std::string str(text);
        const size_t at = str.find("Hitem:");
        if (at != std::string::npos) {
            wantId = static_cast<uint32_t>(std::strtoul(str.c_str() + at + 6, nullptr, 10));
        } else {
            wantName = str;
        }
    }
    if (wantId == 0 && wantName.empty()) return 0;

    auto matches = [&](const game::ItemSlot& s) {
        if (s.empty()) return false;
        if (wantId != 0) return s.item.itemId == wantId;
        return s.item.name == wantName;
    };

    const auto& inv = gh->getInventory();
    for (int i = 0; i < inv.getBackpackSize(); ++i) {
        if (matches(inv.getBackpackSlot(i))) {
            pickupFromContainerSlot(L, gh, 0, i + 1);
            return 0;
        }
    }
    for (int b = 0; b < game::Inventory::NUM_BAG_SLOTS; ++b) {
        for (int sl = 0; sl < inv.getBagSize(b); ++sl) {
            if (matches(inv.getBagSlot(b, sl))) {
                pickupFromContainerSlot(L, gh, b + 1, sl + 1);
                return 0;
            }
        }
    }
    return 0;
}

static int lua_PickupContainerItem(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    int bag = static_cast<int>(luaL_checknumber(L, 1));
    int slot = static_cast<int>(luaL_checknumber(L, 2));

    // Same as the paperdoll: a click while something is waiting for an item to
    // be applied to is that choice, not a pickup.
    if (completedItemTarget(L, containerSlotGuid(gh, bag, slot))) return 0;

    // With the repair cursor up, a click on an item is the repair. The real
    // client consumes the click in C for the same reason, which is why
    // containerframe.lua has no branch of its own for it.
    if (repairedHeldItem(gh, containerSlotGuid(gh, bag, slot))) return 0;

    // A bag click while the cursor holds a vendor's item is the purchase.
    // containerframe.lua routes it here after checking GetCursorInfo.
    if (boughtHeldMerchantItem(L)) return 0;

    // Carrying something out of the guild bank, so this is the withdrawal.
    // The destination is this bag slot rather than the server's choice, which
    // is what dropping on a particular square means.
    if (s_cursorType == CursorType::GUILDBANK) {
        const uint8_t dstBag = containerWireBag(bag);
        const uint8_t dstSlot = containerWireSlot(bag, slot);
        gh->guildBankWithdrawItem(static_cast<uint8_t>(s_cursorBag - 1),
                                  static_cast<uint8_t>(s_cursorSlot - 1),
                                  dstBag, dstSlot, s_cursorSplit);
        setCursorType(L, CursorType::NONE);
        return 0;
    }

    // Carrying something the bags cannot take: the drag ends here and nothing
    // moves. Before cursorWireSlot, which would otherwise answer no and let
    // this fall through to the pickup below - putting the bag's own item on a
    // cursor that is already holding one.
    if (droppedItemFromNowhere(L)) return 0;

    // Already carrying something, so this is the drop rather than the pickup.
    // One function does both halves of a drag in WoW, and without this half a
    // dragged item was picked up and never put down anywhere.
    uint8_t srcBag = 0, srcSlot = 0;
    if (cursorWireSlot(srcBag, srcSlot)) {
        if (gh->isLocalExploration()) {
            // Local bags keep their authoritative order; putting the cursor down
            // cancels the drag rather than sending an unhandled network move.
            clearCursorItem(L); return 0;
        }
        // Through the shared pair rather than written out here. This knew the
        // backpack and treated everything else as a worn bag, so a drop into
        // the bank - container -1 - asked wornBagContainer for container 17 and
        // sent the move to a container that is not one. Nothing in the bank
        // window could be dragged anywhere, including a bag sitting in it.
        const uint8_t dstBag = containerWireBag(bag);
        const uint8_t dstSlot = containerWireSlot(bag, slot);
        // At warning level because it is the outcome of a drag and happens
        // once per drop, and because the log carries nothing below warning -
        // which is why "did the move go out" could not be answered at all.
        LOG_WARNING("FrameXML drop: bag ", s_cursorBag, " slot ", s_cursorSlot,
                    " (wire ", (int)srcBag, "/", (int)srcSlot, ") -> bag ", bag,
                    " slot ", slot, " (wire ", (int)dstBag, "/", (int)dstSlot, ")");
        // Back where it came from: put it down rather than asking the server to
        // swap a slot with itself.
        //
        // The equipped flag counts here too, for the same reason it counts
        // above: a worn item on the cursor carries bag minus one, and so does
        // the bank, so dropping the helm on bank slot one read as putting it
        // back where it came from and quietly did nothing.
        if (s_cursorBag == bag && s_cursorSlot == slot && !cursorItemSlot().equipped) {
            const int sameBag = bag, sameSlot = slot;
            clearCursorItem(L);
            gh->fireAddonEvent("ITEM_LOCK_CHANGED",
                               {std::to_string(sameBag), std::to_string(sameSlot)});
            return 0;
        }

        const int wasBag = s_cursorBag, wasSlot = s_cursorSlot;
        playItemCursorSound(L, s_cursorDisplayId, true);   // 4.1894 the held item's put-down sound
        // Part of a stack moves as a split rather than a swap: a swap would
        // send the whole thing, which is not what was picked up.
        if (s_cursorSplit > 0) {
            gh->splitItemTo(srcBag, srcSlot, dstBag, dstSlot,
                            static_cast<uint8_t>(s_cursorSplit));
        } else {
            gh->swapContainerItems(srcBag, srcSlot, dstBag, dstSlot);
        }
        clearCursorItem(L);
        gh->fireAddonEvent("ITEM_LOCK_CHANGED",
                           {std::to_string(wasBag), std::to_string(wasSlot)});
        gh->fireAddonEvent("ITEM_LOCK_CHANGED",
                           {std::to_string(bag), std::to_string(slot)});
        return 0;
    }

    pickupFromContainerSlot(L, gh, bag, slot);
    return 0;
}

// PickupInventoryItem(slot) - picks up an equipped item
// ClickSendMailItemButton(index, isRightClick) - attach what is held to the
// letter, or take an attachment back.
//
// Lives here rather than with the other mail functions because the cursor
// does, and this is entirely about the cursor: carrying an item means attach
// it, carrying nothing means the slot clicked gives its item back to the bags.
// The attachment index is optional - the drop handler calls this with no
// arguments at all, meaning "attach to wherever there is room", which is what
// attachItemFrom* already does.
static int lua_ClickSendMailItemButton(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;

    if (s_cursorType == CursorType::ITEM) {
        // The cursor counts the backpack as bag zero and the worn bags from
        // one, with slots from one; the attach functions count both from zero.
        const bool attached = (s_cursorBag == 0)
            ? gh->attachItemFromBackpack(s_cursorSlot - 1)
            : (s_cursorBag > 0
                   ? gh->attachItemFromBag(s_cursorBag - 1, s_cursorSlot - 1)
                   : false);
        if (attached) clearCursorItem(L);
        return 0;
    }

    // Nothing held: the click takes an attachment off the letter. Without an
    // index there is nothing to take off, since the caller meant a drop.
    const int index = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (index >= 1) gh->detachMailAttachment(index - 1);
    return 0;
}

// PickupBagFromSlot(inventorySlot) - pick up or put down a bank bag.
//
// The bank's bag buttons hand over an inventory slot rather than an index:
// BankButtonIDToInvSlotID puts the seven bank bags at sixty-eight upward, and
// the wire counts from zero, so the slot sent is one less. That is the same
// arithmetic PickupInventoryItem does for worn equipment, and the cursor
// carries it the same way - a negative bag means "not in a container", which
// cursorWireSlot turns back into container 0xFF and the slot less one.
//
// Deferred for a long time on the belief that this client had no cursor to
// drop things from. It has had one all along, with both halves of a drag in
// one function, and the wire numbers here are the ones its own bank window
// already sends.
/// The nth worn bag, as Lua numbers inventory slots - the four beside the
/// backpack. BagSlotButton_OnDrag passes exactly these.
static constexpr int kFirstWornBagInventorySlot =
    game::slots::toInventorySlot(game::slots::wornBagContainer(0));

static int lua_PickupBagFromSlot(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    const int slot = static_cast<int>(luaL_optnumber(L, 1, 0));

    const int bankIndex = slot - game::slots::firstBankBagInventorySlot();
    const int wornIndex = slot - kFirstWornBagInventorySlot;
    const bool isBank = bankIndex >= 0 && bankIndex < game::slots::bankBagCount();
    const bool isWorn = wornIndex >= 0 && wornIndex < game::Inventory::NUM_BAG_SLOTS;
    // Only the bank half was handled, so dragging one of the four worn bags did
    // nothing at all - it returned here before doing anything. Latent until the
    // bag bar was handed over, because this client's own bar never called it.
    if (!isBank && !isWorn) return 0;

    if (droppedItemFromNowhere(L)) return 0;

    // Carrying something: this is the drop, into the bag slot.
    uint8_t srcBag = 0, srcSlot = 0;
    if (cursorWireSlot(srcBag, srcSlot)) {
        const int srcWorn = s_cursorSlot - kFirstWornBagInventorySlot;
        const bool fromWorn = s_cursorBag == -1 &&
                              srcWorn >= 0 && srcWorn < game::Inventory::NUM_BAG_SLOTS;
        if (fromWorn && isWorn) {
            // Both are worn bags, which has its own verb: it swaps the bags'
            // contents locally as well as sending the move, so the bags on
            // screen do not have to wait for the server to agree.
            gh->swapBagSlots(srcWorn, wornIndex);
        } else {
            gh->swapContainerItems(srcBag, srcSlot, 0xFF,
                                   static_cast<uint8_t>(game::slots::toWireSlot(slot)));
        }
        clearCursorItem(L);
        return 0;
    }

    const auto& held = isBank
        ? gh->getInventory().getBankBagItem(bankIndex)
        : gh->getInventory().getEquipSlot(static_cast<game::EquipSlot>(
              static_cast<int>(game::EquipSlot::BAG1) + wornIndex));
    if (held.empty()) {
        // Dragging a bag that is plainly in the slot has been reported doing
        // nothing, and every step of the arithmetic checks out on paper: the
        // button's id, the worn index, the equipment slot. So say what the
        // slot actually held when the drag arrived, rather than returning in
        // silence as this has always done for an empty slot.
        LOG_WARNING("PickupBagFromSlot: slot ", slot, " (worn index ", wornIndex,
                    ", bank index ", bankIndex, ") reads as empty - nothing to pick up");
        return 0;
    }
    setCursorType(L, CursorType::ITEM);
    s_cursorId = held.item.itemId;
    s_cursorSlot = slot;
    s_cursorBag = -1;
    // The shared cursor as well as this file's own. Everything that receives a
    // drop reads cursorItemSlot(), and a worn bag is an equipped item like any
    // other - PickupInventoryItem below sets exactly this. Without it the bag
    // lifted onto the pointer and then every drop target reported nothing
    // held: PutItemInBag returned false, so BagSlotButton_OnClick fell through
    // to ToggleBag and the bag opened instead of moving.
    cursorItemSlot() = {-1, slot, true};
    // Same omission as the spell above: a bag dragged off its slot was held
    // invisibly. The display id falls back to the item's own, which is where
    // the equipped-item pickup below reads it from when the slot has none.
    uint32_t displayId = held.item.displayInfoId;
    if (displayId == 0) {
        if (const auto* info = gh->getItemInfo(held.item.itemId)) {
            displayId = info->displayInfoId;
        }
    }
    wowee::ui::frameXmlSetCursorItem(
        displayId ? gh->getItemIconPath(displayId) : std::string());
    // And say the slot is locked, as the equipped pickup below does.
    // IsInventoryItemLocked already answers true for it - cursorEquipSlot
    // reads the same s_cursorSlot this just set - but nothing asks again
    // without this, so the square greyed only on the next unrelated redraw.
    // One argument, because the paperdoll's handler tests `not arg2`.
    gh->fireAddonEvent("ITEM_LOCK_CHANGED", {std::to_string(slot)});
    return 0;
}

static int lua_PickupInventoryItem(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    int slot = static_cast<int>(luaL_checknumber(L, 1));
    if (slot < 1 || slot > 23) return 0;

    // Before the pickup, because the paperdoll has no SpellCanTargetItem branch
    // of its own - a left-click on a worn weapon always arrives here, and while
    // a stone or an oil is waiting for a target that click is the target.
    if (slot <= 19 && completedItemTarget(L, gh->getEquipSlotGuid(slot - 1))) return 0;

    // Worn gear is what usually needs repairing, and the paperdoll has no
    // branch of its own for it either.
    if (slot <= 19 && repairedHeldItem(gh, gh->getEquipSlotGuid(slot - 1))) return 0;

    if (droppedItemFromNowhere(L)) return 0;

    // Carrying something: equip it here, which is the other half of the drag.
    uint8_t srcBag = 0, srcSlot = 0;
    if (cursorWireSlot(srcBag, srcSlot)) {
        // an item that binds when worn asks first: UIParent's EQUIP_BIND_CONFIRM (slot) shows the EQUIP_BIND
        // popup, whose accept is EquipPendingItem - the move held back until then (AUTOEQUIP_BIND_CONFIRM is the
        // right-click form).
        const bool fromBags = !cursorItemSlot().equipped && s_cursorSlot >= 1;
        const bool binds = fromBags && ((s_cursorBag == 0 && gh->equipWouldBindFromBackpack(s_cursorSlot - 1)) ||
                                        (s_cursorBag >= 1 && s_cursorBag <= 4 && gh->equipWouldBindFromBag(s_cursorBag - 1, s_cursorSlot - 1)));
        if (binds && slot <= 19) {
            gh->setPendingEquipSwap(srcBag, srcSlot, static_cast<uint8_t>(slot - 1));
            clearCursorItem(L);
            gh->fireAddonEvent("EQUIP_BIND_CONFIRM", {std::to_string(slot)});
            return 0;
        }
        gh->swapContainerItems(srcBag, srcSlot, 0xFF,
                               static_cast<uint8_t>(slot - 1));
        clearCursorItem(L);
        return 0;
    }

    const auto& inv = gh->getInventory();
    const auto& eq = inv.getEquipSlot(static_cast<game::EquipSlot>(slot - 1));
    if (!eq.empty()) {
        setCursorType(L, CursorType::ITEM);
        s_cursorId = eq.item.itemId;
        s_cursorSlot = slot;
        s_cursorBag = -1;
        // The same three things a container pickup does, which this had none
        // of: remember where it came from, put its icon on the pointer, and say
        // the slot is locked. Without them dragging off the character sheet
        // carried nothing visible and left the slot looking untouched.
        cursorItemSlot() = {-1, slot, true};
        uint32_t displayId = eq.item.displayInfoId;
        if (displayId == 0) {
            if (const auto* info = gh->getItemInfo(eq.item.itemId)) {
                displayId = info->displayInfoId;
            }
        }
        wowee::ui::frameXmlSetCursorItem(
            displayId ? gh->getItemIconPath(displayId) : std::string());
        // One argument, not two: the paperdoll's handler is
        // `if ( not arg2 and arg1 == self:GetID() )`, so an equipment lock is
        // the slot alone. A second argument makes that test fail and the square
        // never greys.
        gh->fireAddonEvent("ITEM_LOCK_CHANGED", {std::to_string(slot)});
        LOG_WARNING("FrameXML pickup: equipment slot ", slot,
                    " item ", eq.item.itemId);
    } else {
        LOG_WARNING("FrameXML pickup: equipment slot ", slot,
                    " - nothing equipped there");
    }
    return 0;
}

// DeleteCursorItem() - destroys the item on the cursor.
//
// It only put the cursor down. Nothing was ever destroyed: the item vanished
// from the cursor, the server was never told, and the next bag update put it
// straight back. StaticPopup "DELETE_ITEM" calls this on Accept, so the whole
// drag-an-item-out-to-destroy-it gesture ended in the item reappearing.
//
// cursorWireSlot already converts the held position into the bag and slot the
// server expects, which is the same translation the drop half of a drag uses.
static int lua_DeleteCursorItem(lua_State* L) {
    auto* gh = getGameHandler(L);
    uint8_t bag = 0, slot = 0;
    if (gh && cursorWireSlot(bag, slot)) {
        // The whole stack: WoW asks about a partial stack before it gets here,
        // and the popup that calls this is the confirmation for all of it.
        gh->destroyItem(bag, slot, 0);
    }
    clearCursorItem(L);
    return 0;
}

// AutoEquipCursorItem() - equip item from cursor
static int lua_AutoEquipCursorItem(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (gh && s_cursorType == CursorType::ITEM && s_cursorId != 0) {
        gh->useItemById(s_cursorId);
    }
    clearCursorItem(L);
    return 0;
}

// --- Frame System ---
// Minimal WoW-compatible frame objects with RegisterEvent/SetScript/GetScript.
// Frames are Lua tables with a metatable that provides methods.

// Frame method: frame:RegisterEvent("EVENT")

// The modifier state comes from the keyboard rather than from ImGui, which
// learns it from events this client does not always route there once FrameXML
// owns the mouse. lua_system_api registers the same three names against
// SDL_GetModState; these agree with it now instead of racing it, and the
// duplicate Is*KeyDown bindings that used to live here are gone with them.
static bool shiftHeld() { return (SDL_GetModState() & KMOD_SHIFT) != 0; }
static bool ctrlHeld()  { return (SDL_GetModState() & KMOD_CTRL)  != 0; }
static bool altHeld()   { return (SDL_GetModState() & KMOD_ALT)   != 0; }


/// What bindings.xml declares for a modified-click action, or empty.
///
/// One list, read once. The emitter keeps every <ModifiedClick action= default=>
/// in __WoweeModifiedClick, which is the same file the key bindings panel is
/// built from - so this cannot drift from what the interface believes.
///
/// It had drifted. A table written out by hand here answered ALT for FOCUSCAST,
/// which bindings.xml declares as NONE, so alt-clicking a spell tried to cast
/// it at the focus when nothing had asked for that; and both flyout actions are
/// declared ALT and fell through to a shift default.
static std::string modifiedClickBinding(lua_State* L, const std::string& action) {
    lua_getglobal(L, "__WoweeModifiedClick");
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return {}; }
    lua_getfield(L, -1, action.c_str());
    const char* value = lua_tostring(L, -1);
    std::string out = value ? value : "";
    lua_pop(L, 2);
    return out;
}

/// Whether the modifiers a binding names are all held.
///
/// A binding is a dash-separated list ending in an optional button -
/// "SHIFT-BUTTON1", "CTRL", "NONE". The button half is the caller's business:
/// it already knows which button was pressed, and every caller here is inside
/// a handler for one.
static bool modifiersHeldFor(const std::string& binding) {
    if (binding.empty() || binding == "NONE") return false;
    bool wantShift = false, wantCtrl = false, wantAlt = false;
    std::string wantButton;
    size_t at = 0;
    while (at <= binding.size()) {
        const size_t dash = binding.find('-', at);
        const std::string part = binding.substr(
            at, dash == std::string::npos ? std::string::npos : dash - at);
        if (part == "SHIFT") wantShift = true;
        else if (part == "CTRL") wantCtrl = true;
        else if (part == "ALT") wantAlt = true;
        // A binding names a button as often as it names a modifier, and the
        // two named actions on the same modifier are told apart by nothing
        // else: CHATLINK is SHIFT-BUTTON1 and SOCKETITEM is SHIFT-BUTTON2.
        // Reading only the modifier made both true on any shift-click, so
        // shift-clicking an item in a bag put the link in chat and opened the
        // socketing window behind it - or, when the link could not be
        // inserted, only the socketing window.
        else if (part == "BUTTON1") wantButton = "LeftButton";
        else if (part == "BUTTON2") wantButton = "RightButton";
        if (dash == std::string::npos) break;
        at = dash + 1;
    }
    if (!wantShift && !wantCtrl && !wantAlt) return false;
    if (!wantButton.empty()) {
        // Only while a click is being dispatched. Asked at any other moment -
        // an OnUpdate deciding what a tooltip should say - the modifier alone
        // is the whole of the question, and the button has not been pressed.
        const std::string& clicking = currentClickButton();
        if (!clicking.empty() && clicking != wantButton) return false;
    }
    return (!wantShift || shiftHeld()) && (!wantCtrl || ctrlHeld()) &&
           (!wantAlt || altHeld());
}

// IsModifiedClick(action) → boolean
static int lua_IsModifiedClick(lua_State* L) {
    const char* action = luaL_optstring(L, 1, "");
    std::string act(action);
    for (char& c : act) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (act.empty()) {
        // No action named means "is this click modified at all", which is how
        // the paperdoll and the bags branch: IsModifiedClick() picks between
        // OnModifiedClick and the plain OnClick. Answering with shift alone
        // sent every ctrl-click down the plain path, so ctrl-clicking a worn
        // item picked it up instead of putting it in the dressing room.
        lua_pushboolean(L, (shiftHeld() || ctrlHeld() || altHeld()) ? 1 : 0);
        return 1;
    }
    const std::string binding = modifiedClickBinding(L, act);
    const bool answer = binding.empty() ? shiftHeld() : modifiersHeldFor(binding);
    // The gate the comparison tooltip goes through, said once each way.
    //
    // Shift-hovering an item that differs from the worn one produced no
    // refusal from SetHyperlinkCompareItem at all, which means FrameXML never
    // got as far as calling it - and this is what it asks first. Whether the
    // answer is yes or no, and which binding decided it, is the difference
    // between a modifier this client never sees and a comparison that is
    // refused further along.
    if (act == "COMPAREITEMS") {
        static bool saidYes = false, saidNo = false;
        bool& said = answer ? saidYes : saidNo;
        if (!said) {
            said = true;
            LOG_WARNING("IsModifiedClick(COMPAREITEMS) = ", answer ? "true" : "false",
                        ", binding '", binding.empty() ? "(none - falls back to shift)" : binding,
                        "', shift held ", shiftHeld() ? "yes" : "no");
        }
    }
    lua_pushboolean(L, answer ? 1 : 0);
    return 1;
}

// GetModifiedClick(action) → the binding it is on ("SHIFT", "CTRL-BUTTON1", "NONE")
static int lua_GetModifiedClick(lua_State* L) {
    const char* action = luaL_optstring(L, 1, "");
    std::string act(action);
    for (char& c : act) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const std::string binding = modifiedClickBinding(L, act);
    lua_pushstring(L, binding.empty() ? "SHIFT" : binding.c_str());
    return 1;
}

// SetModifiedClick(action, binding) - rebinding one from the options panel.
//
// It wrote nowhere, so the panel accepted a change and the next question about
// that action answered the old value. The table the emitter fills is the same
// one read above, so writing to it is the whole of it.
static int lua_SetModifiedClick(lua_State* L) {
    const char* action = luaL_optstring(L, 1, "");
    const char* binding = luaL_optstring(L, 2, "NONE");
    if (!action || !*action) return 0;
    std::string act(action);
    for (char& c : act) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    lua_getglobal(L, "__WoweeModifiedClick");
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return 0; }
    lua_pushstring(L, binding);
    lua_setfield(L, -2, act.c_str());
    lua_pop(L, 1);
    return 0;
}


// --- Trading ---
//
// Placing an item is the only part that needs the cursor, which is why these
// live here. The peer's side is read-only: a trade slot of theirs can be looked
// at and not touched, so clicking one does nothing rather than pretending.

// GetTradePlayerItemInfo(i) -> name, texture, numItems, isUsable, enchantment
// GetTradeTargetItemInfo(i) -> name, texture, numItems, quality, isUsable, enchantment (TradeFrame.lua:68/96)
//
// the enchantment is slot 7's: the name of the spell set to be cast on that "will not be traded" item when the
// trade completes - the partner's on this player's item, this player's on the partner's - which TradeFrame writes in
// green under it. The target form also answers its quality, which it left out, so isUsable read the quality's place.
static int pushTradeSlot(lua_State* L, game::GameHandler* gh,
                         const game::GameHandler::TradeSlot& slot, bool target, int index) {
    if (!slot.occupied || slot.itemId == 0) { return luaReturnNil(L); }
    const auto* info = gh->getItemInfo(slot.itemId);
    lua_pushstring(L, info ? info->name.c_str() : "");
    lua_pushstring(L, gh->getItemIconPath(
        info && info->displayInfoId ? info->displayInfoId : slot.displayId).c_str());
    lua_pushnumber(L, slot.stackCount);
    if (target) lua_pushnumber(L, info ? info->quality : 1);
    lua_pushboolean(L, 1);       // isUsable
    const uint32_t spell = index == game::GameHandler::TRADE_SLOT_COUNT
        ? (target ? gh->getTradeSpellOnPeerItem() : gh->getTradeSpellOnMyItem()) : 0;
    const std::string& spellName = spell ? gh->getSpellName(spell) : std::string();
    if (!spellName.empty()) lua_pushstring(L, spellName.c_str()); else lua_pushnil(L);
    return target ? 6 : 5;
}

static int lua_GetTradePlayerItemInfo(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int i = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (!gh || i < 1 || i > game::GameHandler::TRADE_SLOT_COUNT) { return luaReturnNil(L); }
    return pushTradeSlot(L, gh, gh->getMyTradeSlots()[i - 1], false, i);
}

static int lua_GetTradeTargetItemInfo(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int i = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (!gh || i < 1 || i > game::GameHandler::TRADE_SLOT_COUNT) { return luaReturnNil(L); }
    return pushTradeSlot(L, gh, gh->getPeerTradeSlots()[i - 1], true, i);
}

static int pushTradeLink(lua_State* L, game::GameHandler* gh,
                         const game::GameHandler::TradeSlot& slot) {
    const auto* info = (gh && slot.occupied) ? gh->getItemInfo(slot.itemId) : nullptr;
    if (!info || info->name.empty()) { return luaReturnNil(L); }
    const std::string link = game::itemChatLink(slot.itemId, static_cast<uint32_t>(info->quality), info->name);
    lua_pushstring(L, link.c_str());
    return 1;
}

static int lua_GetTradePlayerItemLink(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int i = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (!gh || i < 1 || i > game::GameHandler::TRADE_SLOT_COUNT) { return luaReturnNil(L); }
    return pushTradeLink(L, gh, gh->getMyTradeSlots()[i - 1]);
}

static int lua_GetTradeTargetItemLink(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int i = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (!gh || i < 1 || i > game::GameHandler::TRADE_SLOT_COUNT) { return luaReturnNil(L); }
    return pushTradeLink(L, gh, gh->getPeerTradeSlots()[i - 1]);
}

// ClickTradeButton(slot) - put what is held into the slot, or take back what is
// already there when nothing is held
static int lua_ClickTradeButton(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int i = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (!gh || i < 1 || i > game::GameHandler::TRADE_SLOT_COUNT) return 0;
    uint8_t srcBag = 0, srcSlot = 0;
    // Through the same translation as every other send. This passed FrameXML's
    // own numbering straight to the server - bags counted 0 to 4 and slots from
    // one - where the wire wants the flat space GetItemByPos reads: container
    // 255 with an absolute slot, or a worn bag's equipment slot with a 0-based
    // index inside it. The server finds no item at the slot it was given and
    // answers TRADE_STATUS_TRADE_CANCELED, so offering an item ended the trade.
    if (s_cursorType == CursorType::ITEM && s_cursorBag >= 0 &&
        cursorWireSlot(srcBag, srcSlot)) {
        gh->setTradeItem(static_cast<uint8_t>(i - 1), srcBag, srcSlot);
        clearCursorItem(L);
    } else {
        gh->clearTradeItem(static_cast<uint8_t>(i - 1));
    }
    return 0;
}

// The other side's slots belong to the other player - all but what an enchanter does to the seventh, the item they
// keep: 4.1945 a spell waiting for its item (an enchant formula's cursor) is cast at it there.
static int lua_ClickTargetTradeButton(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int i = static_cast<int>(luaL_optnumber(L, 1, 0));
    if (gh && i == game::GameHandler::TRADE_SLOT_COUNT && gh->isAwaitingItemTarget()) gh->castOnTradeTargetItem();
    return 0;
}

// 4.1954 __WoweeShowCompareTooltip(slot, index) - the SHOW_COMPARE_TOOLTIP(inventorySlot, shoppingTooltipIndex) the
// client's SetHyperlinkCompareItem raises for the worn item it compared against. This interface implements that
// method in Lua (lua_engine.cpp), which calls here at the end of a successful comparison.
static int lua_WoweeShowCompareTooltip(lua_State* L) {
    auto* gh = getGameHandler(L);
    const int slot = static_cast<int>(luaL_optnumber(L, 1, 0));
    const int index = static_cast<int>(luaL_optnumber(L, 2, 1));
    if (gh && slot >= 1 && slot <= 19)
        gh->fireAddonEvent("SHOW_COMPARE_TOOLTIP", {std::to_string(slot), std::to_string(index)});
    return 0;
}

// TRADE_REPLACE_ENCHANT's Yes (StaticPopup.lua:2359).
static int lua_ReplaceTradeEnchant(lua_State* L) {
    if (auto* gh = getGameHandler(L)) gh->replaceTradeEnchant();
    return 0;
}

static int lua_SetTradeMoney(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (gh) gh->setTradeGold(static_cast<uint64_t>(luaL_optnumber(L, 1, 0)));
    return 0;
}

static int lua_CloseTrade(lua_State* L) {
    if (auto* gh = getGameHandler(L)) gh->cancelTrade();
    return 0;
}

static int lua_BeginTrade(lua_State* L) {
    if (auto* gh = getGameHandler(L)) gh->acceptTradeRequest();
    return 0;
}

// --- Keybinding API ---
//
// Which commands exist, and in what order, comes from bindings.xml: the emitter
// turns it into __WoweeBindings (the list the UI walks, header rows included)
// and __WoweeBindingScripts (what each one runs). What each is *bound to* lives
// here instead, because it outlives any one Lua state and has to reach a file.

namespace {

/// command → its two keys, empty meaning not bound. Two because the UI offers a
/// primary and a secondary and will write either.
std::map<std::string, std::array<std::string, 2>>& bindingKeys() {
    static std::map<std::string, std::array<std::string, 2>> keys;
    return keys;
}

std::string bindingsFilePath() {
    return core::getConfigRoot() + "/bindings.cfg";
}

/// ImGui spells keys as "C" and "Space"; the interface expects "C" and "SPACE",
/// and compares them as strings everywhere.
std::string wowKeyFromImGui(ImGuiKey key) {
    // An action with nothing bound to it answers "None", which uppercased is a
    // perfectly ordinary-looking key name and would show as one.
    if (key == ImGuiKey_None) return "";
    const char* name = ImGui::GetKeyName(key);
    if (!name || !*name) return "";
    std::string out(name);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

/// The commands the client has a real action behind. Rebinding one of these has
/// to reach the manager, or the list would show the new key while the client
/// went on answering to the old one.
struct LiveBinding {
    const char* command;
    wowee::ui::KeybindingManager::Action action;
};
const LiveBinding kLiveBindings[] = {
    {"TOGGLECHARACTER0",  wowee::ui::KeybindingManager::Action::TOGGLE_CHARACTER_SCREEN},
    {"TOGGLEBACKPACK",    wowee::ui::KeybindingManager::Action::TOGGLE_BAGS},
    {"TOGGLESPELLBOOK",   wowee::ui::KeybindingManager::Action::TOGGLE_SPELLBOOK},
    {"TOGGLETALENTS",     wowee::ui::KeybindingManager::Action::TOGGLE_TALENTS},
    {"TOGGLEQUESTLOG",    wowee::ui::KeybindingManager::Action::TOGGLE_QUESTS},
    {"TOGGLEWORLDMAP",    wowee::ui::KeybindingManager::Action::TOGGLE_WORLD_MAP},
    {"TOGGLEMINIMAP",     wowee::ui::KeybindingManager::Action::TOGGLE_MINIMAP},
    {"TOGGLEACHIEVEMENT", wowee::ui::KeybindingManager::Action::TOGGLE_ACHIEVEMENTS},
    {"TOGGLEGUILDTAB",    wowee::ui::KeybindingManager::Action::TOGGLE_GUILD_ROSTER},
};

/// The named key whose name matches, or none. ImGui offers no reverse lookup,
/// and the set is small enough that walking it costs nothing next to the file
/// write that follows a rebind.
ImGuiKey imGuiKeyFromWow(const std::string& name) {
    if (name.empty()) return ImGuiKey_None;
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
        if (wowKeyFromImGui(static_cast<ImGuiKey>(k)) == name) {
            return static_cast<ImGuiKey>(k);
        }
    }
    return ImGuiKey_None;
}

/// Tells the client what a command is bound to now, for the commands it acts
/// on. Silent for the rest, which are listed and saved but not yet answered.
/// Hand a binding to the client's own keybinding manager, if it answers that
/// command at all.
///
/// Two things do not survive this, both worth knowing before chasing either as
/// a bug.
///
/// A second key for one command is accepted, works for the session and is gone
/// at the next start. The interface allows two per command and this manager
/// holds one per action, so what is pushed here is keys[0] - the primary - and
/// the other lives only in the Lua map above, which nothing saves. Setting a
/// primary does persist: rebinding the bags from B to N writes toggle_bags=N
/// and comes back as N. Making the second key stick means the manager holding
/// two, which is a change to what a binding is here rather than a repair.
///
/// A binding for a command not in kLiveBindings does not reach the client at
/// all, and is not saved either. That is the intended half of this: those are
/// the commands the interface answers for itself.
void pushBindingToClient(const std::string& command, const std::string& key) {
    for (const auto& live : kLiveBindings) {
        if (command != live.command) continue;
        const ImGuiKey imKey = imGuiKeyFromWow(key);
        wowee::ui::KeybindingManager::getInstance().setKeyForAction(live.action, imKey);
        return;
    }
}

/// The key the client is listening for, when this is a command it acts on.
///
/// Read at the moment it is asked rather than from the copy below, because the
/// client's own settings panel can rebind these too - and then the copy is a
/// second answer to a question the manager already owns, one keystroke out of
/// date and shown on every action button.
std::optional<std::string> liveKeyFor(const std::string& command) {
    for (const auto& live : kLiveBindings) {
        if (command != live.command) continue;
        std::string key =
            wowKeyFromImGui(wowee::ui::KeybindingManager::getInstance()
                                .getKeyForAction(live.action));
        if (key.empty()) return std::nullopt;
        return key;
    }
    return std::nullopt;
}

/// The keys the client is actually listening for, asked of the manager that
/// listens rather than restated here - a second copy would be wrong the moment
/// either side moved. Commands the client has no action for keep their retail
/// default, so the list reads correctly even where nothing acts on it yet.
/// The keys the client's own code polls for the commands it performs itself
/// (clientActsOnBinding): movement and the action bar, Tab targeting, Enter and
/// slash for chat, Z to sheathe. `listed` rows seed the bindings list too.
struct ClientDefaultKey { const char* command; const char* key; bool listed; };
constexpr ClientDefaultKey kClientDefaultKeys[] = {
    {"MOVEFORWARD", "W", true},   {"MOVEBACKWARD", "S", true},
    {"TURNLEFT", "A", true},      {"TURNRIGHT", "D", true},
    {"STRAFELEFT", "Q", true},    {"STRAFERIGHT", "E", true},
    {"JUMP", "SPACE", true},      {"TOGGLEAUTORUN", "NUMLOCK", true},
    {"TOGGLEGAMEMENU", "ESCAPE", true},
    {"SCREENSHOT", "PRINTSCREEN", true},
    {"ACTIONBUTTON1", "1", true}, {"ACTIONBUTTON2", "2", true},
    {"ACTIONBUTTON3", "3", true}, {"ACTIONBUTTON4", "4", true},
    {"ACTIONBUTTON5", "5", true}, {"ACTIONBUTTON6", "6", true},
    {"ACTIONBUTTON7", "7", true}, {"ACTIONBUTTON8", "8", true},
    {"ACTIONBUTTON9", "9", true}, {"ACTIONBUTTON10", "0", true},
    {"ACTIONBUTTON11", "-", true},{"ACTIONBUTTON12", "=", true},
    {"TARGETNEARESTENEMY", "TAB", false}, {"OPENCHAT", "ENTER", false},
    {"OPENCHATSLASH", "/", false},        {"TOGGLESHEATH", "Z", false},
};

void seedBindingDefaults() {
    auto& keys = bindingKeys();
    if (!keys.empty()) return;

    for (const auto& d : kClientDefaultKeys) if (d.listed) keys[d.command] = {d.key, ""};

    // Where a command corresponds to something the client really does, the key
    // shown is the one it really answers to.
    auto& manager = wowee::ui::KeybindingManager::getInstance();
    for (const auto& live : kLiveBindings) {
        const std::string key = wowKeyFromImGui(manager.getKeyForAction(live.action));
        if (!key.empty()) keys[live.command] = {key, ""};
    }
}

/// The command list the emitter built, or zero if bindings.xml never loaded.
int bindingCount(lua_State* L) {
    lua_getglobal(L, "__WoweeBindings");
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return 0; }
    const int n = static_cast<int>(lua_objlen(L, -1));
    lua_pop(L, 1);
    return n;
}

/// The command at a one-based position, empty when out of range.
std::string bindingAt(lua_State* L, int index) {
    lua_getglobal(L, "__WoweeBindings");
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return ""; }
    lua_rawgeti(L, -1, index);
    const char* s = lua_tostring(L, -1);
    std::string out = s ? s : "";
    lua_pop(L, 2);
    return out;
}

}  // namespace

bool clientActsOnBinding(const std::string& command) {
    // The nine the client really performs, asked of the same list that keeps
    // their keys in step rather than restated - a second copy would be wrong
    // the moment either side moved.
    for (const auto& live : kLiveBindings) {
        if (command == live.command) return true;
    }
    // And the rest of what the client answers without going through a binding
    // at all. Each is a real call site: movement and jumping are polled every
    // frame, the action bar takes 1 through 0 and the two beside them in
    // GameScreen, chat opens on Enter and on slash, Tab targets, and Escape has
    // a whole chain of its own in escape_action.hpp.
    //
    // By command rather than by key, because the conflict is that the *action*
    // happens twice. Most bindings toggle something, so two answers to one
    // press cancel out and the key reads as dead - which is worse than doing
    // nothing, since it looks like the binding never ran.
    static constexpr const char* kClientAnswers[] = {
        "MOVEFORWARD", "MOVEBACKWARD", "TURNLEFT", "TURNRIGHT",
        "STRAFELEFT", "STRAFERIGHT", "JUMP", "TOGGLEAUTORUN", "TOGGLERUN",
        "TOGGLEGAMEMENU", "OPENCHAT", "OPENCHATSLASH", "TARGETNEARESTENEMY",
        "SCREENSHOT", "TOGGLESHEATH",
        "ACTIONBUTTON1", "ACTIONBUTTON2", "ACTIONBUTTON3", "ACTIONBUTTON4",
        "ACTIONBUTTON5", "ACTIONBUTTON6", "ACTIONBUTTON7", "ACTIONBUTTON8",
        "ACTIONBUTTON9", "ACTIONBUTTON10", "ACTIONBUTTON11", "ACTIONBUTTON12",
    };
    for (const char* name : kClientAnswers) {
        if (command == name) return true;
    }
    return false;
}

// the realm's account data for the key bindings (bindings-cache.wtf: the account's slot 2, then the
// character's slot 3 over it, as the reference client layers CHARACTER_BINDINGS over ACCOUNT_BINDINGS). Applied once
// per copy the server sends; a key moves off whatever held it first, as SetBinding does.
static uint32_t s_appliedBindingRevision[2] = {0, 0};
static void applyAccountBindings(lua_State* L) {
    auto* gh = getGameHandler(L);
    if (!gh) return;
    namespace ad = wowee::game::account_data;
    bool changed = false;
    for (uint32_t slot : {uint32_t(ad::GlobalBindings), uint32_t(ad::CharacterBindings)}) {
        const uint32_t revision = gh->getAccountDataRevision(slot);
        uint32_t& applied = s_appliedBindingRevision[slot - ad::GlobalBindings];
        if (revision == applied) continue;
        applied = revision;
        const auto& data = gh->getAccountDataSlot(slot);
        if (!data.loaded) continue;
        const auto rows = ad::parseBindings(data.data);
        if (rows.empty()) continue;
        std::map<std::string, std::array<std::string, 2>> fresh;
        for (const auto& [key, command] : rows) {
            auto& keys = fresh[command];
            if (keys[0].empty()) keys[0] = key; else if (keys[1].empty() && keys[0] != key) keys[1] = key;
        }
        for (auto& [command, keys] : fresh) {
            for (auto& [existing, held] : bindingKeys())
                for (std::string& k : held) if (existing != command && !k.empty() && (k == keys[0] || k == keys[1])) {
                    k.clear(); pushBindingToClient(existing, held[0].empty() ? held[1] : held[0]);
                }
            bindingKeys()[command] = keys;
            pushBindingToClient(command, keys[0]);
        }
        changed = true;
    }
    if (changed) gh->fireAddonEvent("UPDATE_BINDINGS", {});
}

// GetBindingKey(command) → key1, key2 (or nil)
static int lua_GetBindingKey(lua_State* L) {
    seedBindingDefaults();
    applyAccountBindings(L);
    const std::string command = luaL_checkstring(L, 1);
    if (auto live = liveKeyFor(command)) {
        lua_pushstring(L, live->c_str());
        lua_pushnil(L);
        return 2;
    }
    auto it = bindingKeys().find(command);
    if (it == bindingKeys().end()) { lua_pushnil(L); lua_pushnil(L); return 2; }
    for (const std::string& key : it->second) {
        if (key.empty()) lua_pushnil(L); else lua_pushstring(L, key.c_str());
    }
    return 2;
}

// GetBindingAction(key[, checkOverride]) → command (or nil). With checkOverride
// the override layer answers first, as it does for a keypress.
static int lua_GetBindingAction(lua_State* L) {
    const std::string command =
        bindingCommandForKey(L, luaL_checkstring(L, 1), lua_toboolean(L, 2) != 0, nullptr);
    if (command.empty()) lua_pushnil(L); else lua_pushstring(L, command.c_str());
    return 1;
}

// GetNumBindings() → how many rows the list has, headers included
static int lua_GetNumBindings(lua_State* L) {
    lua_pushinteger(L, bindingCount(L));
    return 1;
}

// GetBinding(index) → command, key1, key2. A header row is a command like
// "HEADER_MOVEMENT" with no keys, which is how the UI tells the two apart.
static int lua_GetBinding(lua_State* L) {
    seedBindingDefaults();
    applyAccountBindings(L);
    const int index = static_cast<int>(luaL_checkinteger(L, 1));
    const std::string command = bindingAt(L, index);
    if (command.empty()) { lua_pushnil(L); return 1; }
    lua_pushstring(L, command.c_str());
    if (auto live = liveKeyFor(command)) {
        lua_pushstring(L, live->c_str());
        lua_pushnil(L);
        return 3;
    }
    auto it = bindingKeys().find(command);
    if (it == bindingKeys().end()) { lua_pushnil(L); lua_pushnil(L); return 3; }
    for (const std::string& key : it->second) {
        if (key.empty()) lua_pushnil(L); else lua_pushstring(L, key.c_str());
    }
    return 3;
}

// SetBinding(key, command) → true. A nil command clears whatever holds the key,
// which is how the UI unbinds.
static int lua_SetBinding(lua_State* L) {
    seedBindingDefaults();
    applyAccountBindings(L);
    const std::string key = luaL_checkstring(L, 1);
    const char* command = lua_isnoneornil(L, 2) ? nullptr : luaL_checkstring(L, 2);
    // Binding a key to the command that already holds it changes nothing and
    // is not announced: ConsolePort re-applies its calibration (one SetBinding
    // per pad button) from its own UPDATE_BINDINGS handler, and announcing that
    // would have it do so again every frame.
    if (command) {
        const auto held = bindingKeys().find(command);
        if (held != bindingKeys().end() && (held->second[0] == key || held->second[1] == key)) {
            lua_pushboolean(L, 1);
            return 1;
        }
    }

    // A key belongs to one command at a time, so it leaves the one that had it
    // before it joins another - otherwise both claim it and which one answers
    // depends on map order.
    for (auto& [existing, keys] : bindingKeys()) {
        for (std::string& slot : keys) {
            if (slot != key) continue;
            slot.clear();
            // The command that just lost the key has to be told, not only the
            // one that gained it, or the client answers to both. What it
            // answers to now is whichever slot still holds something, which is
            // not always the first.
            pushBindingToClient(existing, keys[0].empty() ? keys[1] : keys[0]);
        }
    }
    if (command) {
        auto& keys = bindingKeys()[command];
        if (keys[0].empty()) keys[0] = key; else keys[1] = key;
        pushBindingToClient(command, keys[0]);
    }
    // Six frames wait on this, the action buttons among them: it is what
    // redraws the little key printed in the corner. Without it a rebind takes
    // effect while every button goes on showing the old key.
    if (auto* gh = getGameHandler(L)) gh->fireAddonEvent("UPDATE_BINDINGS", {});
    lua_pushboolean(L, 1);
    return 1;
}

// SaveBindings(which) → writes what is bound where, for the next run
static int lua_SaveBindings(lua_State* L) {
    const std::string path = bindingsFilePath();
    std::error_code ec;
    std::filesystem::create_directories(
        std::filesystem::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        LOG_WARNING("Could not write the key bindings to ", path);
        return 0;
    }
    for (const auto& [command, keys] : bindingKeys()) {
        // Both slots on one line, the second empty when there is no second key,
        // so a command that lost one is recorded as having lost it.
        out << command << "=" << keys[0] << "," << keys[1] << "\n";
    }
    // and to the realm's account data, the set SaveBindings was asked for: ACCOUNT_BINDINGS (1) is the
    // account's bindings-cache.wtf (slot 2), CHARACTER_BINDINGS (2) the character's (slot 3).
    if (auto* gh = getGameHandler(L)) {
        namespace ad = wowee::game::account_data;
        const int which = static_cast<int>(luaL_optinteger(L, 1, 1));
        gh->queueAccountDataUpload(which == 2 ? uint32_t(ad::CharacterBindings) : uint32_t(ad::GlobalBindings),
                                   ad::writeBindings(bindingKeys()));
    }
    return 0;
}

// LoadBindings(which) → what a previous run saved, over the defaults
static int lua_LoadBindings(lua_State* L) {
    (void)L;
    seedBindingDefaults();
    applyAccountBindings(L);
    std::ifstream in(bindingsFilePath());
    if (!in) return 0;   // Nothing saved yet is not a failure.
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string command = line.substr(0, eq);
        const std::string rest = line.substr(eq + 1);
        const size_t comma = rest.find(',');
        bindingKeys()[command] = {
            rest.substr(0, comma),
            comma == std::string::npos ? "" : rest.substr(comma + 1)
        };
        // What was saved is what the client should answer to, not what it
        // started with - otherwise a rebind survives in the list and nowhere
        // else, and only until the next save overwrites it.
        pushBindingToClient(command, bindingKeys()[command][0]);
    }
    // a copy the realm sent this session is newer than the file (only newer copies are fetched): it goes
    // back over what the file restored.
    s_appliedBindingRevision[0] = s_appliedBindingRevision[1] = 0;
    applyAccountBindings(L);
    if (auto* gh = getGameHandler(L)) gh->fireAddonEvent("UPDATE_BINDINGS", {});
    return 0;
}

// ---- Override bindings, and what running a binding means ---------------------
//
// 3.3.5a keeps a layer above the saved bindings: override bindings, owned by a
// frame (SetOverrideBinding*, gone with ClearOverrideBindings(owner) and with
// the UI), the priority ones ahead of the rest. A key answers the newest
// override that holds it, and only without one its ordinary binding.
// restrictedframes.lua builds the secure SetBinding*/ClearBindings frame methods
// on these, and ConsolePort applies its whole controller layout through them
// (ConsolePort/Config/Binds.lua LoadBindingSet: SetOverrideBinding(handler,
// false, modifier..key, command)). They used to be accepted and dropped, so no
// override ever answered a key.
namespace {
struct OverrideBinding {
    const void* owner;
    bool priority;
    std::string command;
    uint64_t order;
};
std::map<std::string, std::vector<OverrideBinding>>& overrideBindings() {
    static std::map<std::string, std::vector<OverrideBinding>> overrides;
    return overrides;
}
uint64_t s_overrideOrder = 0;
bool s_overridesDirty = false;
std::string s_overridesAnnounced;

/// The override a key answers to: priority before ordinary, newest first.
const OverrideBinding* overrideFor(const std::string& key) {
    auto it = overrideBindings().find(key);
    if (it == overrideBindings().end()) return nullptr;
    const OverrideBinding* best = nullptr;
    for (const auto& o : it->second) {
        if (!best || o.priority > best->priority ||
            (o.priority == best->priority && o.order > best->order)) best = &o;
    }
    return best;
}

/// The command for a key as an override would bind it: the key, its owner and
/// priority are the first three arguments of every SetOverrideBinding* call.
int setOverride(lua_State* L, const std::string& command) {
    luaL_checkany(L, 1);
    const void* owner = lua_topointer(L, 1);
    const bool priority = lua_toboolean(L, 2) != 0;
    const std::string key = canonicalBindingKey(luaL_checkstring(L, 3));
    auto& list = overrideBindings()[key];
    list.erase(std::remove_if(list.begin(), list.end(),
                              [owner](const OverrideBinding& o) { return o.owner == owner; }),
               list.end());
    if (!command.empty()) list.push_back({owner, priority, command, ++s_overrideOrder});
    if (list.empty()) overrideBindings().erase(key);
    s_overridesDirty = true;
    return 0;
}

/// The key the client itself polls for a command it performs natively: the
/// live manager's key for the panels, otherwise the fixed key of the client's
/// own movement / action bar / targeting code (see kClientAnswers).
std::string clientKeyForCommand(const std::string& command) {
    if (auto live = liveKeyFor(command)) return *live;
    for (const auto& d : kClientDefaultKeys) if (command == d.command) return d.key;
    return {};
}
}  // namespace

std::string canonicalBindingKey(std::string key) {
    for (char& c : key) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    bool alt = false, ctrl = false, shift = false;
    for (;;) {
        if (key.size() > 4 && key.compare(0, 4, "ALT-") == 0) { alt = true; key.erase(0, 4); }
        else if (key.size() > 5 && key.compare(0, 5, "CTRL-") == 0) { ctrl = true; key.erase(0, 5); }
        else if (key.size() > 6 && key.compare(0, 6, "SHIFT-") == 0) { shift = true; key.erase(0, 6); }
        else break;
    }
    return std::string(alt ? "ALT-" : "") + (ctrl ? "CTRL-" : "") + (shift ? "SHIFT-" : "") + key;
}

ClientInputHooks& clientInputHooks() {
    static ClientInputHooks hooks;
    return hooks;
}

std::string bindingCommandForKey(lua_State* L, const std::string& rawKey, bool checkOverride,
                                 bool* viaOverride) {
    seedBindingDefaults();
    applyAccountBindings(L);
    const std::string key = canonicalBindingKey(rawKey);
    if (viaOverride) *viaOverride = false;
    if (checkOverride) {
        if (const auto* o = overrideFor(key)) {
            if (viaOverride) *viaOverride = true;
            return o->command;
        }
    }
    for (const auto& [command, keys] : bindingKeys()) {
        if ((!keys[0].empty() && canonicalBindingKey(keys[0]) == key) ||
            (!keys[1].empty() && canonicalBindingKey(keys[1]) == key)) return command;
    }
    return {};
}

void resetOverrideBindings() {
    overrideBindings().clear();
    s_overridesDirty = false;
    s_overridesAnnounced.clear();
}

void flushOverrideBindingEvents(lua_State* L) {
    if (!s_overridesDirty) return;
    s_overridesDirty = false;
    // UPDATE_BINDINGS once per frame and only for a real change: a binding
    // set rebuilt to what it already was (ConsolePort clears and re-applies its
    // whole layout on every UPDATE_BINDINGS) is no change, and announcing it
    // would have the addon rebuild it again on the next frame, forever.
    std::string signature;
    for (const auto& [key, list] : overrideBindings()) {
        if (const auto* o = overrideFor(key)) signature += key + "=" + o->command + "\n";
    }
    if (signature == s_overridesAnnounced) return;
    s_overridesAnnounced = signature;
    lua_getfield(L, LUA_REGISTRYINDEX, "wowee_lua_engine");
    auto* engine = static_cast<LuaEngine*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    if (engine) engine->fireEvent("UPDATE_BINDINGS", {});
}

bool holdClientBinding(const std::string& command, bool down) {
    auto& hooks = clientInputHooks();
    if (!hooks.holdKey) return false;
    const std::string key = clientKeyForCommand(command);
    if (key.empty()) return false;
    hooks.holdKey(key, down);
    return true;
}

bool runBindingCommand(lua_State* L, const std::string& command, bool down, bool clientKey) {
    if (command.empty()) return false;
    const int top = lua_gettop(L);
    auto callGlobal = [&](const char* fn, const std::string& a, const char* b, int nb) {
        lua_getglobal(L, fn);
        if (!lua_isfunction(L, -1)) { lua_settop(L, top); return false; }
        lua_pushstring(L, a.c_str());
        if (nb > 1) lua_pushstring(L, b);
        if (nb > 2) lua_pushboolean(L, down ? 1 : 0);
        if (lua_pcall(L, nb, 1, 0) != 0) {
            LOG_WARNING("Binding ", command, " failed: ", luaL_optstring(L, -1, "?"));
            lua_settop(L, top);
            return false;
        }
        const bool ran = lua_isnil(L, -1) || lua_toboolean(L, -1) != 0;
        lua_settop(L, top);
        return ran;
    };
    // The four command shapes the Set*Binding* families write.
    if (command.compare(0, 6, "CLICK ") == 0) {
        std::string target = command.substr(6), button = "LeftButton";
        if (const size_t colon = target.find(':'); colon != std::string::npos) {
            button = target.substr(colon + 1);
            target.resize(colon);
        }
        return callGlobal("__WoweeClickBinding", target, button.c_str(), 3);
    }
    for (const auto& [prefix, fn] : {std::pair<const char*, const char*>{"SPELL ", "CastSpellByName"},
                                    {"ITEM ", "UseItemByName"}, {"MACRO ", "RunMacro"}}) {
        const size_t n = std::strlen(prefix);
        if (command.compare(0, n, prefix) != 0) continue;
        // Cast, use and run on the press, as the real client does.
        return down ? callGlobal(fn, command.substr(n), nullptr, 1) : true;
    }
    // A command the client performs itself. Through its own key the client's
    // poll already acts, and running it here too would do it twice; through
    // any other key - an override, ConsolePort's F11 for JUMP - the client's
    // key is held for exactly as long as this one, which is what the command
    // means to the client.
    if (clientActsOnBinding(command)) {
        if (clientKey) return false;
        if (holdClientBinding(command, down)) return true;
    }
    lua_getglobal(L, "__WoweeBindingScripts");
    if (!lua_istable(L, -1)) { lua_settop(L, top); return false; }
    lua_getfield(L, -1, command.c_str());
    if (!lua_isfunction(L, -1)) { lua_settop(L, top); return false; }
    if (!down) {
        // Only bindings declared runOnUp hear the release (Bindings.xml).
        lua_getglobal(L, "__WoweeBindingRunOnUp");
        const bool runOnUp = lua_istable(L, -1) &&
            (lua_getfield(L, -1, command.c_str()), lua_toboolean(L, -1) != 0);
        if (!runOnUp) { lua_settop(L, top); return true; }
        lua_settop(L, top + 2);
    }
    lua_pushstring(L, down ? "down" : "up");
    if (lua_pcall(L, 1, 0, 0) != 0) {
        LOG_WARNING("Binding ", command, " failed: ", luaL_optstring(L, -1, "?"));
        lua_settop(L, top);
        return false;
    }
    lua_settop(L, top);
    return true;
}

// RunBinding(command, keystate) → runs the command as its key would
static int lua_RunBinding(lua_State* L) {
    const std::string command = luaL_checkstring(L, 1);
    const char* keystate = lua_isnoneornil(L, 2) ? "down" : luaL_checkstring(L, 2);
    runBindingCommand(L, command, std::strcmp(keystate, "up") != 0, false);
    return 0;
}

// SetOverrideBinding(owner, isPriority, key, command) - nil command clears it.
static int lua_SetOverrideBinding(lua_State* L) {
    return setOverride(L, lua_isnoneornil(L, 4) ? std::string() : std::string(luaL_checkstring(L, 4)));
}
// SetOverrideBindingClick(owner, isPriority, key, buttonName[, mouseButton])
static int lua_SetOverrideBindingClick(lua_State* L) {
    if (lua_isnoneornil(L, 4)) return setOverride(L, {});
    return setOverride(L, std::string("CLICK ") + luaL_checkstring(L, 4) + ":" +
                              luaL_optstring(L, 5, "LeftButton"));
}
static int lua_SetOverrideBindingSpell(lua_State* L) {
    return setOverride(L, lua_isnoneornil(L, 4) ? std::string() : "SPELL " + std::string(luaL_checkstring(L, 4)));
}
static int lua_SetOverrideBindingMacro(lua_State* L) {
    return setOverride(L, lua_isnoneornil(L, 4) ? std::string() : "MACRO " + std::string(luaL_checkstring(L, 4)));
}
static int lua_SetOverrideBindingItem(lua_State* L) {
    return setOverride(L, lua_isnoneornil(L, 4) ? std::string() : "ITEM " + std::string(luaL_checkstring(L, 4)));
}
// ClearOverrideBindings(owner) - every override this owner holds.
static int lua_ClearOverrideBindings(lua_State* L) {
    luaL_checkany(L, 1);
    const void* owner = lua_topointer(L, 1);
    for (auto it = overrideBindings().begin(); it != overrideBindings().end();) {
        auto& list = it->second;
        const size_t before = list.size();
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [owner](const OverrideBinding& o) { return o.owner == owner; }),
                   list.end());
        if (list.size() != before) s_overridesDirty = true;
        it = list.empty() ? overrideBindings().erase(it) : std::next(it);
    }
    return 0;
}
// SetBindingClick/Spell/Item/Macro(key, target[, mouseButton]) - the saved
// binding layer's own forms of the same four command shapes.
static int setBindingTo(lua_State* L, const std::string& command) {
    const std::string key = luaL_checkstring(L, 1);
    lua_settop(L, 0);
    lua_pushstring(L, key.c_str());
    lua_pushstring(L, command.c_str());
    return lua_SetBinding(L);
}
static int lua_SetBindingClick(lua_State* L) {
    return setBindingTo(L, std::string("CLICK ") + luaL_checkstring(L, 2) + ":" + luaL_optstring(L, 3, "LeftButton"));
}
static int lua_SetBindingSpell(lua_State* L) { return setBindingTo(L, "SPELL " + std::string(luaL_checkstring(L, 2))); }
static int lua_SetBindingItem(lua_State* L) { return setBindingTo(L, "ITEM " + std::string(luaL_checkstring(L, 2))); }
static int lua_SetBindingMacro(lua_State* L) { return setBindingTo(L, "MACRO " + std::string(luaL_checkstring(L, 2))); }

// The movement, camera and mouse-look calls behind Bindings.xml's own scripts
// (MOVEFORWARD runs MoveForwardStart, JUMP runs JumpOrAscendStart, ...). This
// client polls those keys itself, so each call holds the client's key for the
// command until its Stop - the same thing the key does. They were no-ops, so a
// binding, a macro or an addon (ConsolePort hooks them for its camera) reached
// nothing.
static int holdFromLua(lua_State* L, const char* command, bool down) {
    (void)L;
    holdClientBinding(command, down);
    return 0;
}
#define WOWEE_HOLD(name, command, down) \
    static int lua_##name(lua_State* L) { return holdFromLua(L, command, down); }
WOWEE_HOLD(MoveForwardStart, "MOVEFORWARD", true)   WOWEE_HOLD(MoveForwardStop, "MOVEFORWARD", false)
WOWEE_HOLD(MoveBackwardStart, "MOVEBACKWARD", true) WOWEE_HOLD(MoveBackwardStop, "MOVEBACKWARD", false)
WOWEE_HOLD(TurnLeftStart, "TURNLEFT", true)         WOWEE_HOLD(TurnLeftStop, "TURNLEFT", false)
WOWEE_HOLD(TurnRightStart, "TURNRIGHT", true)       WOWEE_HOLD(TurnRightStop, "TURNRIGHT", false)
WOWEE_HOLD(StrafeLeftStart, "STRAFELEFT", true)     WOWEE_HOLD(StrafeLeftStop, "STRAFELEFT", false)
WOWEE_HOLD(StrafeRightStart, "STRAFERIGHT", true)   WOWEE_HOLD(StrafeRightStop, "STRAFERIGHT", false)
WOWEE_HOLD(JumpOrAscendStart, "JUMP", true)         WOWEE_HOLD(AscendStop, "JUMP", false)
#undef WOWEE_HOLD
// ToggleAutoRun() is one press of the autorun key.
static int lua_ToggleAutoRun(lua_State* L) {
    holdClientBinding("TOGGLEAUTORUN", true);
    holdClientBinding("TOGGLEAUTORUN", false);
    (void)L;
    return 0;
}
// MouselookStart/MouselookStop/IsMouselooking - the camera follows the mouse
// (on the pad: the right stick turns the camera rather than moving a cursor).
static bool s_mouselook = false;
static int lua_MouselookStart(lua_State* L) {
    (void)L;
    s_mouselook = true;
    if (clientInputHooks().setMouselook) clientInputHooks().setMouselook(true);
    return 0;
}
static int lua_MouselookStop(lua_State* L) {
    (void)L;
    s_mouselook = false;
    if (clientInputHooks().setMouselook) clientInputHooks().setMouselook(false);
    return 0;
}
static int lua_IsMouselooking(lua_State* L) {
    const bool on = clientInputHooks().mouselooking ? clientInputHooks().mouselooking() : s_mouselook;
    lua_pushboolean(L, on ? 1 : 0);
    return 1;
}
// CameraZoomIn(increment) / CameraZoomOut(increment) - yards, toward or away
// from the player, within the camera's own limits.
static int zoomCamera(lua_State* L, float sign) {
    const float yards = static_cast<float>(luaL_optnumber(L, 1, 1.0));
    if (auto* svc = getLuaServices(L); svc && svc->zoomCamera) svc->zoomCamera(sign * yards);
    return 0;
}
static int lua_CameraZoomIn(lua_State* L) { return zoomCamera(L, 1.0f); }
static int lua_CameraZoomOut(lua_State* L) { return zoomCamera(L, -1.0f); }
// FlipCameraYaw(degrees) - turns the camera about the player.
static int lua_FlipCameraYaw(lua_State* L) {
    const float degrees = static_cast<float>(luaL_checknumber(L, 1));
    if (auto* svc = getLuaServices(L); svc && svc->turnCamera) svc->turnCamera(degrees);
    return 0;
}

// P19 SetView(n) / SaveView(n) / ResetView(n), n 1..5, and NextView() / PrevView(): the stored
// camera views the SETVIEW / SAVEVIEW / RESETVIEW / NEXTVIEW / PREVVIEW bindings call.
static int cameraView(lua_State* L, char op, int index) {
    if (auto* svc = getLuaServices(L); svc && svc->cameraView) svc->cameraView(op, index);
    return 0;
}
static int lua_SetView(lua_State* L) { return cameraView(L, 's', static_cast<int>(luaL_checknumber(L, 1))); }
static int lua_SaveView(lua_State* L) { return cameraView(L, 'v', static_cast<int>(luaL_checknumber(L, 1))); }
static int lua_ResetView(lua_State* L) { return cameraView(L, 'r', static_cast<int>(luaL_checknumber(L, 1))); }
static int lua_NextView(lua_State* L) { return cameraView(L, 'n', 1); }
static int lua_PrevView(lua_State* L) { return cameraView(L, 'n', -1); }

// Frame methods: SetPoint, SetSize, SetWidth, SetHeight, GetWidth, GetHeight, GetCenter, SetAlpha, GetAlpha

void registerActionLuaAPI(lua_State* L) {
    static const struct { const char* name; lua_CFunction func; } api[] = {
                {"HasAction",           lua_HasAction},
                // A macro's name, which only a macro has; ActionButton_Update
                // shows it under the icon and expects nothing for a spell.
                // GetActionText(slot) → the name written under the button.
                //
                // Only a macro has one, which is what the action button draws
                // in its Name font string - so with nil answered for every slot
                // a bar full of macros was a row of nameless icons, all of them
                // the same question mark unless the player had picked an icon.
                // The names were there: GetMacroInfo has been reading them off
                // the same handler all along.
                {"GetActionText", [](lua_State* L) -> int {
            int count=0;if(vehicleAction(L,VehicleActionRead::Text,count))return count;
            auto* gh = getGameHandler(L);
            const int slot = static_cast<int>(luaL_optnumber(L, 1, 0)) - 1;
            if (!gh || slot < 0) { lua_pushnil(L); return 1; }
            const auto& bar = gh->getActionBar();
            if (slot >= static_cast<int>(bar.size())) { lua_pushnil(L); return 1; }
            const auto& action = bar[static_cast<size_t>(slot)];
            if (action.type == game::ActionBarSlot::EQUIPMENT_SET) {   // 4.1948 a set button is named for its set
                const auto* set = equipmentSetById(gh, action.id);
                if (set) lua_pushstring(L, set->name.c_str()); else lua_pushnil(L);
                return 1;
            }
            if (action.type != game::ActionBarSlot::MACRO) { lua_pushnil(L); return 1; }
            const std::string name = gh->getMacroName(action.id);
            if (name.empty()) { lua_pushnil(L); return 1; }
            lua_pushstring(L, name.c_str());
            return 1;
        }},
                // Whether the action has a range to be in or out of. Nothing
                // here tracks that yet, and false is what "no range check"
                // looks like - the button simply never dims for distance.
                {"ActionHasRange",      [](lua_State* L) -> int {
                    int count=0;if(vehicleAction(L,VehicleActionRead::HasRange,count))return count;
                    lua_pushboolean(L, 0);
                    return 1;
                }},
                {"GetActionTexture",    lua_GetActionTexture},
                {"IsCurrentAction",     lua_IsCurrentAction},
                {"IsUsableAction",      lua_IsUsableAction},
                {"IsActionInRange",     lua_IsActionInRange},
                {"GetActionInfo",       lua_GetActionInfo},
                {"GetActionCount",      lua_GetActionCount},
                {"GetActionCooldown",   lua_GetActionCooldown},
                {"UseAction",           lua_UseAction},
                {"PickupAction",        lua_PickupAction},
                {"PlaceAction",         lua_PlaceAction},
                {"PickupSpell",         lua_PickupSpell},
                {"PickupCompanion",     lua_PickupCompanion},
                {"PickupGuildBankItem", lua_PickupGuildBankItem},
                {"PlaceGlyphInSocket",  lua_PlaceGlyphInSocket},
                {"SplitGuildBankItem",  lua_SplitGuildBankItem},
                {"PickupSpellBookItem", lua_PickupSpellBookItem},
                {"PickupContainerItem", lua_PickupContainerItem},
                {"PickupItem",          lua_PickupItem},
                // The totem bar's summon flyout calls these two from its
                // OnClick and OnLeave, and nothing in this interface defines
                // them - not multicastactionbarframe.lua beside the XML that
                // calls them, not anywhere. An upstream gap rather than one of
                // this client's, but the raise lands here all the same, and it
                // lands on a shaman clicking their own totem bar.
                //
                // Answered with nothing, which makes the button inert. There
                // is no honest alternative: the missing function is what would
                // have decided which totem the flyout chose, and inventing one
                // would summon whatever this guessed.
                {"MultiCastSummonSpellButtonFlyoutButton_OnClick", lua_ReturnNothing2},
                {"MultiCastSummonSpellButtonFlyoutButton_OnLeave", lua_ReturnNothing2},
                {"PickupInventoryItem", lua_PickupInventoryItem},
                {"PickupBagFromSlot",   lua_PickupBagFromSlot},
                {"ClickSendMailItemButton", lua_ClickSendMailItemButton},
                {"ClearCursor",         lua_ClearCursor},
                {"GetCursorInfo",       lua_GetCursorInfo},
                {"PickupPetAction",     lua_PickupPetAction},
                {"CursorHasItem",       lua_CursorHasItem},
                {"CursorHasSpell",      lua_CursorHasSpell},
                {"DeleteCursorItem",    lua_DeleteCursorItem},
                {"AutoEquipCursorItem", lua_AutoEquipCursorItem},
                {"IsModifiedClick",     lua_IsModifiedClick},
                {"GetModifiedClick",    lua_GetModifiedClick},
                {"SetModifiedClick",    lua_SetModifiedClick},
                // Macros. The client has stored their text all along and
                // persisted it per character; only the interface's way in was
                // missing, so GetNumMacros answered zero and the panel opened
                // empty over a full set.
                //
                // WoW splits the ids: 1-36 are account-wide, 37 and up belong
                // to the character. That split is what GetNumMacros reports and
                // what CreateMacro's perCharacter flag chooses between.
                {"GetNumMacros",        [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            int global = 0, perChar = 0;
            if (gh) {
                for (uint32_t id : gh->getMacroIds()) {
                    if (id <= 36) ++global; else ++perChar;
                }
            }
            lua_pushnumber(L, global);
            lua_pushnumber(L, perChar);
            return 2;
        }},
                // GetMacroInfo(id) → name, icon, body
                {"GetMacroInfo",        [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const uint32_t id = static_cast<uint32_t>(luaL_optnumber(L, 1, 0));
            if (!gh || id == 0 || gh->getMacroText(id).empty()) {
                return luaReturnNil(L);
            }
            std::string name = gh->getMacroName(id);
            if (name.empty()) name = "Macro";
            std::string icon = gh->getMacroIcon(id);
            if (icon.empty()) icon = "Interface\\Icons\\INV_Misc_QuestionMark";
            lua_pushstring(L, name.c_str());
            lua_pushstring(L, icon.c_str());
            lua_pushstring(L, gh->getMacroText(id).c_str());
            return 3;
        }},
                // CreateMacro(name, icon, body, perCharacter) → id
                {"CreateMacro",         [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (!gh) return luaReturnNil(L);
            const char* name = luaL_optstring(L, 1, "Macro");
            const char* icon = luaL_optstring(L, 2, "");
            const char* body = luaL_optstring(L, 3, "");
            const bool perChar = lua_toboolean(L, 4) != 0;
            // The first free id in the half that was asked for. WoW allows 18
            // of each; refusing past that is what stops a full list growing
            // ids the interface will not show.
            const uint32_t first = perChar ? 37u : 1u;
            const uint32_t last  = perChar ? 54u : 36u;
            uint32_t id = 0;
            for (uint32_t candidate = first; candidate <= last; ++candidate) {
                if (gh->getMacroText(candidate).empty()) { id = candidate; break; }
            }
            if (id == 0) return luaReturnNil(L);
            gh->setMacroText(id, body);
            gh->setMacroMeta(id, name, icon);
            lua_pushnumber(L, id);
            return 1;
        }},
                // EditMacro(id, name, icon, body) → id
                {"EditMacro",           [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const uint32_t id = static_cast<uint32_t>(luaL_optnumber(L, 1, 0));
            if (!gh || id == 0) return luaReturnNil(L);
            const char* name = luaL_optstring(L, 2, nullptr);
            const char* icon = luaL_optstring(L, 3, nullptr);
            const char* body = luaL_optstring(L, 4, nullptr);
            // Each part is optional and nil means "leave it": EditMacro is
            // called with only a name when a macro is renamed, and writing the
            // other two as empty would erase the macro being renamed.
            if (body) gh->setMacroText(id, body);
            gh->setMacroMeta(id, name ? name : gh->getMacroName(id),
                                 icon ? icon : gh->getMacroIcon(id));
            lua_pushnumber(L, id);
            return 1;
        }},
                // DeleteMacro(index) - and the rest of the half shifts down.
                //
                // Every macro verb here takes what WoW calls an index and what
                // this client stores as an id, and the two are the same number
                // only while the slots are dense. CreateMacro fills the first
                // free slot, so they start dense; this emptied one and left a
                // hole, and from then on the two disagreed.
                //
                // What that costs: with macros in slots 1, 2 and 3, deleting
                // the second leaves 1 and 3. GetNumMacros counts two, so the
                // macro frame asks for slots 1 and 2 - one macro, one blank
                // row, and the macro in slot 3 invisible and unreachable.
                //
                // Compacting is also what WoW does. Deleting a macro there
                // shifts the ones after it down, which is why a macro on an
                // action bar can move when an earlier one is deleted; matching
                // that is more faithful than keeping a hole, and it is the
                // assumption getMacroIds already documents.
                {"DeleteMacro",         [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const uint32_t id = static_cast<uint32_t>(luaL_optnumber(L, 1, 0));
            if (!gh || id == 0) return 0;
            // Which half this slot belongs to; the two do not shift into
            // each other.
            const uint32_t first = (id >= 37u) ? 37u : 1u;
            const uint32_t last  = (id >= 37u) ? 54u : 36u;
            if (id < first || id > last) return 0;
            for (uint32_t slot = id; slot < last; ++slot) {
                const std::string next = gh->getMacroText(slot + 1);
                if (next.empty()) {
                    gh->setMacroText(slot, "");
                    gh->setMacroMeta(slot, "", "");
                    break;
                }
                gh->setMacroText(slot, next);
                gh->setMacroMeta(slot, gh->getMacroName(slot + 1),
                                       gh->getMacroIcon(slot + 1));
            }
            // The last slot in the half is never written by the loop above.
            gh->setMacroText(last, "");
            gh->setMacroMeta(last, "", "");
            return 0;
        }},
                // Saved as each change is made, so this has nothing to do.
                {"SaveMacros",          [](lua_State* L) -> int { (void)L; return 0; }},
                // PickupMacro(id) - onto the cursor, so it can be dropped on
                // an action slot. The slot type already existed and the packet
                // that sets it already went out for spells and items; a macro
                // was simply never something the cursor could hold.
                {"PickupMacro",         [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const uint32_t id = static_cast<uint32_t>(luaL_optnumber(L, 1, 0));
            if (!gh || id == 0 || gh->getMacroText(id).empty()) return 0;
            setCursorType(L, CursorType::MACRO);
            s_cursorId = id;
            std::string icon = gh->getMacroIcon(id);
            if (icon.empty()) icon = "Interface\\Icons\\INV_Misc_QuestionMark";
            wowee::ui::frameXmlSetCursorItem(icon);
            return 0;
        }},
                {"GetTradePlayerItemInfo", lua_GetTradePlayerItemInfo},
                {"GetTradeTargetItemInfo", lua_GetTradeTargetItemInfo},
                {"GetTradePlayerItemLink", lua_GetTradePlayerItemLink},
                {"GetTradeTargetItemLink", lua_GetTradeTargetItemLink},
                {"ClickTradeButton",    lua_ClickTradeButton},
                {"ClickTargetTradeButton", lua_ClickTargetTradeButton},
                {"PickupEquipmentSetByName", lua_PickupEquipmentSetByName},
                {"ReplaceTradeEnchant",  lua_ReplaceTradeEnchant},
                {"__WoweeShowCompareTooltip", lua_WoweeShowCompareTooltip},
                {"SetTradeMoney",       lua_SetTradeMoney},
                // CancelTradeAccept() - take an acceptance back without
                // closing the trade. The cancel button does this instead of
                // closing while the player has already accepted, so without it
                // the only way out of an accepted trade was to end it.
                {"CancelTradeAccept", [](lua_State* L) -> int {
            if (auto* gh = getGameHandler(L)) gh->unacceptTrade();
            return 0;
        }},
                {"CloseTrade",          lua_CloseTrade},
                {"BeginTrade",          lua_BeginTrade},
                {"GetBindingKey",       lua_GetBindingKey},
                {"GetBindingAction",    lua_GetBindingAction},
                {"GetNumBindings",      lua_GetNumBindings},
                {"GetBinding",          lua_GetBinding},
                {"SetBinding",          lua_SetBinding},
                // GetBindingByKey(key) - the binding a key runs, or nil.
                //
                // Reached from GetBindingFromClick, which StaticPopup_OnKeyDown
                // calls on *every* keypress while a popup is up - so with
                // dialogs handed over, pressing any key with one on screen hit
                // an unbound global and raised. Escape is how a popup is
                // dismissed, so it was the keypress most likely to hit it.
                //
                // Two names are all FrameXML compares against here, and both
                // are fixed in this client: escape opens the game menu and
                // print screen takes a screenshot, neither rebindable. Anything
                // else answers nil, which is what WoW answers for an unbound
                // key and which lets the dialog's own key handling run.
                {"GetBindingByKey", [](lua_State* L) -> int {
            std::string key(luaL_optstring(L, 1, ""));
            for (char& c : key) c = static_cast<char>(std::toupper(
                static_cast<unsigned char>(c)));
            if (key == "ESCAPE")           lua_pushstring(L, "TOGGLEGAMEMENU");
            else if (key == "PRINTSCREEN") lua_pushstring(L, "SCREENSHOT");
            else                           lua_pushnil(L);
            return 1;
        }},
                // GetQuestGreenRange() - how many levels below the player a
                // thing can be before it turns grey.
                //
                // This was left unbound on the grounds that a guessed constant
                // would mis-colour every quest and that nothing live called it.
                // The second half was wrong: TargetFrame_CheckLevel reaches it
                // through GetQuestDifficultyColor for any target the player can
                // attack, so it raised before levelText:Show() and an enemy's
                // level never appeared. A friendly target took the other branch
                // and showed its level, which is why it looked like enemies
                // specifically.
                //
                // No guess needed either. AzerothCore's Formulas.h gives the
                // grey level exactly, and the green range is the distance from
                // the player's level down to it.
                {"GetQuestGreenRange", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const int lvl = gh ? static_cast<int>(gh->getPlayerLevel()) : 1;
            int gray;
            if (lvl <= 5)       gray = 0;
            else if (lvl <= 39) gray = lvl - 5 - lvl / 10;
            else if (lvl <= 59) gray = lvl - 1 - lvl / 5;
            else                gray = lvl - 9;
            lua_pushnumber(L, lvl - gray);
            return 1;
        }},
                // Two latent raises on the escape-key path, bound as no-ops
                // because doing nothing is the right behaviour rather than a
                // placeholder for it. SetUIVisibility is reached only from
                // ToggleGameMenu's first branch, which runs when UIParent is
                // hidden - out of the way until someone hides the interface,
                // and then on the only path that brings it back.
                // ConsoleAddMessage is the sink for FrameXML's debug print.
                {"SetUIVisibility",   [](lua_State* L) -> int { (void)L; return 0; }},
                {"ConsoleAddMessage", [](lua_State* L) -> int { (void)L; return 0; }},
                // GetCurrentBindingSet() - which set SaveBindings should write.
                //
                // 1 is account-wide and 2 is per character. This client keeps
                // one set of bindings, so it is always the first. It was
                // missing rather than stubbed, and interfaceoptionspanels.lua
                // calls SaveBindings(GetCurrentBindingSet()) from three
                // separate option handlers - so changing an option would have
                // thrown rather than saved.
                {"GetCurrentBindingSet", [](lua_State* L) -> int {
            lua_pushnumber(L, 1); return 1;
        }},
                {"SaveBindings",        lua_SaveBindings},
                {"LoadBindings",        lua_LoadBindings},
                {"RunBinding",          lua_RunBinding},
                {"SetOverrideBindingClick", lua_SetOverrideBindingClick},
                {"SetOverrideBinding",      lua_SetOverrideBinding},
                {"SetOverrideBindingSpell", lua_SetOverrideBindingSpell},
                {"SetOverrideBindingMacro", lua_SetOverrideBindingMacro},
                {"SetOverrideBindingItem",  lua_SetOverrideBindingItem},
                {"ClearOverrideBindings", lua_ClearOverrideBindings},
                // Paging lives here, and the getter with it. Both were
                // defined twice - this pair against __WoweeActionBarPage and a
                // bootstrap pair against a local - so whichever won,
                // ChangeActionBarPage could move one number while
                // GetActionBarPage read the other. Removing only the getter
                // made that worse rather than better, which is what happened
                // an hour ago.
                {"GetActionBarPage", [](lua_State* L) -> int {
            lua_getglobal(L, "__WoweeActionBarPage");
            if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushnumber(L, 1); }
            return 1;
        }},
                {"ChangeActionBarPage", [](lua_State* L) -> int {
            int page = static_cast<int>(luaL_checknumber(L, 1));
            if (page < 1) page = 1;
            if (page > 6) page = 6;
            lua_pushnumber(L, page);
            lua_setglobal(L, "__WoweeActionBarPage");
            // The number keys are handled client-side against a page of their
            // own, so it has to be told or they go on casting page one.
            if (auto* svc = getLuaServices(L); svc && svc->setActionBarPage) {
                svc->setActionBarPage(page);
            }
            // Through the engine, which delivers to both registries.
            //
            // This walked __WoweeEvents by hand and stopped there. That table
            // is where an addon's RegisterEvent lands; FrameXML registers
            // through frame:RegisterEvent, which fills __WoweeFrameEvents - so
            // the six frames that listen for this, including the one in
            // actionbutton.lua that redraws every button, were never told.
            //
            // The page number moved and nothing else did, which is exactly
            // what the arrows beside the bar looked like: they clicked, they
            // played their sound, and the icons stayed where they were.
            lua_getfield(L, LUA_REGISTRYINDEX, "wowee_lua_engine");
            auto* engine = static_cast<LuaEngine*>(lua_touserdata(L, -1));
            lua_pop(L, 1);
            if (engine) engine->fireEvent("ACTIONBAR_PAGE_CHANGED", {});
            return 0;
        }},
                // Two returns: whether there is a pet interface at all, and
                // whether it is a hunter's. PetFrame_SetHappiness reads the
                // second to decide whether to draw the happiness icon, and one
                // return left it nil.
                {"HasPetUI", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const bool has = gh && gh->hasPet();
            lua_pushboolean(L, has ? 1 : 0);
            lua_pushboolean(L, 0);   // hunter pet: not distinguished yet
            return 2;
        }},
                // Happiness, for a hunter's pet only. Nil is the honest answer
                // for everyone else and the one PetFrame_SetHappiness guards
                // for - the fallback answering with an object instead made
                // that guard pass and the branch index nothing.
                // GetMirrorTimerInfo(index) → timer, value, maxvalue, scale,
                // paused, label.
                //
                // "UNKNOWN" for a timer that is not running, which is exactly
                // what mirrortimer.lua tests for before using the rest. Absent,
                // the fallback answered with an object, that test passed, and
                // the next line divided a nil by a thousand.
                {"GetMirrorTimerInfo", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const int index = static_cast<int>(luaL_optnumber(L, 1, 1)) - 1;
            // Shared with the packet handler that fires MIRROR_TIMER_START, so
            // that polling and event agree on the name MirrorTimer_Hide will
            // later be asked to match.
            const auto& kNames  = game::GameHandler::kMirrorTimerNames;
            const auto& kLabels = game::GameHandler::kMirrorTimerLabels;
            if (!gh || index < 0 || index > 2 || !gh->getMirrorTimer(index).active) {
                lua_pushstring(L, "UNKNOWN");
                lua_pushnumber(L, 0); lua_pushnumber(L, 0); lua_pushnumber(L, 0);
                lua_pushboolean(L, 0);
                lua_pushstring(L, "");
                return 6;
            }
            const auto& t = gh->getMirrorTimer(index);
            lua_pushstring(L, kNames[index]);
            lua_pushnumber(L, t.value);
            lua_pushnumber(L, t.maxValue);
            lua_pushnumber(L, t.scale);
            lua_pushboolean(L, t.paused ? 1 : 0);
            lua_pushstring(L, kLabels[index]);
            return 6;
        }},
                // GetPetHappiness() → happiness 1..3, and what it does to damage
                //
                // Both values, and that is not tidiness. The pet frame does
                // format(PET_DAMAGE_PERCENTAGE, damagePercentage) - "Causes %d%%
                // of normal damage" - the moment happiness is anything at all,
                // and %d against nil raises. Answering nil, as this did before,
                // was safe only because the line above it returns early on a nil
                // happiness; filling in the first value alone would have turned
                // a blank indicator into a dead pet frame for every hunter.
                //
                // Happiness is a power like mana, at index 4, running from
                // nothing to its own maximum. The three faces are the thirds of
                // that range, and the damage each is worth - three quarters,
                // normal, a quarter more - is the game's, not a guess.
                {"GetPetHappiness", [](lua_State* L) -> int {
            auto* pet = resolveUnit(L, "pet");
            if (!pet) { lua_pushnil(L); return 1; }
            const uint32_t maxHappiness = pet->getMaxPowerByType(4);
            if (maxHappiness == 0) { lua_pushnil(L); return 1; }

            const uint32_t happiness = pet->getPowerByType(4);
            const int level = (happiness * 3 >= maxHappiness * 2) ? 3
                            : (happiness * 3 >= maxHappiness)     ? 2
                                                                  : 1;
            static const int kDamagePercent[4] = {0, 75, 100, 125};
            lua_pushnumber(L, level);
            lua_pushnumber(L, kDamagePercent[level]);
            return 2;
        }},
                // Only referenced from commented-out code in 3.3.5, but a
                // temporary pet's timer is nil when there is no timer.
                {"GetPetTimeRemaining", [](lua_State* L) -> int {
            lua_pushnil(L);
            return 1;
        }},
                // GetPetActionSlotUsable(index) → whether the pet can use it
                //
                // Read as "if usable then draw it normally, else grey it out",
                // so an absent answer greyed out every ability the pet has. A
                // slot holding a spell is usable; an empty one has nothing to
                // grey.
                // CancelItemTempEnchantment(hand) - drop a weapon imbue
                //
                // The interface counts the hands from one and the request from
                // zero, which is the only thing between them.
                {"CancelItemTempEnchantment", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const int hand = static_cast<int>(luaL_optnumber(L, 1, 0));
            if (gh && (hand == 1 || hand == 2)) {
                gh->cancelTempEnchantment(static_cast<uint8_t>(hand - 1));
            }
            return 0;
        }},
                {"GetPetActionSlotUsable", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const int index = static_cast<int>(luaL_optnumber(L, 1, 0));
            if (!gh || index < 1 || index > game::GameHandler::PET_ACTION_BAR_SLOTS) {
                lua_pushboolean(L, 0);
                return 1;
            }
            lua_pushboolean(L, gh->hasPet() &&
                game::pet::populatedPetActionSlot(gh->getPetActionSlot(index - 1)));
            return 1;
        }},
                // GetPetActionInfo(index) →
                //   name, subtext, texture, isToken, isActive,
                //   autoCastAllowed, autoCastEnabled
                //
                // Six of the pet bar's ten slots are not spells at all: three
                // commands (attack, follow, stay) and three stances. This read
                // every slot as a spell, so the low 24 bits - which for those
                // six are 0, 1 or 2 - were looked up as spell ids. The bar's
                // command buttons were drawn with whatever Spell.dbc has at
                // those numbers, or with "Unknown" and a question mark.
                //
                // isToken says which kind a slot is, and PetActionBar_Update
                // reads name and texture as *global names* when it is set:
                //     petActionIcon:SetTexture(_G[texture])
                // Answering a flat false meant even a correct path would have
                // been used the wrong way round.
                {"GetPetActionInfo", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            int index = static_cast<int>(luaL_checknumber(L, 1));
            if (!gh || index < 1 || index > game::GameHandler::PET_ACTION_BAR_SLOTS) {
                return luaReturnNil(L);
            }
            const uint32_t packed = gh->getPetActionSlot(index - 1);
            if (packed == 0) { return luaReturnNil(L); }

            const uint32_t action = game::pet::petActionId(packed);
            const auto type = game::pet::petActionType(packed);

            const char* tokenName = nullptr;
            const char* tokenTexture = nullptr;
            bool active = false;

            if (type == game::pet::ActionType::Command) {
                switch (action) {
                    case game::pet::kStay:
                        tokenName = "PET_ACTION_WAIT";    tokenTexture = "PET_WAIT_TEXTURE";   break;
                    case game::pet::kFollow:
                        tokenName = "PET_ACTION_FOLLOW";  tokenTexture = "PET_FOLLOW_TEXTURE"; break;
                    case game::pet::kAttack:
                        tokenName = "PET_ACTION_ATTACK";  tokenTexture = "PET_ATTACK_TEXTURE"; break;
                    case game::pet::kAbandon:
                        tokenName = "PET_DISMISS";        tokenTexture = "PET_DISMISS_TEXTURE"; break;
                    default: break;
                }
            } else if (type == game::pet::ActionType::Reaction) {
                switch (action) {
                    case game::pet::kPassive:
                        tokenName = "PET_MODE_PASSIVE";    tokenTexture = "PET_PASSIVE_TEXTURE";    break;
                    case game::pet::kDefensive:
                        tokenName = "PET_MODE_DEFENSIVE";  tokenTexture = "PET_DEFENSIVE_TEXTURE";  break;
                    case game::pet::kAggressive:
                        tokenName = "PET_MODE_AGGRESSIVE"; tokenTexture = "PET_AGGRESSIVE_TEXTURE"; break;
                    default: break;
                }
                // The stance the pet is in is the one drawn as chosen.
                active = (action == gh->getPetReact());
            }

            if (tokenName) {
                lua_pushstring(L, tokenName);       // 1: name - a global's name
                lua_pushstring(L, "");              // 2: subtext
                lua_pushstring(L, tokenTexture);    // 3: texture - likewise
                lua_pushboolean(L, 1);              // 4: isToken
                lua_pushboolean(L, active ? 1 : 0); // 5: isActive
                // A command or a stance has nothing to cast automatically, and
                // saying otherwise puts the autocast ring on all six of them.
                lua_pushboolean(L, 0);              // 6: autoCastAllowed
                lua_pushboolean(L, 0);              // 7: autoCastEnabled
                return 7;
            }

            const uint32_t spellId = action;
            if (spellId == 0) { return luaReturnNil(L); }
            const std::string& name = gh->getSpellName(spellId);
            const std::string iconPath = gh->getSpellIconPath(spellId);
            lua_pushstring(L, name.empty() ? "Unknown" : name.c_str());
            lua_pushstring(L, "");
            lua_pushstring(L, iconPath.empty() ? "Interface\\Icons\\INV_Misc_QuestionMark"
                                               : iconPath.c_str());
            lua_pushboolean(L, 0);                                      // isToken
            // A pet spell is never "active" - that is the checked ring, which
            // belongs to the stance. Reading the autocast bits as active put
            // it on every spell the pet knows.
            lua_pushboolean(L, 0);                                      // isActive
            lua_pushboolean(L, 1);                                      // autoCastAllowed
            lua_pushboolean(L, gh->isPetSpellAutocast(spellId) ? 1 : 0);
            return 7;
        }},
                // IsPetAttackAction(index) - which slot is the attack command,
                // so the bar can flash it while the pet is on a target.
                {"IsPetAttackAction", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const int index = static_cast<int>(luaL_optnumber(L, 1, 0));
            bool isAttack = false;
            if (gh && index >= 1 && index <= game::GameHandler::PET_ACTION_BAR_SLOTS) {
                const uint32_t packed = gh->getPetActionSlot(index - 1);
                isAttack = game::pet::petActionType(packed) == game::pet::ActionType::Command &&
                           game::pet::petActionId(packed) == game::pet::kAttack;
            }
            lua_pushboolean(L, isAttack ? 1 : 0);
            return 1;
        }},
                // GetPetActionCooldown(index) → start, duration, enable
                //
                // A flat zero, so a pet ability on cooldown was drawn ready and
                // clickable. The client has tracked pet spell cooldowns all
                // along - they arrive on the same packet as the player's.
                //
                // Only the remaining time is kept, not the original duration,
                // so the cooldown is reported as starting now and lasting what
                // is left. That draws exactly the remaining arc, which is the
                // part anyone reads, and it is what the item cooldown beside it
                // does for the same reason.
                {"GetPetActionCooldown", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const int index = static_cast<int>(luaL_optnumber(L, 1, 0));
            // Enable is one, not zero: zero switches the sweep off entirely,
            // and all three go straight into CooldownFrame_SetTimer.
            if (!gh || index < 1 || index > game::GameHandler::PET_ACTION_BAR_SLOTS) {
                lua_pushnumber(L, 0); lua_pushnumber(L, 0); lua_pushnumber(L, 1);
                return 3;
            }
            const uint32_t packed = gh->getPetActionSlot(index - 1);
            // A command or a stance has no cooldown of its own.
            float remaining = game::pet::isPetSpellAction(packed)
                ? gh->getSpellCooldown(game::pet::petActionId(packed)) : 0.0f;
            // a local pet's cooldown comes from the realm's projection, not from a packet.
            if (remaining <= 0.01f && game::pet::isPetSpellAction(packed))
                remaining = gh->getLocalPetCooldown(game::pet::petActionId(packed));
            if (remaining <= 0.01f) {
                lua_pushnumber(L, 0); lua_pushnumber(L, 0); lua_pushnumber(L, 1);
                return 3;
            }
            lua_pushnumber(L, luaGetTimeNow());
            lua_pushnumber(L, remaining);
            lua_pushnumber(L, 1);
            return 3;
        }},
                {"PetAttack", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet() && gh->hasTarget())
                gh->sendPetAction(
                    game::pet::packPetAction(game::pet::ActionType::Command, game::pet::kAttack),
                    gh->getTargetGuid());
            return 0;
        }},
                // PetStopAttack: CMSG_PET_STOP_ATTACK (the pet's guid; HandlePetStopAttack ends its attack
                // without the Follow/Stay command). The local realm has no stop-attack request of its own, so there it
                // does nothing (deviation: no pet command state is invented for it).
                {"PetStopAttack", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet()) gh->sendPetStopAttack();
            return 0;
        }},
                // ToggleSheath (the Z key): CMSG_SET_SHEATHED between unarmed and melee on the external realm.
                {"ToggleSheath", [](lua_State* L) -> int {
            if (auto* gh = getGameHandler(L)) gh->toggleSheath();
            return 0;
        }},
                {"PetFollow", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet())
                gh->sendPetAction(
                    game::pet::packPetAction(game::pet::ActionType::Command, game::pet::kFollow), 0);
            return 0;
        }},
                {"PetWait", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet())
                gh->sendPetAction(
                    game::pet::packPetAction(game::pet::ActionType::Command, game::pet::kStay), 0);
            return 0;
        }},
                {"PetPassiveMode", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet())
                gh->sendPetAction(
                    game::pet::packPetAction(game::pet::ActionType::Reaction, game::pet::kPassive), 0);
            return 0;
        }},
                {"GetPetActionsUsable", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            lua_pushboolean(L, gh && gh->hasPet());
            return 1;
        }},
                {"CastPetAction", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            int index = static_cast<int>(luaL_checknumber(L, 1));
            if (!gh || !gh->hasPet() || index < 1 || index > game::GameHandler::PET_ACTION_BAR_SLOTS) return 0;
            uint32_t packed = gh->getPetActionSlot(index - 1);
            if (game::pet::populatedPetActionSlot(packed)) {
                // CastPetAction(action, unit) - the unit is what a click-cast
                // binding on a unit frame passes, and dropping it sent the pet
                // at whatever was targeted instead of what was clicked. The
                // same fault CastSpellByID had, two files over.
                uint64_t target = 0;
                if (const char* uid = luaL_optstring(L, 2, nullptr)) {
                    std::string u(uid);
                    toLowerInPlace(u);
                    target = resolveUnitGuid(gh, u);
                }
                if (target == 0)
                    target = gh->hasTarget() ? gh->getTargetGuid() : gh->getPetGuid();
                // a pet spell aimed at the ground (Spell.dbc Targets has TARGET_FLAG_DEST_LOCATION 0x40)
                // waits for the click on the terrain, then goes out as CMSG_PET_CAST_SPELL (external realm).
                const uint32_t petSpell = packed & 0x00FFFFFFu;
                if (game::pet::isPetSpellAction(packed) && !gh->localServiceRealm() &&
                    (gh->getSpellTargetFlags(petSpell) & 0x40u) != 0) {
                    gh->beginPetGroundTargeting(petSpell);
                    return 0;
                }
                gh->sendPetAction(packed, target);
            }
            return 0;
        }},
                {"TogglePetAutocast", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            int index = static_cast<int>(luaL_checknumber(L, 1));
            if (!gh || !gh->hasPet() || index < 1 || index > game::GameHandler::PET_ACTION_BAR_SLOTS) return 0;
            uint32_t packed = gh->getPetActionSlot(index - 1);
            uint32_t spellId = packed & 0x00FFFFFF;
            if (spellId != 0 && game::pet::isPetSpellAction(packed))
                gh->togglePetSpellAutocast(spellId);
            return 0;
        }},
                {"PetDismiss", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet())
                gh->sendPetAction(
                    game::pet::packPetAction(game::pet::ActionType::Command, game::pet::kAbandon), 0);
            return 0;
        }},
                // The other end of the ABANDON_PET dialog, which the pet's
                // unit menu opens. It was built, shown, and raised on accept.
                //
                // Not the same as PetDismiss above, which sends the pet away
                // and can be undone by calling it back. Abandon is permanent,
                // which is what the dialog in front of it is for.
                {"PetAbandon", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet()) gh->abandonPet();
            return 0;
        }},
                // CONFIRM_BUY_STABLE_SLOT's accept, from the stable panel.
                {"BuyStableSlot", [](lua_State* L) -> int {
            if (auto* gh = getGameHandler(L)) gh->buyStableSlot();
            return 0;
        }},
                // VOTE_BOOT_PLAYER's two buttons. The dialog is shown from
                // LFG_BOOT_PROPOSAL_UPDATE, which is fired, so a vote to kick
                // reached the player and neither answer went anywhere.
                //
                // Both buttons matter here: declining is a vote, not a
                // dismissal, and OnCancel sends it.
                {"SetLFGBootVote", [](lua_State* L) -> int {
            if (auto* gh = getGameHandler(L)) gh->lfgSetBootVote(lua_toboolean(L, 1) != 0);
            return 0;
        }},
                // CONFIRM_RESET_INSTANCES' accept, from /resetinstances and
                // the party menu.
                {"ResetInstances", [](lua_State* L) -> int {
            if (auto* gh = getGameHandler(L)) gh->resetInstances();
            return 0;
        }},
                // UNLEARN_SKILL's accept, from the skill panel's unlearn
                // button. The skill line comes from the button's own row.
                // Takes a skill id here, and FrameXML's one caller passes it
                // whatever it was handed as the popup's data - which in the
                // original client is the skills tab's row index, not an id.
                // Nothing shows UNLEARN_SKILL in this build (GetSkillLineInfo
                // answers isAbandonable false, so no row offers to unlearn), so
                // the two never meet; if the popup is ever raised, whichever
                // side passes the index has to resolve it through skillRows()
                // first, or this unlearns the skill whose id happens to equal a
                // row number.
                {"AbandonSkill", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            const auto skillId = static_cast<uint32_t>(luaL_optnumber(L, 1, 0));
            if (gh && skillId) gh->unlearnSkill(skillId);
            return 0;
        }},
                {"IsPetAttackActive", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            lua_pushboolean(L, gh && gh->getPetCommand() == 2 ? 1 : 0); // 2=attack
            return 1;
        }},
                {"PetDefensiveMode", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet())
                gh->sendPetAction(
                    game::pet::packPetAction(game::pet::ActionType::Reaction, game::pet::kDefensive), 0);
            return 0;
        }},
                // The third stance, which was a no-op in another file entirely
                // - so a hunter could set a pet passive or defensive and not
                // aggressive, and the button for it did nothing.
                {"PetAggressiveMode", [](lua_State* L) -> int {
            auto* gh = getGameHandler(L);
            if (gh && gh->hasPet())
                gh->sendPetAction(
                    game::pet::packPetAction(game::pet::ActionType::Reaction, game::pet::kAggressive), 0);
            return 0;
        }},
    };
    for (const auto& [name, func] : api) {
        lua_pushcfunction(L, func);
        lua_setglobal(L, name);
    }
    // The override layer and the input it drives belong to the UI being built.
    resetOverrideBindings();
    s_mouselook = false;
    static const struct { const char* name; lua_CFunction func; } bindingApi[] = {
        {"SetBindingClick", lua_SetBindingClick}, {"SetBindingSpell", lua_SetBindingSpell},
        {"SetBindingItem", lua_SetBindingItem},   {"SetBindingMacro", lua_SetBindingMacro},
        {"MoveForwardStart", lua_MoveForwardStart},   {"MoveForwardStop", lua_MoveForwardStop},
        {"MoveBackwardStart", lua_MoveBackwardStart}, {"MoveBackwardStop", lua_MoveBackwardStop},
        {"TurnLeftStart", lua_TurnLeftStart},         {"TurnLeftStop", lua_TurnLeftStop},
        {"TurnRightStart", lua_TurnRightStart},       {"TurnRightStop", lua_TurnRightStop},
        {"StrafeLeftStart", lua_StrafeLeftStart},     {"StrafeLeftStop", lua_StrafeLeftStop},
        {"StrafeRightStart", lua_StrafeRightStart},   {"StrafeRightStop", lua_StrafeRightStop},
        {"JumpOrAscendStart", lua_JumpOrAscendStart}, {"AscendStop", lua_AscendStop},
        {"ToggleAutoRun", lua_ToggleAutoRun},
        {"MouselookStart", lua_MouselookStart}, {"MouselookStop", lua_MouselookStop},
        {"IsMouselooking", lua_IsMouselooking},
        {"CameraZoomIn", lua_CameraZoomIn}, {"CameraZoomOut", lua_CameraZoomOut},
        {"FlipCameraYaw", lua_FlipCameraYaw},
        {"SetView", lua_SetView}, {"SaveView", lua_SaveView}, {"ResetView", lua_ResetView},
        {"NextView", lua_NextView}, {"PrevView", lua_PrevView},
    };
    for (const auto& [name, func] : bindingApi) {
        lua_pushcfunction(L, func);
        lua_setglobal(L, name);
    }
    // A CLICK binding presses the named button the way a mouse would: down on
    // the key's press for a button registered for ...Down clicks, up on its
    // release for ...Up ones (LeftButtonUp when it registered nothing), which
    // is what lets ConsolePort's secure buttons tell a press from a hold.
    if (luaL_dostring(L,
            "function __WoweeClickBinding(name, button, down)\n"
            "  local f = _G[name]\n"
            "  if type(f) ~= 'table' or type(f.Click) ~= 'function' then return false end\n"
            "  local edge = down and 'Down' or 'Up'\n"
            "  local clicks = f.__clicks or {LeftButtonUp = true}\n"
            "  if f.IsEnabled and not f:IsEnabled() then return true end\n"
            "  if clicks[button .. edge] or clicks['Any' .. edge] then f:Click(button, down) end\n"
            "  return true\n"
            "end\n") != 0) {
        LOG_WARNING("CLICK binding helper failed: ", luaL_optstring(L, -1, "?"));
        lua_pop(L, 1);
    }

    // The cursor, for this client's own windows to read. They keep a separate
    // held item of their own, so a drag out of a handed-over bag into a window
    // that is still this client's - the bank, the mailbox, a trade - had no way
    // to know anything had been picked up.
    //
    // Registered here rather than mirrored into the ui layer because this is
    // where the cursor is. Re-registered on every reload, which rebuilds the
    // Lua state, so the captured pointer is the current one; LuaEngine::shutdown
    // takes the bridge back down again.
    ui::frameXmlSetCursorBridge(
        [](uint8_t& bag, uint8_t& slot) { return cursorWireSlot(bag, slot); },
        [L]() { clearCursorItem(L); });

    // Item artwork for the local realm's bags, which carry a display id and no
    // path of their own - so every stack in them drew a question mark. Here for
    // the same reason as the bridge above: the handler that owns the
    // ItemDisplayInfo.dbc lookup is reachable from this state and not from the
    // bridge that publishes those bags, and this goes down with the state too.
    // The handler is asked for per call rather than captured, because it is set
    // on the state after the API is registered.
    ui::frameXmlSetItemIconResolver([L](uint32_t displayId) -> std::string {
        auto* gh = getGameHandler(L);
        return gh ? gh->getItemIconPath(displayId) : std::string{};
    });
}

} // namespace wowee::addons
