// P4 Mind Control between characters (AzerothCore 4e80596): SPELL_AURA_MOD_POSSESS cast by a character at a character
// (Mind Control 605 and its ranks) - AuraEffect::HandleModPossess -> Unit::SetCharmedBy(charmer, CHARM_TYPE_POSSESS) while the
// aura holds, Unit::RemoveCharmedBy at its removal. Included inside LocalGameplay::Impl.
//
// What the reference does and where it is here:
//  * Spell::CheckCast's MOD_POSSESS arm (Spell.cpp:6672) and CheckEffectTarget: the caster must not be charmed nor already hold
//    a charm (SPELL_FAILED_CHARMED / ALREADY_HAVE_CHARM), the target must not be charmed (SPELL_FAILED_CHARMED; a mounted
//    character may be possessed), and its level is at most CalculateSpellDamage (BasePoints + 1 + RealPointsPerLevel for each
//    caster level above the spell level): characterPossessFailure.
//  * DoSpellHitOnUnit: SpellHitResult (immunity, reflection, the magic hit), DIMINISHING_MIND_CONTROL (MECHANIC_CHARM) with its
//    PvP limit of 10 s (GetDiminishingReturnsLimitDuration) - applyHumanControl, whose aura entry carries control 11.
//  * Unit::SetCharmedBy (Unit.cpp:14609): a character on a transport is not charmed; the charmer is dismounted (RemoveAurasByType
//    MOUNTED) and its own charm ends (StopCastingCharm); the target does CastStop / AttackStop, its own charm ends, it takes the
//    charmer's faction (SetFaction(charmer->GetFaction()), restored by RemoveCharmedBy) and loses its client control
//    (SetClientControl(this, false)): its own movement and actions are refused (localControlKindMask(11) = 64). The charmer's
//    client controls it (SetClientControl(this, true)): LocalAction::PossessMove moves it, at most a second of its own run speed
//    (plus the 1.5 margin of the other possessions) a step, its position revision bumped so its own client takes the new place.
//    CharmInfo::InitPossessCreateSpells for a character is InitEmptyActionBar - the possess bar holds COMMAND_ATTACK alone
//    (HandlePetActionHelper: the possessed character attacks the charmer's target): LocalAction::Attack of the charmer while it
//    possesses goes to the possessed character (possessedAttack).
//  * Unit::GetReactionTo / _IsValidAttackTarget read GetCharmerOrOwnerOrSelf (the charmer and its possessed character are
//    friendly) and GetAffectingPlayer (the charmer: its duel, raid, FFA and PvP state, its faction): possessedView.
//  * Spell::UpdateChanneledTargetList: the channel holds the possessed character while it lives, holds the aura and stays in
//    range (plus the tolerance); the aura's end (its duration, a dispel, the PvP lease) ends the channel, and the channel's end
//    removes the aura - both run RemoveCharmedBy (characterPossessTick).
//  * MOD_POSSESS has no AuraInterruptFlags (Spell.dbc 605: 0) - damage does not break it; the channel's ChannelInterruptFlags
//    (0x6c2c: MOVE, TURNING, JUMP, ...) end it as any channel's.
//  * Unit::Kill / Unit::DealDamage reward GetCharmerOrOwnerPlayerOrPlayerItself: the possessed character's blows tap a creature
//    for the charmer (SetLootRecipient), its kills give the charmer the experience, loot, quest credit, reputation, the killing
//    blow and the honour (charmRewardPlayer / charmRewardGuid; a creature the character possesses, npcPossessedBy, likewise).
// NOT carried: the view of the charmer's body (it stays where it stands, DISABLE_MOVE, as in the
// reference - its client shows the possessed character's view: Application::updateBindSightView).
struct CharacterPossession { uint64_t victim=0,charmer=0; uint32_t spell=0; bool factionOverridden=false; std::pair<uint32_t,uint32_t> oldFaction{};
    LocalRealmPlayer charmerView; };
