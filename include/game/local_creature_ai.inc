// 3.03: hand-ported C++ creature scripts. Included inside LocalGameplay::Impl
// after local_npc_objects.inc. LocalCreatureAI is AzerothCore's CreatureAI /
// ScriptedAI for one creature, LocalBossAI its BossAI (the pinned
// src/server/game/AI/ScriptedAI/ScriptedCreature.cpp): each port in
// local_creature_ports.inc follows one reference script method by method.
// A port runs only when the generator admitted its entry (the creature's
// spells, texts and summons in creature_ports.json all reproduced), and it
// replaces the creature's SmartAI and the generated BossAI flags: the port
// itself calls the BossAI helpers its reference calls. The AIs live on the
// authority only, by creature guid: created with the creature (Reset, as
// InitializeAI does), dropped when it dies, despawns or leaves the world.
struct LocalCreatureAI {
    Impl& g;
    const uint64_t guid;
    const uint32_t entry;
    LocalRealmNpc* self=nullptr;                          // set before every hook
    const std::vector<LocalRealmPlayer*>* playerList=nullptr;
    bool victimValid=false;                               // UpdateVictim for this update
    bool meleeDone=false;                                 // DoMeleeAttackIfReady reached
    bool meleeWhileCasting=false;                         // 3.26 DoMeleeAttackIfReady(ignoreCasting)
    bool invincible=false;                                // ScriptedAI::SetInvincibility
    bool sightAggro=true;                                 // 3.18 false: MoveInLineOfSight without CreatureAI's (no attack on sight)
    LocalBossEventMap events;
    LocalTaskScheduler scheduler;
    LocalCreatureAI(Impl& owner,const LocalRealmNpc& n):g(owner),guid(n.guid),entry(n.entry) {
        scheduler.setRandom([this](uint32_t lo,uint32_t hi){return g.smartRoll(lo,hi);});
    }
    virtual ~LocalCreatureAI()=default;
    LocalCreatureAI(const LocalCreatureAI&)=delete;
    LocalCreatureAI& operator=(const LocalCreatureAI&)=delete;
    LocalRealmNpc& me(){return *self;}
    const std::vector<LocalRealmPlayer*>& players() const {static const std::vector<LocalRealmPlayer*> none;return playerList?*playerList:none;}
    // ---------------------------------------------------------------- hooks
    virtual void reset(){}
    /// 3.26 CreatureAI::InitializeAI (AIM_Initialize): Reset unless the
    /// script overrides it.
    virtual void initializeAI(){reset();}
    /// 3.26 CreatureAI::PathEndReached: a non-repeating waypoint path ended
    /// (after the last node's MovementInform).
    virtual void pathEndReached(uint32_t /*pathId*/){}
    virtual void justEngagedWith(uint64_t /*who*/){}
    /// ScriptedAI::UpdateAI: the victim, then the melee swing.
    virtual void updateAI(uint32_t /*diff*/){if(!updateVictim())return;doMeleeAttackIfReady();}
    virtual void justDied(uint64_t /*killer*/){}
    virtual void killedUnit(uint64_t /*victim*/){}
    /// CreatureAI::EnterEvadeMode: the creature goes home, then Reset.
    virtual void enterEvadeMode(){reset();}
    virtual void justReachedHome(){}
    virtual void movementInform(uint32_t /*type*/,uint32_t /*id*/){}
    virtual void justSummoned(LocalRealmNpc& /*summon*/){}
    virtual void summonedCreatureDies(LocalRealmNpc& /*summon*/,uint64_t /*killer*/){}
    virtual void summonedCreatureDespawn(LocalRealmNpc& /*summon*/){}
    virtual void isSummonedBy(uint64_t /*summoner*/){}
    /// ScriptedAI::DamageTaken: an invincible creature stops at 1 health.
    virtual void damageTaken(uint64_t /*attacker*/,uint32_t& damage){if(invincible&&damage>=me().health)damage=me().health?me().health-1:0;}
    virtual void spellHitTarget(uint64_t /*target*/,uint32_t /*spell*/){}
    /// 4.1900 a character of this creature's instance cast a spell (its cast revision moved; playerCastsTick): the proc
    /// auras a script watches on characters (Unchained Magic's SPELL_AURA_PROC_TRIGGER_SPELL on any cast).
    virtual void playerSpellCast(uint64_t /*player*/,uint32_t /*spell*/){}
    /// 4.1900 CreatureAI::OnSpellClick: a character's spell click on this creature (the client's vehicle / click request);
    /// true when the script took it (the clicked creature's npc_spellclick spell carried by the script).
    virtual bool spellClick(uint64_t /*clicker*/){return false;}
    /// 4.1900 a character's cast of a spell its script gave it outside its spellbook (SPELL_AURA_OVERRIDE_SPELLS: Frenzied
    /// Bloodthirst's Vampiric Bite): true when the script carried the cast (result holds the answer, also a refusal).
    virtual bool playerOverrideCast(uint64_t /*player*/,uint32_t /*spell*/,uint64_t /*target*/,std::string& /*result*/,bool& /*cast*/){return false;}
    /// 4.1899 a character's dispel drew one of this creature's carried auras (addPortAura): AURA_REMOVE_BY_ENEMY_SPELL.
    virtual void portAuraDispelled(uint64_t /*target*/,uint32_t /*spell*/,uint32_t /*stacks*/,uint64_t /*dispeller*/){}
    /// 4.1900 a character's hostile dispel or Spellsteal drew stacks of one of this creature's buffs (after they left).
    virtual void npcBuffDispelled(uint64_t /*caster*/,uint32_t /*spell*/,uint32_t /*stacks*/,bool /*stolen*/){}
    /// 4.1899 CreatureAI::DamageDealt(victim, damage): the damage this creature deals a character (emitCombatEvent).
    virtual void damageDealt(uint64_t /*victim*/,uint32_t& /*damage*/){}
    /// 4.1898 CreatureAI::HealReceived(healer, heal): before a character's heal lands on the creature (Unit::HealBySpell).
    virtual void healReceived(uint64_t /*healer*/,uint32_t& /*heal*/){}
    /// 4.1155 CreatureAI::SpellHit for a character's spell that reached the creature (a heal or buff at a friend).
    virtual void spellHit(uint64_t /*caster*/,uint32_t /*spell*/){}
    /// 4.1178 CreatureScript::OnQuestAccept: a character took the quest from the creature.
    virtual void questAccept(uint64_t /*player*/,uint32_t /*quest*/){}
    /// P15 CreatureScript::OnQuestReward (after the quest is rewarded at this ender).
    virtual void questReward(uint64_t /*player*/,uint32_t /*quest*/){}
    /// P15 a CreatureScript::OnGossipHello that offers only some of its quests for turn-in (SendQuestGiverRequestItems of the
    /// allowed ones): false keeps the quest from being turned in here.
    virtual bool questTurnInAllowed(uint64_t /*player*/,uint32_t /*quest*/){return true;}
    virtual void passengerBoarded(uint64_t /*who*/,bool /*apply*/){} // 4.1333 CreatureAI::PassengerBoarded
    /// 4.1181 CreatureAI::sGossipSelect: the character chose the option of the menu.
    virtual void gossipSelect(uint64_t /*player*/,uint32_t /*menu*/,uint32_t /*option*/){}
    // CreatureAI::ReceiveEmote (HandleTextEmoteOpcode: the text emote at the targeted creature).
    virtual void receiveEmote(uint64_t /*player*/,uint32_t /*textEmote*/){}
    /// 4.1267 CreatureScript::OnGossipHello: true when the script sent its own page (the default menu is not shown).
    virtual bool gossipHello(uint64_t /*player*/){return false;}
    /// 4.1267 PrepareQuestMenu, AddGossipItemFor(menu, option) and SendGossipMenuFor(textId): the page of the script's
    /// own options (the gossip_menu_option rows of `menu`, added without their conditions), with the quest list when asked.
    void sendGossipPage(LocalRealmPlayer& p,uint32_t menu,std::initializer_list<uint16_t> options,uint32_t textId,bool quests) {
        p.gossip.npcGuid=guid;p.gossip.menuId=menu;p.gossip.options.clear();p.gossip.offeredQuestId=0;
        p.gossip.questMenu=quests&&self->questGiver;
        if(const auto* m=g.gossipMenu(menu))for(const auto id:options)for(const auto& o:m->options)if(o.id==id) {
            LocalGossipShownOption shown;shown.id=o.id;shown.icon=o.icon;shown.type=1;shown.text=o.text;
            p.gossip.options.push_back(std::move(shown));
        }
        p.gossip.textId=textId;g.gossipTouch(p);
    }
    /// 4.1693 AddGossipItemFor(player, icon, "text", sender, action) with a script's own option text (no gossip_menu_option
    /// row: npc_sergeant_bly's GOSSIP_BLY) and SendGossipMenuFor(textId): the option's id is the one gossipSelect receives.
    void sendGossipPageText(LocalRealmPlayer& p,uint32_t menu,uint16_t optionId,const char* text,uint32_t textId) {
        p.gossip.npcGuid=guid;p.gossip.menuId=menu;p.gossip.options.clear();p.gossip.offeredQuestId=0;p.gossip.questMenu=false;
        if(text){LocalGossipShownOption shown;shown.id=optionId;shown.icon=0;shown.type=1;shown.text=text;p.gossip.options.push_back(std::move(shown));}
        p.gossip.textId=textId;g.gossipTouch(p);
    }
    /// 3.16 a ported SpellScript's OnEffectHitTarget -> SetHitDamage on the
    /// creature's own spell: the direct damage before the target's reductions
    /// (spell_rajaxx_thundercrash).
    virtual void spellHitDamage(uint64_t /*target*/,uint32_t /*spell*/,uint32_t& /*damage*/){}
    /// CreatureAI::MoveInLineOfSight for a character within the creature's
    /// sight distance (the local tick's own aggro-on-sight follows it).
    virtual void moveInLineOfSight(uint64_t /*who*/){}
    virtual void doAction(int32_t /*action*/){}
    /// 3.30 Creature::GetLootMode at Unit::Kill's FillLoot: a script's
    /// SetLootMode(0) leaves the corpse without items or money.
    virtual bool lootAllowed(){return true;}
    /// 4.1637 Creature::GetLootMode at FillLoot: the loot mode bits a script's AddLootMode / SetLootMode set (hard modes:
    /// LOOT_MODE_HARD_MODE_1..4 = 2, 4, 8, 16); LOOT_MODE_DEFAULT (1) unless the port says otherwise.
    virtual uint32_t lootMode(){return 1;}
    virtual void setData(uint32_t /*type*/,uint32_t /*data*/){}
    /// 4.1687 CreatureAI::SetGUID (SMART_ACTION_SET_GUID: a guid and its index sent to the creature's script).
    virtual void setGuid(uint64_t /*guid*/,int32_t /*index*/){}
    virtual uint32_t getData(uint32_t /*type*/){return 0;}
    /// Timers of the AI's base run before UpdateAI (BossAI's health checks).
    virtual void preUpdate(uint32_t /*diff*/){}
    /// P16 CreatureAI::SetBoundary(instance->GetBossBoundary(bossId)): the boss id whose BossBoundaryData this creature keeps to
    /// (-1 none); DoImmediateBoundaryCheck - the first check at the next update.
    int32_t boundaryBoss=-1;uint32_t boundaryCheckMs=0;
    void setBoundary(uint32_t bossId){boundaryBoss=int32_t(bossId);boundaryCheckMs=0;}
    /// CreatureAI::CheckInRoom: inside the boundary, else EnterEvadeMode(EVADE_REASON_BOUNDARY).
    virtual bool checkInRoom() {
        if(boundaryBoss<0||localInstanceInBoundary(self->mapId,uint32_t(boundaryBoss),self->x,self->y,self->z))return true;
        self->smartEvadeRequested=true;return false;
    }
    // ---------------------------------------------------------------- state
    /// CreatureAI::UpdateVictim: engaged with a victim (the tick selected it).
    bool updateVictim() const {return victimValid;}
    /// Unit::IsActionPreventedByCasting / HasUnitState(UNIT_STATE_CASTING):
    /// a cast bar or a channel (a missile in flight is no cast any more).
    bool casting() const {return self->npcCastingSpellId&&(!self->npcSpellLaunched||self->npcChanneling);}
    void doMeleeAttackIfReady(){meleeDone=true;}
    /// 3.26 a script's DoMeleeAttackIfReady(ignoreCasting): the swing also
    /// during a cast bar (the cast still holds the chase).
    void doMeleeAttackIfReady(bool ignoreCasting){meleeDone=true;meleeWhileCasting=ignoreCasting;}
    uint64_t victim() const {return self->targetGuid;}
    bool engaged() const {return std::any_of(self->threat.begin(),self->threat.end(),[](const auto& e){return e.guid!=0;});}
    /// Unit::HealthBelowPct / HealthAbovePct / HealthBelowPctDamaged
    /// (CountPctFromMaxHealth truncates).
    uint64_t pctHealth(uint32_t pct) const {return uint64_t(float(self->maxHealth)*float(pct)/100.f);}
    bool healthBelowPct(uint32_t pct) const {return self->health<pctHealth(pct);}
    bool healthAbovePct(uint32_t pct) const {return self->health>pctHealth(pct);}
    bool healthBelowPctDamaged(uint32_t pct,uint32_t damage) const {return int64_t(self->health)-int64_t(damage)<int64_t(pctHealth(pct));}
    uint32_t urand(uint32_t lo,uint32_t hi){return g.smartRoll(lo,hi);}
    // ---------------------------------------------------------------- units
    LocalRealmPlayer* playerUnit(uint64_t guid_){return guid_?g.player(guid_,players()):nullptr;}
    /// Player::GroupEventHappens(quest, me): the party members in reach (or the character alone).
    void groupEventHappens(uint64_t player,uint32_t quest) {
        auto* p=playerUnit(player);if(!p||!quest)return;
        std::vector<const LocalRealmPlayer*> credited{p};
        if(const auto group=g.partyOf(p->guid))for(const auto* m:players())
            if(m&&m!=p&&g.partyOf(m->guid)==group&&!m->ghost&&m->mapId==self->mapId&&m->instanceId==self->instanceId&&
               (self->instanceId||distance2(m->x,m->y,m->z,self->x,self->y,self->z)<=74.f*74.f))credited.push_back(m);
        for(const auto* m:credited)g.pendingScriptCommits.push_back({m->guid,kLocalPendingQuestEvent|(quest&~(kLocalPendingQuestEvent|kLocalPendingQuestFail)),0,1});
    }
    LocalRealmNpc* creatureUnit(uint64_t guid_){return guid_?g.npc(guid_):nullptr;}
    bool unitPosition(uint64_t guid_,float& x,float& y,float& z) {
        if(auto* p=playerUnit(guid_)){x=p->x;y=p->y;z=p->z;return true;}
        if(auto* m=creatureUnit(guid_)){x=m->x;y=m->y;z=m->z;return true;}
        return false;
    }
    float unitReach(uint64_t guid_){if(auto* m=creatureUnit(guid_))return localCreatureCombatReach(g.content->npc(m->entry));return kLocalDefaultCombatReach;}
    float ownReach() const {return localCreatureCombatReach(g.content->npc(self->entry));}
    /// Unit::IsWithinMeleeRange.
    bool withinMeleeRange(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return false;
        return localWithinMeleeRange(distance2(self->x,self->y,self->z,x,y,z),ownReach(),unitReach(target));
    }
    /// WorldObject::IsWithinLOSInMap (eye height 2 yd).
    bool withinLOS(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return false;
        return g.collision.isInLineOfSight(self->mapId,self->x,self->y,self->z+2,x,y,z+2,false);
    }
    bool unitHasAura(uint64_t target,uint32_t spell) {
        if(auto* p=playerUnit(target))return localPlayerHasAura(*p,spell)||g.npcDebuffPresent(p->guid,spell);
        if(auto* m=creatureUnit(target))return g.npcBuffPresent(*m,spell);
        return false;
    }
    /// UnitAI::SelectTarget over the threat list (SelectTargetList with the
    /// DefaultTargetSelector): offline references (a target no longer
    /// attackable, dead or elsewhere) are left out; the threat order is
    /// descending, reversed for MinThreat; the distance orders sort by
    /// distance; `position` entries are skipped before the predicate.
    enum class Select { Random, MaxThreat, MinThreat, MaxDistance, MinDistance };
    uint64_t selectTarget(Select method,uint32_t position=0,float dist=0.f,bool playerOnly=false,bool withTank=true,int32_t aura=0) {
        std::vector<std::pair<uint64_t,uint64_t>> list; // guid, threat
        for(const auto& e:self->threat) {
            if(!e.guid)continue;
            if(auto* p=playerUnit(e.guid)){if(p->dead||!p->health||p->mapId!=self->mapId||p->instanceId!=self->instanceId||!g.npcCanAttack(*p,*self))continue;}
            else if(auto* m=creatureUnit(e.guid)){if(m->dead||m->mapId!=self->mapId||m->instanceId!=self->instanceId)continue;}
            else continue;
            list.emplace_back(e.guid,e.amount);
        }
        if(list.size()<=position)return 0;
        if(method==Select::MaxDistance||method==Select::MinDistance) {
            const auto d2=[&](uint64_t id){float x,y,z;unitPosition(id,x,y,z);return distance2(self->x,self->y,self->z,x,y,z);};
            std::stable_sort(list.begin(),list.end(),[&](const auto& a,const auto& b){return method==Select::MinDistance?d2(a.first)<d2(b.first):d2(a.first)>d2(b.first);});
        } else {
            std::stable_sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.second>b.second;});
            if(method==Select::MinThreat)std::reverse(list.begin(),list.end());
        }
        list.erase(list.begin(),list.begin()+std::ptrdiff_t(position));
        const uint64_t tank=withTank?0:self->targetGuid;
        std::erase_if(list,[&](const auto& e){
            if(e.first==tank&&tank)return true;
            if(playerOnly&&!playerUnit(e.first))return true;
            if(dist!=0.f) {
                float x,y,z;unitPosition(e.first,x,y,z);
                const bool within=localWithinCombatRange(distance2(self->x,self->y,self->z,x,y,z),std::abs(dist),ownReach(),unitReach(e.first));
                if(dist>0&&!within)return true;
                if(dist<0&&within)return true;
            }
            if(aura>0&&!unitHasAura(e.first,uint32_t(aura)))return true;
            if(aura<0&&unitHasAura(e.first,uint32_t(-aura)))return true;
            return false;
        });
        if(list.empty())return 0;
        if(method==Select::Random)return list[g.meleeRoll(uint32_t(list.size()-1))].first;
        return list.front().first;
    }
    // ---------------------------------------------------------------- casts
    /// Unit::CastSpell by the creature at a unit (0: no explicit target - the
    /// caster itself for its own area). The cast runs the creature caster's
    /// own checks (Spell::CheckCast, CheckRange, CheckPower); a C++ script's
    /// cast out of range simply fails (no SmartAI range mode). Returns true
    /// when the cast started or landed.
    bool castSpell(uint64_t target,uint32_t spellId,bool triggered=false) {
        const auto* d=g.npcResolveSpell(spellId);
        // an encounter-reward spell the creature spell runtime does not cast (a script's credit cast - Ulduar's,
        // Icecrown's, the Argent Confessor's): its Spell::finish credit all the same, the cast's other work not reproduced.
        if((!d||!g.npcSpellUsable(d))&&!self->dead&&g.encounterRewardSpell(spellId)){g.encounterSpellCredit(*self,spellId);return false;}
        // Spell::CheckCast: a dead caster casts only a triggered spell
        // (not an aura's) or one castable while dead (Skarvald's ghost at his death).
        if(!d||!g.npcSpellUsable(d)||(self->dead&&!triggered&&!d->npcCastableWhileDead))return false;
        SmartUnit unit;
        if(!target||target==guid)unit.m=self;
        else if(auto* p=playerUnit(target))unit.p=p;
        else if(auto* m=creatureUnit(target))unit.m=m;
        else return false;
        LocalNpcSpellProfile row{};row.owner=int64_t(entry);row.entry=entry;row.chance=100;row.action=kLocalSmartActionCast;
        row.a1=spellId;row.a2=triggered?kLocalSmartCastTriggered:0u;row.target=kLocalSmartTargetVictim;
        const uint32_t unitFlags=g.npcUnitFlags(*self);
        const bool stunned=localNpcStunned(*self)||(unitFlags&kLocalUnitFlagStunned);
        const bool silenced=localNpcSilenced(*self)||(unitFlags&kLocalUnitFlagSilenced)||g.npcBuffPacify(*self)==2;
        // 3.15: the reference starts the next cast while the last missile still
        // flies (UNIT_STATE_CASTING ends at the launch); the runtime keeps one
        // spell slot, so a launched missile lands now before the new cast.
        if(self->npcCastingSpellId&&self->npcSpellLaunched&&!self->npcChanneling)g.npcSpellImpactAll(*self,players());
        const auto code=g.smartCastAt(*self,row,*d,unit,players(),silenced,stunned,false);
        if(code)LOG_INFO("[LOCAL_CREATURE_AI] cast refused npc=",guid," entry=",entry," spell=",spellId," target=",target," code=",unsigned(code)); // 3.15: the reason a port's cast did not start
        return code==0;
    }
    // ---------------------------------------------------------------- 4.1637 difficulty
    /// Map::GetSpawnMode: the instance's difficulty (0 normal / 10-player, 1 heroic / 25-player, 2 10-player heroic,
    /// 3 25-player heroic); 0 in the open world.
    uint8_t spawnMode() const {return self?self->spawnMode:0;}
    bool raidMap() const {const auto* m=self?definition(g.maps,self->mapId):nullptr;return m&&m->instanceType==2;}
    /// Map::IsHeroic: a dungeon's heroic mode, a raid's two heroic modes.
    bool isHeroic() const {return spawnMode()>=(raidMap()?2u:1u);}
    /// Map::Is25ManRaid.
    bool is25ManRaid() const {return raidMap()&&(spawnMode()&1u);}
    /// DUNGEON_MODE(normal, heroic).
    template<class T> T dungeonMode(T normal,T heroic) const {return spawnMode()?heroic:normal;}
    /// RAID_MODE(10, 25) and RAID_MODE(10, 25, 10 heroic, 25 heroic).
    template<class T> T raidMode(T n10,T n25) const {return (spawnMode()&1u)?n25:n10;}
    template<class T> T raidMode(T n10,T n25,T h10,T h25) const {
        switch(spawnMode()){case 1:return n25;case 2:return h10;case 3:return h25;default:return n10;}
    }
    bool doCast(uint64_t target,uint32_t spell,bool triggered=false){return castSpell(target,spell,triggered);}
    bool doCastVictim(uint32_t spell,bool triggered=false){return self->targetGuid&&castSpell(self->targetGuid,spell,triggered);}
    bool doCastSelf(uint32_t spell,bool triggered=false){return castSpell(guid,spell,triggered);}
    bool doCastAOE(uint32_t spell,bool triggered=false){return castSpell(0,spell,triggered);}
    /// ScriptedAI::DoCastRandomTarget / DoCastMaxThreat: SelectTarget, then the cast.
    bool doCastRandomTarget(uint32_t spell,uint32_t position=0,float dist=0.f,bool playerOnly=true,bool triggered=false,bool withTank=true,int32_t aura=0) {
        const uint64_t t=selectTarget(Select::Random,position,dist,playerOnly,withTank,aura);return t&&castSpell(t,spell,triggered);
    }
    bool doCastMaxThreat(uint32_t spell,uint32_t position=0,float dist=0.f,bool playerOnly=true,bool triggered=false) {
        const uint64_t t=selectTarget(Select::MaxThreat,position,dist,playerOnly);return t&&castSpell(t,spell,triggered);
    }
    // ---------------------------------------------------------------- 3.04 auras and casts
    /// Unit::AddAura(spell, target): the aura part alone, the creature as caster.
    void addAura(uint32_t spell,uint64_t target) {
        const auto* d=g.npcResolveSpell(spell);if(!d||!g.npcSpellUsable(d))return;
        if(!target||target==guid){g.npcApplyPositive(*self,*self,*d,players(),true);return;}
        if(auto* m=creatureUnit(target))g.npcApplyPositive(*self,*m,*d,players(),true);
        else if(auto* p=playerUnit(target);p&&g.npcSpellHasAura(*d)&&!p->dead&&p->health)g.npcAuraApply(*self,*p,*d,players(),false,false);
    }
    /// 4.1529 Unit::RemoveAurasDueToSpell on a character: the creature-cast auras of that spell on it end.
    void removeAuraFromPlayer(uint64_t target,uint32_t spell) {
        auto* p=playerUnit(target);if(!p)return;
        for(auto& a:g.npcPeriodic)if(a.target==target&&a.spell==spell&&a.remaining){g.npcControlEnded(a,p);a.remaining=0;g.npcAuraRemoved(a);}
    }
    void removeAurasDueToSpell(uint32_t spell){g.npcEraseBuffs(*self,[&](const LocalNpcBuff& b){return b.spellId==spell;});}
    /// Unit::RemoveAllAuras on the creature.
    void removeAllAuras(){g.npcClearBuffs(*self);self->controls.clear();self->snares.clear();self->damageAuras.clear();self->stormstrikeAuras.clear();}
    /// Unit::InterruptNonMeleeSpells(false): the cast bar or the channel ends.
    void interruptNonMeleeSpells(){if(self->npcCastingSpellId&&(!self->npcSpellLaunched||self->npcChanneling))g.npcCancelChannelOrCast(*self);}
    /// Unit::ApplySpellImmune(0, IMMUNITY_MECHANIC, mechanic, apply).
    void applyMechanicImmunity(uint32_t mechanic,bool apply){Impl::npcApplyImmunity(*self,5,mechanic,apply);}
    /// Creature::SetInCombatWithZone: in a dungeon every living player of the instance.
    void setInCombatWithZone(){g.smartSetInCombatWithZone(*self,0.f,players());}
    /// ScriptedAI::ScheduleTimedEvent: `exec` after min..max (max alone when
    /// min is 0), repeated every repeatMin..repeatMax; a unique id runs once
    /// until ClearUniqueTimedEventsDone (BossAI::_Reset).
    std::vector<uint32_t> uniqueTimedEventsDone;
    void scheduleTimedEvent(uint32_t timerMin,uint32_t timerMax,std::function<void()> exec,uint32_t repeatMin,uint32_t repeatMax=0,uint32_t uniqueId=0) {
        if(uniqueId&&std::find(uniqueTimedEventsDone.begin(),uniqueTimedEventsDone.end(),uniqueId)!=uniqueTimedEventsDone.end())return;
        scheduler.schedule(timerMin?timerMin:timerMax,timerMax,[exec,repeatMin,repeatMax,uniqueId](LocalTaskContext& c){
            exec();
            if(!uniqueId){if(repeatMax)c.repeat(repeatMin,repeatMax);else c.repeat(repeatMin);}
        });
        if(uniqueId)uniqueTimedEventsDone.push_back(uniqueId);
    }
    /// MotionMaster::MoveFollow (FOLLOW_MOTION_TYPE; MovementInform on arrival).
    void moveFollow(uint64_t target,float distance,float angle){g.smartSetFollow(*self,target,distance,angle,0,0,0,false);}
    /// WorldObject::FindNearestGameObject and GameObject::SetGoState (an
    /// instance door or button keeps its state; other objects show it only).
    const LocalGameObject* findNearestGameObject(uint32_t entry_,float range) {
        const LocalGameObject* best=nullptr;float bestD=range*range;
        for(const auto* o:g.content->instanceObjectsNear(self->mapId,self->x,self->y,range)) {
            if(o->entry!=entry_)continue;
            const float d=distance2(self->x,self->y,self->z,o->x,o->y,o->z);
            if(d<=bestD){best=o;bestD=d;}
        }
        return best;
    }
    void setGoState(const LocalGameObject* o,uint32_t state){if(o){SmartUnit u;u.g=o;g.smartSetGoState(state,{u},self->instanceId);}}
    /// Unit::CastSpell by another creature (a script's `other->CastSpell(...)`).
    bool castSpellBy(LocalRealmNpc& caster,uint64_t target,uint32_t spellId,bool triggered=false) {
        auto* saved=self;self=&caster;
        const bool ok=castSpell(target==caster.guid?0:target,spellId,triggered);
        self=saved;return ok;
    }
    /// MotionMaster::MoveIdle + Clear, and MoveChase back: the chase of the
    /// victim holds while `hold` (the creature keeps its victim).
    void holdChase(bool hold){self->npcCombatMove=!hold;if(hold)g.npcMoveIdle(*self);}
    /// MotionMaster::MoveRandom(distance) where the creature stands.
    void moveRandom(float distance){auto& m=*self;if(distance<=0){g.npcMoveIdle(m);return;}m.npcMotion=3;m.npcRandomDistance=uint32_t(distance);g.npcRandomInitialize(m,distance);m.npcRandomNextMoveMs=0;}
    /// MotionMaster::MoveWaypoint(path, repeat) (MovementInform(WAYPOINT_MOTION_TYPE, node id) at each node).
    void moveWaypoint(uint32_t path,bool repeat){g.npcPatrolStart(*self,path,repeat,0);}
    /// 3.22 MotionMaster::MoveRandom(distance) on another creature (a summon).
    void moveRandomOf(LocalRealmNpc& m,float distance) {
        if(distance<=0){g.npcMoveIdle(m);return;}
        m.npcMotion=3;m.npcRandomDistance=uint32_t(distance);g.npcRandomInitialize(m,distance);m.npcRandomNextMoveMs=0;
    }
    /// 3.22 Unit::SetVisible: an invisible creature (SERVERSIDE_VISIBILITY_GM)
    /// is seen by no character and aggroes none.
    void setVisible(bool visible){self->npcHidden=!visible;}
    /// 3.22 ThreatManager::AddThreat with a negative amount: the reference's
    /// threat falls by it, not below zero (ThreatReference::AddThreat).
    void reduceThreat(uint64_t target,uint64_t amount){for(auto& e:self->threat)if(e.guid==target)e.amount=e.amount>amount?e.amount-amount:0;}
    /// Creature::SetHomePosition at the creature's position.
    void setHomeHere(){self->homeX=self->x;self->homeY=self->y;self->homeZ=self->z;}
    void stopMoving(){g.npcStopMoving(*self);}
    /// Creature::DespawnOrUnsummon.
    void despawnOrUnsummon(LocalRealmNpc& m) {
        if(m.npcSummonType){if(!m.npcUnsummoned)g.npcUnsummon(m,players());}
        else if(!m.npcDespawned){m.npcDespawnPending=true;m.npcDespawnDelayMs=1;}
    }
    /// InstanceScript::DoForAllMinions: the boss's minions in the world.
    template<class Fn> void doForAllMinions(uint32_t bossId,Fn fn) {
        for(size_t k=0;k<g.npcs.size();++k) {
            auto& m=g.npcs[k];
            if(m.instanceId!=self->instanceId||m.mapId!=self->mapId||m.npcUnsummoned||m.npcDespawned)continue;
            if(const auto* minion=localInstanceMinion(m.mapId,m.entry);minion&&minion->bossId==bossId)fn(m);
        }
    }
    // ---------------------------------------------------------------- talk
    /// CreatureAI::Talk(group, target): the creature_text group, if it has one.
    void talk(uint8_t group,uint64_t target=0) {
        if(!g.content->creatureText(self->entry,group))return;
        g.smartSpeak(guid,group,playerUnit(target)?target:0,players());
    }
    /// 3.17 CreatureAI::Talk of another creature (its own creature_text group).
    void talkOf(const LocalRealmNpc& m,uint8_t group){if(g.content->creatureText(m.entry,group))g.smartSpeak(m.guid,group,0,players());}
    /// 4.1249 CreatureAI::Talk after Creature::SetEntry: the creature_text of the entry it now carries.
    void talkAs(uint32_t entry_,uint8_t group) {
        const auto* text=g.content->creatureText(entry_,group);if(!text)return;
        LocalCreatureTalkRule rule;rule.lines=text->lines;g.speak(*self,rule,nullptr,players());
    }
    /// 4.1249 Unit::SetNpcFlag / RemoveNpcFlag on the creature itself.
    void setNpcFlags(uint32_t flags){self->npcFlagsOverridden=true;self->npcFlagsOverride=flags;}
    /// 3.17 Unit::SelectNearbyTarget(nullptr, dist): a random attackable character within the distance (creature foes are not selected here).
    uint64_t selectNearbyPlayer(float dist) {
        std::vector<uint64_t> out;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&g.npcCanAttack(*p,*self)&&distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=dist*dist&&withinLOS(p->guid))out.push_back(p->guid);
        return out.empty()?0:out[urand(0,uint32_t(out.size()-1))];
    }
    /// 3.17 Unit::IsInCombat of another creature: a threat list with anyone on it.
    bool creatureEngaged(const LocalRealmNpc& m) const {return std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;});}
    /// 3.17 Unit::ApplySpellImmune(0, IMMUNITY_SCHOOL, mask, apply).
    void applySchoolImmunity(uint8_t mask,bool apply){Impl::npcApplyImmunity(*self,2,mask,apply);}
    // ---------------------------------------------------------------- motion and state
    void movePoint(uint32_t id,float x,float y,float z){g.npcMovePoint(*self,id,x,y,z);}
    /// MotionMaster::Clear + MoveChase: the chase resumes (no point movement).
    void moveChase(){if(self->npcMotion==1||self->npcMotion==5)g.npcMoveIdle(*self);}
    void setCombatMovement(bool on){self->npcCombatMove=on;}
    void setReactState(uint8_t state){self->npcReactState=std::min<uint8_t>(state,2);}
    void setUnitFlag(uint32_t flag,bool set){g.npcSetUnitFlags(*self,flag,set);}
    void setFacing(float o){self->orientation=o;}
    void setFaction(uint32_t faction){self->npcFactionOverride=faction;}
    /// Unit::GetNearPoint towards a unit: `distance` yards beyond its bounding
    /// radius at `angle` from it.
    void nearPoint(uint64_t around,float distance,float angle,float& x,float& y,float& z) {
        unitPosition(around,x,y,z);
        const auto* other=creatureUnit(around);
        const float r=other?localCreatureBoundingRadius(g.content->npc(other->entry)):kLocalDefaultCombatReach;
        x+=(r+distance)*std::cos(angle);y+=(r+distance)*std::sin(angle);
    }
    float angleTo(uint64_t target){float x,y,z;if(!unitPosition(target,x,y,z))return self->orientation;return std::atan2(y-self->y,x-self->x);}
    /// CreatureAI::DoZoneInCombat.
    void doZoneInCombat(LocalRealmNpc* creature=nullptr){g.zoneInCombat(creature?*creature:*self,players());}
    /// UnitAI::AttackStart on another creature's AI at a unit.
    void attackStart(LocalRealmNpc& attacker,uint64_t target) {
        if(attacker.dead||!target)return;
        if(auto* p=playerUnit(target)){if(!g.npcCanAttack(*p,attacker))return;g.addThreat(attacker,p->guid,1);if(!attacker.targetGuid)attacker.targetGuid=p->guid;}
        else if(auto* m=creatureUnit(target);m&&m!=&attacker)g.npcAttackCreature(attacker,*m,players());
    }
    // ---------------------------------------------------------------- summons
    /// WorldObject::SummonCreature (TempSummonType numbering as the reference's).
    LocalRealmNpc* summon(uint32_t entry_,float x,float y,float z,float o,uint8_t type,uint32_t durationMs) {
        return g.npcSummon(*self,entry_,x,y,z,o,type,durationMs,0,false,players());
    }
    /// 4.1702 a summon a character's own spell places (a SUMMON effect the character casts, often through a force cast the
    /// creature makes it do: Focused Eyebeam Summon 63343 / 63701, Iron Roots Summon Effect 65160 / 65158): the summon's
    /// summoner is the character (TempSummon::GetSummonerUnit), IsSummonedBy(character) - no creature's JustSummoned.
    LocalRealmNpc* summonByPlayer(uint64_t player,uint32_t entry_,float x,float y,float z,float o,uint8_t type,uint32_t durationMs) {
        auto* p=playerUnit(player);if(!p||p->dead||!p->health)return nullptr;
        auto* m=g.npcSummonAt(p->mapId,p->instanceId,p->guid,entry_,x,y,z,o,type,durationMs,0,players(),p->guid);
        if(!m)return nullptr;
        const uint64_t id=m->guid;
        g.creatureAIPlayerSummoned(*m,player,players());
        return creatureUnit(id);
    }
    /// 4.1702 whether the realm's spell decoder runs this spell (a creature cast of it would take effect); a port carries a
    /// refused spell's effect itself only then, so that an admitted spell is never applied twice.
    bool spellRuns(uint32_t spell) const {const auto* d=g.npcResolveSpell(spell);return d&&g.npcSpellUsable(d);}
    /// 4.1476 WorldObject::SummonCreatureGroup of the creature (creature_ports.json "summonGroups" puts the
    /// creature_summon_groups rows in local_npc_summon_groups_generated.inc): every member at its own position with its
    /// TempSummonType and time, summoned by this creature (JustSummoned); the summons in row order (the list out-parameter).
    std::vector<LocalRealmNpc*> summonCreatureGroup(uint32_t group) {
        std::vector<uint64_t> ids;
        const auto members=localNpcSummonGroup(self->entry,group);
        for(const auto* m=members.first;m!=members.second;++m)
            if(auto* s=summon(m->entry,m->x,m->y,m->z,m->o,uint8_t(std::min<uint32_t>(m->type,255)),m->timeMs))ids.push_back(s->guid);
        std::vector<LocalRealmNpc*> out; // looked up after all summons: a summon may move the creature storage
        for(const auto id:ids)if(auto* s=creatureUnit(id))out.push_back(s);
        return out;
    }
    /// 3.12 WorldObject::SummonGameObject: a wild object of the entry at the
    /// point for its lifetime (a trap arms and fires as 2.41's summoned traps do).
    bool summonGameObject(uint32_t entry_,float x,float y,float z,float o,uint32_t durationMs){return g.summonObject(*self,entry_,x,y,z,o,durationMs,true,0,0,players())!=nullptr;}
    /// 3.14 Creature::AI()->Talk on another creature (a summon's own text group).
    /// 4.1263 Creature::UpdateEntry: the creature takes another template (name, display, flags, health) - the AI stays.
    void updateEntry(uint32_t entry_){g.npcUpdateTemplate(*self,entry_,false);}
    void talkBy(LocalRealmNpc& who,uint8_t group){if(g.content->creatureText(who.entry,group))g.smartSpeak(who.guid,group,0,players());}
    /// 3.14 ThreatMgr::AddThreat by an amount; Unit::isAttackReady; Creature::CallForHelp
    /// (the runtime's own assistance rule and radius).
    void addThreat(uint64_t target,uint64_t amount){if(target&&amount)g.addThreat(*self,target,amount);}
    bool attackReady() const {return self->attackTimer<=0.f;}
    void callForHelp(){if(auto* p=playerUnit(self->targetGuid))g.npcCallAssistance(*self,*p);}
    /// 3.12 ScriptedAI::DoGetThreat / DoModifyThreatByPercent.
    uint64_t threatOf(uint64_t target) const {for(const auto& e:self->threat)if(e.guid==target)return e.amount;return 0;}
    void modifyThreatByPercent(uint64_t target,int32_t pct){if(target)g.modifyThreatPct(*self,target,pct);}
    /// 3.15 ThreatMgr::ResetAllThreat (every entry to zero; the list stays,
    /// SelectVictim then takes the highest), UnitAI::SetData on another creature
    /// (a SmartAI receiver runs its DATA_SET rows, a ported one its setData),
    /// Creature::GetCreaturesWithEntryInRange.
    void resetAllThreat(){for(auto& e:self->threat)e.amount=0;}
    /// 3.15 WorldObject::IsWithinDistInMap (centre to centre); MotionMaster::MoveFollow on another creature.
    bool withinDist(uint64_t target,float range){float x,y,z;if(!unitPosition(target,x,y,z))return false;return distance2(self->x,self->y,self->z,x,y,z)<=range*range;}
    void moveFollowBy(LocalRealmNpc& who,uint64_t target,float distance,float angle){g.smartSetFollow(who,target,distance,angle,0,0,0,false);}
    void setDataOn(LocalRealmNpc& m,uint32_t id,uint32_t value){g.smartSetData(m,id,value,self->guid,players());}
    /// 3.30 CreatureAI::DoAction of another creature (its port).
    void doActionOf(LocalRealmNpc& m,int32_t action) {
        auto* ai=g.bindAI(m,players());if(!ai)ai=g.ensureCreatureAI(m,players());
        if(ai)ai->doAction(action);
    }
    std::vector<LocalRealmNpc*> creaturesWithEntryInRange(uint32_t entry_,float range) {
        std::vector<LocalRealmNpc*> out;
        for(auto& m:g.npcs)if(m.entry==entry_&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==self->mapId&&m.instanceId==self->instanceId&&distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=range*range)out.push_back(&m);
        return out;
    }
    /// 3.16 every creature of the entry in the creature's own instance (an
    /// InstanceScript's stored guids of an entry, living or dead).
    std::vector<LocalRealmNpc*> creaturesWithEntry(uint32_t entry_) {
        std::vector<LocalRealmNpc*> out;
        for(auto& m:g.npcs)if(m.entry==entry_&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==self->mapId&&m.instanceId==self->instanceId)out.push_back(&m);
        return out;
    }
    /// 3.16 InstanceScript::GetCreature(index): the creature of the entry the
    /// instance script's object data stores under the index (localInstanceStorage).
    LocalRealmNpc* instanceCreature(uint32_t index) {
        for(const auto* s=localInstanceStorage(self->mapId,index);s&&s->mapId==self->mapId&&s->index==index;++s) // P16 a shared index's entries
            for(auto& m:g.npcs)if(m.entry==s->entry&&m.mapId==self->mapId&&m.instanceId==self->instanceId&&!m.npcDespawned&&!m.npcUnsummoned)return &m;
        return nullptr;
    }
    /// 3.16 Unit::NearTeleportTo on the creature itself: the position alone
    /// (the tick's state sync carries it, as the 2.56 teleports).
    void nearTeleportTo(float x,float y,float z,float o){self->x=x;self->y=y;self->z=z;self->orientation=o;}
    /// 4.1899 a port's hold on a character (see Impl::holdPlayer): 1 stun (the ice block), 2 root.
    void holdPlayer(LocalRealmPlayer& p,uint32_t spell,uint32_t ms,uint8_t control=1){g.holdPlayer(*self,p,spell,ms,players(),control);}
    /// 4.1900 Creature::setDeathState(JustRespawned) where it lies and UpdateEntry (a revived corpse: Svalna's Revive Champion).
    bool reviveCreatureAs(LocalRealmNpc& n,uint32_t newEntry){return g.npcReviveAs(n,newEntry);}
    void releasePlayer(uint64_t player,uint32_t spell){g.releasePlayer(player,spell,players());}
    bool playerHeld(uint64_t player,uint32_t spell=0) const {return g.playerHeld(player,spell);}
    /// 3.16 CreatureAI::EnterEvadeMode of another creature: the tick evades it
    /// (as SMART_ACTION_EVADE), its own AI's reset following.
    void enterEvadeModeOf(LocalRealmNpc& m){m.smartEvadeRequested=true;}
    /// 3.16 WorldObject::GetDistance (the combat reaches taken off).
    float distanceTo(uint64_t target){float x,y,z;if(!unitPosition(target,x,y,z))return 0.f;return std::max(0.f,std::sqrt(distance2(self->x,self->y,self->z,x,y,z))-ownReach()-unitReach(target));}
    /// WorldObject::GetDistance(GetHomePosition()).
    float distanceFromHome() const {return std::sqrt(distance2(self->x,self->y,self->z,self->homeX,self->homeY,self->homeZ));}
    /// ScriptedAI::DoSpawnCreature: at an offset from the creature.
    LocalRealmNpc* doSpawnCreature(uint32_t entry_,float dx,float dy,float dz,float o,uint8_t type,uint32_t durationMs) {
        return summon(entry_,self->x+dx,self->y+dy,self->z+dz,o,type,durationMs);
    }
    /// WorldObject::FindNearestCreature (living ones unless `alive` is false).
    LocalRealmNpc* findNearestCreature(uint32_t entry_,float range,bool alive=true) {
        LocalRealmNpc* best=nullptr;float bestD=range*range;
        for(auto& m:g.npcs) {
            if(&m==self||m.entry!=entry_||m.mapId!=self->mapId||m.instanceId!=self->instanceId||m.npcDespawned||m.npcUnsummoned)continue;
            if(alive==m.dead)continue;
            const float d=distance2(self->x,self->y,self->z,m.x,m.y,m.z);
            if(d<=bestD){best=&m;bestD=d;}
        }
        return best;
    }
    /// ScriptedAI::DoFindFriendlyMissingBuff: living friendly creatures within
    /// the range (the creature itself included) without the aura.
    std::vector<LocalRealmNpc*> doFindFriendlyMissingBuff(float range,uint32_t spell) {
        std::vector<LocalRealmNpc*> out;
        for(auto& m:g.npcs) {
            if(m.dead||m.npcDespawned||m.npcUnsummoned||m.mapId!=self->mapId||m.instanceId!=self->instanceId)continue;
            if(distance2(self->x,self->y,self->z,m.x,m.y,m.z)>range*range||!g.npcFriendly(*self,m))continue;
            if(!g.npcBuffPresent(m,spell))out.push_back(&m);
        }
        return out;
    }
    /// ScriptedAI::DoSelectLowestHpFriendly: the living friendly creature in
    /// range missing at least `minHpDiff` health, the one missing the most.
    LocalRealmNpc* doSelectLowestHpFriendly(float range,uint32_t minHpDiff=1) {
        LocalRealmNpc* best=nullptr;uint32_t bestMissing=0;
        for(auto& m:g.npcs) {
            if(m.dead||m.npcDespawned||m.npcUnsummoned||m.mapId!=self->mapId||m.instanceId!=self->instanceId)continue;
            if(distance2(self->x,self->y,self->z,m.x,m.y,m.z)>range*range||!g.npcFriendly(*self,m))continue;
            const uint32_t missing=m.maxHealth>m.health?m.maxHealth-m.health:0;
            if(missing>=minHpDiff&&missing>bestMissing){best=&m;bestMissing=missing;}
        }
        return best;
    }
    // ---------------------------------------------------------------- instance
    const LocalInstanceBoss* instanceBoss() const {return self->instanceId?localInstanceBoss(self->mapId,self->entry):nullptr;}
    uint8_t bossState(uint32_t bossId) const {return g.bossState(self->instanceId,bossId);}
    void setBossState(uint32_t bossId,uint8_t state){if(self->instanceId)g.setBossState(self->instanceId,bossId,state);}
    uint32_t instanceData(uint32_t type) const {return g.instanceDataValue(self->instanceId,self->mapId,type);}
    void setInstanceData(uint32_t type,uint32_t data){g.smartSetInstanceData(*self,type,data);}
    /// P20 LAN272 InstanceScript::SendEncounterUnit(type, unit, param1): SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT to the instance's
    /// characters (ENCOUNTER_FRAME_ENGAGE 0 / DISENGAGE 1 name the unit; param1 its frame priority).
    static constexpr uint8_t kEncounterFrameEngage=0,kEncounterFrameDisengage=1;
    void sendEncounterUnit(uint8_t type,const LocalRealmNpc& unit,uint8_t param1=0){g.encounterUnit(self->mapId,self->instanceId,type,unit.guid,param1,0,players());}
    /// P20 LAN272 Map::SetZoneOverrideLight(zone, light, fade) - the zone being this map's (its SendZoneMessage's characters).
    void setZoneOverrideLight(uint32_t light,uint32_t fadeMs){g.zoneOverrideLight(self->mapId,self->instanceId,light,fadeMs,players());}
    /// 4.1871 an InstanceScript achievement flag (CheckAchievementCriteriaMeet) of this instance, for both criteria ids.
    void setInstanceCriteria(uint32_t criteria10,uint32_t criteria25,bool met) {
        g.setInstanceCriteria(self->instanceId,criteria10,met);
        if(criteria25)g.setInstanceCriteria(self->instanceId,criteria25,met);
    }
    /// 4.1895 InstanceScript::DoStartTimedAchievement(ACHIEVEMENT_TIMED_TYPE_EVENT, entry) for the instance's characters.
    void startTimedAchievement(uint32_t entry,uint32_t type=1){g.startTimedAchievement(self->instanceId,self->mapId,type,entry);}
    /// 4.1895 InstanceScript::DoUpdateAchievementCriteria(type, misc1) for the instance's characters.
    void doUpdateAchievementCriteria(uint32_t type,uint32_t misc1,uint64_t misc2=0){g.instanceAchievementUpdate(self->instanceId,self->mapId,type,misc1,misc2);}
    /// 4.1895 InstanceScript::DoStopTimedAchievement(type, entry).
    void stopTimedAchievement(uint32_t entry,uint32_t type=1){g.stopTimedAchievement(self->instanceId,self->mapId,type,entry);}
    /// 4.1877 an instance script's fail-once flag (StorePersistentData(..., 1)), kept under one criteria id.
    void failInstanceCriteria(uint32_t criteria){g.failInstanceCriteria(self->instanceId,criteria);}
    /// 4.1900 HasUnitState(UNIT_STATE_LOST_CONTROL): a stun, fear or confuse holds the creature (not a root or silence).
    bool lostControl() const {
        for(const auto& c:self->controls)
            if(c.remainingMs&&(c.kind==uint8_t(LocalNpcControlKind::Stun)||c.kind==uint8_t(LocalNpcControlKind::Fear)||c.kind==uint8_t(LocalNpcControlKind::Confuse)))return true;
        return false;
    }
    /// 4.1900 a trinket's escape (Medallion of Immunity, PvP Trinket): the controls end (their diminishing kept), the spell cast.
    void trinketEscape(uint32_t spell){g.releaseNpcControls(*self);doCastSelf(spell,true);}
    /// 4.1899 a carried aura of this creature on a character that the character's dispels can draw (its Spell.dbc dispel type).
    void addPortAura(uint64_t target,uint32_t spell,uint8_t dispelType,uint8_t stacks=1){g.addPortAura(self->guid,target,spell,dispelType,stacks);}
    void removePortAura(uint64_t target=0,uint32_t spell=0){g.removePortAura(self->guid,target,spell);}
    /// 4.1899 a script's per-character list for CheckAchievementCriteriaMeet: add the character, or clear the list.
    void markCharacterCriteria(uint32_t criteria,uint64_t guid){g.markCharacterCriteria(self->instanceId,criteria,guid);}
    void clearCharacterCriteria(uint32_t criteria){g.clearCharacterCriteria(self->instanceId,criteria);}
    /// 4.1877 instance_naxxramas PERSISTENT_DATA_IMMORTAL_FAIL: the boss scripts' KilledUnit of a player (The Immortal /
    /// The Undying, kept under criteria 7616).
    void naxxImmortalKill(uint64_t victim){if(playerUnit(victim))failInstanceCriteria(7616);}
    /// 4.1871 an instance script's runtime counter: add (or reset with a negative value), the new count.
    uint32_t instanceCounter(uint32_t key,int32_t add){return self->instanceId?g.instanceCounter(self->instanceId,key,add):0;}
    /// 4.1871 an instance script's death time of this creature's entry (GameTime seconds + 1; 0 = not dead since the reset).
    void recordInstanceDeath(){instanceCounter(self->entry,-1);instanceCounter(self->entry,int32_t(std::time(nullptr)%0x7fffffff)+1);}
    /// 4.1871 all the entries recorded dead (recordInstanceDeath) and pairwise less than `seconds` apart.
    bool instanceDeathsWithin(std::initializer_list<uint32_t> entries,uint32_t seconds) {
        std::vector<uint32_t> at;
        for(const uint32_t e:entries){const uint32_t t=instanceCounter(e,0);if(!t)return false;at.push_back(t);}
        for(size_t i=0;i<at.size();++i)for(size_t j=i+1;j<at.size();++j)if((at[i]>at[j]?at[i]-at[j]:at[j]-at[i])>=seconds)return false;
        return true;
    }
};
/// BossAI: the boss id of the map's instance script, the summon list, the
/// health checks and the default UpdateAI (the events while not casting,
/// then the melee swing).
struct LocalBossAI : LocalCreatureAI {
    std::vector<uint64_t> summons;
    struct HealthCheck { uint32_t pct=0; std::function<void()> exec; uint8_t status=0; bool allowedWhileCasting=true; };
    static constexpr uint8_t kHealthProcessed=0,kHealthScheduled=1,kHealthPending=2;
    std::vector<HealthCheck> healthChecks;
    HealthCheck nextHealthCheck{0,{},kHealthProcessed,false};
    uint32_t healthCheckDelayMs=0; // the scheduler's 1 s retry of a pending check
    /// BossAI's constructor: the scheduler holds while the boss is casting.
    LocalBossAI(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){
        scheduler.setValidator([this]{return !casting();});
        // P16 BossAI::BossAI's SetBoundary(GetBossBoundary(bossId)); self is bound only after construction (ensureCreatureAI), so n.
        if(const auto* b=n.instanceId?localInstanceBoss(n.mapId,n.entry):nullptr)setBoundary(b->bossId);
    }
    void reset() override {_reset();}
    void justEngagedWith(uint64_t) override {_justEngagedWith();}
    void justDied(uint64_t) override {_justDied();}
    void enterEvadeMode() override {_enterEvadeMode();}
    /// BossAI::UpdateAI.
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        scheduler.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        doMeleeAttackIfReady();
    }
    virtual void executeEvent(uint32_t /*id*/){}
    /// BossAI::JustSummoned: summons.Summon, DoZoneInCombat while engaged.
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);if(engaged())doZoneInCombat(&s);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    /// BossAI::DamageTaken: the next health check at its percentage.
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(nextHealthCheck.status!=kHealthProcessed&&healthBelowPctDamaged(nextHealthCheck.pct,damage)) {
            if(!nextHealthCheck.allowedWhileCasting&&casting()){nextHealthCheck.status=kHealthPending;return;}
            processHealthCheck();
        }
    }
    /// BossAI::ScheduleHealthCheckEvent.
    void scheduleHealthCheck(std::initializer_list<uint32_t> pcts,std::function<void()> exec,bool allowedWhileCasting=true) {
        for(const auto pct:pcts)healthChecks.push_back({pct,exec,kHealthScheduled,allowedWhileCasting});
        if(!healthChecks.empty())nextHealthCheck=healthChecks.front();
    }
    void processHealthCheck() {
        nextHealthCheck.status=kHealthProcessed;
        const auto check=nextHealthCheck;
        if(check.exec)check.exec();
        std::erase_if(healthChecks,[&](const auto& h){return h.pct==check.pct;});
        if(!healthChecks.empty())nextHealthCheck=healthChecks.front();
    }
    /// BossAI::_CheckHealthAfterCast: a pending check runs 1 s after the
    /// cast, re-armed while the boss is still casting.
    void preUpdate(uint32_t diff) override {
        if(nextHealthCheck.status!=kHealthPending||!engaged()){healthCheckDelayMs=0;return;}
        if(!healthCheckDelayMs){if(!casting())healthCheckDelayMs=1000;return;}
        if(healthCheckDelayMs>diff){healthCheckDelayMs-=diff;return;}
        healthCheckDelayMs=0;
        if(casting()){healthCheckDelayMs=1000;return;}
        processHealthCheck();
    }
    void despawnSummons() {
        const auto list=summons;summons.clear();
        for(const auto id:list)if(auto* m=g.npc(id);m&&m->npcSummonType&&!m->npcUnsummoned)g.npcUnsummon(*m,players());
    }
    /// SummonList::HasEntry.
    bool summonsHaveEntry(uint32_t entry_) {
        return std::any_of(summons.begin(),summons.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&m->entry==entry_&&!m->npcUnsummoned;});
    }
    /// BossAI::_Reset (the creature alive and out of combat).
    void _reset() {
        if(self->dead||engaged())return;
        events.reset();scheduler.cancelAll();despawnSummons();healthChecks.clear();self->bossPulseMs=0;uniqueTimedEventsDone.clear();
        if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossNotStarted);
    }
    /// BossAI::_JustDied.
    void _justDied() {
        events.reset();scheduler.cancelAll();despawnSummons();healthChecks.clear();self->bossPulseMs=0;
        if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossDone);
    }
    /// BossAI::_JustEngagedWith: the combat pulse, DoZoneInCombat, IN_PROGRESS.
    void _justEngagedWith() {
        doZoneInCombat();
        if(const auto* b=instanceBoss()){self->bossPulseMs=5000;setBossState(b->bossId,kLocalBossInProgress);}
    }
    /// BossAI::_EnterEvadeMode: CreatureAI::EnterEvadeMode (Reset), then
    /// NOT_STARTED unless the boss is DONE.
    void _enterEvadeMode() {
        reset();
        if(const auto* b=instanceBoss();b&&bossState(b->bossId)!=kLocalBossDone)setBossState(b->bossId,kLocalBossNotStarted);
    }
};
#include "game/local_escort_ai.inc"
#include "game/local_creature_ports.inc"
#include "game/local_boss_ports_outland.inc" // 4.1439
#include "game/local_boss_ports_northrend.inc" // 4.1440
#include "game/local_boss_ports_dungeons2.inc" // 4.1448
#include "game/local_boss_ports_wrath5.inc" // 4.1476
#include "game/local_instance_npc_ports.inc" // 4.1453
#include "game/local_creature_ports_vehicles.inc" // 4.1430
#include "game/local_creature_ports_events.inc" // 4.1434
#include "game/local_creature_ports_world2.inc" // 4.1460
#include "game/local_creature_ports_quests.inc" // 4.1522
#include "game/local_creature_ports_bfu.inc" // 4.1690
#include "game/local_creature_ports_oculus.inc" // 4.1716
#include "game/local_boss_ports_raids.inc" // 4.1441
#include "game/local_boss_ports_raids_wrath.inc" // 4.1447
#include "game/local_boss_ports_events.inc" // 4.1477
#include "game/local_boss_ports_raids_old.inc" // 4.1446
#include "game/local_boss_ports_classic.inc" // 4.1438
#include "game/local_boss_ports_cot.inc" // 4.1475
#include "game/local_boss_ports_hor.inc" // 4.1478
#include "game/local_boss_ports_mechanisms.inc" // 4.1479
#include "game/local_boss_ports_r4.inc" // 4.1484
#include "game/local_boss_ports_r5.inc" // 4.1494
#include "game/local_boss_ports_r6.inc" // 4.1506
#include "game/local_boss_ports_r7.inc" // 4.1514
#include "game/local_boss_ports_r8.inc" // 4.1521
#include "game/local_boss_ports_bt_swp.inc" // 4.1525
#include "game/local_boss_ports_kz_hy.inc" // 4.1526
#include "game/local_boss_ports_ssc_tk.inc" // 4.1524
#include "game/local_boss_ports_bt2.inc" // 4.1528
#include "game/local_boss_ports_bt3.inc" // 4.1535
#include "game/local_boss_ports_illidan.inc" // 4.1541
#include "game/local_boss_ports_swp.inc" // 4.1529
#include "game/local_boss_ports_kz2.inc" // 4.1530
#include "game/local_boss_ports_kael.inc" // 4.1532
#include "game/local_boss_ports_ssc.inc" // 4.1531
#include "game/local_boss_ports_swp2.inc" // 4.1536
#include "game/local_boss_ports_swp3.inc" // 4.1542
#include "game/local_boss_ports_za_aq.inc" // 4.1545
#include "game/local_boss_ports_swp4.inc" // 4.1546
#include "game/local_boss_ports_uld.inc" // 4.1544
#include "game/local_boss_ports_uld2.inc" // 4.1550
#include "game/local_boss_ports_uld3.inc" // 4.1559
#include "game/local_boss_ports_uld4.inc" // 4.1564
#include "game/local_boss_ports_uld5.inc" // 4.1567
#include "game/local_boss_ports_os_ony.inc" // 4.1574
#include "game/local_boss_ports_icc.inc" // 4.1579
#include "game/local_boss_ports_icc2.inc" // 4.1584
#include "game/local_boss_ports_icc3.inc" // 4.1589
#include "game/local_boss_ports_icc4.inc" // 4.1898 Valithria Dreamwalker
#include "game/local_boss_ports_igb.inc" // P16 the Icecrown Gunship Battle
#include "game/local_boss_ports_toc.inc" // 4.1593
#include "game/local_boss_ports_p16b.inc" // 4.1599
#include "game/local_boss_ports_naxx2.inc" // 4.1604
#include "game/local_boss_ports_frozen_halls.inc" // 4.1604
#include "game/local_boss_ports_northrend5.inc" // 4.1609
#include "game/local_boss_ports_northrend5b.inc" // 4.1613
#include "game/local_boss_ports_toch.inc" // 4.1623
#include "game/local_boss_ports_p16g.inc" // 4.1628
#include "game/local_boss_ports_p16h.inc" // 4.1633
#include "game/local_boss_ports_p16j.inc" // 4.1643
#include "game/local_boss_ports_p16k.inc" // 4.1662
#include "game/local_boss_ports_bwl.inc" // 4.1692
#include "game/local_boss_ports_p16l.inc" // 4.1692
#include "game/local_boss_ports_p16m.inc" // 4.1697
#include "game/local_instance_ports.inc" // 3.05
#include "game/local_instance_teleporters.inc" // 4.1633
// ---------------------------------------------------------------- dispatch
std::map<uint64_t,std::unique_ptr<LocalCreatureAI>> creatureAIs;
LocalCreatureAI* creatureAI(const LocalRealmNpc& n) {
    if(creatureAIs.empty())return nullptr;
    const auto it=creatureAIs.find(n.guid);
    // Creature::UpdateEntry keeps the AI: a port's creature under another template (smartScriptEntry the first).
    return it!=creatureAIs.end()&&(it->second->entry==n.entry||(n.smartScriptEntry&&it->second->entry==n.smartScriptEntry))?it->second.get():nullptr;
}
/// 3.18 CreatureAI::MoveInLineOfSight's attack on sight: a port whose
/// reference overrides it without the base call starts no attack there.
bool creatureAISightAggro(const LocalRealmNpc& n) const {
    const auto it=creatureAIs.find(n.guid);
    return it==creatureAIs.end()||it->second->entry!=n.entry||it->second->sightAggro;
}
LocalCreatureAI* bindAI(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    auto* ai=creatureAI(n);if(!ai)return nullptr;
    ai->self=&n;ai->playerList=&players;return ai;
}
/// Creature::AIM_Initialize for a creature of a ported script (alive, on
/// the authority): the AI, then its InitializeAI (Reset by default).
LocalCreatureAI* ensureCreatureAI(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(n.dead||n.npcUnsummoned||n.scriptActorId)return nullptr;
    if(auto* ai=bindAI(n,players))return ai;
    if(!localCreaturePort(n.entry))return nullptr;
    auto made=makeCreatureAI(n);
    if(!made)return nullptr;
    auto* ai=made.get();
    creatureAIs[n.guid]=std::move(made);
    ai->self=&n;ai->playerList=&players;
    LOG_INFO("[LOCAL_CREATURE_AI] init npc=",n.guid," entry=",n.entry);
    ai->initializeAI();
    return ai;
}
/// 4.1899 a port's hold on a character: a creature control the port keeps itself where the spell runtime cannot apply the
/// spell (a refused aura: Hodir's Flash Freeze trapped 61969, Freeze 62469's root, Kologarn's Stone Grip). It shows as a
/// harmful view with its control kind (refreshHealingViews: 1 stun - the client loses its control, the character cannot
/// cast, as for a creature's MOD_STUN - or 2 root), interrupts the character's cast at a stun, and ends at its time, the
/// character's death or map change, or the port's release.
struct LocalPlayerHold { uint64_t player=0,source=0; uint32_t spell=0,remainingMs=0,durationMs=0,mapId=0,instanceId=0; uint8_t control=1; };
std::vector<LocalPlayerHold> playerHolds;
/// 4.1900 a dead creature alive again where its corpse lies (Creature::setDeathState(DeathState::JustRespawned), its full health,
/// no loot, a fresh combat epoch and script state) under another template (UpdateEntry); its AI is bound anew at its next update
/// (the dead creature's AI was pruned), so the new entry's port runs. A later respawn takes the spawn's entry again.
bool npcReviveAs(LocalRealmNpc& n,uint32_t entry) {
    if(!n.dead||!content||!content->npc(entry))return false;
    n.combatEpoch=allocateNpcEpoch();n.dead=false;n.skinnable=false;n.lootable=false;n.lootOwner=0;n.rolledLoot.clear();npcClearBuffs(n);
    n.npcManaReady=false;n.npcRangeInit=false;n.npcSpellTimerInitialized=false;n.npcCombatMove=true;n.npcAutoAttack=true;
    n.npcDespawned=false;n.npcDiePending=false;n.npcDespawnPending=false;n.npcReactState=255;n.targetGuid=0;n.threat={};
    if(n.entry!=entry)npcUpdateTemplate(n,entry,false);
    n.health=n.maxHealth;
    return true;
}
void holdPlayer(const LocalRealmNpc& source,LocalRealmPlayer& p,uint32_t spell,uint32_t ms,const std::vector<LocalRealmPlayer*>& players,uint8_t control=1) {
    if(p.dead||!p.health||!ms)return;
    std::erase_if(playerHolds,[&](const LocalPlayerHold& h){return h.player==p.guid&&h.spell==spell;});
    playerHolds.push_back({p.guid,source.guid,spell,ms,ms,p.mapId,p.instanceId,control});
    if(localControlKindMask(control)&(1|4|8)){clearCast(p,LocalCastStatus::Interrupted);localStopRangedAuto(p);}
    LOG_INFO("[LOCAL_CREATURE_AI] hold player=",p.guid," spell=",spell," control=",unsigned(control)," ms=",ms);
    refreshHealingViews(players);
}
bool playerHeld(uint64_t player,uint32_t spell=0) const {
    return std::any_of(playerHolds.begin(),playerHolds.end(),[&](const LocalPlayerHold& h){return h.player==player&&h.remainingMs&&(!spell||h.spell==spell);});
}
void releasePlayer(uint64_t player,uint32_t spell,const std::vector<LocalRealmPlayer*>& players) {
    const auto before=playerHolds.size();
    std::erase_if(playerHolds,[&](const LocalPlayerHold& h){return h.player==player&&(!spell||h.spell==spell);});
    if(playerHolds.size()!=before)refreshHealingViews(players);
}
bool playerHoldsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    if(playerHolds.empty())return false;
    bool ended=false;
    for(auto& h:playerHolds) {
        const auto* p=player(h.player,players);
        if(!p||p->dead||!p->health||p->mapId!=h.mapId||p->instanceId!=h.instanceId||h.remainingMs<=elapsedMs){h.remainingMs=0;ended=true;}
        else h.remainingMs-=elapsedMs;
    }
    if(!ended)return false;
    std::erase_if(playerHolds,[](const LocalPlayerHold& h){return !h.remainingMs;});
    refreshHealingViews(players);
    return true;
}
/// The AIs of creatures that died, despawned or left the world go.
/// 4.1900 the characters' casts seen once per update (LocalRealmPlayer::castRevision / lastCastSpellId), handed to the
/// creature AIs of the character's map instance (playerSpellCast). Casts within one update collapse into the last.
std::unordered_map<uint64_t,uint32_t> seenCastRevision;
void playerCastsTick(const std::vector<LocalRealmPlayer*>& players) {
    for(auto* p:players) {
        if(!p)continue;
        auto [it,created]=seenCastRevision.try_emplace(p->guid,p->castRevision);
        if(created||it->second==p->castRevision)continue;
        it->second=p->castRevision;
        if(!p->instanceId||!p->lastCastSpellId||creatureAIs.empty())continue;
        std::vector<LocalCreatureAI*> ais;
        for(auto& [guid,ai]:creatureAIs)if(const auto* n=npc(guid);n&&!n->dead&&n->mapId==p->mapId&&n->instanceId==p->instanceId)ais.push_back(ai.get());
        for(auto* ai:ais)ai->playerSpellCast(p->guid,p->lastCastSpellId);
    }
}
/// 4.1900 a character's cast offered to the creature AIs of its map instance before the spellbook check (playerOverrideCast);
/// a carried cast moves the character's cast revision (playerSpellCast). True when a script took it; `cast` says whether it went.
bool portPlayerOverrideCast(LocalRealmPlayer& p,uint32_t spell,uint64_t target,std::string& result,bool& cast) {
    if(!p.instanceId||p.dead||creatureAIs.empty())return false;
    std::vector<LocalCreatureAI*> ais;
    for(auto& [guid,ai]:creatureAIs)if(const auto* n=npc(guid);n&&!n->dead&&n->mapId==p.mapId&&n->instanceId==p.instanceId)ais.push_back(ai.get());
    for(auto* ai:ais) {
        cast=false;
        if(!ai->playerOverrideCast(p.guid,spell,target,result,cast))continue;
        if(cast){if(!++p.castRevision)++p.castRevision;p.lastCastSpellId=spell;p.lastCastTarget=target;}
        return true;
    }
    return false;
}
void pruneCreatureAIs() {
    for(auto it=creatureAIs.begin();it!=creatureAIs.end();) {
        const auto* n=npc(it->first);
        // Creature::UpdateEntry keeps the AI (creatureAI's smartScriptEntry rule): the Scholomance Occultist's Dark Shade.
        if(!n||n->dead||n->npcUnsummoned||(n->entry!=it->second->entry&&n->smartScriptEntry!=it->second->entry)){removePortAura(it->first,0,0);it=creatureAIs.erase(it);} // 4.1899 its carried auras go with it
        else ++it;
    }
}
bool creatureAIUpdate(LocalRealmNpc& n,uint32_t elapsedMs,bool victim,const std::vector<LocalRealmPlayer*>& players,bool& melee) {
    auto* ai=bindAI(n,players);if(!ai)return false;
    ai->victimValid=victim;ai->meleeDone=false;ai->meleeWhileCasting=false;
    // P16 Creature::Update: while the AI is engaged, CheckInRoom every 2.5 s (m_boundaryCheckTime) - the evade boundary.
    if(ai->boundaryBoss>=0&&n.instanceId&&ai->engaged()&&!n.dead) {
        if(ai->boundaryCheckMs>elapsedMs)ai->boundaryCheckMs-=elapsedMs;
        else{ai->boundaryCheckMs=2500;ai->checkInRoom();}
    }
    ai->preUpdate(elapsedMs);
    ai->updateAI(elapsedMs);
    melee=ai->meleeDone;
    syncScriptCriteria(n,*ai); // 4.1877
    return true;
}
/// 4.1877 AchievementCriteriaScript::OnCheck of the SCRIPT rows that read this creature AI's GetData
/// (kLocalAchievementScriptChecks): the answer kept in the instance's criteria flags, so a check after the creature's
/// death (its AI pruned) still reads its last state.
void syncScriptCriteria(const LocalRealmNpc& n,LocalCreatureAI& ai) {
    if(!n.instanceId)return;
    const auto rows=localAchievementScriptChecks(n.entry);
    for(const auto* c=rows.first;c!=rows.second;++c)setInstanceCriteria(n.instanceId,c->criteria,localAchievementScriptCheckMet(*c,ai.getData(c->data)));
}
/// 3.26 the running update's DoMeleeAttackIfReady(ignoreCasting = true).
bool creatureAIMeleeWhileCasting(const LocalRealmNpc& n) const {
    if(creatureAIs.empty())return false;
    const auto it=creatureAIs.find(n.guid);
    return it!=creatureAIs.end()&&it->second->entry==n.entry&&it->second->meleeDone&&it->second->meleeWhileCasting;
}
void creatureAIEngaged(LocalRealmNpc& n,uint64_t who,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* ai=bindAI(n,players))ai->justEngagedWith(who);
}
/// Unit::Kill: the victim's JustDied, its summoner's SummonedCreatureDies,
/// the killer's KilledUnit.
void creatureAIDied(LocalRealmNpc& n,uint64_t killer,const std::vector<LocalRealmPlayer*>& players) {
    instancePortUnitDeath(n); // 3.05 InstanceScript::OnUnitDeath (Unit::setDeathState, before JustDied)
    moltenCoreUnitDeath(n,players); // 4.1470 instance_molten_core.cpp SummonMajordomoExecutus (local_boss_ports_raids_old.inc)
    if(auto* ai=bindAI(n,players)) {
        ai->justDied(killer);syncScriptCriteria(n,*ai); // 4.1877 the state at the death
        // the victim's own answers, kept for its kill credit (OnCheck's `target`): another creature of the entry
        // may sync the shared flags before the credit commits.
        auto& held=killedCreatureScriptFlags[n.entry];held.clear();
        const auto rows=localAchievementScriptChecks(n.entry);
        for(const auto* c=rows.first;c!=rows.second;++c)held.emplace_back(c->criteria,localAchievementScriptCheckMet(*c,ai->getData(c->data)));
    }
    if(n.npcSummoner)if(auto* summoner=npc(n.npcSummoner);summoner&&!summoner->dead)if(auto* ai=bindAI(*summoner,players))ai->summonedCreatureDies(n,killer);
    if(auto* k=npc(killer);k&&k!=&n&&!k->dead)if(auto* ai=bindAI(*k,players))ai->killedUnit(n.guid);
}
/// 4.1637 the port's loot mode bits at the kill (Creature::GetLootMode).
uint32_t creatureAILootMode(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return 1;
    auto* ai=bindAI(n,players);
    return ai?ai->lootMode():1u;
}
/// 3.30 the port's loot mode at the kill (lootAllowed).
bool creatureAILootAllowed(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return true;
    auto* ai=bindAI(n,players);
    return !ai||ai->lootAllowed();
}
void creatureAIKilledUnit(LocalRealmNpc& n,uint64_t victim,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* ai=bindAI(n,players))ai->killedUnit(victim);
}
/// CreatureAI::EnterEvadeMode after the creature is home (the local evade
/// returns it at once), then JustReachedHome.
void creatureAIEvade(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* ai=bindAI(n,players)){ai->enterEvadeMode();if(auto* again=bindAI(n,players))again->justReachedHome();}
}
void creatureAIDamageTaken(LocalRealmNpc& n,uint64_t attacker,uint32_t& damage,const std::vector<LocalRealmPlayer*>& players) {
    if(n.dead)return;
    if(auto* ai=bindAI(n,players))ai->damageTaken(attacker,damage);
}
/// 4.1898 Unit::HealBySpell on a creature: its AI's HealReceived may change the amount before it lands.
void creatureAIHealReceived(LocalRealmNpc& n,uint64_t healer,uint32_t& heal,const std::vector<LocalRealmPlayer*>& players) {
    if(n.dead||creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->healReceived(healer,heal);
}
void creatureAIMovementInform(LocalRealmNpc& n,uint32_t type,uint32_t id,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* ai=bindAI(n,players))ai->movementInform(type,id);
}
void creatureAIPathEndReached(LocalRealmNpc& n,uint32_t pathId,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->pathEndReached(pathId);
}
/// TempSummon::InitSummon: the summoner's JustSummoned, the summon's IsSummonedBy.
void creatureAISummoned(LocalRealmNpc& summoner,LocalRealmNpc& summon,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* ai=bindAI(summoner,players))ai->justSummoned(summon);
    if(auto* ai=ensureCreatureAI(summon,players))ai->isSummonedBy(summoner.guid);
}
/// 4.1206 TempSummon::InitSummon of a character's summon: the summon's IsSummonedBy (a character has no JustSummoned).
void creatureAIPlayerSummoned(LocalRealmNpc& summon,uint64_t player,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* ai=ensureCreatureAI(summon,players))ai->isSummonedBy(player);
}
void creatureAIUnsummoned(LocalRealmNpc& summon,const std::vector<LocalRealmPlayer*>& players) {
    if(!summon.npcSummoner)return;
    if(auto* summoner=npc(summon.npcSummoner);summoner&&!summoner->dead)if(auto* ai=bindAI(*summoner,players))ai->summonedCreatureDespawn(summon);
}
/// Creature::m_SightDistance (SET_SIGHT_DIST; CONFIG_SIGHT_MONSTER 50 yd):
/// every living character of the creature's map instance within it.
void creatureAILineOfSight(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty()||n.dead)return;
    auto* ai=bindAI(n,players);if(!ai)return;
    const float sight=n.npcSightDistance?float(n.npcSightDistance):50.f;
    for(auto* p:players) {
        if(!p||p->dead||p->ghost||p->mapId!=n.mapId||p->instanceId!=n.instanceId)continue;
        if(distance2(p->x,p->y,p->z,n.x,n.y,n.z)>sight*sight)continue;
        ai->moveInLineOfSight(p->guid);
        if(!bindAI(n,players)||n.dead)return;
    }
}
void creatureAISpellHitTarget(LocalRealmNpc& n,uint64_t target,uint32_t spell,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* ai=bindAI(n,players))ai->spellHitTarget(target,spell);
}
void creatureAIGossipSelect(LocalRealmNpc& n,uint64_t player,uint32_t menu,uint32_t option,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->gossipSelect(player,menu,option);
}
bool creatureAIGossipHello(LocalRealmNpc& n,uint64_t player,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return false;
    auto* ai=bindAI(n,players);return ai&&ai->gossipHello(player); // 4.1267
}
void creatureAIReceiveEmote(LocalRealmNpc& n,uint64_t player,uint32_t emote,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->receiveEmote(player,emote); // 4.1249
}
void creatureAIPassengerBoarded(LocalRealmNpc& n,uint64_t who,bool apply,const std::vector<LocalRealmPlayer*>& players) { // 4.1333
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->passengerBoarded(who,apply);
}
void creatureAIQuestAccept(LocalRealmNpc& n,uint64_t player,uint32_t quest,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->questAccept(player,quest);
}
void creatureAIQuestReward(LocalRealmNpc& n,uint64_t player,uint32_t quest,const std::vector<LocalRealmPlayer*>& players) { // P15
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->questReward(player,quest);
}
bool creatureAIQuestTurnInAllowed(LocalRealmNpc& n,uint64_t player,uint32_t quest,const std::vector<LocalRealmPlayer*>& players) { // P15
    if(creatureAIs.empty())return true;
    auto* ai=bindAI(n,players);return !ai||ai->questTurnInAllowed(player,quest);
}
void creatureAISpellHit(LocalRealmNpc& n,uint64_t caster,uint32_t spell,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->spellHit(caster,spell);
}
void creatureAISpellHitDamage(LocalRealmNpc& n,uint64_t target,uint32_t spell,uint32_t& damage,const std::vector<LocalRealmPlayer*>& players) {
    if(creatureAIs.empty())return;
    if(auto* ai=bindAI(n,players))ai->spellHitDamage(target,spell,damage);
}
// ---------------------------------------------------------------- 3.03 assistance
/// Creature::CanAssistTo(caller, enemy) with the faction check: aggressive,
/// alive, not a civilian, attackable and selectable, not immune to creatures,
/// not engaged, not owned, not IGNORE_ALL_ASSISTANCE_CALLS, the caller's
/// faction and a faction template that responds to calls for help, hostile
/// to the enemy and able to see it. Actors other systems drive (script
/// actors, escorts, vehicles, crews, a fleeing creature) are left out here.
bool npcCanAssist(const LocalRealmNpc& m,const LocalRealmNpc& caller,const LocalRealmPlayer& enemy) const {
    if(m.guid==caller.guid||m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.mapId!=caller.mapId||m.instanceId!=caller.instanceId)return false;
    if(m.scriptActorId||m.escortOwner||m.vehicleId||m.transportEntry||m.fleeMode||m.npcHidden)return false;
    if(npcReactState(m)!=2)return false;
    const uint32_t flagsExtra=localNpcMeleeFlags(m.entry);
    if(flagsExtra&(0x2u|0x04000000u))return false; // CREATURE_FLAG_EXTRA_CIVILIAN, IGNORE_ALL_ASSISTANCE_CALLS
    if(npcUnitFlags(m)&(0x2u|0x02000000u|kLocalUnitFlagImmuneToNpc))return false;
    if(m.targetGuid||std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;}))return false;
    if(m.npcSummonOwned)return false;
    const uint32_t faction=npcFaction(m);
    if(!faction||faction!=npcFaction(caller))return false;
    const auto* t=definition(factions,faction);
    if(!t||!(t->flags&0x1u))return false; // FACTION_TEMPLATE_FLAG_RESPOND_TO_CALL_FOR_HELP
    if(!canAttackFn||!canAttackFn(enemy,m))return false;
    return localPhaseVisible(enemy.phaseMask,m.requiredPhaseMask,m.excludedPhaseMask);
}
/// Creature::CallAssistance: once until reset, every creature that can
/// assist within CreatureFamilyAssistanceRadius (10 yd plus both combat
/// reaches) and in line of sight joins after CreatureFamilyAssistanceDelay.
void npcCallAssistance(LocalRealmNpc& n,const LocalRealmPlayer& enemy) {
    if(n.npcAssistCalled||n.dead)return;
    n.npcAssistCalled=true;
    const float ownReach=localCreatureCombatReach(content->npc(n.entry));
    for(auto& m:npcs) {
        if(m.assistDelayMs||!npcCanAssist(m,n,enemy))continue;
        const float range=kLocalAssistanceRadius+ownReach+localCreatureCombatReach(content->npc(m.entry));
        if(distance2(n.x,n.y,n.z,m.x,m.y,m.z)>=range*range)continue;
        if(!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2,m.x,m.y,m.z+2,false))continue;
        m.assistTargetGuid=enemy.guid;m.assistDelayMs=kLocalAssistanceDelayMs;
        LOG_DEBUG("[LOCAL_ASSIST] caller=",n.guid," assistant=",m.guid," enemy=",enemy.guid);
    }
}
/// Unit::Attack for a creature: CallAssistance unless
/// CREATURE_FLAG_EXTRA_DONT_CALL_ASSISTANCE, and the assistance timer.
void npcAttackStarted(LocalRealmNpc& n,const LocalRealmPlayer& enemy) {
    if(!(localNpcMeleeFlags(n.entry)&0x02000000u))npcCallAssistance(n,enemy);
    n.npcAssistTimerMs=kLocalAssistancePeriodMs;
}
/// Creature::Update's assistance timer: every CreatureFamilyAssistancePeriod
/// a creature in combat (not a summon in an instance) calls again.
void npcAssistanceTick(LocalRealmNpc& n,const LocalRealmPlayer& enemy,uint32_t elapsedMs) {
    if(!n.npcAssistTimerMs)return;
    if(n.npcAssistTimerMs>elapsedMs){n.npcAssistTimerMs-=elapsedMs;return;}
    if(!(n.npcSummonType&&n.instanceId)){n.npcAssistCalled=false;npcCallAssistance(n,enemy);}
    n.npcAssistTimerMs=kLocalAssistancePeriodMs;
}
// ---------------------------------------------------------------- 3.04 area triggers
/// AreaTriggerScript::OnTrigger for the ported scripts: a character entering
/// the trigger's volume (the client's AreaTrigger.dbc) in an instance; an
/// OnlyOnceAreaTriggerScript marks the trigger done for the instance first
/// (InstanceScript::MarkAreaTriggerDone), whatever its handler returns.
std::set<std::pair<uint64_t,uint32_t>> areaTriggerInside;   // player, trigger
/// 3.50 where each character's surroundings were last loaded (regions()):
/// map, instance and position of the region pass.
struct LocalRegionMark{uint32_t mapId=0,instanceId=0;float x=0,y=0,z=0;};
std::map<uint64_t,LocalRegionMark> regionLoadedAt;
/// InstanceMap::AddPlayerToMap loads the character's grid before anything can
/// react to it, so an area trigger never meets a region whose creatures are
/// not there yet. Here the regions load on a 0.5 s pass and the triggers run
/// every tick: a character the last pass has not loaded around (a new map or
/// instance, or 90 yd away from where it loaded) waits for the next pass.
bool regionLoadedAround(const LocalRealmPlayer& p) const {
    const auto it=regionLoadedAt.find(p.guid);
    if(it==regionLoadedAt.end()||it->second.mapId!=p.mapId||it->second.instanceId!=p.instanceId)return false;
    const float dx=p.x-it->second.x,dy=p.y-it->second.y,dz=p.z-it->second.z;
    return dx*dx+dy*dy+dz*dz<=90.f*90.f;
}
std::set<std::pair<uint32_t,uint32_t>> areaTriggersDone;    // instance, trigger
/// InstanceMap::Reset/InstanceSaveMgr reset: discard only state keyed by the
/// retired instance id. Persistent character/instance records are handled by
/// the reset caller; these are runtime caches and event queues.
void forgetInstanceRuntimeState(uint32_t instanceId) {
    if(!instanceId)return;
    std::erase_if(instanceData,[&](const auto& entry){return uint32_t(entry.first)==instanceId;});
    std::erase_if(areaTriggersDone,[&](const auto& entry){return entry.first==instanceId;});
    std::erase_if(pendingGoStates,[&](const auto& pending){return pending.instanceId==instanceId;});
    std::erase_if(instancePortPlayersInside,[&](const auto& entry){return entry.second==instanceId;});
    instanceResetWarnings.erase(instanceId);
    sunkenTempleStates.erase(instanceId);
    shadowLabyrinthRitualists.erase(instanceId);
    iccBloodPrinceTrash.erase(instanceId); // P16
    shatteredHallsRescueMs.erase(instanceId); // P15
    shatteredHallsTeams.erase(instanceId); // P15
}
/// 3.19 a plain AreaTriggerScript (not OnlyOnceAreaTriggerScript) runs at
/// every entry: The Beast's two triggers.
static bool areaTriggerPortWorld(uint32_t id){return id==4497||(id>=5703&&id<=5706)||(id>=3546&&id<=3552)||id==4356||id==4752||id==5108||(id>=1726&&id<=1740)||id==4017;} // 4.1269 at_commander_dawnforge; 4.1334 the Crown Chemical Co. triggers; 4.1789 at_nats_landing (4752, Dustwallow Marsh) and at_stormwright_shelf (5108, the Storm Peaks) are open-world triggers too (their ports 4.1629 / 4.1534 never ran outside an instance), at_scent_larkorwi (1726-1740); 4.1790 at_twilight_grove (4017, Duskwood)
static bool areaTriggerPortRepeats(uint32_t id){return id==4016||id==1946||id==5632||id==5660||id==2066||id==2067||id==1526||id==2026||id==4033||id==4036||id==4752||id==5718||id==5698||id==5649;} // 4.1962 at_malfurion_stormrage // 4.1751 at_scarshield_infiltrator // 4.1633 at_frozen_throne_teleport, at_icc_saurfang_portal, at_icc_shutdown_traps // 4.1629 at_nats_landing // 4.1545 at_cthun_stomach_exit, at_cthun_center // 4.1106 at_blackrock_stadium too // 4.1090 at_ring_of_law checks its own state // 4.1685 at_hor_battered_hilt_start / _throw
/// 3.19 a BasicEvent a port puts on another creature (Creature::m_Events):
/// it runs on that creature at its time, whatever becomes of the port's own
/// creature; a creature gone or dead by then runs nothing.
struct LocalCreatureTimedEvent{uint64_t guid=0;uint32_t remainingMs=0;std::function<void(Impl&,LocalRealmNpc&,const std::vector<LocalRealmPlayer*>&)> fn;};
std::vector<LocalCreatureTimedEvent> creatureTimedEvents;
void creatureTimedEvent(uint64_t guid,uint32_t delayMs,std::function<void(Impl&,LocalRealmNpc&,const std::vector<LocalRealmPlayer*>&)> fn) {
    creatureTimedEvents.push_back({guid,delayMs,std::move(fn)});
}
// the Midsummer Ice Stones (GameObject entry -> the zone's lieutenant, spell_midsummer_summon_ahune_lieutenant).
static constexpr uint32_t kLocalAhuneLieutenantTrigger=46595,kLocalAhuneLieutenantSpell=46592;
static constexpr std::pair<uint32_t,uint32_t> kLocalAhuneLieutenantStones[]{
    {188148,26215},{188149,26215},{188150,26215},{188049,26116},{188137,26116},{188138,26116},{188130,26178},{188134,26178},{188135,26178},
    {188139,26204},{188143,26204},{188144,26204},{188145,26214},{188146,26214},{188147,26214},{188151,26216},{188152,26216},{188153,26216},{188154,26216}};
