// Phasing extras (included inside LocalGameplay::Impl).
//
// A character's phase aura (AuraEffect::HandlePhase: SPELL_AURA_PHASE, 261) that no spell_area row grants - the
// reference casts it from an item's use spell (Incense Burner, Lorehammer), a quest's source or reward spell, a gossip
// or SmartAI cast at the character (Remulos's Fitful Dream, Koltira's World of Shadows) or the character's own
// invoker cast (On the Other Side). include/game/local_spell_import.hpp decodes every such spell (buffPhaseMask,
// buffPhaseAtCaster, itemSpell / triggeredOnly); these helpers put it on the character as any held aura, and
// updatePhaseAreas ORs its mask into the character's phase (4.1415 statAuras' buffPhaseMask) at the next region pass.

// A pure phase aura definition (a decoded character phase aura, or 4.1416 World of Shadows).
static bool localPlayerPhaseAura(const LocalSpellDefinition* d) {
    return d&&d->buffPhaseMask&&d->unsupportedReason.empty()&&(d->itemSpell||d->triggeredOnly);
}

// Aura::Create on the character by caster (Unit::AddAura): the held aura, the stats and an immediate region pass
// (the new phase mask shows and hides the phased spawns at once).
bool applyPlayerPhaseAura(LocalRealmPlayer& p,const LocalSpellDefinition& aura,uint64_t caster,const char* origin) {
    if(!content||p.dead||!p.health||!localPlayerPhaseAura(&aura))return false;
    const bool applied=localApplyItemTriggeredAura(p,*content,aura,caster?caster:p.guid);
    if(applied){stats(p,*content,false);regionTimer=1;}
    LOG_INFO("[LOCAL_PHASE] aura origin=",origin," player=",p.guid," spell=",aura.id," mask=",aura.buffPhaseMask," caster=",caster," applied=",applied?1:0);
    return applied;
}

// a ride spell's own SPELL_AURA_PHASE on its rider (patch_vehicle_catalog.py write_ride_phases): Gymer's
// 55430 holds phase 256 (The Storm King's Vengeance 12919 - its Vargul, Algar the Chosen and Prince Navarius stand
// only there) while the character sits; the ride aura, its phase effect with it, goes when the character leaves.
// Deviation: AuraEffect::HandlePhase sets the rider's phase to the aura's mask alone (and Unit::SetPhaseMask moves the
// summoned hull with it); here the mask is ORed into the character's, so the phase-1 world (and the hull) stay seen.
struct LocalVehicleRidePhase { uint32_t spell, mask; };
static constexpr LocalVehicleRidePhase kLocalVehicleRidePhases[]={
#include "game/local_vehicle_ride_phases_generated.inc"
};
// P14 Spell::EffectSummonType casts its own effect's ride (CalcValue, a CONTROL_VEHICLE spell) at the summon: a vehicle template
// several spells summon is ridden with the summoning spell's - Prince Arthas Menethil 32326: Arthas 1 60602 -> Echoes from the
// Past 58902 (phase 2), Arthas 2 61622 -> 61623 (phase 4), Arthas 3 61625 -> 61624 (phase 8)
// (patch_vehicle_catalog.py summoned_vehicle_rides; the rows whose ride differs from the boarding's).
struct LocalVehicleSummonRide { uint32_t summonSpell, entry, ride; };
static constexpr LocalVehicleSummonRide kLocalVehicleSummonRides[]={
#include "game/local_vehicle_summon_rides_generated.inc"
};
/// The ride spell a hull is held by: its summoning spell's own ride, else its boarding's (0: not a boardable hull).
uint32_t vehicleRideSpell(const LocalRealmNpc& hull) const {
    if(!content||!content->catalog)return 0;
    const auto* boarding=content->catalog->vehicleBoarding(hull.entry);
    if(!boarding||boarding->vehicleId!=hull.vehicleId)return 0;
    if(hull.npcSummonSpellId)for(const auto& r:kLocalVehicleSummonRides)if(r.summonSpell==hull.npcSummonSpellId&&r.entry==hull.entry)return r.ride;
    return boarding->spell;
}
uint32_t vehicleRidePhaseMask(const LocalRealmPlayer& p) {
    if(!p.vehicleGuid||!content||!content->catalog)return 0;
    const auto* hull=npc(p.vehicleGuid);
    if(!hull||hull->dead)return 0;
    const uint32_t ride=vehicleRideSpell(*hull);
    for(const auto& r:kLocalVehicleRidePhases)if(r.spell&&r.spell==ride)return r.mask;
    return 0;
}

// AuraEffect::HandlePhase on a creature: Unit::SetPhaseMask(the aura's mask) - the creature is seen by the characters
// sharing a bit with it (localPhaseVisible) until its respawn takes the spawn's mask again (as 4.1139 SET_INGAME_PHASE_MASK).
void npcPhaseAura(LocalRealmNpc& m,const LocalSpellDefinition& aura,const char* origin) {
    if(m.dead||!m.health)return;
    m.requiredPhaseMask=aura.buffPhaseMask;m.excludedPhaseMask=0;
    LOG_INFO("[LOCAL_PHASE] creature aura origin=",origin," npc=",m.guid," spell=",aura.id," mask=",aura.buffPhaseMask);
}

