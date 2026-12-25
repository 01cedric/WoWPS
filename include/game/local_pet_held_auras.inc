// P4 the auras a pet holds from its own spell a character reflected (AzerothCore 4e80596 Spell::DoAllEffectOnTarget's
// SPELL_MISS_REFLECT: reflectResult NONE turns the unit target into the caster, so every APPLY_AURA lands on the pet with the pet
// for its caster - Unit::_AddAura / AuraEffect::HandleEffect as on any unit). Authority-only state included in LocalGameplay,
// never saved (a pet's timed auras are not in its save here) and gone with the pet (retirePet):
//   kind 1 MOD_SILENCE - Spell Lock's 24259 (UNIT_FLAG_SILENCED: Spell::CheckCast refuses the pet's spells of PreventionType
//          SILENCE, SPELL_FAILED_SILENCED - petHeldSilenced);
//   kind 2 PERIODIC_DAMAGE - Fire Breath 34889, Spirit Strike 61193, Poison Spit 35387, Venom Web Spray 54706 (AuraEffect::
//          HandlePeriodicDamageAurasTick at the pet: its own taken modifiers, resistances and absorbs, damagePetFrom's periodic arm);
//   kind 3 MOD_RESISTANCE_PCT on armour - Acid Spit 55749 (-10 % a stack, StackAmount 2: Aura::ModStackAmount on a recast);
//   kind 4 MOD_CASTING_SPEED_NOT_STACK - Lava Breath 58604, Poison Spit 35387 (-25 %: Unit::ApplyCastTimePercentMod of a negative
//          amount multiplies UNIT_MOD_CAST_SPEED by 1.25, so the pet's cast times - the Imp's Firebolt, Seduction - grow by it);
//   kind 5 MOD_MELEE_HASTE - Soothing Kiss 27275 (-10 %: Unit::ApplyAttackTimePercentMod, the pet's swing period x 1.10).
// Each keeps the spell's DispelType (Spell.dbc column 2): Devour Magic reflected at the felhunter (Spell::EffectDispel at the pet
// itself - Unit::GetDispellableAuraList: the pet is friendly to itself, so its harmful magic auras qualify) takes one of them, or
// one of the creature auras the pet holds (petControls, petNpcDots), and 19658 heals the felhunter (petDispelOwnMagic).
// NOT here: no reflectable pet spell carries MOD_ATTACK_POWER (Demoralizing Screech 24423 is SPELL_ATTR0_IS_ABILITY, never
// reflected), and Growl's / Torment's / Taunt's EffectThreat at the pet itself has no threat list to land in.
struct PetHeldAura { uint64_t pet=0; uint32_t spell=0,remainingMs=0; uint8_t kind=0; int32_t amount=0; uint32_t interval=0,tickMs=0,school=1; uint8_t dispel=0,stacks=1; };
std::vector<PetHeldAura> petHeldAuras;
/// Aura::_ApplyForTargets / RefreshDuration: one aura per spell and kind on the pet (its own caster); a recast refreshes it and adds a
/// stack up to `maxStacks`, the amount per stack.
void holdPetReflectedAura(const LocalRealmPet& summon,uint32_t spell,uint8_t kind,int32_t amount,uint32_t durationMs,uint8_t maxStacks=1,
                          uint32_t intervalMs=0,uint32_t school=1,uint8_t dispelFallback=0) { // the ability row's DispelType where the import has no row
    if(summon.dead||!summon.health||!durationMs||durationMs>600000||!kind||kind>5||(kind==2&&(!intervalMs||amount<=0)))return;
    const auto* d=content->spell(spell);
    for(auto& h:petHeldAuras)if(h.pet==summon.guid&&h.spell==spell&&h.kind==kind) {
        h.remainingMs=durationMs;h.stacks=uint8_t(std::min<uint32_t>(std::max<uint8_t>(1,maxStacks),uint32_t(h.stacks)+1u));h.amount=amount;
        if(kind==2){h.interval=intervalMs;if(!h.tickMs||h.tickMs>intervalMs)h.tickMs=intervalMs;}
        return;
    }
    if(petHeldAuras.size()>=1024)return;
    petHeldAuras.push_back({summon.guid,spell,durationMs,kind,amount,intervalMs,intervalMs,school?school:1u,uint8_t(d?d->dispelType:dispelFallback),1});
    if(kind==1)if(const auto it=petCasts.find(summon.guid);it!=petCasts.end()) // AuraEffect::HandleAuraModSilence: InterruptSpell of a SILENCE cast
        if(const auto* cast=content->spell(it->second.spell);cast&&cast->preventionType==kLocalPreventionSilence)petCasts.erase(it);
    LOG_INFO("[LOCAL_PET] reflected aura pet=",summon.guid," spell=",spell," kind=",int(kind)," amount=",amount," ms=",durationMs);
}
/// UNIT_FLAG_SILENCED: a spell of PreventionType SILENCE fails while the pet holds a MOD_SILENCE (an ability the import keeps no row
/// of is read by its class: MAGIC spells are SILENCE, melee abilities PACIFY).
bool petHeldSilenced(uint64_t guid,uint32_t spell,uint32_t damageClass=1)const {
    if(petHeldAuras.empty()||std::none_of(petHeldAuras.begin(),petHeldAuras.end(),[&](const PetHeldAura& h){return h.pet==guid&&h.kind==1&&h.remainingMs;}))return false;
    const auto* d=content->spell(spell);
    return (d?d->preventionType:(damageClass==1?kLocalPreventionSilence:uint8_t(0)))==kLocalPreventionSilence;
}
/// The sum of one kind's amounts (times its stacks) on the pet.
int32_t petHeldTotal(uint64_t guid,uint8_t kind)const {
    int32_t total=0;
    for(const auto& h:petHeldAuras)if(h.pet==guid&&h.kind==kind&&h.remainingMs)total+=h.amount*int32_t(std::max<uint8_t>(1,h.stacks));
    return total;
}
/// kind 3 on the pet's armour (Unit::HandleStatModifier's TOTAL_PCT of the resistance).
uint32_t petHeldArmor(uint64_t guid,uint32_t armor)const {
    if(petHeldAuras.empty())return armor;
    const int32_t pct=std::max(-100,petHeldTotal(guid,3));
    return uint32_t(std::max<int64_t>(0,int64_t(armor)*(100+pct)/100));
}
/// kind 4 / 5 on a cast time / swing period: ApplyPercentModFloatValue of -amount (a slow lengthens it).
uint32_t petHeldSlowed(uint64_t guid,uint8_t kind,uint32_t ms)const {
    if(petHeldAuras.empty())return ms;
    int64_t out=ms;
    for(const auto& h:petHeldAuras)if(h.pet==guid&&h.kind==kind&&h.remainingMs&&h.amount<0)out=out*(100-std::max(-1000,h.amount))/100;
    return uint32_t(std::clamp<int64_t>(out,0,600000));
}
void tickPetHeldAuras(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<PetHeldAura> due;
    for(auto& h:petHeldAuras)for(uint32_t rest=std::min(elapsedMs,h.remainingMs);rest;) {
        if(h.kind!=2){h.remainingMs-=rest;break;}
        const auto step=std::min(rest,h.tickMs);rest-=step;h.tickMs-=step;h.remainingMs-=step;
        if(!h.tickMs){due.push_back(h);h.tickMs=h.interval;}
    }
    std::erase_if(petHeldAuras,[&](const PetHeldAura& h){return !h.remainingMs||!pet(h.pet);});
    for(const auto& h:due)if(auto* summon=pet(h.pet);summon&&!summon->dead&&summon->health)
        damagePetFrom(*summon,summon->guid,summon->level,nullptr,uint32_t(h.amount),players,LocalMeleeOutcome::Hit,h.spell,h.school,true,true);
}
/// Spell::EffectDispel of Devour Magic at the pet itself (its reflection): Unit::GetDispellableAuraList of the pet's own harmful magic
/// auras - the reflected ones above and a creature's control, slow or periodic damage (one entry per aura, whatever its stacks) - one
/// drawn at random and removed whole (all of its effects: a Venom Web Spray's root with its damage). True when one went.
bool petDispelOwnMagic(LocalRealmPet& summon,uint32_t dispelSpell) {
    std::vector<std::pair<uint32_t,uint64_t>> list; // spell, caster
    const auto add=[&](uint32_t spell,uint64_t caster,uint8_t dispel) {
        if(dispel!=1||std::find(list.begin(),list.end(),std::pair{spell,caster})!=list.end())return;
        list.push_back({spell,caster});
    };
    const auto magic=[&](uint32_t spell){const auto* d=content->spell(spell);return d?d->dispelType:uint8_t(0);};
    for(const auto& h:petHeldAuras)if(h.pet==summon.guid&&h.remainingMs)add(h.spell,summon.guid,h.dispel);
    for(const auto& c:petControls)if(c.pet==summon.guid&&c.remainingMs)add(c.spell,c.caster,magic(c.spell));
    for(const auto& t:petNpcDots)if(t.pet==summon.guid&&t.remainingMs)add(t.spell,t.caster,magic(t.spell));
    if(list.empty())return false;
    const auto [spell,caster]=list[size_t(meleeRoll(uint32_t(list.size()-1)))];
    if(caster==summon.guid)std::erase_if(petHeldAuras,[&](const PetHeldAura& h){return h.pet==summon.guid&&h.spell==spell;});
    std::erase_if(petControls,[&](const PetControl& c){return c.pet==summon.guid&&c.spell==spell&&c.caster==caster;});
    std::erase_if(petNpcDots,[&](const PetNpcDot& t){return t.pet==summon.guid&&t.spell==spell&&t.caster==caster;});
    dispelLog(summon.guid,summon.guid,dispelSpell,spell,false,summon.mapId,summon.instanceId,summon.x,summon.y,summon.z); // SMSG_SPELLDISPELLOG
    LOG_INFO("[LOCAL_PET] dispel pet=",summon.guid," spell=",dispelSpell," aura=",spell);
    return true;
}