// spell_inoculate_nestlewood_owlkin's AfterEffectRemove (AURA_REMOVE_BY_EXPIRE): UpdateEntry, Talk 0, MoveRandom(15),
// IMMUNE_TO_PC, DespawnOrUnsummon(15 s), the caster's RewardPlayerAndGroupAtEvent (74 yd party credit) of the new entry.
// GERATEN: P15 or the Boon of Life 17179 (spell_scholomance_boon_of_life_aura::OnRemove, not by cancel; no aura object, a timer): `changed` 0, the creature takes displayId,
// is healed to full (heal), talks group 0 (talk) and its instance's SetData(dataType, dataValue) follows (dataSet).
struct LocalPendingAuraExpiry{uint64_t target=0,caster=0;uint32_t remainingMs=0,entry=0,changed=0,displayId=0,dataType=0,dataValue=0;bool heal=false,talk=false,dataSet=false;};
std::vector<LocalPendingAuraExpiry> pendingAuraExpiries;
void pendingAuraExpiriesTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<pendingAuraExpiries.size();) {
        auto& e=pendingAuraExpiries[i];
        if(e.remainingMs>elapsedMs){e.remainingMs-=elapsedMs;++i;continue;}
        const auto due=e;pendingAuraExpiries.erase(pendingAuraExpiries.begin()+std::ptrdiff_t(i));
        auto* m=npc(due.target);
        if(!m||m->dead||m->entry!=due.entry||m->npcDespawned||m->npcUnsummoned)continue;
        if(!due.changed) { // P15 the Boon of Life's human form: Talk, SetDisplayId, SetHealth(max), InstanceScript::SetData
            if(due.talk)smartSpeak(m->guid,0,0,players);
            if(due.displayId)m->displayId=due.displayId;
            if(due.heal)m->health=m->maxHealth;
            if(due.dataSet)smartSetInstanceData(*m,due.dataType,due.dataValue);
            continue;
        }
        npcUpdateTemplate(*m,due.changed,false);
        if(auto* again=npc(due.target)) {
            smartSpeak(again->guid,0,0,players);
            again->npcMotion=3;again->npcRandomDistance=15;npcRandomInitialize(*again,15.f);again->npcRandomNextMoveMs=0;
            npcSetUnitFlags(*again,kLocalUnitFlagImmuneToPc,true);
            again->npcDespawnPending=true;again->npcDespawnDelayMs=15000;again->npcDespawnRespawnSeconds=0;
        }
        auto* caster=player(due.caster,players);if(!caster)continue;
        const auto group=partyOf(caster->guid);
        for(auto* member:players)if(member&&(member==caster||(group&&partyOf(member->guid)==group&&!member->dead&&member->mapId==caster->mapId&&
            member->instanceId==caster->instanceId&&distance2(member->x,member->y,member->z,caster->x,caster->y,caster->z)<=74*74)))npcKillCredit(*member,due.changed);
    }
}
struct LocalPendingZoneSummon{uint32_t mapId=0,instanceId=0,entry=0;float x=0,y=0,z=0,o=0;uint32_t remainingMs=0;
    uint64_t by=0;uint32_t spellId=0;uint8_t type=kLocalSummonTimedOrDead;uint32_t durationMs=60000;
    uint32_t guardianSpell=0;}; // 4.1394 a character's delayed summon too; P13 a missile's guardian summon (Spell::SummonGuardian at the point)