// A SmartAI cast of a phase aura: SMART_ACTION_CAST by a creature lands the aura on its character targets (and puts its
// creature targets in the phase) when the phase effect aims at the cast's target; a TARGET_UNIT_CASTER phase effect puts
// the creature itself in the phase (4.1462). SMART_ACTION_INVOKER_CAST by the invoker puts it on the invoker (at the
// caster) or on its character targets. Returns whether the row was a phase aura cast (handled, whatever it hit).
bool smartPhaseAuraCast(LocalRealmNpc& n,uint32_t spellId,const std::vector<SmartUnit>& targets,LocalRealmPlayer* invoker) {
    if(!content)return false;
    const auto* aura=content->spell(spellId);
    if(!localPlayerPhaseAura(aura))return false;
    if(invoker&&aura->buffPhaseAtCaster) {
        applyPlayerPhaseAura(*invoker,*aura,invoker->guid,"smart-invoker");
        return true;
    }
    if(!invoker&&aura->buffPhaseAtCaster){npcPhaseAura(n,*aura,"smart-self");return true;} // 4.1462 the creature's own phase
    for(const auto& t:targets) {
        if(t.p)applyPlayerPhaseAura(*t.p,*aura,invoker?invoker->guid:n.guid,invoker?"smart-invoker":"smart");
        else if(t.m&&!invoker)npcPhaseAura(*t.m,*aura,"smart"); // 4.1462
    }
    return true;
}

// SMART_ACTION_ADD_AURA of a phase aura (Unit::AddAura: the aura on each target whatever its effects' implicit
// targets): a character target holds it (Vol'jin's WGH Phase 59062 at The Battle For The Undercity's taker), a creature
// target takes the phase. Returns whether the row was a phase aura (handled).
bool smartPhaseAddAura(LocalRealmNpc& n,uint32_t spellId,const std::vector<SmartUnit>& targets) {
    if(!content)return false;
    const auto* aura=content->spell(spellId);
    if(!localPlayerPhaseAura(aura))return false;
    for(const auto& t:targets) {
        if(t.p)applyPlayerPhaseAura(*t.p,*aura,n.guid,"smart-add-aura");
        else if(t.m)npcPhaseAura(*t.m,*aura,"smart-add-aura");
    }
    return true;
}

// SMART_ACTION_REMOVEAURASFROMSPELL at a character: Unit::RemoveAurasDueToSpell of a held phase aura (the character
// leaves the phase). Returns whether one went.
bool removePlayerPhaseAura(LocalRealmPlayer& p,uint32_t spellId) {
    if(!content)return false;
    const auto* aura=content->spell(spellId);
    if(!localPlayerPhaseAura(aura))return false;
    const auto before=p.statAuras.size();
    std::erase_if(p.statAuras,[&](const LocalStatAura& a){return a.spellId==spellId;});
    if(p.statAuras.size()==before)return false;
    localDropOrphanLinkedAuras(p,*content);stats(p,*content,false);regionTimer=1;
    LOG_INFO("[LOCAL_PHASE] aura removed player=",p.guid," spell=",spellId);
    return true;
}

// The Emerald Dream's portals (Player::HandleSpellClick of a creature that is no vehicle): Arch Druid Lilliandra's
// Forcecast Portal: Moonglade (57536 -> 57535) and Keeper Remulos's Forcecast Portal: Return from Moonglade (57670 ->
// 57541) summon them at their spell_target_position; the click casts its npc_spellclick_spells spell at the clicker, a
// TELEPORT_UNITS to that spell's spell_target_position, under the click conditions (CONDITION_SOURCE_TYPE_SPELL_CLICK_EVENT):
// - Moonglade Portal 32790, Portal: Moonglade Effect 57654 - quest 13073 in any state (CONDITION_QUEST_NONE, negated);
// - Moonglade Return Portal 32788, Portal: Return from Moonglade Effect 57539 - quest 13075 complete (CONDITION_QUEST_COMPLETE).
struct LocalPhasePortalClick { uint32_t entry,spell,quest; uint8_t rule; uint32_t map; float x,y,z,o; }; // rule 0 any state, 1 complete
static constexpr LocalPhasePortalClick kLocalPhasePortalClicks[]={
    {32788u,57539u,13075u,1u,571u,6215.54f,-8.40005f,410.165f,3.83859f},
    {32790u,57654u,13073u,0u,1u,7828.84f,-2245.65f,463.707f,0.962113f},
};
static const LocalPhasePortalClick* phasePortalClick(uint32_t entry) {
    for(const auto& c:kLocalPhasePortalClicks)if(c.entry==entry)return &c;
    return nullptr;
}
// The click conditions for the clicker: quest in the log or done (rule 0), or complete in the log (rule 1).
static bool phasePortalClickAllowed(const LocalRealmPlayer& p,const LocalPhasePortalClick& c) {
    const auto logged=std::find_if(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==c.quest;});
    if(c.rule==1)return logged!=p.quests.end()&&logged->status==LocalQuestStatus::Complete;
    return logged!=p.quests.end()||std::find(p.completedQuestIds.begin(),p.completedQuestIds.end(),c.quest)!=p.completedQuestIds.end();
}
