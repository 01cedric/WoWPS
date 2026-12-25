// a character's persistent area aura, inside LocalGameplay::Impl
// (AzerothCore 4e80596).
//
// Spell::EffectPersistentAreaAura creates a DynamicObject at the destination
// with one DynObjAura over it (an aura per cast: dynamic object auras always
// stack, Aura::CanStackWith). DynamicObject::Update removes it with its
// duration, or when its caster leaves the world - not when the caster dies.
// Aura::UpdateTargetMap every 500 ms (UPDATE_TARGET_MAP_INTERVAL):
// DynObjAura::FillTargetMap with AnyAoETargetUnitInObjectRangeCheck - the
// living enemies the caster may attack, no totem, no creature avoiding area
// damage, within the radius plus their combat reach by the exact 3D distance
// (WorldObject::IsWithinDistInMap with the target's size), in the object's line
// of sight unless SPELL_ATTR2_IGNORE_LINE_OF_SIGHT. No hit roll: the aura is
// applied, not cast.
// AuraEffect::Update ticks every application at the same moment, every
// amplitude (AuraEffect::CalculatePeriodic: the caster's haste where
// SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC), the last tick at the expiry:
//   - PERIODIC_DAMAGE (HandlePeriodicDamageAurasTick): the effect's amount
//     (CalcValue through the caster's effect modifiers, fixed at the cast) with
//     the caster's SpellDamageBonusDone at the tick - for a DYNOBJ_AURA_TYPE
//     the "done" bonus is taken per tick and per target - then the target's
//     taken modifiers, the school's resistance and absorbs, the periodic
//     critical of the caster's ABILITY_PERIODIC_CRIT auras; threat from the
//     damage;
//   - PERIODIC_DUMMY of Death and Decay (spell_dk_death_and_decay_aura):
//     CastCustomSpell(target, 52212, the aura's amount, triggered) - a magic
//     hit roll, SpellDamageBonusDone (spell_bonus_data 0.04805 attack power),
//     Glyph of Death and Decay's +20 % (spell_dk_death_and_decay), the
//     critical, the damage.
struct PlayerGround {
    uint64_t owner=0;
    uint32_t spell=0,mapId=0,instanceId=0,remaining=0,next=0,interval=0,checkMs=0,amount=0;
    float x=0,y=0,z=0,radius=0;
    uint16_t critChanceBasisPoints=0;
    std::vector<uint64_t> inside;
    std::vector<uint64_t> insideHumans; // P4 the characters inside (AnyAoETargetUnitInObjectRangeCheck: IsValidAttackTarget)
};
std::vector<PlayerGround> playerGrounds;
static constexpr size_t kLocalMaxPlayerGrounds=64;
static constexpr uint32_t kLocalGroundTargetMapMs=500;