std::vector<LocalPendingZoneSummon> pendingZoneSummons;
void pendingZoneSummonsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<pendingZoneSummons.size();) {
        auto& e=pendingZoneSummons[i];
        if(e.remainingMs>elapsedMs){e.remainingMs-=elapsedMs;++i;continue;}
        const auto due=e;pendingZoneSummons.erase(pendingZoneSummons.begin()+std::ptrdiff_t(i));
        if(!due.by){npcSummonAt(due.mapId,due.instanceId,0,due.entry,due.x,due.y,due.z,due.o,kLocalSummonTimedOrDead,60000,kLocalAhuneLieutenantSpell,players);continue;}
        // a character's: Spell::EffectSummonType with the character as summoner (gone or elsewhere: nothing).
        const auto* by=player(due.by,players);
        if(!by||by->mapId!=due.mapId||by->instanceId!=due.instanceId)continue;
        if(due.guardianSpell){
            auto* owner=player(due.by,players);const auto* spell=content->spell(due.guardianSpell);
            const std::array<float,3> dest{due.x,due.y,due.z};
            if(owner&&!owner->dead&&spell&&spell->unsupportedReason.empty()&&spell->summonGuardianAtDest)summonGuardian(*owner,*spell,nullptr,players,&dest);
            continue;
        }
        auto* summon=npcSummonAt(due.mapId,due.instanceId,due.by,due.entry,due.x,due.y,due.z,due.o,due.type,due.durationMs,due.spellId,players,due.by);
        if(!summon)continue;
        const uint64_t summonGuid=summon->guid;
        smartFireEvents(*summon,kLocalSmartEventJustSummoned,due.by,players);
        if(auto* placed=npc(summonGuid))creatureAIPlayerSummoned(*placed,due.by,players);
    }
}
/// 4.1405 go_tadpole_cage (Oh Noes, the Tadpoles! 11560): go_tadpole_cageAI keeps one state per cage - requireSummon 2
/// (UpdateAI of a spawned cage, its grid active: here a character within 100 yd) summons 1-3 Winterfin Tadpoles (25201,
/// CORPSE_TIMED_DESPAWN 30 s) 0.6 yd around it; GossipHello with nothing pending sets 1, and with the quest incomplete
/// each tadpole within 5 yd credits the user (KilledMonsterCredit), follows them (1 yd, a random angle) and goes in
/// 45-60 s; the cage's return to GO_READY (its autoCloseTime, 90 s) sets 2 again. The use goes on as a goober's.
struct TadpoleCage { uint8_t requireSummon=2; uint32_t readyMs=0; };
std::unordered_map<uint32_t,TadpoleCage> tadpoleCages;
std::vector<const LocalGameObject*> tadpoleCageObjects;bool tadpoleCagesIndexed=false;
static constexpr uint32_t kLocalTadpoleCageEntry=187373,kLocalTadpoleEntry=25201,kLocalTadpoleQuest=11560;
void tadpoleCagesTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    if(!tadpoleCagesIndexed){tadpoleCagesIndexed=true;for(const auto& o:content->gameObjects)if(o.entry==kLocalTadpoleCageEntry&&o.catalogObject)tadpoleCageObjects.push_back(&o);}
    for(const auto* o:tadpoleCageObjects) {
        auto& cage=tadpoleCages[o->id];
        if(cage.requireSummon==1){if(cage.readyMs>elapsedMs)cage.readyMs-=elapsedMs;else{cage.readyMs=0;cage.requireSummon=2;}continue;}
        if(cage.requireSummon!=2)continue;
        if(std::none_of(players.begin(),players.end(),[&](const auto* p){return p&&p->mapId==o->mapId&&!p->instanceId&&distance2(p->x,p->y,p->z,o->x,o->y,o->z)<=100.f*100.f;}))continue;
        cage.requireSummon=0;
        const uint32_t count=smartRoll(1,3);
        for(uint32_t i=0;i<count;++i) {
            const float a=2.f*3.14159265f*float(i)/3.f;
            npcSummonAt(o->mapId,0,0,kLocalTadpoleEntry,o->x+std::cos(a)*0.6f,o->y+std::sin(a)*0.6f,o->z,o->orientation,kLocalSummonCorpseTimed,30000,0,players);
        }
    }
}
/// P15 spell_q11919_q11940_drake_hunt_aura (zone_borean_tundra.cpp:40-78): Red Dragonblood 46620 (DUMMY, SpellDuration 1:
/// 10 s), the harpooning character's cross cast at a Nexus Drake Hatchling (26127's SmartAI row 3). AfterEffectRemove by
/// expiry, the caster still there: the hatchling's auras go (RemoveAllAurasExceptType(DUMMY): its buffs, the characters'
/// controls, slows and damage over time), evade disabled, CombatStop, threat cleared, MoveFollow(caster, 4 yd, pi), Subdued
/// 46675 at itself (a DUMMY marker no row reads), FACTION_FRIENDLY (35), SetImmuneToAll, DespawnOrUnsummon(180 s); the
/// caster's Drake Hatchling Subdued 46691 (a DUMMY marker no condition or row reads) is not kept. A second cast refreshes
/// the timer (the aura's reapplication). Raelorasz's SET_DATA then gives the stored harpooner the 26175 credit.
struct DrakeHunt { uint64_t caster=0; uint32_t remainingMs=0; };
std::unordered_map<uint64_t,DrakeHunt> drakeHunts;
void drakeHuntCast(LocalRealmNpc& m,const LocalRealmPlayer& caster) {
    if(drakeHunts.size()>=256&&!drakeHunts.count(m.guid))return;
    drakeHunts[m.guid]={caster.guid,10000};
    LOG_INFO("[LOCAL_SMART] drake hunt npc=",m.guid," caster=",caster.guid);
}
void drakeHuntTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto it=drakeHunts.begin();it!=drakeHunts.end();) {
        auto* m=npc(it->first);
        if(!m||m->dead||m->npcDespawned||m->npcUnsummoned){it=drakeHunts.erase(it);continue;} // the aura goes with its holder
        if(it->second.remainingMs>elapsedMs){it->second.remainingMs-=elapsedMs;++it;continue;}
        const uint64_t casterGuid=it->second.caster;it=drakeHunts.erase(it);
        auto* c=player(casterGuid,players);
        if(!c||c->mapId!=m->mapId||c->instanceId!=m->instanceId)continue; // GetCaster() gone: nothing
        npcClearBuffs(*m);m->controls.clear();m->snares.clear();m->damageAuras.clear();m->stormstrikeAuras.clear();
        m->npcEvadeDisabled=true;
        npcCancelChannelOrCast(*m);m->npcNextSwingSpellId=0;m->npcNextSwingTargetGuid=0;
        m->targetGuid=0;m->threat={};m->talkEngaged=false;m->smartCombatStopped=true;
        smartSetFollow(*m,c->guid,4.f,3.14159265f,0,0,0,false);
        m->npcFactionOverride=35;
        npcSetUnitFlags(*m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        m->npcDespawnPending=true;m->npcDespawnDelayMs=180000;m->npcDespawnRespawnSeconds=0;
        LOG_INFO("[LOCAL_SMART] drake hunt subdued npc=",m->guid," caster=",c->guid);
    }
}
/// P15 npc_khunok_the_behemoth::MoveInLineOfSight (zone_borean_tundra.cpp:211-237; patch_quest_catalog.py
/// COMPANION_PROXIMITY_CREDITS): a living Orphaned Mammoth Calf 25861 within 10 yd of Khu'nok the Behemoth 25862 whose owner is
/// a character makes the owner cast Mammoth Calf Escort Credit 46231 at itself - QUEST_COMPLETE of Khu'nok Will Know 11878
/// (Spell::EffectQuestComplete: AreaExploredOrEventHappens) and Dismiss Orphaned Mammoth 46237 (a DUMMY no script reads) -
/// and the calf despawns (DespawnOrUnsummon). Line of sight is not checked (MoveInLineOfSight's own visibility range is wider).
struct CompanionProximityCredit { uint32_t listener,companion; float yards; uint32_t quest; };
static constexpr std::array<CompanionProximityCredit,1> kLocalCompanionProximityCredits{{{25862u,25861u,10.f,11878u}}};
void companionProximityTick(const std::vector<LocalRealmPlayer*>& players) {
    for(const auto& rule:kLocalCompanionProximityCredits)
        for(auto& m:npcs) {
            if(m.entry!=rule.companion||!m.npcCompanion||m.dead||m.npcUnsummoned||m.npcDespawned||!m.npcSummoner)continue;
            auto* owner=player(m.npcSummoner,players);
            if(!owner||owner->dead||owner->mapId!=m.mapId||owner->instanceId!=m.instanceId)continue;
            const bool near=std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& l){
                return l.entry==rule.listener&&!l.dead&&!l.npcUnsummoned&&!l.npcDespawned&&l.mapId==m.mapId&&l.instanceId==m.instanceId&&
                       distance2(l.x,l.y,l.z,m.x,m.y,m.z)<=rule.yards*rule.yards;});
            if(!near)continue;
            questEventCredit(*owner,*content,rule.quest);
            npcUnsummon(m,players);
            LOG_INFO("[LOCAL_QUEST] companion credit player=",owner->guid," quest=",rule.quest," companion=",m.guid);
        }
}
/// GossipHello: false when a summon is pending (the use goes on alike); the credits go to the staged user.
void tadpoleCageUsed(const LocalGameObject& o,LocalRealmPlayer& user,LocalScriptActionBatch& actions) {
    auto& cage=tadpoleCages[o.id];
    if(cage.requireSummon)return;
    cage.requireSummon=1;cage.readyMs=90000;
    if(!std::any_of(user.quests.begin(),user.quests.end(),[](const auto& q){return q.id==kLocalTadpoleQuest&&q.status==LocalQuestStatus::Active;}))return;
    for(auto& m:npcs)if(m.entry==kLocalTadpoleEntry&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned&&m.mapId==o.mapId&&m.instanceId==user.instanceId&&
                       distance2(m.x,m.y,m.z,o.x,o.y,o.z)<=5.f*5.f) {
        objectiveCredit(user,*content,LocalQuestObjective::Type::Kill,kLocalTadpoleEntry,&actions);
        m.npcDespawnPending=true;m.npcDespawnDelayMs=45000+smartRoll(0,15000);
        smartSetFollow(m,user.guid,1.f,float(smartRoll(0,6283))/1000.f,0,0,0,false);
    }
}
/// 4.1408 go_wind_stone (zone_silithus.cpp): the Lesser Wind Stone (gossip 6540), Wind Stone (6542) and Greater Wind Stone
/// (6543). GossipHello without the Twilight set's aura (24746; and the Medallion's 24748, the Ring's 24782 for the greater
/// stones) casts Punishment (24803) at the character. GossipSelect: nothing while the stone's last summon lives; option 0-4
/// is the random, fire, water, earth or air summon - its trigger spell's CheckCast (the reagents: the Twilight Cultist
/// Mantle, Cowl and Robe, the Medallion and Ring for the higher stones, the option's crest or signet, counted worn or
/// carried), then the character's cast takes them (Player::DestroyItemCount: the bags first, then what is worn) and the
/// stone summons the creature (TIMED_DESPAWN_OUT_OF_COMBAT 6 s, corpse 5 min) facing away from the character, its loot
/// the character's, its line (SAY 0) at them, its attack 5.2 s later; the stone goes 5 s later for 5 min / 15 min / 3 h.
struct WindStoneOption { uint8_t option; uint32_t npcs[4]; uint32_t reagents[6]; };
struct WindStoneKind { uint32_t menu; uint32_t respawnMs; WindStoneOption options[5]; };
static constexpr uint32_t kLocalTwilightSetAura=24746,kLocalTwilightMedallionAura=24748,kLocalTwilightRingAura=24782,kLocalWindStonePunishment=24803;
static constexpr WindStoneKind kLocalWindStones[3]={
    {6540,300000,{{0,{15211,15209,15307,15212},{20406,20408,20407,0,0,0}},{1,{15209,0,0,0},{20406,20408,20407,20416,0,0}},
                  {2,{15211,0,0,0},{20406,20408,20407,20420,0,0}},{3,{15307,0,0,0},{20406,20408,20407,20419,0,0}},
                  {4,{15212,0,0,0},{20406,20408,20407,20418,0,0}}}},
    {6542,900000,{{0,{15207,15206,15208,15220},{20406,20408,20407,20422,0,0}},{1,{15206,0,0,0},{20406,20408,20407,20422,20432,0}},
                  {2,{15207,0,0,0},{20406,20408,20407,20422,20436,0}},{3,{15208,0,0,0},{20406,20408,20407,20422,20435,0}},
                  {4,{15220,0,0,0},{20406,20408,20407,20422,20433,0}}}},
    {6543,10800000,{{0,{15305,15203,15205,15204},{20406,20408,20407,20422,20451,0}},{1,{15203,0,0,0},{20406,20408,20407,20422,20451,20447}},
                    {2,{15305,0,0,0},{20406,20408,20407,20422,20451,20450}},{3,{15205,0,0,0},{20406,20408,20407,20422,20451,20449}},
                    {4,{15204,0,0,0},{20406,20408,20407,20422,20451,20448}}}}};
