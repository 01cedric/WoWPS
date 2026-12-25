#pragma once
#include <algorithm>
#include <iterator>
#include "game/local_gameplay.hpp"
#include "game/local_auction_catalog.hpp"
namespace wowee::game {
// The riding trainers' trainer_spell rows (33388, 33391, 34090, 34091: MoneyCost,
// ReqSkillRank, ReqLevel); reputation discounts and class-specific training
// quests are separate unsupported scopes.
struct LocalRidingRank { uint16_t skill, previous; uint8_t level; uint32_t cost; const char* name; };
inline constexpr LocalRidingRank LocalRidingRanks[] = {
    {75,0,20,40000,"Apprentice Riding"}, {150,75,40,500000,"Journeyman Riding"},
    {225,150,60,2500000,"Expert Riding"}, {300,225,70,50000000,"Artisan Riding"} // 4.373
};
// Cold Weather Flying: trainer_spell (36,54197,10000000,762,225,...,77).
inline constexpr uint32_t kLocalColdWeatherFlyingSpell=54197, kLocalColdWeatherFlyingCost=10000000;
inline constexpr uint8_t kLocalColdWeatherFlyingLevel=77;
inline bool localValidRidingSkill(uint16_t skill){return skill==0||skill==75||skill==150||skill==225||skill==300;}
// The item's RequiredSkillRank: a flying mount wants expert riding (artisan for
// the 280 % and faster ones), a ground mount apprentice or journeyman.
inline uint16_t localMountRidingRequirement(const LocalSpellDefinition& spell) {
    if(spell.mountFlightSpeedPercent)return spell.mountFlightSpeedPercent>150 ? 300 : 225;
    return spell.mountSpeedPercent>60 ? 150 : 75;
}
// AreaTable's AREA_FLAG_OUTLAND areas and their AREA_FLAG_NO_FLY_ZONE.
struct LocalFlyableArea { uint32_t id, mapId; uint8_t noFly; };
inline constexpr LocalFlyableArea kLocalFlyableAreas[]={
#include "game/local_flyable_areas_generated.inc"
};
inline const LocalFlyableArea* localFlyableArea(uint32_t id) {
    const auto* end=std::end(kLocalFlyableAreas);
    const auto* it=std::lower_bound(std::begin(kLocalFlyableAreas),end,id,[](const LocalFlyableArea& a,uint32_t v){return a.id<v;});
    return it!=end&&it->id==id?it:nullptr;
}
/// SpellInfo::CheckLocation's SPELL_ATTR4_ONLY_FLYING_AREAS arm (the area's row,
/// else the zone's; `strict` at the cast adds the no-fly flag) with
/// Player::canFlyInZone's Northrend rule (Cold Weather Flying unless the mount
/// ignores it).
inline bool localFlyingAllowed(const LocalRealmPlayer& p,uint32_t zoneId,uint32_t areaId,const LocalSpellDefinition& mount,bool strict) {
    const auto* area=localFlyableArea(areaId?areaId:zoneId);
    if(!area&&areaId&&zoneId)area=localFlyableArea(zoneId);
    if(!area||(strict&&area->noFly))return false;
    if(p.mapId==571&&!mount.mountIgnoresColdWeather&&!p.coldWeatherFlying)return false;
    return true;
}
inline bool localMountSupported(const LocalWorldContent& content,uint32_t itemId) {
    const auto* item=localAuctionMetadata(itemId);
    const auto* spell=item && item->mountSpell ? content.spell(item->mountSpell) : nullptr;
    return spell && spell->mountDisplayId && spell->unsupportedReason.empty();
}
// 2.49: instance_template.allowmount at the pin - the instance maps a character
// may mount in (tools/local_realm/generate_npc_spell_profiles.py writes it).
// Spell::CheckCast refuses a MOUNTED spell elsewhere inside an instance
// (SPELL_FAILED_NO_MOUNTS_ALLOWED, Spell.cpp:6730-6735) and
// WorldSession::HandleMoveWorldportAck takes a mount off on entry
// (MovementHandler.cpp:254-270). Outside every instance a mount is allowed.
// an AreaGroupId mount is exempt from it (Spell.cpp:6734) and bound to its areas
// (local_area_group.hpp: SpellInfo::CheckLocation, Player::UpdateAreaDependentAuras);
// the entry dismount of HandleMoveWorldportAck has no such exemption.
inline constexpr uint32_t kLocalInstanceMountMaps[]={
#include "game/local_instance_mounts_generated.inc"
};
inline bool localInstanceAllowsMount(uint32_t mapId) {
    for(const auto m:kLocalInstanceMountMaps)if(m==mapId)return true;
    return false;
}
inline bool localMountAllowedHere(const LocalRealmPlayer& p) { return !p.instanceId||localInstanceAllowsMount(p.mapId); }
/// SPELL_ATTR0_ONLY_OUTDOORS on the mount (383 of the 396 MOUNTED spells):
/// Spell::CheckCast refuses it indoors (Spell.cpp:5723-5725) and
/// Player::CheckAreaExploreAndOutdoor takes it off on going indoors
/// (Player.cpp:5881-5900) - the client's own indoor flag in the movement state.
inline bool localMountOutdoorsOk(const LocalRealmPlayer& p,const LocalSpellDefinition& mount) {
    return !mount.sourceOnlyOutdoors||!(p.movementState&kLocalMovementIndoors);
}
inline const LocalSpellDefinition* localActiveMount(const LocalWorldContent& content,const LocalRealmPlayer& player) {
    const auto* spell=player.mountSpellId ? content.spell(player.mountSpellId) : nullptr;
    return spell && spell->mountDisplayId && spell->unsupportedReason.empty() ? spell : nullptr;
}
}
