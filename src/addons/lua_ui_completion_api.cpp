// lua_ui_completion_api.cpp - 4.1618 the 3.3.5a interface globals an audit
// against the original API list found unbound.
//
// The audit compared about a thousand globals the 3.3.5a interface and its
// common addons call with what the client binds. Eighty-one were missing; this
// file binds the ones that exist in 3.3.5a (several on the list arrived in
// 4.x - GetLFGMode, GetTalentTreeRoles, GetPrimaryTalentTree, GetTaxiMapID,
// GetMapNameByID, ShowQuestComplete, GetQuestLogIsAutoComplete, GetCurrencyInfo
// - and are left unbound on purpose, as the real client leaves them).
//
// Every global here is set only when nothing has bound it yet, so a fuller
// binding elsewhere always wins and this file can never take one away.
//
// What is real and what is not, per global, is said where it is bound. The
// rule followed: where the client really knows the answer it is given; where
// it does not, the answer is the one the real client gives when it does not
// know either (nil), never a plausible invention.
#include "addons/lua_api_helpers.hpp"
#include "addons/lua_engine.hpp"
#include "game/game_utils.hpp"
#include "game/calendar_month.hpp"
#include "ui/widget_tree.hpp"

#include <cmath>
#include <string>
#include <unordered_set>