void castPlayerGround(LocalRealmPlayer& p,const LocalSpellDefinition& d,float x,float y,float z,
                      const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    if(!d.groundAura||!d.durationMs||!d.groundIntervalMs)return;
    if(playerGrounds.size()>=kLocalMaxPlayerGrounds){LOG_WARNING("[LOCAL_GROUND] full player=",p.guid," spell=",d.id);return;}
    const auto& c=*content;
    PlayerGround gnd;
    gnd.owner=p.guid;gnd.spell=d.id;gnd.mapId=p.mapId;gnd.instanceId=p.instanceId;gnd.remaining=d.durationMs;
    gnd.interval=localPlayerHastedPeriodic(p,c,d,d.groundIntervalMs);gnd.next=gnd.interval;
    gnd.x=x;gnd.y=y;gnd.z=z;gnd.radius=d.groundRadius;
    // Glyph of Frost Trap: SPELLMOD_RADIUS +2 yd on Frost Trap Aura (hunter flags[0] 0x10).
    if(d.groundAura==3&&d.spellFamily==9&&(d.spellFamilyFlags[0]&0x10u)&&localGlyphAuraActive(p,*content,56847))gnd.radius+=2.f;
    gnd.amount=localSpellEffectAmountAfterTalents(p,c,d,scaledSpellAmount(p,d,d.groundAmount,d.groundAmountMax,d.groundPerLevel),true,0);
    gnd.critChanceBasisPoints=d.groundAura==1?localPeriodicCritChanceBasisPoints(&p,c,d):0;
    playerGrounds.push_back(gnd);
    playerGroundTargets(playerGrounds.back(),p,gameplay,&players);
    LOG_INFO("[LOCAL_GROUND] player=",p.guid," spell=",d.id," at=",x,",",y,",",z," radius=",gnd.radius," amount=",gnd.amount,
             " periodMs=",gnd.interval," durationMs=",gnd.remaining," inside=",playerGrounds.back().inside.size());
}
void playerGroundTargets(PlayerGround& gnd,const LocalRealmPlayer& owner,const LocalGameplay& gameplay,const std::vector<LocalRealmPlayer*>* players=nullptr) {
    gnd.inside.clear();gnd.insideHumans.clear();
    const auto* d=content->spell(gnd.spell);
    if(!d)return;
    for(auto& n:npcs) {
        if(n.dead||!n.health||n.transportEntry||n.mapId!=gnd.mapId||n.instanceId!=gnd.instanceId||!gameplay.canAttack(owner,n))continue;
        const auto* definition=content->npc(n.entry);
        if(definition&&definition->immuneAoE)continue;
        const float reach=localCreatureCombatReach(definition);
        const float range=gnd.radius+reach;
        const auto dist=distance2(gnd.x,gnd.y,gnd.z,n.x,n.y,n.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!d->sourceIgnoreLineOfSight&&!localLineOfSightReady(&collision,gnd.mapId,gnd.x,gnd.y,gnd.z,n.x,n.y,n.z,reach))continue;
        gnd.inside.push_back(n.guid);
    }
    std::sort(gnd.inside.begin(),gnd.inside.end());
    // P4 DynObjAura::FillTargetMap's characters: the ones the caster may attack (a duel, open-world PvP, a battleground), alive,
    // within the radius plus the character's combat reach by the exact 3D distance, in the object's line of sight unless
    // SPELL_ATTR2_IGNORE_LINE_OF_SIGHT (Consecration, Death and Decay, Frost Trap Aura).
    if(players&&d->groundAura>=1&&d->groundAura<=3)for(auto* p:*players) {
        if(!p||p==&owner||p->mapId!=gnd.mapId||p->instanceId!=gnd.instanceId||!humanCanAttack(owner,*p,2))continue;
        const float range=gnd.radius+kLocalDefaultCombatReach;
        const auto dist=distance2(gnd.x,gnd.y,gnd.z,p->x,p->y,p->z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!d->sourceIgnoreLineOfSight&&!localLineOfSightReadyPlayers(&collision,gnd.mapId,gnd.x,gnd.y,gnd.z,p->x,p->y,p->z))continue;
        gnd.insideHumans.push_back(p->guid);
    }
    std::sort(gnd.insideHumans.begin(),gnd.insideHumans.end());
}
void playerGroundTick(PlayerGround& gnd,LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    const auto* d=c.spell(gnd.spell);
    if(!d)return;
    const auto* child=d->groundAura==2?c.spell(d->groundTriggerSpell):nullptr;
    if(d->groundAura==2&&(!child||!child->unsupportedReason.empty()))return;
    // Flare on the hostile characters inside (a PvP enemy): Stealth and
    // invisibility end.
    if(d->groundAura==4)for(auto* p:players) {
        if(!p||p->dead||p==&owner||p->mapId!=gnd.mapId||p->instanceId!=gnd.instanceId||friendlyPlayer(owner,*p))continue;
        if(distance2(gnd.x,gnd.y,gnd.z,p->x,p->y,p->z)>gnd.radius*gnd.radius)continue;
        breakStealth(*p);if(playerInvisible(*p))breakInvisibility(*p);
    }
    // P4 the characters inside (insideHumans): Consecration's PERIODIC_DAMAGE tick (no hit roll, the caster's done bonus at each
    // tick, the periodic critical less the character's resilience, CalculateAOEDamageReduction: humanPeriodicTick's `ground`),
    // Frost Trap Aura's snare renewed at each target map update (applyHumanControl), Death and Decay's 52212 cast at the character
    // (its own SpellHitResult, the glyph's 20 %, damageHumanSpell).
    for(const auto guid:gnd.insideHumans) {
        auto* t=player(guid,players);
        if(!t||t->dead||!t->health||!humanCanAttack(owner,*t,2))continue;
        const auto resilience=humanResilienceBonus(*t,2);if(!resilience)continue;
        if(d->groundAura==1) {
            NpcPeriodic a;a.caster=owner.guid;a.target=t->guid;a.spell=d->id;a.stacks=1;a.casterLevel=owner.level;a.mapId=t->mapId;a.instanceId=t->instanceId;
            a.amount=localSpellAmountAfterTalents(owner,c,*d,localSpellAmountWithBonus(owner,c,*d,gnd.amount,true,false,0,0),true);
            a.humanPeriodicCritBasisPoints=uint16_t(std::clamp(int(float(gnd.critChanceBasisPoints)-100.f*(localIncomingCritReductionPct(*t,c)+*resilience)),0,10000));
            humanPeriodicTick(a,*t,players,true);
        } else if(d->groundAura==3) {
            if(humanControlRoom(owner,*t,*d))applyHumanControl(owner,*t,*d,gnd.interval+kLocalGroundTargetMapMs,humanSpellImmune(*t,*d)?LocalMeleeOutcome::Immune:LocalMeleeOutcome::Hit,players);
        } else if(child) {
            const auto outcome=humanSpellHitOutcome(owner,*t,*child);
            uint32_t amount=localSpellAmountAfterTalents(owner,c,*child,localSpellAmountWithBonus(owner,c,*child,gnd.amount,false,false,0,0),false);
            if(localGlyphAuraActive(owner,c,kLocalGlyphOfDeathAndDecay))amount+=uint32_t(float(amount)*20.f/100.f);
            damageHumanSpell(owner,*t,*child,localOutcomeNullifiesDamage(outcome)&&outcome!=LocalMeleeOutcome::Reflect?0:amount,outcome,players,-1.f,2);
        }
    }
    for(const auto guid:gnd.inside) {
        auto* n=npc(guid);
        if(!n||n->dead||!n->health)continue;
        const auto* definition=c.npc(n->entry);
        // Flare: the stealth and invisibility the creature holds go.
        if(d->groundAura==4) {
            const auto before=n->npcBuffs.size();
            std::erase_if(n->npcBuffs,[](const auto& b){return b.stealthed||b.invisible;});
            if(n->npcBuffs.size()!=before)LOG_INFO("[LOCAL_FLARE] revealed npc=",n->guid);
            continue;
        }
        // Frost Trap Aura: the DynObjAura's MOD_DECREASE_SPEED on each enemy
        // inside, renewed at every target map update and gone soon after it leaves.
        if(d->groundAura==3) {
            if(definition&&localNpcImmuneToSpell(*definition,*n,*d,false))continue;
            applyCharacterSnare(owner,*n,*d,gnd.interval+kLocalGroundTargetMapMs);
            continue;
        }
        if(d->groundAura==1) {
            if(definition&&localNpcImmuneToDamage(*definition,*n,*d,false)) {
                damageNpc(*n,owner,0,players,false,d->id,true,0,nullptr,LocalMeleeOutcome::Immune);
                continue;
            }
            const uint32_t amount=localSpellAmountAfterTalents(owner,c,*d,localSpellAmountWithBonus(owner,c,*d,gnd.amount,true,false,0,localSpellDamageVersus(owner,c,*d,n->entry)),true);
            damageNpc(*n,owner,amount,players,(d->schoolMask&1)!=0,d->id,true,0,nullptr,LocalMeleeOutcome::Hit,false,0,0,false,false,
                      gnd.critChanceBasisPoints);
            continue;
        }
        // spell_dk_death_and_decay_aura: the triggered 52212 at the unit.
        const auto outcome=definition&&localNpcImmuneToSpell(*definition,*n,*child,false)?LocalMeleeOutcome::Immune:
            playerSpellHitOutcome(owner,*n,*child);
        if(localOutcomeNullifiesDamage(outcome)){damageNpc(*n,owner,0,players,false,child->id,false,0,nullptr,outcome);continue;}
        uint32_t amount=localSpellAmountAfterTalents(owner,c,*child,localSpellAmountWithBonus(owner,c,*child,gnd.amount,false,false,0,localSpellDamageVersus(owner,c,*child,n->entry)),false);
        if(localGlyphAuraActive(owner,c,kLocalGlyphOfDeathAndDecay))amount+=uint32_t(float(amount)*20.f/100.f);
        const bool critical=rollSpellCritical(owner,*child,n);
        damageNpc(*n,owner,critical?localMagicCriticalAmount(amount):amount,players,false,child->id,false,0,nullptr,
                  critical?LocalMeleeOutcome::Critical:outcome);
    }
}
bool playerGroundsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    if(playerGrounds.empty())return false;
    for(size_t i=0;i<playerGrounds.size();++i) {
        auto* owner=player(playerGrounds[i].owner,players);
        auto& gnd=playerGrounds[i];
        if(!owner||owner->mapId!=gnd.mapId||owner->instanceId!=gnd.instanceId){gnd.remaining=0;continue;}
        auto elapsed=std::min(elapsedMs,gnd.remaining);
        gnd.remaining-=elapsed;
        gnd.checkMs+=elapsed;
        if(gnd.checkMs>=kLocalGroundTargetMapMs){gnd.checkMs%=kLocalGroundTargetMapMs;playerGroundTargets(gnd,*owner,gameplay,&players);}
        while(gnd.interval&&gnd.next<=elapsed) {
            elapsed-=gnd.next;gnd.next=gnd.interval;
            playerGroundTick(playerGrounds[i],*owner,players);
        }
        playerGrounds[i].next-=std::min(playerGrounds[i].next,elapsed);
    }
    std::erase_if(playerGrounds,[](const auto& gnd){return !gnd.remaining;});
    return true;
}
