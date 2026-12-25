// Spell::EffectDispel of a character's pure dispel, inside
// LocalGameplay::Impl (AzerothCore 4e80596, SpellEffects.cpp:2718-2831).
//
// Unit::GetDispellableAuraList: the target's own, non-passive auras whose
// SpellInfo::GetDispelMask meets the effect's mask; a DISPEL_MAGIC aura only
// when its application's positivity differs from the caster's friendliness
// to the target (a friend's harmful magic, an enemy's helpful magic); each
// listed with its stack amount. Then, `damage` times while the list holds
// anything: a random entry (urand), Aura::CalcDispelChance - no
// SPELLMOD_RESIST_DISPEL_CHANCE without a spell mod owner (the aura's caster
// is a creature) - so every draw succeeds unless the target holds SPELL_AURA_MOD_DISPEL_RESIST (4.1897: a creature's
// own Frost State; no character-on-character offensive dispel exists here), takes one stack and drops the entry at
// none; last,
// Unit::RemoveAurasDueToSpellByDispel takes the drawn stacks
// (ModStackAmount, AURA_REMOVE_BY_ENEMY_SPELL; the removal links follow).
//
// The creatures' auras on a character live in npcPeriodic (all harmful), a
// creature's own buffs in npcBuffs (all helpful): a friendly dispel reads the
// first, a hostile one the second.

