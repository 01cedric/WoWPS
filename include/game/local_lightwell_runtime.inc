// Lightwell: Spell::EffectSummonType's SUMMON_TYPE_LIGHTWELL arm (a
// TempSummon with npc_pet_pri_lightwell's TotemAI - 30 % of the priest's
// health, the priest's level, Lightwell Charges cast on itself), its
// npc_spellclick_spells row (60123 for the priest's raid; the condition
// forbids a clicker who carries the rank's renew) and spell_pri_lightwell:
// the renew cast at the clicker with the priest as its original caster, one
// charge spent, the Lightwell gone with the last. spell_pri_lightwell_renew
// ends the renew once the damage taken reaches 30 % of the target's maximum
// health. Included inside LocalGameplay::Impl.
struct Lightwell { uint64_t pet=0; uint32_t renew=0; uint8_t charges=0; };
std::vector<Lightwell> lightwells;
struct LightwellGuard { uint64_t target=0; uint32_t spell=0,remaining=0; };
std::vector<LightwellGuard> lightwellGuards;
Lightwell* lightwellOf(uint64_t petGuid) {
    for(auto& w:lightwells)if(w.pet==petGuid)return &w;
    return nullptr;
}
bool summonLightwell(LocalRealmPlayer& owner,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    const auto* creature=localTotemCreature(d.lightwellEntry);
    const auto duration=localSpellDuration(owner,*content,d);
    if(!creature||!d.lightwellRenewSpell||!d.lightwellCharges||!duration||duration>3600000)return false;
    if(localTotemCount(pets)>=kLocalMaxTotems)return false;
    LocalRealmPet well;
    well.guid=allocatePetGuid(owner.instanceId);well.ownerGuid=owner.guid;well.summonEpoch=allocateSummonEpoch();
    well.entry=d.lightwellEntry;well.displayId=kLocalLightwellDisplay;
    well.mapId=owner.mapId;well.instanceId=owner.instanceId;
    well.summonSpellId=d.id;well.kind=LocalPetKind::Totem;
    well.level=std::clamp<uint8_t>(owner.level,1,80);
    well.maxHealth=well.health=std::max(1u,uint32_t(float(owner.maxHealth)*0.3f));
    well.remainingMs=duration;well.react=LocalPetReact::Passive;well.name=creature->name;
    // TARGET_DEST_DEST: the realm has no ground cursor; the well stands before the priest.
    well.x=owner.x+kLocalTotemDistance*std::cos(owner.orientation);well.y=owner.y+kLocalTotemDistance*std::sin(owner.orientation);
    well.z=owner.z;well.orientation=owner.orientation;
    if(!validLocalPet(well))return false;
    pets.push_back(std::move(well));
    lightwells.push_back({pets.back().guid,d.lightwellRenewSpell,d.lightwellCharges});
    LOG_INFO("[LOCAL_LIGHTWELL] owner=",owner.guid," well=",pets.back().guid," entry=",d.lightwellEntry," charges=",unsigned(d.lightwellCharges)," durationMs=",duration);
    (void)players;
    return true;
}
/// The spellclick: empty when the clicker received the renew.
std::string useLightwell(LocalRealmPlayer& clicker,uint64_t petGuid,const std::vector<LocalRealmPlayer*>& players) {
    auto* w=lightwellOf(petGuid);
    auto* well=pet(petGuid);
    if(!w||!well||well->dead||!well->health)return "Invalid target";
    if(clicker.dead||well->mapId!=clicker.mapId||well->instanceId!=clicker.instanceId)return "Invalid target";
    const float dx=well->x-clicker.x,dy=well->y-clicker.y,dz=well->z-clicker.z;
    if(dx*dx+dy*dy+dz*dz>kLocalObjectInteractionDistance*kLocalObjectInteractionDistance)return "Out of range";
    auto* owner=player(well->ownerGuid,players);
    if(!owner||owner->dead)return "Invalid target";
    const auto party=partyOf(owner->guid);
    if(owner->guid!=clicker.guid&&(!party||partyOf(clicker.guid)!=party))return "You are not in the priest's party";
    const auto* renew=content->spell(w->renew);
    if(!renew||!renew->unsupportedReason.empty()||!renew->periodicHeal)return "Invalid target";
    if(std::any_of(periodicHeals.begin(),periodicHeals.end(),[&](const auto& h){return h.target==clicker.guid&&h.spell==w->renew&&h.remaining;}))
        return "You already have Lightwell Renew";
    const auto& c=*content;
    const auto amplitude=localPlayerHastedPeriodic(*owner,c,*renew,renew->periodicIntervalMs);
    uint32_t amount=localSpellAmountAfterTalents(*owner,c,*renew,localSpellAmountWithBonus(*owner,c,*renew,localSpellEffectAmountAfterTalents(*owner,c,*renew,
        scaledSpellAmount(*owner,*renew,renew->periodicHeal,renew->periodicHealMax,renew->periodicHealPerLevel),true),true,true),true);
    if(localGlyphAuraActive(*owner,c,kLocalGlyphOfLightwell))amount+=amount*uint32_t(kLocalGlyphOfLightwellPct)/100u;
    PeriodicHeal aura{owner->guid,clicker.guid,renew->id,renew->durationMs,amplitude,amplitude,amount,clicker.mapId,clicker.instanceId};
    aura.critChanceBasisPoints=localPeriodicCritChanceBasisPoints(owner,c,*renew);
    if(periodicHeals.size()>=MaxPeriodicHeals||
       std::count_if(periodicHeals.begin(),periodicHeals.end(),[&](const auto& h){return h.target==clicker.guid;})>=long(MaxPeriodicHealsPerTarget))
        return "Too many effects";
    periodicHeals.push_back(aura);
    std::erase_if(lightwellGuards,[&](const auto& g){return g.target==clicker.guid&&g.spell==renew->id;});
    lightwellGuards.push_back({clicker.guid,renew->id,std::max(1u,clicker.maxHealth*30u/100u)});
    LOG_INFO("[LOCAL_LIGHTWELL] well=",petGuid," clicker=",clicker.guid," renew=",renew->id," amount=",amount," charges=",unsigned(w->charges-1));
    if(!--w->charges)retirePet(petGuid,"charges spent",players);
    return {};
}
/// spell_pri_lightwell_renew::CheckDropCharge on the damage a character takes.
void lightwellRenewDamaged(const LocalRealmPlayer& p,uint32_t damage) {
    if(!damage)return;
    for(auto it=lightwellGuards.begin();it!=lightwellGuards.end();) {
        if(it->target!=p.guid){++it;continue;}
        auto heal=std::find_if(periodicHeals.begin(),periodicHeals.end(),[&](const auto& h){return h.target==p.guid&&h.spell==it->spell&&h.remaining;});
        if(heal==periodicHeals.end()){it=lightwellGuards.erase(it);continue;}
        if(it->remaining>damage){it->remaining-=damage;++it;continue;}
        heal->remaining=0;
        LOG_INFO("[LOCAL_LIGHTWELL] renew broken player=",p.guid," spell=",it->spell);
        it=lightwellGuards.erase(it);
    }
}