std::vector<CharacterPossession> characterPossessions;
const CharacterPossession* characterPossessionOf(uint64_t victim) const {
    for(const auto& e:characterPossessions)if(e.victim==victim)return &e;
    return nullptr;
}
const CharacterPossession* characterPossessing(uint64_t charmer) const {
    for(const auto& e:characterPossessions)if(e.charmer==charmer)return &e;
    return nullptr;
}
/// GetCharmerOrOwnerPlayerOrPlayerItself of a character: its charmer while possessed (on its map), else itself.
LocalRealmPlayer& charmRewardPlayer(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(const auto* e=characterPossessionOf(p.guid))if(auto* c=player(e->charmer,players);c&&c!=&p&&c->mapId==p.mapId&&c->instanceId==p.instanceId)return *c;
    return p;
}
/// The same for a guid: a possessed character's charmer, a possessed creature's possessor (npcPossessedBy), else the guid.
uint64_t charmRewardGuid(uint64_t guid) {
    if(const auto* e=characterPossessionOf(guid))return e->charmer;
    if(const auto* n=npc(guid);n&&n->npcPossessedBy)return n->npcPossessedBy;
    return guid;
}
/// A possession of a character by a character (Mind Control) at a character: channelProfile 20's MOD_POSSESS.
static bool humanPossessProfile(const LocalSpellDefinition& d) {
    return d.channelProfile==20&&d.enslaveMaxLevel&&d.durationMs&&d.durationMs<=600000&&!d.indefiniteDuration&&d.clientSpell&&!d.passive&&
        !d.npcOnly&&d.unsupportedReason.empty();
}
/// GetAffectingPlayer for a possessed character: the charmer's duel, raid, team, FFA / PvP state and faction on the
/// possessed character's body (its place, phase, health, equipment and resilience its own).
LocalRealmPlayer possessedView(const CharacterPossession& e,const LocalRealmPlayer& victim) const {
    auto view=victim;const auto& c=e.charmerView;
    view.guid=c.guid;view.race=c.race;view.pvpDesired=c.pvpDesired;view.pvpActive=c.pvpActive;view.pvpEndMs=c.pvpEndMs;view.ffaPvp=c.ffaPvp;
    view.contestedPvpMs=c.contestedPvpMs;view.reputations=c.reputations;
    return view;
}
/// Spell::CheckCast's MOD_POSSESS arm at a character: empty when allowed.
std::string characterPossessFailure(const LocalRealmPlayer& p,const LocalRealmPlayer& v,const LocalSpellDefinition& d) const {
    if(characterPossessionOf(p.guid)||playerCharmer(p))return "Can't do that while charmed";
    if(characterPossessing(p.guid)||std::any_of(enslavedDemons.begin(),enslavedDemons.end(),[&](const auto& e){return std::any_of(pets.begin(),pets.end(),[&](const auto& m){return m.guid==e.pet&&m.ownerGuid==p.guid;});})||
       possessionOf(p.guid))return "You already control a charmed creature";
    if(v.dead||!v.health||v.guid==p.guid)return "Invalid target";
    if(characterPossessionOf(v.guid)||playerCharmer(v))return "Target is already charmed";
    const int32_t cap=int32_t(d.enslaveMaxLevel)+int32_t(d.possessLevelPerLevel)*std::max(0,int32_t(p.level)-int32_t(d.spellLevel));
    if(int32_t(v.level)>cap)return "Target is too high level";
    return {};
}
/// Unit::SetCharmedBy(charmer, CHARM_TYPE_POSSESS) on the character the aura landed on: false when nothing was charmed
/// (the aura immune or diminished away, a character on a transport).
bool possessCharacter(LocalRealmPlayer& p,LocalRealmPlayer& v,const LocalSpellDefinition& d,uint32_t duration,LocalMeleeOutcome outcome,
                      const std::vector<LocalRealmPlayer*>& players) {
    if(!characterPossessFailure(p,v,d).empty()||v.transportEntry||v.vehicleGuid||v.flight.active)return false;
    // The aura (its diminishing returns and PvP limit; MOD_MELEE_HASTE's penalty is the possessed unit's swing).
    if(localOutcomeNullifiesDamage(applyHumanControl(p,v,d,duration,outcome,players)))return false;
    NpcPeriodic* aura=nullptr;
    for(auto& a:npcPeriodic)if(a.remaining&&a.caster==p.guid&&a.target==v.guid&&a.spell==d.id)aura=&a;
    if(!aura)return false;
    aura->control=11;
    // SetCharmedBy: the charmer dismounts, both stop their charms (StopCastingCharm), the target CastStop / AttackStop; Mind
    // Control's SPELL_ATTR1_DISMISS_PET_FIRST dismisses the charmer's pet (Spell::prepare).
    p.mountSpellId=0;
    if(auto* current=controlledPetOf(p.guid))retirePet(current->guid,"dismissed",players);
    if(possessionOf(p.guid))possessEndRequest(p.guid);
    if(v.castingSpellId)clearCast(v,LocalCastStatus::Interrupted);
    localStopRangedAuto(v);v.attackTarget=0;v.nextSwingSpellId=0;v.nextSwingTarget=0;
    if(possessionOf(v.guid))possessEndRequest(v.guid);
    CharacterPossession e;e.victim=v.guid;e.charmer=p.guid;e.spell=d.id;e.charmerView=p;
    // SetFaction(charmer->GetFaction()), _oldFactionId kept for RemoveCharmedBy.
    if(const auto it=playerFactionOverrides.find(v.guid);it!=playerFactionOverrides.end()){e.factionOverridden=true;e.oldFaction=it->second;}
    playerFactionOverrides[v.guid]={playerFactionId(p),d.id};
    characterPossessions.push_back(std::move(e));
    refreshHealingViews(players);
    LOG_INFO("[LOCAL_POSSESS] character start charmer=",p.guid," victim=",v.guid," spell=",d.id," durationMs=",aura->remaining);
    return true;
}
/// Unit::RemoveCharmedBy: the faction back, CastStop / AttackStop, the aura gone and the charmer's channel with it.
void releaseCharacterPossession(size_t index,const std::vector<LocalRealmPlayer*>& players) {
    const auto e=characterPossessions[index];
    characterPossessions.erase(characterPossessions.begin()+std::ptrdiff_t(index));
    if(e.factionOverridden)playerFactionOverrides[e.victim]=e.oldFaction;else playerFactionOverrides.erase(e.victim);
    auto* v=player(e.victim,players);auto* p=player(e.charmer,players);
    for(auto& a:npcPeriodic)if(a.remaining&&a.caster==e.charmer&&a.target==e.victim&&a.spell==e.spell){npcControlEnded(a,v);npcAuraRemoved(a);a.remaining=0;a.control=0;}
    if(v){if(v->castingSpellId)clearCast(*v,LocalCastStatus::Interrupted);localStopRangedAuto(*v);v->attackTarget=0;v->nextSwingSpellId=0;v->nextSwingTarget=0;}
    if(p&&p->castingSpellId==e.spell&&p->castChanneling&&p->castTarget==e.victim){endChannelAuras(*p,e.spell);clearCast(*p,LocalCastStatus::Interrupted);}
    refreshHealingViews(players);
    LOG_INFO("[LOCAL_POSSESS] character end charmer=",e.charmer," victim=",e.victim," spell=",e.spell);
}
/// The possessions' hold each tick: both characters here and alive, the aura on the possessed one (its duration, a dispel,
/// the PvP lease), the charmer still channelling at it. The charmer's view follows its state.
bool characterPossessTick(const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(size_t i=0;i<characterPossessions.size();) {
        auto& e=characterPossessions[i];
        const auto* v=player(e.victim,players);const auto* p=player(e.charmer,players);
        bool holds=v&&p&&!v->dead&&v->health&&!p->dead&&p->health&&p->castingSpellId==e.spell&&p->castChanneling&&p->castTarget==e.victim&&
            v->mapId==p->mapId&&v->instanceId==p->instanceId;
        if(holds)holds=std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){
            return a.remaining&&a.caster==e.charmer&&a.target==e.victim&&a.spell==e.spell&&a.control==11&&(!a.humanMatch||humanControlLeaseReady(a,players));});
        if(holds){e.charmerView=*p;++i;continue;}
        releaseCharacterPossession(i,players);changed=true;
    }
    return changed;
}
/// LocalAction::PossessMove of a charmer that possesses a character: false when it possesses none.
bool movePossessedCharacter(const LocalRealmPlayer& p,const LocalRealmCommand& cmd,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    const auto* e=characterPossessing(p.guid);
    if(!e)return false;
    auto* v=player(e->victim,players);
    if(!v||v->dead){result="You are not controlling anything";return true;}
    if(!cmd.hasDest||!std::isfinite(cmd.destX)||!std::isfinite(cmd.destY)||!std::isfinite(cmd.destZ)||!std::isfinite(cmd.vehicleAimYaw)){result="Invalid position";return true;}
    // A stun or root on the possessed character holds it (UNIT_STATE_ROOT / STUNNED).
    if(localPlayerControl(*v,*content)&3u){result="Can't do that while rooted";return true;}
    const float bound=localPlayerMoveSpeeds(*v,*content,true).speeds[1]*1.5f;
    if(distance2(v->x,v->y,v->z,cmd.destX,cmd.destY,cmd.destZ)>bound*bound){result="Moved too far";return true;}
    v->x=cmd.destX;v->y=cmd.destY;v->z=cmd.destZ;v->orientation=std::remainder(cmd.vehicleAimYaw,6.28318530718f);
    if(v->orientation<0)v->orientation+=6.28318530718f;
    if(!++v->positionRevision)++v->positionRevision;
    result="Possessed character moved";return true;
}
/// The possess bar's COMMAND_ATTACK (HandlePetActionHelper on the possessed character: Unit::Attack of the charmer's target).
bool possessedAttack(const LocalRealmPlayer& p,uint64_t target,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    const auto* e=characterPossessing(p.guid);
    if(!e)return false;
    auto* v=player(e->victim,players);
    if(!v||v->dead){result="You are not controlling anything";return true;}
    if(auto* human=player(target,players)) {
        if(!humanCanAttack(*v,*human)){result="Invalid target";return true;}
        if(distance2(v->x,v->y,v->z,human->x,human->y,human->z)>30*30){result="Target is too far away";return true;}
        if(v->attackTarget!=human->guid){v->nextSwingSpellId=0;v->nextSwingTarget=0;}
        v->attackTarget=human->guid;result="Possessed character attacks";return true;
    }
    auto* n=npc(target);
    if(!n||n->dead||!canAttackFn||!canAttackFn(*v,*n)){result="Invalid target";return true;}
    if(distance2(v->x,v->y,v->z,n->x,n->y,n->z)>30*30){result="Target is too far away";return true;}
    if(v->attackTarget!=n->guid){v->nextSwingSpellId=0;v->nextSwingTarget=0;}
    v->attackTarget=n->guid;result="Possessed character attacks";return true;
}