std::unordered_map<uint32_t,uint64_t> windStoneSummons; // object id -> its last summon
static const WindStoneKind* windStoneKind(const LocalGameObject& o) {
    if(o.kind!=LocalGameObjectKind::QuestGiver)return nullptr;
    for(const auto& k:kLocalWindStones)if(k.menu==o.gossipMenuId)return &k;
    return nullptr;
}
void windStoneHello(const LocalGameObject& o,LocalRealmPlayer& p) {
    const auto* kind=windStoneKind(o);if(!kind)return;
    const bool set=localPlayerHasAura(p,kLocalTwilightSetAura),medallion=localPlayerHasAura(p,kLocalTwilightMedallionAura),ring=localPlayerHasAura(p,kLocalTwilightRingAura);
    const bool ok=kind->menu==6540?set:kind->menu==6542?set&&medallion:set&&medallion&&ring;
    if(!ok&&pendingTriggeredCasts.size()<64)if(const auto* s=content->spell(kLocalWindStonePunishment);s&&s->unsupportedReason.empty())
        pendingTriggeredCasts.push_back({p.guid,p.guid,s->id});
}
/// True when the option was the stone's (the page is closed either way).
bool windStoneSelect(const LocalGameObject& o,LocalRealmPlayer& p,uint32_t option,const std::vector<LocalRealmPlayer*>& players) {
    const auto* kind=windStoneKind(o);if(!kind)return false;
    gossipClose(p);
    if(const auto it=windStoneSummons.find(o.id);it!=windStoneSummons.end()) {
        if(const auto* last=npc(it->second);last&&!last->dead&&!last->npcUnsummoned&&!last->npcDespawned)return true;
        windStoneSummons.erase(it);
    }
    if(option>4)return true;
    const auto& choice=kind->options[option];
    for(const auto item:choice.reagents)if(item&&!localPlayerItemCount(p,item,false))return true; // SPELL_FAILED_REAGENTS
    for(const auto item:choice.reagents)if(item) {
        removeItem(p,item,1);
        for(size_t slot=0;slot<p.equipment.size();++slot)if(p.equipment[slot]==item&&uint32_t(std::count(p.equipment.begin(),p.equipment.end(),item))>totalItem(p,item))p.equipment[slot]=0;
    }
    stats(p,*content,false);
    uint32_t count=0;for(const auto e:choice.npcs)if(e)++count;
    const uint32_t entry=choice.npcs[count>1?smartRoll(0,count-1):0];
    auto* summon=npcSummonAt(o.mapId,p.instanceId,0,entry,o.x,o.y,o.z,p.orientation-3.14159265f,kLocalSummonTimedOutOfCombat,6000,0,players);
    if(summon) {
        summon->lootOwner=p.guid;windStoneSummons[o.id]=summon->guid;
        const uint64_t player=p.guid;
        smartSpeak(summon->guid,0,player,players);
        creatureTimedEvent(summon->guid,5200,[player](Impl& g,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& ps) {
            if(auto* target=g.player(player,ps);target&&!target->dead&&g.npcCanAttack(*target,m)){g.addThreat(m,target->guid,1);if(!m.targetGuid)m.targetGuid=target->guid;}
        });
    }
    pendingWorldDespawns.push_back({o.id,5000,kind->respawnMs});
    return true;
}
/// 4.1744 go_apexis_relic (Outland/zone_blades_edge_mountains.cpp): the Apexis Relic (185890, menu 8703) and Monument
/// (185944, menu 8704). OnGossipSelect closes the page; with 1 / 35 Apexis Shards (32569) the character's Take Reagents
/// (41145 / 41146: the reagents are its only kept effect) and its SummonCreature of the Simon Game Bunny (22923,
/// TEMPSUMMON_MANUAL_DESPAWN) at the object, whose SetGUID(character, large) starts the game (PortSimonBunny). A running
/// game near the object stands for the relic's GO_FLAG_NOT_SELECTABLE: the option does nothing then.
static constexpr uint32_t kLocalApexisRelic=185890,kLocalApexisMonument=185944,kLocalApexisShard=32569,kLocalSimonBunny=22923;
static bool apexisRelic(const LocalGameObject& o){return o.kind==LocalGameObjectKind::QuestGiver&&(o.entry==kLocalApexisRelic||o.entry==kLocalApexisMonument);}
LocalRealmNpc* simonBunnyNear(uint32_t mapId,uint32_t instanceId,float x,float y,float z,float range) {
    LocalRealmNpc* best=nullptr;float bestD=range*range;
    for(auto& m:npcs)if(m.entry==kLocalSimonBunny&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned&&m.mapId==mapId&&m.instanceId==instanceId)
        if(const float d=distance2(m.x,m.y,m.z,x,y,z);d<=bestD){best=&m;bestD=d;}
    return best;
}
void apexisRelicSelect(const LocalGameObject& o,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    gossipClose(p);
    const bool large=o.entry==kLocalApexisMonument;
    if(simonBunnyNear(o.mapId,p.instanceId,o.x,o.y,o.z,large?13.f:5.f))return;
    const uint32_t need=large?35u:1u;
    if(totalItem(p,kLocalApexisShard)<need)return; // Player::HasItemCount
    removeItem(p,kLocalApexisShard,need);stats(p,*content,false);
    if(auto* bunny=npcSummonAt(o.mapId,p.instanceId,p.guid,kLocalSimonBunny,o.x,o.y,o.z,0.f,kLocalSummonManual,0,0,players,p.guid))
        if(auto* ai=ensureCreatureAI(*bunny,players))ai->setGuid(p.guid,large?1:0);
}
/// 4.1744 go_simon_cluster::OnGossipHello: the nearest living Simon Game Bunny within 12 yd hears the pressed colour
/// (SetData; the port maps the cluster by its display as StartGame maps the entries). The cluster's goober spell at the
/// user (40055 / 40165-40167, a visual aura) is not kept. False: no game near (the clusters' GO_FLAG_NOT_SELECTABLE).
bool simonClusterUse(const LocalGameObject& o,uint64_t player,uint32_t instanceId,const std::vector<LocalRealmPlayer*>& players) {
    auto* bunny=simonBunnyNear(o.mapId,instanceId,o.x,o.y,o.z,12.f);
    if(!bunny)return false;
    auto* ai=ensureCreatureAI(*bunny,players);if(!ai)return false;
    ai->setData(o.displayId,uint32_t(player&0xffffffffu));
    return true;
}
/// P15 go_skull_pile / go_ancient_skull_pile (Outland/zone_terokkar_forest.cpp:486-619): the Skull Piles of Skettis (185913,
/// menu 8660) and the Ancient Skull Pile (185928, menu 8687).
/// OnGossipHello (521-534): the skull pile's four options and text 11057 with Adversarial Blood (11885) incomplete or
/// rewarded, else text 10888 alone; the ancient pile's option and text 11058 always.
/// OnGossipSelect (511-519, 597-608) closes the page. The skull pile's option is the character's CastSpell(self) of the
/// descendant's summon (40632 / 40642 / 40640 / 40644, not triggered): its reagent (10 Time-Lost Scrolls 32620, Spell::CheckItems)
/// or nothing; SUMMON (SummonProperties 64: SUMMON_CATEGORY_WILD, type 0; SpellDuration 21: none - TEMPSUMMON_DEAD_DESPAWN,
/// SpellEffects.cpp:2475-2496) at TARGET_DEST_CASTER_SUMMON (front left, 2 yd), and SPELL_CAST_OK despawns the pile
/// (GameObject::DespawnOrUnsummon: back after its spawntimesecs, 300 s). The ancient pile's option despawns it (900 s) while
/// the character carries a Time-Lost Offering (32720), then Summon Terokk 41004 - reagent 1 Time-Lost Offering, SEND_EVENT
/// 15014 (event_scripts: Terokk 21838 at his spot for 10 min).
/// Not kept: the summons' ACTIVATE_OBJECT (effect 86, a custom animation of the pile).
static constexpr uint32_t kLocalSkullPile=185913,kLocalAncientSkullPile=185928,kLocalAdversarialBlood=11885,
                          kLocalTimeLostScroll=32620,kLocalTimeLostOffering=32720;