namespace wowee::addons {

namespace {

/// The item id named by a number, an item string or an item link.
uint32_t itemIdArg(lua_State* L, int index) {
    if (lua_isnumber(L, index)) return static_cast<uint32_t>(lua_tonumber(L, index));
    if (lua_isstring(L, index)) {
        const std::string s = lua_tostring(L, index);
        const auto pos = s.find("item:");
        if (pos != std::string::npos) {
            try { return static_cast<uint32_t>(std::stoul(s.substr(pos + 5))); } catch (...) {}
        }
    }
    return 0;
}

/// ItemModType (3.3.5a ItemPrototype.h) to the GlobalStrings token GetItemStats
/// keys its table by. Gaps are stat types 3.3.5a items never carry.
const char* itemModToken(uint32_t type) {
    switch (type) {
        case 0:  return "ITEM_MOD_MANA_SHORT";
        case 1:  return "ITEM_MOD_HEALTH_SHORT";
        case 3:  return "ITEM_MOD_AGILITY_SHORT";
        case 4:  return "ITEM_MOD_STRENGTH_SHORT";
        case 5:  return "ITEM_MOD_INTELLECT_SHORT";
        case 6:  return "ITEM_MOD_SPIRIT_SHORT";
        case 7:  return "ITEM_MOD_STAMINA_SHORT";
        case 12: return "ITEM_MOD_DEFENSE_SKILL_RATING_SHORT";
        case 13: return "ITEM_MOD_DODGE_RATING_SHORT";
        case 14: return "ITEM_MOD_PARRY_RATING_SHORT";
        case 15: return "ITEM_MOD_BLOCK_RATING_SHORT";
        case 16: return "ITEM_MOD_HIT_MELEE_RATING_SHORT";
        case 17: return "ITEM_MOD_HIT_RANGED_RATING_SHORT";
        case 18: return "ITEM_MOD_HIT_SPELL_RATING_SHORT";
        case 19: return "ITEM_MOD_CRIT_MELEE_RATING_SHORT";
        case 20: return "ITEM_MOD_CRIT_RANGED_RATING_SHORT";
        case 21: return "ITEM_MOD_CRIT_SPELL_RATING_SHORT";
        case 22: return "ITEM_MOD_HIT_TAKEN_MELEE_RATING_SHORT";
        case 23: return "ITEM_MOD_HIT_TAKEN_RANGED_RATING_SHORT";
        case 24: return "ITEM_MOD_HIT_TAKEN_SPELL_RATING_SHORT";
        case 25: return "ITEM_MOD_CRIT_TAKEN_MELEE_RATING_SHORT";
        case 26: return "ITEM_MOD_CRIT_TAKEN_RANGED_RATING_SHORT";
        case 27: return "ITEM_MOD_CRIT_TAKEN_SPELL_RATING_SHORT";
        case 28: return "ITEM_MOD_HASTE_MELEE_RATING_SHORT";
        case 29: return "ITEM_MOD_HASTE_RANGED_RATING_SHORT";
        case 30: return "ITEM_MOD_HASTE_SPELL_RATING_SHORT";
        case 31: return "ITEM_MOD_HIT_RATING_SHORT";
        case 32: return "ITEM_MOD_CRIT_RATING_SHORT";
        case 33: return "ITEM_MOD_HIT_TAKEN_RATING_SHORT";
        case 34: return "ITEM_MOD_CRIT_TAKEN_RATING_SHORT";
        case 35: return "ITEM_MOD_RESILIENCE_RATING_SHORT";
        case 36: return "ITEM_MOD_HASTE_RATING_SHORT";
        case 37: return "ITEM_MOD_EXPERTISE_RATING_SHORT";
        case 38: return "ITEM_MOD_ATTACK_POWER_SHORT";
        case 39: return "ITEM_MOD_RANGED_ATTACK_POWER_SHORT";
        case 40: return "ITEM_MOD_FERAL_ATTACK_POWER_SHORT";
        case 41: return "ITEM_MOD_SPELL_HEALING_DONE_SHORT";
        case 42: return "ITEM_MOD_SPELL_DAMAGE_DONE_SHORT";
        case 43: return "ITEM_MOD_MANA_REGENERATION_SHORT";
        case 44: return "ITEM_MOD_ARMOR_PENETRATION_RATING_SHORT";
        case 45: return "ITEM_MOD_SPELL_POWER_SHORT";
        case 46: return "ITEM_MOD_HEALTH_REGEN_SHORT";
        case 47: return "ITEM_MOD_SPELL_PENETRATION_SHORT";
        case 48: return "ITEM_MOD_BLOCK_VALUE_SHORT";
        default: return nullptr;
    }
}

void addStat(lua_State* L, const char* token, double value) {
    if (!token || value == 0.0) return;
    lua_getfield(L, -1, token);
    const double prior = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : 0.0;
    lua_pop(L, 1);
    lua_pushnumber(L, prior + value);
    lua_setfield(L, -2, token);
}

/// The level at and below which a unit is grey to a character of this level -
/// gives no experience - which is what UnitIsTrivial reports. The client's
/// own table (the same one AzerothCore keeps as Acore::XP::GetGrayLevel).
uint32_t grayLevel(uint32_t level) {
    if (level <= 5) return 0;
    if (level <= 39) return level - 5 - level / 10;
    if (level <= 59) return level - 1 - level / 5;
    return level - 9;
}

/// The summed EffectBasePoints + 1 of every APPLY_AURA effect of one aura type
/// the player holds - the active auras and, once each, the passive spells the
/// player knows (talents such as Precision are passives the 3.3.5a client
/// counts from its own spell list). The same figure the client's
/// GetTotalAuraModifier reads for its character sheet.
double playerAuraModifier(game::GameHandler* gh, uint32_t auraType) {
    if (!gh) return 0.0;
    std::unordered_set<uint32_t> seen;
    double total = 0.0;
    const auto add = [&](uint32_t spellId, bool needPassive) {
        if (spellId == 0 || !seen.insert(spellId).second) return;
        gh->getSpellName(spellId);              // fills the cache
        const auto it = gh->spellNameCacheRef().find(spellId);
        if (it == gh->spellNameCacheRef().end()) return;
        const auto& e = it->second;
        if (needPassive && !(e.attr & 0x40u)) return;   // SPELL_ATTR0_PASSIVE
        for (int k = 0; k < 3; ++k) {
            if (e.effectIds[k] == 6u && e.effectAuraIds[k] == auraType)  // SPELL_EFFECT_APPLY_AURA
                total += e.effectBasePoints[k] + 1;
        }
    };
    for (const auto& a : gh->getPlayerAuras()) if (!a.isEmpty()) add(a.spellId, false);
    for (const uint32_t sid : gh->getKnownSpells()) add(sid, true);
    return total;
}

/// Answer the player's own invite to the event the view frame has open.
int respondToOpenedEvent(lua_State* L, uint32_t status) {
    auto* gh = getGameHandler(L);
    if (!gh) return 0;
    const uint64_t eventId = gh->getCalendarEventDetail().eventId;
    if (eventId == 0) return 0;
    for (const auto& invite : gh->getCalendarData().invites) {
        if (invite.eventId != eventId) continue;
        gh->respondToCalendarInvite(eventId, invite.inviteId, status);
        break;
    }
    return 0;
}

/// Frames in creation order, for EnumerateFrames / GetNumFrames: widgets of the
/// Frame kind that have a Lua object behind them (textures and font strings
/// are regions, not frames, and are skipped as the real client skips them).
/// On true the frame is left on the stack.
bool isEnumerableFrame(lua_State* L, const ui::WidgetTree& tree, uint32_t id, int registry) {
    const auto* w = tree.get(id);
    if (!w || w->kind != ui::WidgetKind::Frame) return false;
    lua_pushinteger(L, static_cast<lua_Integer>(id));
    lua_rawget(L, registry);
    if (lua_istable(L, -1)) return true;
    lua_pop(L, 1);
    return false;
}

}  // namespace

void registerUiCompletionLuaAPI(lua_State* L) {
    static const std::pair<const char*, lua_CFunction> api[] = {

    // GetItemCooldown(item) -> start, duration, enable. The same per-spell
    // cooldown the bag and the action bar already read, by item id rather
    // than by slot - so a cooldown on an item not carried still answers.
    {"GetItemCooldown", [](lua_State* L) -> int {
        auto* gh = getGameHandler(L);
        double start = 0.0, duration = 0.0;
        if (gh) itemUseCooldown(gh, itemIdArg(L, 1), start, duration);
        lua_pushnumber(L, start);
        lua_pushnumber(L, duration);
        lua_pushnumber(L, 1);
        return 3;
    }},

    // GetItemStats(link [, table]) -> {token = value}. From the item template
    // the server sent: the primary stats, every extra stat, armor and the
    // resistances, weapon damage per second. Sockets are not listed - the
    // template's socket colours are read for the socketing frame only.
    {"GetItemStats", [](lua_State* L) -> int {
        auto* gh = getGameHandler(L);
        const uint32_t id = itemIdArg(L, 1);
        const auto* info = (gh && id) ? gh->getItemInfo(id) : nullptr;
        if (!info) {
            if (gh && id) gh->queryItemInfo(id, 0);
            return luaReturnNil(L);
        }
        if (lua_istable(L, 2)) {
            lua_pushvalue(L, 2);
            // The caller's table is emptied first, as the real client does.
            lua_pushnil(L);
            while (lua_next(L, -2)) {
                lua_pop(L, 1);
                lua_pushvalue(L, -1);
                lua_pushnil(L);
                lua_settable(L, -4);
            }
        } else {
            lua_newtable(L);
        }
        addStat(L, "ITEM_MOD_AGILITY_SHORT", info->agility);
        addStat(L, "ITEM_MOD_STRENGTH_SHORT", info->strength);
        addStat(L, "ITEM_MOD_INTELLECT_SHORT", info->intellect);
        addStat(L, "ITEM_MOD_SPIRIT_SHORT", info->spirit);
        addStat(L, "ITEM_MOD_STAMINA_SHORT", info->stamina);
        for (const auto& s : info->extraStats) addStat(L, itemModToken(s.statType), s.statValue);
        addStat(L, "RESISTANCE0_NAME", info->armor);
        addStat(L, "RESISTANCE1_NAME", info->holyRes);
        addStat(L, "RESISTANCE2_NAME", info->fireRes);
        if (info->delayMs > 0 && info->damageMax > 0.0f) {
            const double dps = (info->damageMin + info->damageMax) * 0.5 / (info->delayMs / 1000.0);
            addStat(L, "ITEM_MOD_DAMAGE_PER_SECOND_SHORT", std::round(dps * 10.0) / 10.0);
        }
        return 1;
    }},

    // UnitIsFeignDeath(unit). The real client reads UNIT_FLAG2_FEIGN_DEATH,
    // which this client does not keep; a feigning unit is the one showing
    // UNIT_DYNFLAG_DEAD (0x20) while it still has health, which is what that
    // flag goes with.
    {"UnitIsFeignDeath", [](lua_State* L) -> int {
        auto* unit = resolveUnit(L, luaL_optstring(L, 1, "player"));
        lua_pushboolean(L, unit && (unit->getDynamicFlags() & 0x20u) && unit->getHealth() > 0);
        return 1;
    }},

    // UnitIsTrivial(unit) - grey to the player: at or below the level that
    // gives no experience.
    {"UnitIsTrivial", [](lua_State* L) -> int {
        auto* gh = getGameHandler(L);
        auto* unit = resolveUnit(L, luaL_optstring(L, 1, "target"));
        if (!gh || !unit) { lua_pushboolean(L, 0); return 1; }
        lua_pushboolean(L, unit->getLevel() <= grayLevel(gh->getPlayerLevel()));
        return 1;
    }},

    // InteractUnit(unit) - the right-click on a unit, as the interact key
    // gives it.
    {"InteractUnit", [](lua_State* L) -> int {
        auto* gh = getGameHandler(L);
        if (!gh) return 0;
        std::string uid = luaL_optstring(L, 1, "target");
        toLowerInPlace(uid);
        if (const uint64_t guid = resolveUnitGuid(gh, uid)) gh->interactWithNpc(guid);
        return 0;
    }},
    // GetHitModifier() - the melee hit chance auras and talents give
    // (SPELL_AURA_MOD_HIT_CHANCE, 54), as the character sheet's hit tooltip
    // shows it beside the rating. Ratings are GetCombatRatingBonus's.
    {"GetHitModifier", [](lua_State* L) -> int {
        lua_pushnumber(L, playerAuraModifier(getGameHandler(L), 54));
        return 1;
    }},
    // GetSpellHitModifier() - the same for spells (SPELL_AURA_MOD_SPELL_HIT_CHANCE, 55).
    {"GetSpellHitModifier", [](lua_State* L) -> int {
        lua_pushnumber(L, playerAuraModifier(getGameHandler(L), 55));
        return 1;
    }},
    // GetRangedHaste() - the ranged haste percent: the CR_HASTE_RANGED
    // rating bonus combined multiplicatively with the ranged haste auras
    // (SPELL_AURA_MOD_RANGED_HASTE 140, MOD_RANGED_AMMO_HASTE 141), the way the
    // rating and the aura handlers each scale the ranged attack time.
    // Deviation: auras that change every attack speed (MELEE_SLOW 193) are not
    // folded in, since their sign depends on the server-side apply.
    {"GetRangedHaste", [](lua_State* L) -> int {
        auto* gh = getGameHandler(L);
        if (!gh) { lua_pushnumber(L, 0); return 1; }
        double mult = 1.0 + gh->getCombatRatingBonus(18) / 100.0;   // CR_HASTE_RANGED, 0-based
        mult *= 1.0 + playerAuraModifier(gh, 140) / 100.0;
        mult *= 1.0 + playerAuraModifier(gh, 141) / 100.0;
        lua_pushnumber(L, (mult - 1.0) * 100.0);
        return 1;
    }},
    // GetPowerRegen() -> inactive, active regeneration per second of the
    // player's power type. Mana is the server's regen pair (GetManaRegen);
    // energy regenerates at 10 a second and focus at 5 (Player::Regenerate);
    // rage and runic power do not regenerate. Deviation: their out-of-combat
    // decay is not reported, and energy haste from auras is not applied.
    {"GetPowerRegen", [](lua_State* L) -> int {
        auto* gh = getGameHandler(L);
        auto* unit = resolveUnit(L, "player");
        const uint8_t pt = unit ? unit->getPowerType() : 0;
        double inactive = 0.0, active = 0.0;
        if (pt == 0 && gh) { inactive = gh->getManaRegen(); active = gh->getManaRegenCasting(); }
        else if (pt == 3) { inactive = active = 10.0; }
        else if (pt == 2) { inactive = active = 5.0; }
        lua_pushnumber(L, inactive);
        lua_pushnumber(L, active);
        return 2;
    }},
    // the view frame's own answer buttons, on the event it has open
    // (CalendarInviteStatus: 1 accepted, 2 declined, 8 tentative).
    {"CalendarEventAvailable", [](lua_State* L) -> int { return respondToOpenedEvent(L, 1); }},
    {"CalendarEventDecline",   [](lua_State* L) -> int { return respondToOpenedEvent(L, 2); }},
    {"CalendarEventTentative", [](lua_State* L) -> int { return respondToOpenedEvent(L, 8); }},
    // CalendarGetAbsMonth(month, year) -> month, year, numDays, firstWeekday.
    {"CalendarGetAbsMonth", [](lua_State* L) -> int {
        const auto info = game::calendarMonthAt(static_cast<int>(luaL_checknumber(L, 1)),
                                                static_cast<int>(luaL_checknumber(L, 2)), 0);
        lua_pushnumber(L, info.month);
        lua_pushnumber(L, info.year);
        lua_pushnumber(L, info.numDays);
        lua_pushnumber(L, info.firstWeekday);
        return 4;
    }},
    // EnumerateFrames([frame]) - the next frame after the given one in
    // creation order, the first with no argument, nil past the end.
    {"EnumerateFrames", [](lua_State* L) -> int {
        auto* tree = getWidgetTree(L);
        if (!tree) return luaReturnNil(L);
        uint32_t from = 0;
        if (lua_istable(L, 1)) {
            lua_getfield(L, 1, "__wid");
            from = static_cast<uint32_t>(lua_tointeger(L, -1));
            lua_pop(L, 1);
        }
        lua_getglobal(L, "__WoweeFramesByWid");
        if (!lua_istable(L, -1)) { lua_pop(L, 1); return luaReturnNil(L); }
        const int registry = lua_gettop(L);
        for (uint32_t id = from + 1; id < tree->size(); ++id) {
            if (isEnumerableFrame(L, *tree, id, registry)) { lua_remove(L, registry); return 1; }
        }
        lua_pop(L, 1);
        return luaReturnNil(L);
    }},
    // GetNumFrames() - how many frames exist.
    {"GetNumFrames", [](lua_State* L) -> int {
        auto* tree = getWidgetTree(L);
        lua_Number n = 0;
        if (tree) {
            lua_getglobal(L, "__WoweeFramesByWid");
            if (lua_istable(L, -1)) {
                const int registry = lua_gettop(L);
                for (uint32_t id = 1; id < tree->size(); ++id)
                    if (isEnumerableFrame(L, *tree, id, registry)) { lua_pop(L, 1); ++n; }
            }
            lua_pop(L, 1);
        }
        lua_pushnumber(L, n);
        return 1;
    }},
    // SpellCanTargetGlyph() - a glyph is waiting for its socket, which is
    // when the talent frame's glyph sockets highlight.
    {"SpellCanTargetGlyph", [](lua_State* L) -> int {
        auto* gh = getGameHandler(L);
        lua_pushboolean(L, gh && gh->pendingGlyphItem() != 0);
        return 1;
    }},
    };

    for (const auto& [name, func] : api) {
        lua_getglobal(L, name);
        const bool bound = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (bound) continue;
        lua_pushcfunction(L, func);
        lua_setglobal(L, name);
    }

    // The rest is derived from globals that are already real, so it is written
    // the way the interface itself would write it. Each line binds only when
    // the global is still free.
    static const char* kShims = R"LUA(
local function bind(name, fn) if _G[name] == nil then _G[name] = fn end end

-- Item and cursor helpers over GetItemInfo / GetInventoryItemLink / the cursor.
bind("GetItemIcon", function(item) return (select(10, GetItemInfo(item))) end)
bind("GetInventoryItemQuality", function(unit, slot)
    local link = GetInventoryItemLink(unit, slot)
    return link and (select(3, GetItemInfo(link))) or nil
end)
bind("CursorHasMoney", function() return (GetCursorMoney and GetCursorMoney() or 0) > 0 end)
-- Equipping the cursor's item into a named slot is a pick-up on that slot
-- while the cursor holds the item, exactly as the real client routes it.
bind("EquipCursorItem", function(slot) if CursorHasItem() then PickupInventoryItem(slot) end end)
bind("AutoStoreLootItem", function(slot) LootSlot(slot) end)
bind("AttackTarget", function() StartAttack() end)

-- Quest log lookups over GetQuestLogTitle (the ninth return is the quest id).
bind("GetQuestLogIndexByID", function(questID)
    for i = 1, GetNumQuestLogEntries() do
        local id = select(9, GetQuestLogTitle(i))
        if id == questID then return i end
    end
    return 0
end)

-- Instances: who may press Reset All Instances.
bind("CanShowResetInstances", function()
    local inInstance = IsInInstance()
    if inInstance then return false end
    if GetNumPartyMembers() > 0 or GetNumRaidMembers() > 0 then return IsPartyLeader() or IsRaidLeader() end
    return true
end)

-- Macros: nothing is ever "running" between frames in this client, and a
-- macro has no spell or item of its own until its body is parsed for one,
-- which the real client does lazily too; nil is its answer when unknown.
bind("GetRunningMacro", function() return nil end)
bind("GetRunningMacroButton", function() return nil end)
bind("GetMacroSpell", function() return nil end)
bind("GetMacroItem", function() return nil end)
bind("SetMacroSpell", function() end)
bind("SetMacroItem", function() end)

-- Heal prediction: 3.3.5a sends none to this client, and nil is the
-- documented "no prediction" answer.
bind("UnitGetIncomingHeals", function() return nil end)
-- Range for an item with no range spell is unknown, and nil says so.
bind("IsItemInRange", function() return nil end)
bind("GetCurrentKeyBoardFocus", function() return nil end)

-- 4.1645 the calendar's far bound for viewing is the far bound for creating:
-- nothing on the wire says the server allows looking further than booking.
bind("CalendarGetMaxDate", function() return CalendarGetMaxCreateDate() end)
-- 4.1645 the preview points of the shown talent group, as the talent frame's
-- "points spent" line asks for them.
bind("GetPreviewTalentPointsSpent", function(isPet, group)
    return GetGroupPreviewTalentPointsSpent and GetGroupPreviewTalentPointsSpent(isPet, group) or 0
end)
-- 4.1645 the client does not keep when each statistic last moved, and nil is
-- the real client's answer for "none recently".
bind("GetLatestUpdatedStats", function() return nil end)

-- Movement and camera bindings. This client polls movement itself every
-- frame (clientActsOnBinding), so a Lua call to these must not error and must
-- not move twice; they are accepted and left to the client.
-- The platform questions IsMacClient already answers: this client is neither,
-- and ConsolePort reads IsWindowsClient to offer a WoWmapper reload button that
-- the built-in mapper (addons/consoleport_bridge.hpp) makes pointless.
bind("IsWindowsClient", function() return false end)
bind("IsLinuxClient", function() return false end)
-- UIDoFramesIntersect(a, b): whether the two frames' screen rects overlap, as
-- the client tests it (ConsolePort's interface cursor uses it to drop controls
-- scrolled out of their scroll frame).
bind("UIDoFramesIntersect", function(a, b)
    local al, ar, at, ab = a:GetLeft(), a:GetRight(), a:GetTop(), a:GetBottom()
    local bl, br, bt, bb = b:GetLeft(), b:GetRight(), b:GetTop(), b:GetBottom()
    if not (al and ar and at and ab and bl and br and bt and bb) then return nil end
    local as, bs = a:GetEffectiveScale(), b:GetEffectiveScale()
    al, ar, at, ab = al * as, ar * as, at * as, ab * as
    bl, br, bt, bb = bl * bs, br * bs, bt * bs, bb * bs
    if al < br and bl < ar and ab < bt and bb < at then return 1 end
    return nil
end)
-- HasBonusActionBar(): a stance, form or stealth bar is swapped in - what the
-- bonus bar offset already says.
bind("HasBonusActionBar", function()
    local offset = GetBonusBarOffset and GetBonusBarOffset() or 0
    if offset and offset > 0 then return 1 end
    return nil
end)
-- PickupEquipmentSet(index): the set by its position in the list, onto the
-- cursor the way PickupEquipmentSetByName already puts it there.
bind("PickupEquipmentSet", function(index)
    local name = GetEquipmentSetInfo and GetEquipmentSetInfo(index)
    if name and PickupEquipmentSetByName then PickupEquipmentSetByName(name) end
end)

-- The movement, jump, autorun and mouselook calls are real now (lua_action_api.cpp:
-- they hold the client's own key); these remain unimplemented.
for _, n in ipairs({"SitStandOrDescendStart",
    "DescendStop","ToggleRun","TurnOrActionStart",
    "TurnOrActionStop","CameraOrSelectOrMoveStart","CameraOrSelectOrMoveStop","MoveViewInStart",
    "MoveViewInStop","MoveViewOutStart","MoveViewOutStop","MoveViewLeftStart","MoveViewLeftStop",
    "MoveViewRightStart","MoveViewRightStop","MoveViewUpStart","MoveViewUpStop","MoveViewDownStart",
    "MoveViewDownStop"}) do
    bind(n, function() end)
end
)LUA";
    if (luaL_dostring(L, kShims) != 0) {
        lua_pop(L, 1);
    }
}

}  // namespace wowee::addons