/// Whether an aura of `spellId` is in a dispel's list (GetDispellableAuraList).
bool localDispellable(uint32_t spellId,uint32_t dispelMask,bool auraPositive,bool casterFriendly) const {
    const auto* d=content->spell(spellId);
    if(!d||d->passive||!(localDispelMask(d->dispelType)&dispelMask))return false;
    if(d->dispelType==1&&auraPositive==casterFriendly)return false;
    return true;
}
uint32_t localDispelMaskOf(const LocalSpellDefinition& d) const {
    uint32_t mask=0;
    for(unsigned k=0;k<3;++k)if(d.dispelTypes[k])mask|=localDispelMask(d.dispelTypes[k]);
    return mask;
}
/// Spell::CheckCast's SPELL_FAILED_NOTHING_TO_DISPEL for a pure dispel
/// (Spell.cpp:6264-6306): the target's list for the spell's whole mask.
size_t playerDispellableCount(const LocalRealmPlayer& target,const LocalSpellDefinition& d) const {
    const auto mask=localDispelMaskOf(d);size_t count=0;
    for(const auto& a:npcPeriodic)if(a.target==target.guid&&a.remaining&&localDispellable(a.spell,mask,false,true))++count;
    for(const auto& a:portAuras)if(a.target==target.guid&&(localDispelMask(a.dispelType)&mask))++count; // 4.1899 a port's carried aura
    return count;
}
size_t npcDispellableBuffCount(const LocalRealmNpc& n,const LocalSpellDefinition& d) const {
    if(n.npcDispelEffectImmune)return 0; // 4.1900 immune to SPELL_EFFECT_DISPEL
    const auto mask=localDispelMaskOf(d);size_t count=0;
    for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&localDispellable(b.spellId,mask,true,false))++count;
    return count;
}
/// One effect's draws over a list of (entry, stacks): the successes per entry.
/// 4.1897 resistPct: Aura::CalcDispelChance's SPELL_AURA_MOD_DISPEL_RESIST total of an offensive dispel's target - a
/// failed draw still spends the attempt (Spell::EffectDispel's ++count) and leaves the entry in the list.
template<class Entry> std::vector<std::pair<size_t,uint32_t>> drawDispels(std::vector<Entry> list,uint8_t attempts,uint32_t resistPct=0) {
    std::vector<std::pair<size_t,uint32_t>> success;
    for(uint32_t count=0;count<attempts&&!list.empty();) {
        const auto pick=size_t(meleeRoll(uint32_t(list.size()-1)));
        if(resistPct&&meleeRoll(99)<std::min<uint32_t>(resistPct,100)){++count;continue;}
        auto& entry=list[pick];
        auto found=std::find_if(success.begin(),success.end(),[&](const auto& s){return s.first==entry.first;});
        if(found==success.end())success.push_back({entry.first,1});else ++found->second;
        if(!--entry.second)list.erase(list.begin()+std::ptrdiff_t(pick));
        ++count;
    }
    return success;
}
/// A friendly dispel at a character: the creatures' harmful auras on it.
void dispelPlayerAuras(const LocalRealmPlayer& caster,LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    for(unsigned k=0;k<3;++k) {
        if(!d.dispelTypes[k]||!d.dispelCounts[k])continue;
        const auto mask=localDispelMask(d.dispelTypes[k]);
        std::vector<std::pair<size_t,uint32_t>> list;
        for(size_t i=0;i<npcPeriodic.size();++i) {
            const auto& a=npcPeriodic[i];
            if(a.target==target.guid&&a.remaining&&localDispellable(a.spell,mask,false,true))list.push_back({i,std::max<uint32_t>(1,a.stacks)});
        }
        // the ports' carried auras join the same list (indices past npcPeriodic's).
        const size_t portBase=npcPeriodic.size();
        for(size_t j=0;j<portAuras.size();++j)
            if(portAuras[j].target==target.guid&&(localDispelMask(portAuras[j].dispelType)&mask))list.push_back({portBase+j,portAuras[j].stacks});
        std::vector<std::pair<LocalPortAura,uint32_t>> portDispelled;
        for(const auto& [index,stacks]:drawDispels(std::move(list),d.dispelCounts[k])) {
            if(index>=portBase){portDispelled.push_back({portAuras[index-portBase],stacks});continue;}
            auto& a=npcPeriodic[index];
            LOG_INFO("[LOCAL_DISPEL] player=",caster.guid," spell=",d.id," target=",target.guid," aura=",a.spell," stacks=",stacks);
            dispelLog(caster.guid,target.guid,d.id,a.spell,false,caster.mapId,caster.instanceId,caster.x,caster.y,caster.z); // P20 LAN269
            if(a.stacks>stacks){a.stacks=uint8_t(a.stacks-stacks);continue;}
            if(a.control)npcControlEnded(a,&target);
            if((a.spell==kLocalNpcUnstableAffliction||a.spell==35183u/* P14 F1 round 3: the proc's Unstable Affliction, the same script */)&&npcDispelBackfires.size()<64)npcDispelBackfires.push_back({a.caster,caster.guid,a.amount}); // 4.1305
            npcAuraRemovalByDispel=true;npcAuraRemoved(a);npcAuraRemovalByDispel=false;a.remaining=0;a.control=0; // 4.1526 AURA_REMOVE_BY_ENEMY_SPELL
        }
        for(const auto& [a,stacks]:portDispelled) { // AURA_REMOVE_BY_ENEMY_SPELL of a port's aura: its owner's script reacts
            LOG_INFO("[LOCAL_DISPEL] player=",caster.guid," spell=",d.id," target=",target.guid," port aura=",a.spell," stacks=",stacks);
            dispelLog(caster.guid,target.guid,d.id,a.spell,false,caster.mapId,caster.instanceId,caster.x,caster.y,caster.z); // P20 LAN269
            removePortAura(a.owner,a.target,a.spell);
            if(const auto it=creatureAIs.find(a.owner);it!=creatureAIs.end())it->second->portAuraDispelled(a.target,a.spell,stacks,caster.guid);
        }
    }
}
/// P4 a hostile dispel at a character (Purge, Spellsteal at an enemy character: TARGET_UNIT_TARGET_ENEMY): Spell::EffectDispel over
/// the character's own helpful auras (its timed buffs, statAuras: GetDispellableAuraList's positive magic for an enemy caster), each
/// draw Aura::CalcDispelChance's SPELLMOD_RESIST_DISPEL_CHANCE of the aura's character caster (its talents), the drawn stacks
/// removed by AURA_REMOVE_BY_ENEMY_SPELL; Spellsteal's go to the thief (two minutes at most). Deviation: the character's own
/// SPELL_AURA_MOD_DISPEL_RESIST is not read.
bool humanDispelProfile(const LocalSpellDefinition& d) const {
    if(d.dispelProfile!=2||d.dispelTarget!=2||d.dispelBesideAura||!localDispelMaskOf(d))return false;
    auto shape=d;shape.dispelProfile=0;shape.dispelTarget=0;shape.damage=1;shape.spellSteal=false;
    return humanDirectSpellProfile(shape);
}
bool humanDispellableBuff(const LocalRealmPlayer& target,const LocalStatAura& a,uint32_t mask,bool steal) const {
    if(!a.remainingMs||a.mapId!=target.mapId||a.instanceId!=target.instanceId||!localDispellable(a.spellId,mask,true,false))return false;
    const auto* s=content->spell(a.spellId);
    return s&&!(steal&&s->cannotBeStolen);
}
size_t humanDispellableBuffCount(const LocalRealmPlayer& target,const LocalSpellDefinition& d) const {
    const auto mask=localDispelMaskOf(d);
    return size_t(std::count_if(target.statAuras.begin(),target.statAuras.end(),[&](const auto& a){return humanDispellableBuff(target,a,mask,d.spellSteal);}));
}
void dispelHumanBuffs(LocalRealmPlayer& caster,LocalRealmPlayer& target,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(unsigned k=0;k<3;++k) {
        if(!d.dispelTypes[k]||!d.dispelCounts[k])continue;
        const auto mask=localDispelMask(d.dispelTypes[k]);
        std::vector<std::pair<size_t,uint32_t>> list;
        for(size_t i=0;i<target.statAuras.size();++i)if(humanDispellableBuff(target,target.statAuras[i],mask,d.spellSteal))
            list.push_back({i,std::max<uint32_t>(1,target.statAuras[i].stacks)});
        std::vector<std::pair<size_t,uint32_t>> drawn;
        for(uint32_t count=0;count<d.dispelCounts[k]&&!list.empty();++count) {
            const auto pick=size_t(meleeRoll(uint32_t(list.size()-1)));
            auto& entry=list[pick];const auto& aura=target.statAuras[entry.first];
            int32_t resist=0;
            if(const auto* owner=aura.casterGuid?player(aura.casterGuid,players):&target)if(const auto* s=content->spell(aura.spellId))
                resist=std::max(0,localTalentCastModifier(*owner,*content,*s,28,false)); // SPELLMOD_RESIST_DISPEL_CHANCE
            if(resist&&meleeRoll(99)<uint32_t(std::min(resist,100)))continue; // a failed draw spends the attempt, the entry stays
            auto found=std::find_if(drawn.begin(),drawn.end(),[&](const auto& s){return s.first==entry.first;});
            if(found==drawn.end())drawn.push_back({entry.first,1});else ++found->second;
            if(!--entry.second)list.erase(list.begin()+std::ptrdiff_t(pick));
        }
        for(const auto& [index,stacks]:drawn) {
            auto& a=target.statAuras[index];
            LOG_INFO("[LOCAL_PVP_DISPEL] player=",caster.guid," spell=",d.id," target=",target.guid," aura=",a.spellId," stacks=",stacks);
            dispelLog(caster.guid,target.guid,d.id,a.spellId,d.spellSteal,caster.mapId,caster.instanceId,caster.x,caster.y,caster.z); // P20 LAN269
            if(d.spellSteal)if(const auto* s=content->spell(a.spellId);s&&s->unsupportedReason.empty()&&localHasTimedAura(*s)) {
                LocalStatAura stolen{s->id,std::min<uint32_t>(120000,a.remainingMs),caster.mapId,caster.instanceId,caster.guid};
                std::erase_if(caster.statAuras,[&](const LocalStatAura& own){return own.spellId==s->id;});
                if(caster.statAuras.size()<kLocalMaxStatAuras)caster.statAuras.push_back(stolen);
            }
            if(a.stacks>stacks){a.stacks=uint8_t(a.stacks-stacks);continue;}
            a.remainingMs=0;changed=true;
        }
    }
    // The emptied buffs leave with the tick's own sweep (its removal links); the stats change now.
    if(changed)stats(target,*content,false);
    if(d.spellSteal)stats(caster,*content,false);
}
/// The dispel's SpellHit at the character (its hit result rolled by the cast: MagicSpellHitResult, the reflection - a reflected
/// dispel at its caster finds no helpful aura an enemy may take), then EffectDispel on a hit.
void humanDispelHit(LocalRealmPlayer& caster,LocalRealmPlayer& target,const LocalSpellDefinition& d,LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players) {
    LocalCombatEvent event{0,caster.guid,target.guid,d.id,target.mapId,target.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
    event.outcome=outcome;event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=4;event.schoolMask=d.schoolMask;
    if(outcome==LocalMeleeOutcome::Reflect){event.reflectionOnly=true;event.reflectionSource=target.guid;}
    emitCombatEvent(event,players);
    if(localOutcomeNullifiesDamage(outcome)||target.dead)return;
    engageHumanCombat(caster,target);
    dispelHumanBuffs(caster,target,d,players);
}
/// 4.145 spell_item_anti_venom: every DISPEL_POISON aura of SpellLevel 25 or
/// less leaves the target (RemoveAurasDueToSpell, all stacks).
void antiVenom(const LocalRealmPlayer& caster,LocalRealmPlayer& target,uint32_t spellId) {
    for(auto& a:npcPeriodic) {
        if(a.target!=target.guid||!a.remaining)continue;
        const auto* d=content->spell(a.spell);
        if(!d||d->dispelType!=4||d->spellLevel>25)continue;
        LOG_INFO("[LOCAL_DISPEL] player=",caster.guid," spell=",spellId," target=",target.guid," aura=",a.spell," anti-venom");
        if(a.control)npcControlEnded(a,&target);
        npcAuraRemoved(a);a.remaining=0;a.control=0;
    }
}
/// A hostile dispel at a creature: its own helpful auras.
/// 4.165 Spell::EffectStealBeneficialBuff (Spellsteal): the hostile list without
/// SPELL_ATTR4_CANNOT_BE_STOLEN, and each drawn aura goes to the caster
/// (Unit::RemoveAurasDueToSpellBySteal: its duration at most two minutes) - here
/// when the aura's spell has a character's timed aura to give.
void dispelNpcBuffs(const LocalRealmPlayer& caster,LocalRealmNpc& n,const LocalSpellDefinition& d) {
    if(n.npcDispelEffectImmune)return; // 4.1900 immune to SPELL_EFFECT_DISPEL
    for(unsigned k=0;k<3;++k) {
        if(!d.dispelTypes[k]||!d.dispelCounts[k])continue;
        const auto mask=localDispelMask(d.dispelTypes[k]);
        std::vector<std::pair<size_t,uint32_t>> list;
        for(size_t i=0;i<n.npcBuffs.size();++i) {
            const auto& b=n.npcBuffs[i];
            if(d.spellSteal)if(const auto* s=content->spell(b.spellId);!s||s->cannotBeStolen)continue;
            if((b.remainingMs||b.indefinite)&&localDispellable(b.spellId,mask,true,false))list.push_back({i,std::max<uint32_t>(1,b.stacks)});
        }
        std::vector<std::pair<uint32_t,uint64_t>> gone;
        std::vector<std::pair<uint32_t,uint32_t>> drawn; // 4.1900 (spell, stacks) drawn
        uint32_t resist=0; // 4.1897 the creature's SPELL_AURA_MOD_DISPEL_RESIST (Frost State)
        for(const auto& b:n.npcBuffs)if(b.dispelResistPct&&(b.remainingMs||b.indefinite))resist+=b.dispelResistPct;
        for(const auto& [index,stacks]:drawDispels(std::move(list),d.dispelCounts[k],resist)) {
            auto& b=n.npcBuffs[index];
            LOG_INFO("[LOCAL_DISPEL] player=",caster.guid," spell=",d.id," npc=",n.guid," aura=",b.spellId," stacks=",stacks);
            dispelLog(caster.guid,n.guid,d.id,b.spellId,d.spellSteal,caster.mapId,caster.instanceId,caster.x,caster.y,caster.z); // P20 LAN269
            if(d.spellSteal)if(const auto* s=content->spell(b.spellId);s&&!s->npcOnly&&s->unsupportedReason.empty()&&localHasTimedAura(*s)) {
                const uint32_t ms=std::min<uint32_t>(120000,b.indefinite?120000u:b.remainingMs);
                LocalStatAura stolen{s->id,ms,caster.mapId,caster.instanceId,caster.guid};
                // Only a character's own Spellsteal reaches here (Mass Dispel never steals).
                auto& thief=const_cast<LocalRealmPlayer&>(caster);
                std::erase_if(thief.statAuras,[&](const LocalStatAura& a){return a.spellId==s->id;});
                if(thief.statAuras.size()<kLocalMaxStatAuras){thief.statAuras.push_back(stolen);LOG_INFO("[LOCAL_SPELLSTEAL] player=",caster.guid," aura=",s->id," ms=",ms);}
            }
            drawn.push_back({b.spellId,stacks}); // 4.1900 for the creature script's hook below
            if(b.stacks>stacks){b.stacks=uint8_t(b.stacks-stacks);continue;}
            gone.push_back({b.spellId,b.casterGuid});
        }
        if(!gone.empty())npcEraseBuffs(n,[&](const LocalNpcBuff& b){
            return std::any_of(gone.begin(),gone.end(),[&](const auto& g){return g.first==b.spellId&&g.second==b.casterGuid;});});
        // the creature's script hears each drawn buff (its SpellHit of the dispel or Spellsteal, AURA_REMOVE_BY_ENEMY_SPELL).
        if(!drawn.empty())if(const auto it=creatureAIs.find(n.guid);it!=creatureAIs.end())
            for(const auto& [spell,stacks]:drawn)it->second->npcBuffDispelled(caster.guid,spell,stacks,d.spellSteal);
    }
}
/// 4.87 Mass Dispel at (x, y, z): Spell::EffectDispel of one magic aura on up
/// to MaxAffectedTargets friendly characters in the radius (their creature
/// debuffs; a random subset, Trinity::Containers::RandomResize), then 32592's
/// on as many enemies (their own buffs; the hit puts them in combat with the
/// caster), then 39897's Spell::EffectDispelMechanic on a new selection: every
/// aura of an IMMUNE_SHIELD (29) mechanic goes (CalcDispelChance: a creature's
/// aura has no SPELLMOD_RESIST_DISPEL_CHANCE owner). Each unit in line of sight
/// of the destination. SPELL_ATTR0_NO_IMMUNITIES: no immunity check.
template<class CanAttack>
void massDispel(const LocalRealmPlayer& caster,const LocalSpellDefinition& d,float x,float y,float z,
                const std::vector<LocalRealmPlayer*>& players,CanAttack&& canAttackNpc) {
    const float r2=d.massDispelRadius*d.massDispelRadius;
    const size_t limit=d.maxAffectedTargets?d.maxAffectedTargets:std::numeric_limits<size_t>::max();
    const auto* lineOfSight=collision.empty()?nullptr:&collision;
    const auto trim=[&](auto& list){while(list.size()>limit)list.erase(list.begin()+std::ptrdiff_t(meleeRoll(uint32_t(list.size()-1))));};
    std::vector<LocalRealmPlayer*> friends;
    for(auto* t:players) {
        if(!t||t->dead||!t->health||t->mapId!=caster.mapId||t->instanceId!=caster.instanceId||!friendlyPlayer(caster,*t))continue;
        const auto dist=distance2(t->x,t->y,t->z,x,y,z);
        if(!std::isfinite(dist)||dist>r2||!localLineOfSightReadyPlayers(lineOfSight,caster.mapId,x,y,z,t->x,t->y,t->z))continue;
        friends.push_back(t);
    }
    trim(friends);
    for(auto* t:friends)dispelPlayerAuras(caster,*t,d);
    const auto enemies=[&]{
        std::vector<LocalRealmNpc*> list;
        for(auto& n:npcs) {
            if(n.dead||!n.health||n.transportEntry||n.mapId!=caster.mapId||n.instanceId!=caster.instanceId||!canAttackNpc(n))continue;
            const float reach=localCreatureCombatReach(content->npc(n.entry));
            const float dist=std::sqrt(distance2(n.x,n.y,n.z,x,y,z))-reach;
            if(!std::isfinite(dist)||dist>d.massDispelRadius||!localLineOfSightReady(lineOfSight,caster.mapId,x,y,z,n.x,n.y,n.z,reach))continue;
            list.push_back(&n);
        }
        trim(list);return list;};
    for(auto* n:enemies()) {
        reduceThreat(*n,caster.guid,0); // SetInCombatWith
        dispelNpcBuffs(caster,*n,d);
        selectThreatTarget(*n,players);
    }
    for(auto* n:enemies()) {
        npcEraseBuffs(*n,[&](const LocalNpcBuff& b){
            const auto* s=content->spell(b.spellId);
            const bool shield=s&&(localSpellMechanicMask(*s)&(1u<<29));
            if(shield)LOG_INFO("[LOCAL_DISPEL] mass player=",caster.guid," npc=",n->guid," shield=",b.spellId);
            return shield;});
    }
}