static bool skullPile(const LocalGameObject& o){return o.kind==LocalGameObjectKind::QuestGiver&&(o.entry==kLocalSkullPile||o.entry==kLocalAncientSkullPile);}
bool skullPileHello(const LocalGameObject& o,LocalRealmPlayer& p) {
    if(!skullPile(o))return false;
    const auto talker=goGossipTalker(o);
    if(o.entry==kLocalAncientSkullPile){gossipSendMenu(p,talker,8687,11058);return true;}
    // Player::GetQuestStatus INCOMPLETE (in the log, not complete) or GetQuestRewardStatus.
    const bool offered=std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kLocalAdversarialBlood&&q.status==LocalQuestStatus::Active;})||
                       std::binary_search(p.completedQuestIds.begin(),p.completedQuestIds.end(),kLocalAdversarialBlood);
    if(offered)gossipSendMenu(p,talker,8660,11057);
    else gossipSendMenu(p,talker,0,10888);
    return true;
}
void skullPileSelect(const LocalGameObject& o,LocalRealmPlayer& p,uint32_t option,const std::vector<LocalRealmPlayer*>& players) {
    gossipClose(p);
    if(o.entry==kLocalAncientSkullPile) {
        const bool offering=totalItem(p,kLocalTimeLostOffering)>=1;
        if(offering)pendingWorldDespawns.push_back({o.id,0,900000});
        if(!offering)return; // 41004's reagent: SPELL_FAILED_REAGENTS
        removeItem(p,kLocalTimeLostOffering,1);stats(p,*content,false);
        startEventScript(15014,p.guid,0,p.mapId,p.instanceId,players);
        return;
    }
    static constexpr uint32_t kSummons[4]{23163,23161,23165,23162}; // Gezzarak, Akkarai, Karrog, Vakkiz (options 0-3)
    static constexpr uint32_t kSpells[4]{40632,40642,40640,40644};
    if(option>3||totalItem(p,kLocalTimeLostScroll)<10)return;
    removeItem(p,kLocalTimeLostScroll,10);stats(p,*content,false);
    const float x=p.x+2.f*std::cos(p.orientation+3.14159265f/4),y=p.y+2.f*std::sin(p.orientation+3.14159265f/4);
    npcSummonAt(p.mapId,p.instanceId,p.guid,kSummons[option],x,y,p.z,p.orientation,kLocalSummonDead,0,kSpells[option],players);
    pendingWorldDespawns.push_back({o.id,0,300000});
}
/// 4.1411 Unit::getAttackerForHelper of a character: its victim (a living creature), else the first creature fighting it.
uint64_t playerAttackerForHelper(const LocalRealmPlayer& p) {
    if(const auto* v=p.attackTarget?npc(p.attackTarget):nullptr;v&&!v->dead&&v->mapId==p.mapId&&v->instanceId==p.instanceId)return v->guid;
    for(const auto& m:npcs)if(m.targetGuid==p.guid&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned&&m.mapId==p.mapId&&m.instanceId==p.instanceId)return m.guid;
    return 0;
}
/// 4.1414 a use's credits at its aura's removal (an AuraScript's OnEffectRemove: KilledMonsterCredit): after the aura's
/// duration, for the character still online.
/// 4.1427 a vehicle ability the hull casts as a creature casts its own spells (smartCastAt: the spell's cast time, range,
/// line of sight and effects) - at `target` (a creature) or, without one, at itself.
/// 4.1812 the hull's cost is its vehicle power (Vehicle::Install's power display: Spell::CheckPower / TakePower read the
/// hull's energy or mana, the ability's own check and payment in the vehicle command), not the creature's empty energy pool:
/// smartCastAt skips its creature cost while this is set (an energy cost - flat, or with a percentage, Electroshock 62522 -
/// failed npcCanPay's empty pool before).
bool vehicleCastPaidByHull=false;
bool vehicleNpcCast(LocalRealmNpc& hull,uint32_t spellId,uint64_t target,const std::vector<LocalRealmPlayer*>& players) {
    const auto* d=npcResolveSpell(spellId);
    if(!d||!npcSpellUsable(d)||hull.dead)return false;
    SmartUnit unit;
    if(target){unit.m=npc(target);if(!unit.m)return false;}
    else unit.m=&hull;
    LocalNpcSpellProfile row{};row.owner=int64_t(hull.entry);row.entry=hull.entry;row.chance=100;row.action=kLocalSmartActionCast;
    row.a1=spellId;row.target=kLocalSmartTargetVictim;
    const uint32_t unitFlags=npcUnitFlags(hull);
    const bool stunned=localNpcStunned(hull)||(unitFlags&kLocalUnitFlagStunned);
    const bool silenced=localNpcSilenced(hull)||(unitFlags&kLocalUnitFlagSilenced)||npcBuffPacify(hull)==2;
    if(hull.npcCastingSpellId&&hull.npcSpellLaunched&&!hull.npcChanneling)npcSpellImpactAll(hull,players);
    vehicleCastPaidByHull=true;
    const auto code=smartCastAt(hull,row,*d,unit,players,silenced,stunned,false);
    vehicleCastPaidByHull=false;
    LOG_INFO("[LOCAL_VEHICLE] creature cast hull=",hull.guid," entry=",hull.entry," spell=",spellId," target=",target," code=",unsigned(code));
    return code==0;
}
/// 4.1434 spell_braziers_hit (midsummer.cpp): each Braziers Hit! (45724) a Torch Tossing Target Bunny casts at its thrower
/// stacks on the character; at 8 stacks under Torch Tossing Training (45716) or 20 under Practice (46630) the character
/// casts Torch Tossing Training Success (45719, 46651: QUEST_COMPLETE 11731 / 11921, 11922 / 11926 - both, as the
/// script does). The training auras are the quests' SourceSpellID and last the quests' own timers: the quest in the log
/// (not failed) stands for its aura. The stack restarts when a Torch Tossing quest is accepted.
std::unordered_map<uint64_t,uint32_t> braziersHits;
void braziersHit(LocalRealmPlayer& p) {
    const auto active=[&](uint32_t quest){return std::any_of(p.quests.begin(),p.quests.end(),[&](const LocalQuestProgress& q){
        return q.id==quest&&q.status==LocalQuestStatus::Active;});};
    const uint32_t stacks=++braziersHits[p.guid];
    const bool training=active(11731)||active(11922),practice=active(11921)||active(11926);
    LOG_INFO("[LOCAL_HOLIDAY] braziers hit player=",p.guid," stacks=",stacks," training=",training?1:0," practice=",practice?1:0);
    if((training&&stacks>=8)||(practice&&stacks>=20)) {
        for(const uint32_t quest:{11731u,11921u,11922u,11926u})
            pendingScriptCommits.push_back({p.guid,kLocalPendingQuestEvent|(quest&~kLocalPendingQuestEvent),0,1});
        braziersHits.erase(p.guid);
    }
}
/// 4.1443 Digging for Treasure Ping (51420), the tick of the character's Rainspeaker Treasures: See Invisibility: its DUMMY at
/// TARGET_UNIT_DEST_AREA_ENTRY around the character (TARGET_DEST_CASTER) - every Glinting Dirt within the radius the character
/// sees (Spell::CheckTarget's CanSeeOrDetect: its INVISIBILITY 9 against the aura's detection) hears it (SmartAI SPELLHIT).
bool treasurePing(const LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<uint64_t> heard;
    for(const auto& m:npcs)if(m.entry==kLocalTreasurePingEntry&&!m.dead&&m.health&&!m.npcDespawned&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&
        distance2(p.x,p.y,p.z,m.x,m.y,m.z)<=kLocalTreasurePingRadius*kLocalTreasurePingRadius&&!npcInvisibleTo(p,m))heard.push_back(m.guid);
    for(const auto guid:heard)if(auto* m=npc(guid);m&&!m->dead) {
        smartFireEvents(*m,kLocalSmartEventSpellHit,p.guid,players,kLocalTreasurePingSpell,1);
        if(auto* again=npc(guid))creatureAISpellHit(*again,p.guid,kLocalTreasurePingSpell,players);
    }
    return !heard.empty();
}
// the linked teleport back at an item use's aura expiry (spell_linked_spell -49097 -> 49098, Arugal Teleport Back):
// due after the aura's duration, only while the user is still on the map the use took it to. NOT kept: the aura's other
// removals (cancel, death, logout) - here the trip always lasts its duration.
struct LocalPendingReturnTeleport{uint64_t player=0;uint32_t fromMap=0,mapId=0;float x=0,y=0,z=0,o=0;uint32_t remainingMs=0;};
std::vector<LocalPendingReturnTeleport> pendingReturnTeleports;
void pendingReturnTeleportsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<pendingReturnTeleports.size();) {
        auto& e=pendingReturnTeleports[i];
        if(e.remainingMs>elapsedMs){e.remainingMs-=elapsedMs;++i;continue;}
        const auto due=e;pendingReturnTeleports.erase(pendingReturnTeleports.begin()+std::ptrdiff_t(i));
        auto* p=player(due.player,players);
        if(!p||p->mapId!=due.fromMap||p->flight.active)continue;
        if(p->mapId!=due.mapId){p->mapId=due.mapId;p->instanceId=0;p->hasInstanceReturn=false;regionTimer=1;}
        p->x=due.x;p->y=due.y;p->z=due.z;p->orientation=due.o;p->transportEntry=0;p->portalCooldown=2;++p->positionRevision;
        finishLocalTeleport(*p,*content);
        LOG_INFO("[LOCAL_ITEM_USE] return teleport player=",p->guid," map=",p->mapId);
    }
}
// P15 spell_midsummer_fling_torch (Events/midsummer.cpp), the Torch Catching quests (11657 / 11923, the dailies More Torch
// Catching 11924 / 11925). The Unlit Torches' Fling Torch (46747, at the Midsummer spell focus 1365) throws a torch (Fling
// Torch 45669, a TRIGGER_MISSILE at 4.5 yd/s) to a point 8 yd from the nearest [PH] Torch Catching Target Bunny (26188,
// within 100 yd): anywhere on that circle for the first throw, the far half (seen from the thrower) after a catch. The
// missile's Juggle Torch (45671, the players within 3 yd of the point, 2D: TARGET_UNIT_DEST_AREA_ENTRY) is the catch when
// it reaches the thrower: the Torch Counter (45693) stacks; at 4 (10 while More Torch Catching is incomplete in the log)
// the team's success spell (46081 / 46654: QUEST_COMPLETE of both quests) and the counter goes, else the next throw. A
// torch that lands with the thrower not in reach casts Missed Torch and removes the counter.
// Not kept: the torch and shadow visuals, Missed Torch's stun and Flames of Failure on the players near the point, and
// the counter's KILL_CREDIT2 25515.
static constexpr uint32_t kLocalTorchTargetBunny=26188u,kLocalTorchSuccessA=46081u,kLocalTorchSuccessH=46654u;
static constexpr float kLocalTorchSpeed=4.5f,kLocalTorchRadius=8.f,kLocalTorchCatchReach=3.f,kLocalTorchBunnySearch=100.f;
struct LocalTorchThrow{uint64_t player=0;uint32_t landMs=0,mapId=0,instanceId=0;float x=0,y=0,z=0;};
std::vector<LocalTorchThrow> torchThrows;
std::unordered_map<uint64_t,uint8_t> torchCounters;
void torchCatchThrow(const LocalRealmPlayer& p,bool fullCircle) {
    const LocalRealmNpc* bunny=nullptr;float best=kLocalTorchBunnySearch*kLocalTorchBunnySearch;
    for(const auto& m:npcs)if(m.entry==kLocalTorchTargetBunny&&!m.dead&&!m.npcDespawned&&m.mapId==p.mapId&&m.instanceId==p.instanceId) {
        const float d=distance2(p.x,p.y,p.z,m.x,m.y,m.z);if(d<=best){best=d;bunny=&m;}
    }
    if(!bunny)return; // ThrowNextTorch: no bunny, no throw
    const float pi=3.14159265f;
    const float roll=float(meleeRoll(10000))/10000.f; // frand
    const float angle=fullCircle?(-pi+2.f*pi*roll):(-0.5f*pi+pi*roll);
    const float facing=std::atan2(bunny->y-p.y,bunny->x-p.x); // pos.SetOrientation(caster->GetAbsoluteAngle(bunny))
    LocalTorchThrow t;t.player=p.guid;t.mapId=p.mapId;t.instanceId=p.instanceId;
    t.x=bunny->x+kLocalTorchRadius*std::cos(facing+angle);t.y=bunny->y+kLocalTorchRadius*std::sin(facing+angle);t.z=bunny->z;
    const float flight=std::sqrt(distance2(p.x,p.y,p.z,t.x,t.y,t.z))/kLocalTorchSpeed;
    t.landMs=uint32_t(std::clamp(flight*1000.f,1.f,60000.f));
    torchThrows.push_back(t);
    LOG_INFO("[LOCAL_HOLIDAY] torch thrown player=",p.guid," x=",t.x," y=",t.y," landMs=",t.landMs);
}
void torchCatchStart(const LocalRealmPlayer& p){if(torchThrows.size()<64)torchCatchThrow(p,true);}
bool torchCatchTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    if(torchThrows.empty())return false;
    std::vector<LocalTorchThrow> landed;
    for(size_t i=0;i<torchThrows.size();) {
        auto& t=torchThrows[i];
        if(t.landMs>elapsedMs){t.landMs-=elapsedMs;++i;continue;}
        landed.push_back(t);torchThrows.erase(torchThrows.begin()+std::ptrdiff_t(i));
    }
    for(const auto& t:landed) {
        auto* p=player(t.player,players);
        if(!p)continue;
        const float dx=p->x-t.x,dy=p->y-t.y;
        const bool caught=!p->dead&&p->health&&p->mapId==t.mapId&&p->instanceId==t.instanceId&&dx*dx+dy*dy<=kLocalTorchCatchReach*kLocalTorchCatchReach;
        if(!caught){torchCounters.erase(p->guid);LOG_INFO("[LOCAL_HOLIDAY] torch missed player=",p->guid);continue;}
        const bool horde=p->race==2||p->race==5||p->race==6||p->race==8||p->race==10;
        const auto incomplete=[&](uint32_t quest){return std::any_of(p->quests.begin(),p->quests.end(),[&](const LocalQuestProgress& q){
            return q.id==quest&&q.status==LocalQuestStatus::Active;});};
        const uint8_t need=incomplete(horde?11925u:11924u)?10:4;
        auto& count=torchCounters[p->guid];
        count=uint8_t(std::min<int>(255,count+1));
        LOG_INFO("[LOCAL_HOLIDAY] torch caught player=",p->guid," count=",unsigned(count)," need=",unsigned(need));
        if(count>=need) {
            torchCounters.erase(p->guid);
            // 46081 (Alliance: 11657, 11924) / 46654 (Horde: 11923, 11925): QUEST_COMPLETE of the quests in the log.
            for(const uint32_t quest:horde?std::array<uint32_t,2>{11923u,11925u}:std::array<uint32_t,2>{11657u,11924u})
                pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(quest&~kLocalPendingQuestEvent),0,1});
            continue;
        }
        if(torchThrows.size()<64)torchCatchThrow(*p,false);
    }
    return !landed.empty();
}
struct LocalPendingDelayedCredit{uint64_t player=0;uint32_t entry=0,remainingMs=0;};
std::vector<LocalPendingDelayedCredit> pendingDelayedCredits;
void pendingDelayedCreditsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<pendingDelayedCredits.size();) {
        auto& e=pendingDelayedCredits[i];
        if(e.remainingMs>elapsedMs){e.remainingMs-=elapsedMs;++i;continue;}
        const auto due=e;pendingDelayedCredits.erase(pendingDelayedCredits.begin()+std::ptrdiff_t(i));
        if(const auto* p=player(due.player,players))npcKillCredit(*p,due.entry);
    }
}
// an item spell's hit at one creature of its area (LocalSpellDefinition::itemAreaUnitTarget) - Spell::DoAllEffectOnTarget:
// each effect whose own area holds the creature (`effects`, a bit per effect), in effect order, then CreatureAI::SpellHit (its SPELLHIT
// rows, a port's SpellHit) - also of a creature the hit itself killed or despawned (npcSpellHitKilledGuid). Its delayed form
// (pendingItemAreaHits) is the missile's flight: Spell::AddUnitTarget's timeDelay; a creature that died meanwhile is not hit
// (DoAllEffectOnTarget: the unit's alive state at the selection), nor one the user no longer stands on the map with.
// Deviation: the SCHOOL_DAMAGE is the rolled amount (no spell power, critical, resistance or absorb, as the catalog's use damage).
/// P13 an item script's WorldObject::SummonCreature (TEMPSUMMON_TIMED_DESPAWN by the user): the creature at the point, its SmartAI's JUST_SUMMONED and
/// a ported AI's summoned hook as the item-use summons do. Returns the guid, 0 when the catalog has no such creature.
uint64_t itemScriptSummon(LocalRealmPlayer& p,uint32_t entry,float x,float y,float z,float o,uint32_t ms,uint32_t spell,const std::vector<LocalRealmPlayer*>& players) {
    auto* summon=npcSummonAt(p.mapId,p.instanceId,p.guid,entry,x,y,z,o,kLocalSummonTimed,ms,spell,players,p.guid);
    if(!summon)return 0;
    const uint64_t guid=summon->guid;
    smartFireEvents(*summon,kLocalSmartEventJustSummoned,p.guid,players);
    if(auto* placed=npc(guid))creatureAIPlayerSummoned(*placed,p.guid,players);
    return guid;
}
/// P13 the nearest living creature of an entry within a radius of the user (the scripts' TARGET_UNIT_NEARBY_ENTRY / TARGET_DEST_NEARBY_ENTRY).
LocalRealmNpc* itemScriptNearestNpc(const LocalRealmPlayer& p,uint32_t entry,float radius) {
    LocalRealmNpc* best=nullptr;float bestD=radius*radius;
    for(auto& m:npcs) {
        if(m.entry!=entry||m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.mapId!=p.mapId||m.instanceId!=p.instanceId)continue;
        const float d2=(m.x-p.x)*(m.x-p.x)+(m.y-p.y)*(m.y-p.y)+(m.z-p.z)*(m.z-p.z);
        if(d2<=bestD){bestD=d2;best=&m;}
    }
    return best;
}
void itemAreaHit(LocalRealmPlayer& p,LocalRealmNpc& m,const LocalSpellDefinition& d,uint8_t effects,const std::vector<LocalRealmPlayer*>& players) {
    const uint64_t guid=m.guid;bool gone=false;
    // Spell::EffectDispel: every aura of the DispelType (GetDispellableAuraList; BasePoints 999999 draws - 255 here, past any list).
    if(d.itemAreaDispelType&&(effects&1u)){LocalSpellDefinition x=d;x.dispelTypes={d.itemAreaDispelType,0,0};x.dispelCounts={255,0,0};dispelNpcBuffs(p,m,x);}
    for(size_t k=0;k<2;++k)if(d.itemAreaDamageMax[k]&&(effects&(1u<<k)))if(auto* hit=npc(guid);hit&&!hit->dead) {
        const uint32_t amount=d.itemAreaDamageMin[k]+meleeRoll(d.itemAreaDamageMax[k]-d.itemAreaDamageMin[k]);
        damageNpc(*hit,p,amount,players,(d.schoolMask&1)!=0,d.id);
        emitCombatEvent({0,p.guid,guid,d.id,p.mapId,p.instanceId,amount,amount,0,LocalCombatEventKind::SpellDamage,false,0,LocalMeleeOutcome::Hit},players);
        if(const auto* after=npc(guid);!after||after->dead)gone=true;
    }
    // Launching Reaver Buster 33824's PERIODIC_DAMAGE_PERCENT tick (bit 8): itemScriptPctMin-Max % of the unit's maximum health.
    if(d.itemScriptPctMax&&(effects&8u))if(auto* hit=npc(guid);hit&&!hit->dead) {
        const uint32_t pct=d.itemScriptPctMin+meleeRoll(d.itemScriptPctMax-d.itemScriptPctMin);
        const uint32_t amount=uint32_t(uint64_t(hit->maxHealth)*pct/100u);
        damageNpc(*hit,p,amount,players,(d.schoolMask&1)!=0,d.id);
        emitCombatEvent({0,p.guid,guid,d.id,p.mapId,p.instanceId,amount,amount,0,LocalCombatEventKind::SpellDamage,true,0,LocalMeleeOutcome::Hit},players);
        return;
    }
    // Spell::EffectThreat: AddThreat(caster, damage) - the creature engages the user.
    if(d.itemAreaThreat&&(effects&4u))if(auto* held=npc(guid);held&&!held->dead){addThreat(*held,p.guid,d.itemAreaThreat);if(!held->targetGuid)held->targetGuid=p.guid;}
    // spell_item_skyguard_blasting_charges::HandleDummy: DespawnOrUnsummon(0s, 30s) - Creature::ForcedDespawn at once.
    if(d.itemAreaDespawnRespawnSeconds&&(effects&1u))if(auto* held=npc(guid);held&&!held->dead){held->npcDespawnRespawnSeconds=d.itemAreaDespawnRespawnSeconds;npcForceDespawn(*held,players);gone=true;}
    if(auto* hit=npc(guid)) {
        const uint64_t saved=npcSpellHitKilledGuid;if(gone)npcSpellHitKilledGuid=guid;
        smartFireEvents(*hit,kLocalSmartEventSpellHit,p.guid,players,d.id,d.schoolMask);
        npcSpellHitKilledGuid=saved;
    }
    if(auto* hit=npc(guid))creatureAISpellHit(*hit,p.guid,d.id,players);
    LOG_INFO("[LOCAL_ITEM_USE] area hit player=",p.guid," spell=",d.id," npc=",guid," effects=",unsigned(effects));
}
// the delayed hits above, and spell_item_skyguard_blasting_charges::HandleOpenObject's UseDoorOrButton() of a
// summoned goober (GO_STATE_ACTIVE until the template's auto-close time - the Monstrous Kaliri Egg's 3 s - then GO_STATE_READY).
struct LocalPendingItemAreaHit{uint64_t player=0,unit=0;uint32_t spell=0,remainingMs=0,restoreMs=0;uint8_t effects=0;bool object=false;};
std::vector<LocalPendingItemAreaHit> pendingItemAreaHits;
void itemAreaObjectUse(uint64_t objectGuid,uint32_t restoreMs) {
    auto* o=transientObject(objectGuid);
    if(!o||o->goState==0)return; // not GO_READY: UseDoorOrButton does nothing
    o->goState=0;++transientObjectsRevision;
    if(restoreMs&&pendingItemAreaHits.size()<256)pendingItemAreaHits.push_back({0,objectGuid,0,restoreMs,0,0,true});
}
void pendingItemAreaHitsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<pendingItemAreaHits.size();) {
        auto& e=pendingItemAreaHits[i];
        if(e.remainingMs>elapsedMs){e.remainingMs-=elapsedMs;++i;continue;}
        const auto due=e;pendingItemAreaHits.erase(pendingItemAreaHits.begin()+std::ptrdiff_t(i));
        if(due.object&&!due.player){if(auto* o=transientObject(due.unit);o&&o->goState==0){o->goState=1;++transientObjectsRevision;}continue;} // ResetDoorOrButton
        LocalRealmPlayer* p=nullptr;for(auto* x:players)if(x&&x->guid==due.player)p=x;
        const auto* d=content?content->spell(due.spell):nullptr;
        if(!p||!d)continue;
        if(due.object){itemAreaObjectUse(due.unit,due.restoreMs);continue;}
        if(auto* m=npc(due.unit);m&&!m->dead&&!m->npcDespawned&&m->mapId==p->mapId&&m->instanceId==p->instanceId)itemAreaHit(*p,*m,*d,due.effects,players);
    }
}
// spell_item_eye_of_grillok: Absorb Eye of Grillok's tick (delayMs) despawns the aimed Eye of Grillok and gives the caster
// Eye of Grillok 38495, whose PERIODIC_TRIGGER_SPELL casts Quest Credit for Eye of Grillok (38530) every tickMs at the nearest
// living Quest Credit Bunny within range (TARGET_UNIT_NEARBY_ENTRY under its condition): the bunny's SpellHit. The bunny's
// Cancel (38529, REMOVE_AURA) ends the carry at that hit; the user's death, a gone eye before the tick or the aura's
// duration end it too.
struct LocalPendingCarryHit{uint64_t player=0,target=0;uint32_t delayMs=0,tickMs=0,remainingMs=0,nextMs=0,entry=0,spell=0;float range=0;bool started=false;};
std::vector<LocalPendingCarryHit> pendingCarryHits;
void pendingCarryHitsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<pendingCarryHits.size();) {
        auto& e=pendingCarryHits[i];
        const auto* p=player(e.player,players);
        bool drop=!p||p->dead;
        if(!drop&&!e.started) {
            if(e.delayMs>elapsedMs){e.delayMs-=elapsedMs;++i;continue;}
            auto* eye=npc(e.target);
            if(!eye||eye->dead||eye->npcDespawned||eye->npcUnsummoned)drop=true;
            else {
                if(eye->npcSummonType)npcUnsummon(*eye,players);
                else if(!eye->npcDespawnPending){eye->npcDespawnPending=true;eye->npcDespawnDelayMs=1;}
                e.started=true;
                ++i;continue;
            }
        }
        if(!drop&&e.remainingMs<=elapsedMs)drop=true;
        if(!drop) {
            e.remainingMs-=elapsedMs;
            if(e.nextMs>elapsedMs){e.nextMs-=elapsedMs;++i;continue;}
            e.nextMs=e.tickMs;
            const LocalRealmNpc* best=nullptr;float bestD=e.range*e.range;
            for(const auto& m:npcs)if(m.entry==e.entry&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==p->mapId&&m.instanceId==p->instanceId)
                if(const float d2=distance2(m.x,m.y,m.z,p->x,p->y,p->z);d2<=bestD){bestD=d2;best=&m;}
            if(!best){++i;continue;}
            const auto due=e;const uint64_t hitGuid=best->guid;
            pendingCarryHits.erase(pendingCarryHits.begin()+std::ptrdiff_t(i));
            if(auto* hit=npc(hitGuid))smartFireEvents(*hit,kLocalSmartEventSpellHit,due.player,players,due.spell,1);
            if(auto* again=npc(hitGuid);again&&!again->dead)creatureAISpellHit(*again,due.player,due.spell,players);
            continue;
        }
        pendingCarryHits.erase(pendingCarryHits.begin()+std::ptrdiff_t(i));
    }
}
void creatureTimedEventsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<creatureTimedEvents.size();) {
        auto& e=creatureTimedEvents[i];
        if(e.remainingMs>elapsedMs){e.remainingMs-=elapsedMs;++i;continue;}
        auto event=std::move(e);creatureTimedEvents.erase(creatureTimedEvents.begin()+std::ptrdiff_t(i));
        if(auto* m=npc(event.guid);m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned)event.fn(*this,*m,players);
    }
}
/// 3.19 Unit::CastSpell(self, spell, triggered) by a creature outside its own
/// AI (a port's timed event on another creature), as LocalCreatureAI::castSpell.
bool creatureCastSelf(LocalRealmNpc& m,uint32_t spellId,bool triggered,const std::vector<LocalRealmPlayer*>& players) {
    const auto* d=npcResolveSpell(spellId);
    if(!d||!npcSpellUsable(d)||m.dead)return false;
    SmartUnit unit;unit.m=&m;
    LocalNpcSpellProfile row{};row.owner=int64_t(m.entry);row.entry=m.entry;row.chance=100;row.action=kLocalSmartActionCast;
    row.a1=spellId;row.a2=triggered?kLocalSmartCastTriggered:0u;row.target=kLocalSmartTargetSelf;
    const uint32_t unitFlags=npcUnitFlags(m);
    const bool stunned=localNpcStunned(m)||(unitFlags&kLocalUnitFlagStunned);
    const bool silenced=localNpcSilenced(m)||(unitFlags&kLocalUnitFlagSilenced)||npcBuffPacify(m)==2;
    return smartCastAt(m,row,*d,unit,players,silenced,stunned,false)==0;
}
void areaTriggerPortsTick(const std::vector<LocalRealmPlayer*>& players) {
    if(std::size(kLocalAreaTriggerPorts)<=1)return;
    // spell_linked_spell -71450 -> -71459: the crate goes with the uniform however the uniform ends.
    for(auto* p:players)if(p&&localPlayerHasAura(*p,kLocalChemicalContraband)&&!localPlayerHasAura(*p,kLocalServiceUniform))
        outdoorRemoveAura(*p,kLocalChemicalContraband);
    for(const auto id:kLocalAreaTriggerPorts) {
        if(id==0xffffffffu)break;
        const auto volume=std::find_if(volumes.begin(),volumes.end(),[&](const auto& v){return v.id==id;});
        if(volume==volumes.end())continue;
        for(auto* p:players) {
            if(!p)continue;
            const bool inside=!p->dead&&!p->ghost&&insideVolume(*volume,*p);
            const auto key=std::make_pair(p->guid,id);
            if(!inside){areaTriggerInside.erase(key);continue;}
            if(!regionLoadedAround(*p))continue; // 3.50 the surroundings first
            if(!areaTriggerInside.insert(key).second)continue; // still inside
            // an open-world AreaTriggerScript runs at every entering (WorldSession::HandleAreaTriggerOpcode).
            if(!p->instanceId&&!areaTriggerPortWorld(id))continue;
            if(p->instanceId&&!areaTriggerPortRepeats(id)&&!areaTriggersDone.insert({p->instanceId,id}).second)continue;
            LOG_INFO("[LOCAL_AREATRIGGER] script trigger=",id," player=",p->guid," instance=",p->instanceId);
            areaTriggerPort(id,*p,players);
        }
    }
}
/// Creature::HasWeaponForAttack(OFF_ATTACK): DualWieldMode ENABLED - by the
/// script (SetCanDualWield) or CREATURE_FLAG_EXTRA_USE_OFFHAND_ATTACK. The
/// AUTO mode's virtual off-hand item is not in the catalog.
bool npcHasOffhandAttack(const LocalRealmNpc& n) const {
    return n.npcDualWield==1||(n.npcDualWield==0&&(localNpcMeleeFlags(n.entry)&0x800u));
}
/// The creature's mana and damage-scaling row: its SmartAI owner's first
/// row, else its port's row (Creature::InitStatsForLevel's class, expansion
/// and ModMana for a creature without SmartAI).
const LocalNpcSpellProfile* npcStatsProfile(const LocalRealmNpc& n) const {
    if(const auto* row=localNpcSpellProfile(smartOwner(n)))return row;
    return localCreaturePort(n.entry);
}
/// localNpcSpellDamageScale for the creature's stats row (0 without one).
float npcDamageScale(const LocalRealmNpc& n,bool scales,uint32_t spellLevel) const {
    const auto* row=npcStatsProfile(n);
    return row?localNpcSpellDamageScaleRow(*row,n.level,scales,spellLevel):0.f;
}
