    // Included inside Impl, after local_npc_smart.inc (2.38). Temporary summons
    // (TempSummon), the creature's own movement generators (MotionMaster's
    // active slot: point, escort path, random, follow, jump), SmartAI's escort
    // state machine, the despawn timer, persistent area auras (dynamic
    // objects) and the text timer / delayed talks of SmartScript.
    uint32_t nextNpcSummonSerial=0;
    uint64_t nextNpcGroundEffectId=1;
    /// A persistent area aura (Spell::EffectPersistentAA): a dynamic object of
    /// the spell's radius at its destination for the spell's duration; the
    /// enemies inside carry the spell's aura (DynObjAura::FillTargetMap every
    /// 500 ms), those leaving lose it, all of them lose it with the object.
    struct NpcGroundEffect { uint64_t id=0,caster=0;uint32_t spellId=0,mapId=0,instanceId=0,remainingMs=0,checkMs=0;float x=0,y=0,z=0,radius=0;
        std::vector<uint64_t> creatureCarriers; // 4.1815 the creatures carrying its aura (npcGroundEffectApplyCreatures)
        std::vector<uint64_t> allyCarriers; // P14
        uint32_t healMs=0,trigMs=0;int32_t value=-1; }; // P14 F2r6 value: a TRIGGER_SPELL_WITH_VALUE's periodic damage per tick (-1: the spell's own); R6 F3 trigMs: the periodic trigger timer (npcGroundTrigger)
        // // F6r4 the friendly characters' percent-heal timer (npcGroundAllyPlayerTick) the caster's allies carrying a DYNOBJ_NONE aura (npcGroundEffectApplyAllies)
    std::vector<NpcGroundEffect> npcGroundEffects;
    static constexpr size_t kLocalMaxNpcSummons=48, kLocalMaxNpcGroundEffects=32;
    static constexpr float kLocalNpcWalkSpeed=2.5f, kLocalNpcRunSpeed=7.f, kLocalEscortMaxPlayerDist=60.f, kLocalInteractionDistance=5.5f;
    // Movement::gravity (MoveSplineInit, MotionMaster::MoveJump).
    static constexpr float kLocalMovementGravity=19.29110527f;
    // ------------------------------------------------------------- summons
    size_t npcLiveSummons() const { size_t c=0;for(const auto& m:npcs)if(m.npcSummonType&&!m.npcUnsummoned)++c;return c; }
    bool npcIsSummon(const LocalRealmNpc& n) const { return n.npcSummonType!=0; }
    /// Map::SummonCreature + TempSummon::InitStats / InitSummon for a creature
    /// summoner: the creature enters at the position with its template, the
    /// summoner's faction when asked, its own SmartAI (AI_INIT, JUST_CREATED,
    /// RESET, RESPAWN, then JUST_SUMMONED with the summoner as invoker), and
    /// the summoner's SUMMONED_UNIT rows and summon list. Returns null when
    /// the actor budget is spent or the entry has no definition.
    /// 3.07: Map::SummonCreature at a map and instance - the summon without a
    /// creature summoner (a group, an instance script, an object's script).
    LocalRealmNpc* npcSummonAt(uint32_t mapId,uint32_t instanceId,uint64_t by,uint32_t entry,float x,float y,float z,float o,uint8_t type,uint32_t durationMs,
                               uint32_t spellId,const std::vector<LocalRealmPlayer*>& players,uint64_t ownerGuid=0,bool takeFaction=false,uint32_t ownerFaction=0) {
        if(!entry||!content->npc(entry)||npcs.size()>=LocalGameplay::MaxNpcs||npcs.size()>=npcs.capacity()||npcLiveSummons()>=kLocalMaxNpcSummons) {
            LOG_WARNING("[LOCAL_SUMMON] refused entry=",entry," by=",by," npcs=",npcs.size()," summons=",npcLiveSummons());
            return nullptr;
        }
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||!std::isfinite(o))return nullptr;
        // TempSummon::InitStats: a MANUAL type becomes DEAD_DESPAWN without a
        // duration and TIMED_DESPAWN with one.
        if(type==kLocalSummonManual)type=durationMs?kLocalSummonTimed:kLocalSummonDead;
        if(type<1||type>8)type=kLocalSummonDead;
        LocalNpcSpawn spawn;
        nextNpcSummonSerial=(nextNpcSummonSerial+1)&0x3fffffffu;if(!nextNpcSummonSerial)nextNpcSummonSerial=1;
        spawn.id=0x40000000u|nextNpcSummonSerial;spawn.entry=entry;spawn.mapId=mapId;spawn.x=x;spawn.y=y;spawn.z=z;spawn.orientation=o;
        strandVehicleSeats(entry,spawn); // 4.1226 Creature::CreateVehicleKit: a vehicle template's seats (vehicles.idx)
        auto n=makeNpcAtEpoch(spawn,instanceId,allocateNpcEpoch());
        if(std::any_of(npcs.begin(),npcs.end(),[&](const auto& m){return m.guid==n.guid;}))return nullptr;
        n.npcSummoner=ownerGuid;n.npcSummonType=type;n.npcSummonTimerMs=n.npcSummonLifetimeMs=durationMs;n.npcSummonSpellId=spellId;
        n.homeX=x;n.homeY=y;n.homeZ=z;n.orientation=o;
        if(takeFaction){n.npcFactionOverride=ownerFaction;n.npcSummonOwned=true;}
        // A summon never carries loot or a respawn (TempSummon::UnSummon at DEAD).
        n.lootable=false;n.respawnTimer=0;
        npcs.push_back(std::move(n));
        auto& created=npcs.back();
        applyAddonInvisibility(created); // 4.1324 Creature::LoadCreaturesAddon of a summon: its template's addon (no spawn row)
        applyAddonAuras(created,players);
        LOG_INFO("[LOCAL_SUMMON] entry=",entry," guid=",created.guid," by=",by," type=",unsigned(type)," durationMs=",durationMs," spell=",spellId," faction=",npcFaction(created));
        // SmartAI::InitializeAI on the summon.
        smartEnsureInit(created,players);
        return &created;
    }
    LocalRealmNpc* npcSummon(LocalRealmNpc& summoner,uint32_t entry,float x,float y,float z,float o,uint8_t type,uint32_t durationMs,uint32_t spellId,bool ownerFaction,
                             const std::vector<LocalRealmPlayer*>& players,bool owned=true) {
        // Map::SummonCreatureGroup summons without a summoner: no owner
        // links, no JustSummoned / IsSummonedBy rows.
        auto* made=npcSummonAt(summoner.mapId,summoner.instanceId,summoner.guid,entry,x,y,z,o,type,durationMs,spellId,players,
                               owned?summoner.guid:0,ownerFaction&&owned,ownerFaction&&owned?npcFaction(summoner):0);
        if(!made)return nullptr;
        auto& created=*made;
        if(!owned)return npc(created.guid);
        // TempSummon::InitSummon: the summoner's JustSummoned and the summon's IsSummonedBy.
        if(summoner.smartSummons.size()<64)summoner.smartSummons.push_back(created.guid);
        smartFireEvents(summoner,kLocalSmartEventSummonedUnit,created.guid,players);
        smartFireEvents(created,kLocalSmartEventJustSummoned,summoner.guid,players);
        if(auto* placed=npc(created.guid))bossJustSummoned(summoner,*placed,players); // 3.02 BossAI::JustSummoned
        if(auto* placed=npc(created.guid))creatureAISummoned(summoner,*placed,players); // 3.03 JustSummoned / IsSummonedBy
        return npc(created.guid);
    }
    /// TempSummon::UnSummon: the summoner's SummonedCreatureDespawn (the
    /// SUMMON_DESPAWNED rows with the entry, the summon list), then the
    /// creature leaves the world at the next stable tick boundary.
    void npcUnsummon(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.npcSummonType||n.npcUnsummoned)return;
        n.npcUnsummoned=true;n.npcDespawned=true;
        npcCancelChannelOrCast(n);n.targetGuid=0;n.threat={};n.lootable=false;n.lootOwner=0;
        if(!n.dead){n.health=0;n.dead=true;n.combatEpoch=allocateNpcEpoch();localResetNpcSpellState(n);npcClearBuffs(n);}
        for(auto* p:players)if(p) {
            if(p->attackTarget==n.guid)p->attackTarget=0;
            if(p->rangedTarget==n.guid)localStopRangedAuto(*p);
            if(p->comboTarget==n.guid)clearLocalCombo(*p);
            if(p->castTarget==n.guid)clearCast(*p,LocalCastStatus::Interrupted);
        }
        for(auto& m:npcs){if(m.targetGuid==n.guid){for(auto& e:m.threat)if(e.guid==n.guid)e={};m.targetGuid=0;}if(m.followGuid==n.guid)smartStopFollow(m,false,players);}
        std::erase_if(npcGroundEffects,[&](const auto& gnd){return gnd.caster==n.guid;});
        npcSummonerDied(n,players);
        creatureAIUnsummoned(n,players); // 3.03 SummonedCreatureDespawn
        LOG_INFO("[LOCAL_SUMMON] unsummon guid=",n.guid," entry=",n.entry," by=",n.npcSummoner);
        if(auto* summoner=npc(n.npcSummoner)) {
            std::erase(summoner->smartSummons,n.guid);
            smartFireEvents(*summoner,kLocalSmartEventSummonDespawned,n.guid,players,n.entry);
        }
    }
    /// Unit::setDeathState -> RemoveAllControlled(true): the owned summons
    /// (guardians, minions) of a dying creature are unsummoned; wild ones stay.
    void npcSummonerDied(const LocalRealmNpc& summoner,const std::vector<LocalRealmPlayer*>& players) {
        for(auto& m:npcs)if(m.npcSummoner==summoner.guid&&m.npcSummonOwned&&m.npcSummonType&&!m.npcUnsummoned)npcUnsummon(m,players);
    }
    /// SmartAI::SummonedCreatureDies / SummonedCreatureEvade on the summoner.
    void npcSummonDied(LocalRealmNpc& summon,const std::vector<LocalRealmPlayer*>& players) {
        if(!summon.npcSummonType)return;
        if(auto* summoner=npc(summon.npcSummoner))smartFireEvents(*summoner,kLocalSmartEventSummonedUnitDies,summon.guid,players);
    }
    void npcSummonEvaded(LocalRealmNpc& summon,const std::vector<LocalRealmPlayer*>& players) {
        if(!summon.npcSummonType)return;
        if(auto* summoner=npc(summon.npcSummoner))smartFireEvents(*summoner,kLocalSmartEventSummonedUnitEvade,summon.guid,players);
    }
    /// TempSummon::Update: the lifetime by type. A dead summon keeps its corpse
    /// for the corpse delay (Creature::Update, DeathState::Corpse) and leaves
    /// at DEAD; CORPSE_DESPAWN / TIMED_OR_CORPSE leave at once, CORPSE_TIMED
    /// after its own timer. Returns true when the summon left.
    bool npcSummonUpdate(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.npcSummonType||n.npcUnsummoned)return false;
        // a companion leaves with its owner (Unit::setDeathState's RemoveAllControlled, the owner's
        // RemoveFromWorld): the owner dead, gone or on another map.
        if(n.npcCompanion) {
            const auto* owner=player(n.npcSummoner,players);
            if(!owner||owner->dead||owner->mapId!=n.mapId||owner->instanceId!=n.instanceId){npcUnsummon(n,players);return true;}
        }
        const bool engaged=n.targetGuid||std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;});
        const auto timed=[&](){if(n.npcSummonTimerMs<=elapsedMs){npcUnsummon(n,players);return true;}n.npcSummonTimerMs-=elapsedMs;return false;};
        if(n.dead) {
            // The first tick of the corpse: the summoner's SummonedCreatureDies,
            // the corpse delay (Corpse.Decay for a normal creature, 60 s).
            if(!n.npcCorpseRemainingMs){n.npcCorpseRemainingMs=60000;npcSummonDied(n,players);}
            switch(n.npcSummonType) {
                case kLocalSummonCorpse:case kLocalSummonTimedOrCorpse:npcUnsummon(n,players);return true;
                case kLocalSummonCorpseTimed:return timed();
                default:break;
            }
            // The corpse delay, then DEAD (RemoveCorpse -> UnSummon).
            if(n.npcCorpseRemainingMs<=elapsedMs){npcUnsummon(n,players);return true;}
            n.npcCorpseRemainingMs-=elapsedMs;
            return false;
        }
        switch(n.npcSummonType) {
            case kLocalSummonManual:case kLocalSummonDead:case kLocalSummonCorpse:case kLocalSummonCorpseTimed:return false;
            case kLocalSummonTimed:return timed();
            case kLocalSummonTimedOutOfCombat:case kLocalSummonTimedOrCorpse:case kLocalSummonTimedOrDead:
                if(!engaged)return timed();
                n.npcSummonTimerMs=n.npcSummonLifetimeMs;return false;
            default:npcUnsummon(n,players);return true;
        }
    }
    /// The position a summon or ground effect takes for a destination code
    /// (Spell::SelectImplicit*DestTargets): the caster, the summon spot
    /// (PET_FOLLOW_DIST 2 yd, front-left), a direction at the radius (at
    /// least the caster's reach; the diagonals default to 3 yd without a
    /// radius), a random point, or the explicit target's position.
    void npcDestPosition(const LocalRealmNpc& n,uint8_t dest,float radius,const LocalRealmPlayer* targetPlayer,const LocalRealmNpc* targetNpc,float& x,float& y,float& z,float& o,
                         const LocalSpellDefinition* d=nullptr) {
        x=n.x;y=n.y;z=n.z;o=n.orientation;
        if(dest==kLocalNpcDestTarget){if(targetPlayer){x=targetPlayer->x;y=targetPlayer->y;z=targetPlayer->z;o=targetPlayer->orientation;}else if(targetNpc){x=targetNpc->x;y=targetNpc->y;z=targetNpc->z;o=targetNpc->orientation;}return;}
        // TARGET_DEST_DB: the row on the caster's map, else the caster.
        if(dest==kLocalNpcDestDb){if(d&&d->npcDestDb&&d->npcDestDbMap==n.mapId){x=d->npcDestDbX;y=d->npcDestDbY;z=d->npcDestDbZ;o=d->npcDestDbO;}return;}
        // SelectImplicitTargetDestTargets: from the explicit target's spot
        // at its facing plus the direction, the radius (a random share of it
        // for TARGET_DEST_TARGET_RANDOM), MovePositionToFirstCollision.
        // SelectImplicitDestDestTargets from the caster's spot: the radius in
        // the direction (a random share for DEST_DEST_RANDOM), no object size.
        if(dest>=kLocalNpcDestDestFirst&&dest<=kLocalNpcDestDestLast) {
            static constexpr float angles[10]={0.f,3.14159265f,-3.14159265f/2,3.14159265f/2,-3.14159265f/4,-3*3.14159265f/4,3*3.14159265f/4,3.14159265f/4,0.f,0.f};
            const unsigned i=dest-kLocalNpcDestDestFirst;float angle=angles[i],dist=radius;
            if(i==8){angle=float(meleeRoll(6283))/1000.f;dist=radius*float(meleeRoll(1000))/1000.f;}
            else if(i==9)angle=float(meleeRoll(6283))/1000.f;
            float tx=n.x+dist*std::cos(n.orientation+angle),ty=n.y+dist*std::sin(n.orientation+angle);
            if(!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+1,tx,ty,n.z+1,false)){tx=n.x;ty=n.y;}
            x=tx;y=ty;z=groundZ(n.mapId,x,y,z);return; // 4.1869 CheckCollisionAndGetValidCoords' ground height
        }
        // P14 the nearest enemy player's spot (targetPlayer; none: the caster's - Spell::CheckDst), then
        // SelectImplicitDestDestTargets' DEST_DEST_RANDOM: MovePosition by radius x rand_norm at a random angle.
        if(dest==kLocalNpcDestNearestPlayerRandom) {
            const float bx=targetPlayer?targetPlayer->x:n.x,by=targetPlayer?targetPlayer->y:n.y,bz=targetPlayer?targetPlayer->z:n.z;
            const float angle=float(meleeRoll(6283))/1000.f,dist=radius*float(meleeRoll(1000))/1000.f;
            float tx=bx+dist*std::cos(n.orientation+angle),ty=by+dist*std::sin(n.orientation+angle);
            if(dist>0&&!collision.isInLineOfSight(n.mapId,bx,by,bz+1,tx,ty,bz+1,false)){tx=bx;ty=by;}
            x=tx;y=ty;z=dist>0?groundZ(n.mapId,tx,ty,bz):bz;return;
        }
        if(localNpcDestTargetRelative(dest)) {
            float bx=n.x,by=n.y,bz=n.z,bo=n.orientation;
            if(targetPlayer){bx=targetPlayer->x;by=targetPlayer->y;bz=targetPlayer->z;bo=targetPlayer->orientation;}
            else if(targetNpc){bx=targetNpc->x;by=targetNpc->y;bz=targetNpc->z;bo=targetNpc->orientation;}
            float angle=localNpcDestTargetAngle(dest),dist=radius; // 4.1965 the diagonals too
            switch(dest){case kLocalNpcDestTargetRandom:angle=float(meleeRoll(6283))/1000.f;dist=radius*float(meleeRoll(1000))/1000.f;break;
                case kLocalNpcDestTargetRadius:angle=float(meleeRoll(6283))/1000.f;break;default:break;}
            float tx=bx+dist*std::cos(bo+angle),ty=by+dist*std::sin(bo+angle);
            if(!collision.isInLineOfSight(n.mapId,bx,by,bz+1,tx,ty,bz+1,false)){tx=bx;ty=by;}
            x=tx;y=ty;z=groundZ(n.mapId,tx,ty,bz);o=bo;return; // 4.1869 MovePositionToFirstCollision's ground height
        }
        if(dest==kLocalNpcDestCaster)return;
        // TARGET_DEST_NEARBY_ENTRY: the nearest named creature's spot (none:
        // the caster's; the summon checks the search first).
        if(dest==kLocalNpcDestNearbyEntry){if(d)npcNearbyEntryDest(n,*d,x,y,z,o);return;}
        // spell_gen_random_target32: GetNearPosition(radius, a random
        // angle) - MovePosition keeps no object size and checks no collision.
        if(dest==kLocalNpcDestNear) {
            const float angle=n.orientation+float(meleeRoll(6283))/1000.f;
            x=n.x+radius*std::cos(angle);y=n.y+radius*std::sin(angle);return;
        }
        const float reach=localCreatureCombatReach(content->npc(n.entry));
        float dist=radius,angle=0.f;
        switch(dest) {
            case kLocalNpcDestSummon:dist=2.f;angle=3.14159265f/4;break;
            case kLocalNpcDestFront:angle=0;break;case kLocalNpcDestBack:angle=3.14159265f;break;
            case kLocalNpcDestRight:angle=-3.14159265f/2;break;case kLocalNpcDestLeft:angle=3.14159265f/2;break;
            case kLocalNpcDestFrontRight:angle=-3.14159265f/4;if(radius<=0)dist=3.f;break;
            case kLocalNpcDestBackRight:angle=-3*3.14159265f/4;if(radius<=0)dist=3.f;break;
            case kLocalNpcDestBackLeft:angle=3*3.14159265f/4;if(radius<=0)dist=3.f;break;
            case kLocalNpcDestFrontLeft:angle=3.14159265f/4;if(radius<=0)dist=3.f;break;
            case kLocalNpcDestRandom:angle=float(meleeRoll(6283))/1000.f;if(dist>reach)dist=reach+(dist-reach)*float(meleeRoll(1000))/1000.f;break;
            case kLocalNpcDestRadius:angle=float(meleeRoll(6283))/1000.f;break;
            default:break;
        }
        if(dist<reach)dist=reach;
        const float direction=n.orientation+angle;
        float tx=n.x+dist*std::cos(direction),ty=n.y+dist*std::sin(direction);
        // MovePositionToFirstCollision: an obstructed line keeps the caster's spot.
        if(!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+1,tx,ty,n.z+1,false)){tx=n.x;ty=n.y;}
        x=tx;y=ty;
        // CheckCollisionAndGetValidCoords takes the destination's ground height (Map::GetHeight); unknown: unchanged.
        z=groundZ(n.mapId,x,y,z);
    }
    /// 3.29 Spell::SelectImplicitNearbyTargets for TARGET_DEST_NEARBY_ENTRY: the
    /// nearest living creature its SPELL_IMPLICIT_TARGET rows name (2D, below
    /// the spell's maximum range: localNpcEntryDest), its position and facing.
    bool npcNearbyEntryDest(const LocalRealmNpc& n,const LocalSpellDefinition& d,float& x,float& y,float& z,float& o) {
        const LocalNpcEntryHitDummy* e=nullptr;
        for(uint32_t k=0;k<3&&!e;++k)e=localNpcEntryDest(d.npcCasterPartOf?d.npcCasterPartOf:d.id,k);
        if(!e)return false;
        const LocalRealmNpc* best=nullptr;float bestDist=e->yards;
        for(const auto& m:npcs) {
            if(m.dead||!m.health||m.npcDespawned||m.mapId!=n.mapId||m.instanceId!=n.instanceId||m.scriptActorId||
               std::find(e->entries.begin(),e->entries.end(),m.entry)==e->entries.end())continue;
            const float dist=std::hypot(m.x-n.x,m.y-n.y);
            if(dist<bestDist){bestDist=dist;best=&m;}
        }
        if(!best)return false;
        x=best->x;y=best->y;z=best->z;o=best->orientation;
        return true;
    }
    /// R6 F8 the character's TARGET_DEST_NEARBY_ENTRY (Spell::SelectImplicitNearbyTargets from the character: the nearest creature of the implicit-
    /// target rows' entries within the range, its spot) - the bomber pilots' Summon Infra-Green Bomber 59552 (the Infra-Green Flight Master 31690).
    bool playerNearbyEntryDest(const LocalRealmPlayer& p,const LocalSpellDefinition& d,float& x,float& y,float& z,float& o) {
        const LocalNpcEntryHitDummy* e=nullptr;
        for(uint32_t k=0;k<3&&!e;++k)e=localNpcEntryDest(d.npcCasterPartOf?d.npcCasterPartOf:d.id,k);
        if(!e)return false;
        const LocalRealmNpc* best=nullptr;float bestDist=e->yards;
        for(const auto& m:npcs) {
            if(m.dead||!m.health||m.npcDespawned||m.mapId!=p.mapId||m.instanceId!=p.instanceId||m.scriptActorId||
               std::find(e->entries.begin(),e->entries.end(),m.entry)==e->entries.end())continue;
            const float dist=std::hypot(m.x-p.x,m.y-p.y);
            if(dist<bestDist){bestDist=dist;best=&m;}
        }
        if(!best)return false;
        x=best->x;y=best->y;z=best->z;o=best->orientation;
        return true;
    }
    /// Unit::GetRandomPoint within `range` of (x, y, z) - a random angle and distance.
    void npcRandomPoint(float cx,float cy,float cz,float range,float& x,float& y,float& z) {
        const float angle=float(meleeRoll(6283))/1000.f,dist=range*std::sqrt(float(meleeRoll(1000))/1000.f);
        x=cx+dist*std::cos(angle);y=cy+dist*std::sin(angle);z=cz;
    }
    /// 4.1869 WorldObject::GetRandomPoint on a known map: the point then UpdateGroundPositionZ ("update to LOS height if
    /// available") - Map::GetHeight from the host's scene or the client's map data (groundZ); where neither knows the
    /// spot the source height stays, as before.
    void npcRandomPoint(uint32_t mapId,float cx,float cy,float cz,float range,float& x,float& y,float& z) {
        npcRandomPoint(cx,cy,cz,range,x,y,z);
        z=groundZ(mapId,x,y,z);
    }
    /// 4.1499 Unit::GetGuardianPet: the creature's controllable guardian while it is in the world (a dead one stays the pet
    /// - EffectHealthLeech then skips it - until its unsummon clears the slot, Unit::SetMinion(false)).
    LocalRealmNpc* npcGuardianPetOf(const LocalRealmNpc& n) {
        if(!n.npcGuardianPet)return nullptr;
        auto* pet=npc(n.npcGuardianPet);
        if(!pet||pet->npcUnsummoned||pet->npcDespawned||pet->npcSummoner!=n.guid)return nullptr;
        return pet;
    }
    /// 4.1499 Unit::SetMinion(apply) for a controllable guardian (Guardian::Guardian: SUMMON_TYPE_PET or SUMMON_CATEGORY_PET):
    /// one pet - an earlier pet of another entry is unsummoned and the new one takes the slot; one of the same entry keeps it.
    void npcSetGuardianPet(LocalRealmNpc& n,LocalRealmNpc& summon,const std::vector<LocalRealmPlayer*>& players) {
        if(auto* old=npcGuardianPetOf(n)) {
            if(old==&summon||old->entry==summon.entry)return;
            npcUnsummon(*old,players);
        }
        n.npcGuardianPet=summon.guid;
    }
    /// Spell::EffectSummonType for a creature caster at impact: the summons at
    /// the destination (the first exactly there, the rest at random points
    /// within the radius), ally / pet ones with the summoner's faction.
    void npcSpellSummon(LocalRealmNpc& n,const LocalSpellDefinition& d,uint64_t primaryGuid,const std::vector<LocalRealmPlayer*>& players) {
        if(!d.npcSummonEntry)return; // a dead caster's triggered DEATH cast summons as well
        float x,y,z,o;
        // 3.29: a TARGET_DEST_NEARBY_ENTRY search that finds nothing fails the cast.
        if(d.npcSummonDest==kLocalNpcDestNearbyEntry&&!npcNearbyEntryDest(n,d,x,y,z,o)) {
            LOG_INFO("[LOCAL_NPC_SPELL] summon npc=",n.guid," spell=",d.id," reason=no-nearby-entry");return;
        }
        npcDestPosition(n,d.npcSummonDest,d.npcSummonRadius,player(primaryGuid,players),npc(primaryGuid),x,y,z,o,&d);
        // F3 a point trigger's summon (TARGET_DEST_DEST behind the missile's destination): the point, not the explicit target's spot.
        if(npcAreaPointSet&&d.npcSummonDest==kLocalNpcDestTarget){x=npcAreaPointX;y=npcAreaPointY;z=npcAreaPointZ;}
        // a script's raised destination (localSummonDestLift: the Summon Frost Wyrm 20 yd, P14 Rain of Darkness 15 yd).
        z+=localSummonDestLift(d.id);
        const uint8_t type=d.durationMs?kLocalSummonTimed:kLocalSummonDead;
        // 2.75: a count rolled per cast (Spell::EffectSummonType's damage).
        uint32_t total=std::max<uint8_t>(1,d.npcSummonCount);
        if(d.npcSummonCountMax>total)total+=meleeRoll(d.npcSummonCountMax-total);
        for(uint32_t count=0;count<total;++count) {
            float sx=x,sy=y,sz=z;
            if(count)npcRandomPoint(n.mapId,x,y,z,d.npcSummonRadius,sx,sy,sz); // 4.1869 on the ground
            auto* summon=npcSummon(n,d.npcSummonEntry,sx,sy,sz,n.orientation,type,d.durationMs,d.id,d.npcSummonOwnerFaction,players);
            if(!summon)break;
            // SUMMON_TYPE_TOTEM: Spell::EffectSummonType's damage override
            // sets the totem's max and current health.
            if(d.npcSummonHealth){summon->maxHealth=d.npcSummonHealth;summon->health=d.npcSummonHealth;}
            if(d.npcSummonCategory==kLocalSummonCategoryPet||d.npcSummonType==kLocalSummonTypePet)npcSetGuardianPet(n,*summon,players);
        }
        // P14 the further SUMMON effects (npcExtraSummon*): Spell::EffectSummonType of each, its entry at its own destination
        // (m_destTargets per effect) with the first one's properties - Minions of Malathrom 3537, Hukku's Guardians 12790,
        // Summon Embers 10869 (front left, front right, the caster).
        for(uint8_t e=0;e<d.npcExtraSummonCount;++e) {
            float ex,ey,ez,eo;
            npcDestPosition(n,d.npcExtraSummonDest[e],d.npcExtraSummonRadius[e],player(primaryGuid,players),npc(primaryGuid),ex,ey,ez,eo,&d);
            ez+=localSummonDestLift(d.id);
            auto* summon=npcSummon(n,d.npcExtraSummonEntry[e],ex,ey,ez,n.orientation,type,d.durationMs,d.id,d.npcSummonOwnerFaction,players);
            if(!summon)break;
            if(d.npcSummonHealth){summon->maxHealth=d.npcSummonHealth;summon->health=d.npcSummonHealth;}
            if(d.npcSummonCategory==kLocalSummonCategoryPet||d.npcSummonType==kLocalSummonTypePet)npcSetGuardianPet(n,*summon,players);
        }
    }
    /// 4.1150 Spell::EffectSummonType cast by a character (a SmartAI row's
    /// INVOKER_CAST): the summons at its spot, its summon spot or a random
    /// point around it (SelectImplicitCasterDestTargets, the character's
    /// combat reach), summoned by it - the summon's IsSummonedBy rows.
    void playerSpellSummon(LocalRealmPlayer& p,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players,const float* at=nullptr,
                           float atFacing=0.f) {
        // P14 F7r5 SUMMON_TYPE_MINIPET (SummonProperties type 5; the generator's COMPANION_SUMMON_SPELLS: Warden Nork's 45963): Spell::EffectSummonType's
        // MINIPET case - the character's companion that follows it, not a wild summon (summonCompanion; a second cast of the same entry dismisses it).
        // GERATEN: placed at the companion's near point beside the character, not at the spell_target_position destination of 45963.
        if(d.npcSummonType==5){summonCompanion(p,d.npcSummonEntry,d.id,players,d.indefiniteDuration?0u:uint32_t(d.durationMs));return;}
        const uint8_t dest=d.npcSummonDest;
        // or a direction from the character at the effect radius (TARGET_DEST_CASTER_FRONT .. FRONT_LEFT).
        const bool direction=dest>=kLocalNpcDestFront&&dest<=kLocalNpcDestFrontLeft;
        // or TARGET_DEST_DEST_* with no destination yet: SelectImplicitDestDestTargets from the character's spot,
        // the radius in the direction (a random share for DEST_DEST_RANDOM), no object size (Summon High Abbot 48757).
        const bool destDest=dest>=kLocalNpcDestDestFirst&&dest<=kLocalNpcDestDestLast;
        // or beside the explicit target (`at`, facing atFacing): a forced cast's forcing creature (TARGET_DEST_TARGET_*).
        const bool targetSide=localNpcDestTargetRelative(dest);
        if(dest!=kLocalNpcDestCaster&&dest!=kLocalNpcDestSummon&&dest!=kLocalNpcDestRandom&&dest!=kLocalNpcDestRadius&&dest!=kLocalNpcDestTarget&&
           dest!=kLocalNpcDestDb&&dest!=kLocalNpcDestNearbyEntry&&!direction&&!destDest&&!targetSide)return;
        if(targetSide&&!at)return;
        if(dest==kLocalNpcDestDb&&(!d.npcDestDb||d.npcDestDbMap!=p.mapId))return; // 4.1181 spell_target_position on another map
        if(dest==kLocalNpcDestTarget&&!at)return; // 4.1151 the explicit target's spot
        constexpr float reach=1.5f; // DEFAULT_PLAYER_COMBAT_REACH
        float x=p.x,y=p.y,z=p.z;
        float facing=p.orientation;
        if(dest==kLocalNpcDestTarget){x=at[0];y=at[1];z=at[2];}
        else if(dest==kLocalNpcDestNearbyEntry){if(!playerNearbyEntryDest(p,d,x,y,z,facing))return;} // R6 F8 none in range: the cast fails
        else if(targetSide) {
            // SelectImplicitTargetDestTargets: the effect radius in the direction from the target (MovePositionToFirstCollision).
            float angle=localNpcDestTargetAngle(dest),dist=d.npcSummonRadius;
            if(dest==kLocalNpcDestTargetRandom){angle=float(meleeRoll(6283))/1000.f;dist*=float(meleeRoll(1000))/1000.f;}
            else if(dest==kLocalNpcDestTargetRadius)angle=float(meleeRoll(6283))/1000.f;
            x=at[0];y=at[1];z=at[2];facing=atFacing;
            const float tx=at[0]+dist*std::cos(atFacing+angle),ty=at[1]+dist*std::sin(atFacing+angle);
            if(collision.isInLineOfSight(p.mapId,at[0],at[1],at[2]+1,tx,ty,at[2]+1,false)){x=tx;y=ty;}
        }
        else if(dest==kLocalNpcDestDb){x=d.npcDestDbX;y=d.npcDestDbY;z=d.npcDestDbZ;facing=d.npcDestDbO;}
        else if(destDest) {
            static constexpr float angles[10]={0.f,3.14159265f,-3.14159265f/2,3.14159265f/2,-3.14159265f/4,-3*3.14159265f/4,3*3.14159265f/4,3.14159265f/4,0.f,0.f};
            const unsigned i=dest-kLocalNpcDestDestFirst;float angle=angles[i],dist=d.npcSummonRadius;
            if(i==8){angle=float(meleeRoll(6283))/1000.f;dist*=float(meleeRoll(1000))/1000.f;}
            else if(i==9)angle=float(meleeRoll(6283))/1000.f;
            const float tx=p.x+dist*std::cos(p.orientation+angle),ty=p.y+dist*std::sin(p.orientation+angle);
            if(collision.isInLineOfSight(p.mapId,p.x,p.y,p.z+1,tx,ty,p.z+1,false)){x=tx;y=ty;}
        }
        else if(dest!=kLocalNpcDestCaster) {
            float dist=d.npcSummonRadius,angle=float(meleeRoll(6283))/1000.f;
            if(dest==kLocalNpcDestSummon){dist=2.f;angle=3.14159265f/4;}
            else if(direction) {
                // SpellImplicitTargetInfo::CalcDirectionAngle; a diagonal one without a radius at DefaultTotemDistance (3).
                constexpr float pi=3.14159265f;
                static constexpr float angles[]={0.f,pi,-pi/2,pi/2,-pi/4,-3*pi/4,3*pi/4,pi/4};
                angle=angles[dest-kLocalNpcDestFront];
                if(dest>=kLocalNpcDestFrontRight&&dist<=0.f)dist=3.f;
            }
            else if(dest==kLocalNpcDestRandom&&dist>reach)dist=reach+(dist-reach)*float(meleeRoll(1000))/1000.f;
            if(dist<reach)dist=reach;
            const float tx=p.x+dist*std::cos(p.orientation+angle),ty=p.y+dist*std::sin(p.orientation+angle);
            if(collision.isInLineOfSight(p.mapId,p.x,p.y,p.z+1,tx,ty,p.z+1,false)){x=tx;y=ty;}
        }
        const uint8_t type=d.durationMs?kLocalSummonTimed:kLocalSummonDead;
        uint32_t total=std::max<uint8_t>(1,d.npcSummonCount);
        if(d.npcSummonCountMax>total)total+=meleeRoll(d.npcSummonCountMax-total);
        const uint32_t faction=d.npcSummonOwnerFaction?playerFactionId(p):0u;
        for(uint32_t count=0;count<total;++count) {
            float sx=x,sy=y,sz=z;
            if(count)npcRandomPoint(p.mapId,x,y,z,d.npcSummonRadius,sx,sy,sz); // 4.1869 on the ground
            auto* summon=npcSummonAt(p.mapId,p.instanceId,p.guid,d.npcSummonEntry,sx,sy,sz,facing,type,d.durationMs,d.id,players,p.guid,faction!=0,faction);
            if(!summon)break;
            if(d.npcSummonHealth){summon->maxHealth=d.npcSummonHealth;summon->health=d.npcSummonHealth;}
            if(d.npcSummonPersonal)summon->npcPrivateOwner=p.guid; // 4.1766 SUMMON_PROP_FLAG_PERSONAL_SPAWN: SetPrivateObjectOwner(caster)
            const uint64_t summonGuid=summon->guid;
            smartFireEvents(*summon,kLocalSmartEventJustSummoned,p.guid,players);
            // SUMMON_CATEGORY_VEHICLE: Spell::EffectSummonType has the original caster cast the ride spell
            // at the summon (the vehicle taxis a gossip or quest gives: the Valgarde Gryphon, the Iron Rune Construct).
            if(d.npcSummonCategory==4&&!count)pendingVehicleBoards.push_back({p.guid,summonGuid});
        }
    }
    std::vector<std::pair<uint64_t,uint64_t>> pendingVehicleBoards; // 4.1289 (rider, summoned vehicle)
    // P14 a script's boarding of a given seat (Load into Catapult: the Demolisher's catapult seat 3) and a passenger thrown
    // from its seat to a point (Throw Passenger), settled with the other rides (settlePendingScriptKills).
    struct PendingSeatBoard { uint64_t rider=0, hull=0; uint8_t seat=0; uint32_t marker=0; };
    std::vector<PendingSeatBoard> pendingVehicleSeatBoards;
    struct PendingVehicleThrow { uint64_t rider=0, hull=0; float x=0, y=0, z=0; };
    std::vector<PendingVehicleThrow> pendingVehicleThrows;
    // P14 the hulls carrying a seat marker (Passenger Loaded) while the marked seat's character rides it: hull, seat, marker.
    struct SeatMarker { uint64_t hull=0; uint8_t seat=0; uint32_t marker=0; };
    std::vector<SeatMarker> vehicleSeatMarkers;
    // P14 a vehicle's OBS_MOD_HEALTH on a passenger (the Salvaged Chopper's First Aid Kit): the character it landed on keeps it
    // (leaving the seat ends nothing), amountPct of its maximum health each interval for the duration.
    struct VehiclePassengerHeal { uint64_t hull=0, target=0; uint32_t spell=0, remainingMs=0, nextMs=0, intervalMs=0, amountPct=0; };
    std::vector<VehiclePassengerHeal> vehiclePassengerHeals;
    // the quest tames in progress (the Taming Rods' dummy aura on the beast): user, beast, time left, quest, charm.
    struct PendingTame { uint64_t player=0, beast=0; uint32_t remainingMs=0, quest=0, charmMs=0; };
    std::vector<PendingTame> pendingTames;
    bool questTameBusy(uint64_t beast) {
        if(std::any_of(pendingTames.begin(),pendingTames.end(),[&](const auto& t){return t.beast==beast;}))return true;
        const auto* m=npc(beast);return m&&m->npcTamed;
    }
    /// AuraEffect::HandleAuraDummy at the dummy's removal: with user and beast alive the final spell - its quest event
    /// (EffectQuestComplete) and MOD_CHARM (spell_hun_taming_the_beast: threat and combat end; the beast follows its
    /// charmer and despawns as the charm ends).
    bool tickQuestTames(uint32_t ms,const std::vector<LocalRealmPlayer*>& players) {
        bool changed=false;
        for(auto it=pendingTames.begin();it!=pendingTames.end();) {
            auto* p=player(it->player,players);auto* m=npc(it->beast);
            if(!p||!m||p->dead||!p->health||m->dead||!m->health||m->npcDespawned||m->mapId!=p->mapId||m->instanceId!=p->instanceId) {
                LOG_INFO("[LOCAL_ITEM_USE] tame broken player=",it->player," beast=",it->beast);it=pendingTames.erase(it);changed=true;continue;
            }
            if(it->remainingMs>ms){it->remainingMs-=ms;++it;continue;}
            pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|it->quest,0,1});
            npcCancelChannelOrCast(*m);m->targetGuid=0;m->threat={};m->talkEngaged=false;m->smartCombatStopped=true;
            m->npcTamed=true;
            if(const uint32_t f=playerFactionId(*p))m->npcFactionOverride=f;
            smartSetFollow(*m,p->guid,2.1f,3.14159265f/2,0,0,0,false);
            m->npcDespawnPending=true;m->npcDespawnDelayMs=std::max<uint32_t>(1,it->charmMs);m->npcDespawnRespawnSeconds=0;
            LOG_INFO("[LOCAL_ITEM_USE] tamed player=",p->guid," beast=",m->guid," quest=",it->quest);
            it=pendingTames.erase(it);changed=true;
        }
        return changed;
    }
    std::vector<uint64_t> pendingVehicleEjects; // 4.1291 the vehicles whose character riders leave (settlePendingScriptKills)
    // a vehicle quest ability's periodic trigger the creature hears (localVehicleHeard): the aura on the creature
    // ticks once its first period has passed (AuraEffect::CalculatePeriodic), the hull casting the trigger
    // (NeedsToBeTriggeredByCaster) and the creature's SmartAI hearing the hull's charmer then.
    struct PendingVehicleHeard { uint64_t hull=0,target=0,driver=0; uint32_t spell=0,remainingMs=0; };
    std::vector<PendingVehicleHeard> pendingVehicleHeards;
    /// 4.1571 spell_gen_eject_passenger: `vehicle->GetPassenger(seat)->ExitVehicle()` on the caster's own kit. Unit::_ExitVehicle -
    /// an accessory (UNIT_MASK_ACCESSORY, the minion rows) leaving for any reason but its vehicle's death is unsummoned
    /// (UnSummon(2s), at once here, as updateVehicleRiders does); any other passenger stays, here at the vehicle's own position
    /// (the reference's exit spline moves it to the vehicle base, or to the seat's exit parameters). Not carried: a character
    /// in that seat - none of the hulls that cast these spells is boardable.
    void ejectPassengerSeat(const LocalRealmNpc& hull,uint8_t seat,const std::vector<LocalRealmPlayer*>& players) {
        for(auto it=vehicleRiders.begin();it!=vehicleRiders.end();++it) {
            if(it->vehicle!=hull.guid||it->seat!=seat)continue;
            const auto r=*it;vehicleRiders.erase(it);
            if(auto* rider=npc(r.rider);rider&&!rider->dead) {
                if(r.minion){if(rider->npcSummonType)npcUnsummon(*rider,players);}
                else{rider->x=hull.x;rider->y=hull.y;rider->z=hull.z;rider->homeX=hull.x;rider->homeY=hull.y;rider->homeZ=hull.z;}
            }
            LOG_INFO("[LOCAL_VEHICLE] eject seat vehicle=",hull.guid," seat=",unsigned(seat)," rider=",r.rider," minion=",r.minion?1:0);
            return;
        }
    }
    void ejectAllPassengers(const LocalRealmNpc& hull) {
        std::erase_if(vehicleRiders,[&](const VehicleRider& v){return v.vehicle==hull.guid;});
        if(pendingVehicleEjects.size()<64&&std::find(pendingVehicleEjects.begin(),pendingVehicleEjects.end(),hull.guid)==pendingVehicleEjects.end())
            pendingVehicleEjects.push_back(hull.guid);
    }
    // ------------------------------------------------------------- 4.1162 event scripts
    /// Map::ScriptsStart(sEventScripts, event, source, target): each row of the
    /// event after its delay (seconds), source and target kept by their guids.
    struct PendingEventStep { const LocalEventScriptStep* step=nullptr; uint32_t remainingMs=0; uint64_t source=0,target=0; uint32_t mapId=0,instanceId=0;
        bool objectTarget=false; float tx=0,ty=0,tz=0; }; // 4.1164 a game object the target (goober / chest event)
    std::vector<PendingEventStep> pendingEventSteps;
    std::map<std::pair<uint32_t,uint32_t>,uint64_t> eventRespawnedObjects; // 4.1165 (instance, spawn guid) -> the object it stands as
    /// 4.1389 SMART_ACTION_RESPAWN_TARGET at a world gameobject spawn not spawned by default (local_smart_respawn_objects):
    /// GameObject::SetRespawnTime(goRespawnTime) and Respawn - it appears at its spawn for that many seconds (at least 5,
    /// as the event respawns), once while it stands. The Wooden Outhouse's Goodsteel Ledger.
    void smartWorldObjectRespawn(uint32_t mapId,uint32_t instanceId,uint32_t guid,uint32_t seconds,const std::vector<LocalRealmPlayer*>& players) {
        struct Row{uint32_t guid,entry,map;float x,y,z,o;};
        static constexpr Row rows[]={
#include "game/local_smart_respawn_objects_generated.inc"
        };
        const auto* end=std::end(rows);
        const auto* row=std::lower_bound(std::begin(rows),end,guid,[](const Row& a,uint32_t g){return a.guid<g;});
        if(row==end||row->guid!=guid||row->map!=mapId)return;
        const auto key=std::make_pair(instanceId,guid);
        if(const auto it=eventRespawnedObjects.find(key);it!=eventRespawnedObjects.end()&&transientObject(it->second))return; // isSpawned
        const ObjectSummoner by{0,0,mapId,instanceId,0};
        if(auto* placed=placeObject(by,row->entry,row->x,row->y,row->z,row->o,std::max(5u,seconds)*1000u,false,0,0,players)) {
            eventRespawnedObjects[key]=placed->guid;
            LOG_INFO("[LOCAL_SMART] respawn world object guid=",guid," entry=",row->entry," seconds=",std::max(5u,seconds));
        }
    }
    bool startEventScript(uint32_t event,uint64_t source,uint64_t target,uint32_t mapId,uint32_t instanceId,const std::vector<LocalRealmPlayer*>& players,
                          const LocalGameObject* objectTarget=nullptr) {
        // InstanceScript::ProcessEvent of an admitted instance script (the spell's SEND_EVENT reaches it besides the
        // event_scripts rows): Blackrock Spire's EVENT_UROK_DOOMHOWL (Omokk's Head at Urok's Tribute Pile).
        if(instanceId&&mapId==BlackrockSpireInstance::kMap&&event==kBrsEventUrok&&localInstancePort(mapId)){blackrockSpireProcessEvent(instanceId,event);return true;}
        // P15 and Magisters' Terrace's EVENT_SPAWN_KALECGOS (the Scrying Orb's camera event).
        if(instanceId&&mapId==MagistersTerraceInstance::kMap&&event==MagistersTerraceInstance::kEventSpawnKalecgos&&localInstancePort(mapId)){magistersTerraceProcessEvent(instanceId,event);return true;}
        const auto rows=localEventScript(event);
        if(rows.first==rows.second)return false;
        LOG_INFO("[LOCAL_EVENT] start event=",event," source=",source," target=",target);
        for(const auto* s=rows.first;s!=rows.second;++s)if(pendingEventSteps.size()<256)pendingEventSteps.push_back({s,s->delayS*1000u,source,target,mapId,instanceId,objectTarget!=nullptr,
            objectTarget?objectTarget->x:0.f,objectTarget?objectTarget->y:0.f,objectTarget?objectTarget->z:0.f});
        tickEventScripts(0,players); // the rows of no delay at once (ScriptsStart's immedScript)
        return true;
    }
    bool tickEventScripts(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(pendingEventSteps.empty())return false;
        std::vector<PendingEventStep> due;
        for(auto it=pendingEventSteps.begin();it!=pendingEventSteps.end();) {
            if(it->remainingMs>elapsedMs){it->remainingMs-=elapsedMs;++it;continue;}
            due.push_back(*it);it=pendingEventSteps.erase(it);
        }
        for(const auto& d:due)runEventStep(d,players);
        return !due.empty();
    }
    void runEventStep(const PendingEventStep& d,const std::vector<LocalRealmPlayer*>& players) {
        const auto& s=*d.step;
        auto* sourcePlayer=player(d.source,players);auto* sourceNpc=sourcePlayer?nullptr:npc(d.source);
        auto* targetPlayer=player(d.target,players);auto* targetNpc=targetPlayer?nullptr:npc(d.target);
        switch(s.command) {
            case kLocalEventCommandSummon:{
                // _GetScriptWorldObject(source): the summoner must still be there.
                if(!sourcePlayer&&!sourceNpc)break;
                // CheckIfExists: a living creature of the entry within 60 yd of the point stops it.
                if(s.dataint&&std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& m){return m.entry==s.datalong&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&
                    m.mapId==d.mapId&&m.instanceId==d.instanceId&&distance2(m.x,m.y,m.z,s.x,s.y,s.z)<=60.f*60.f;}))break;
                // WorldObject::SummonCreature(TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, the despawn time) by the source.
                auto* made=npcSummonAt(d.mapId,d.instanceId,d.source,s.datalong,s.x,s.y,s.z,s.o,kLocalSummonTimedOrDead,s.datalong2,0,players,d.source);
                if(!made)break;
                const uint64_t guid=made->guid;
                if(sourceNpc&&sourceNpc->smartSummons.size()<64){sourceNpc->smartSummons.push_back(guid);smartFireEvents(*sourceNpc,kLocalSmartEventSummonedUnit,guid,players);}
                if(auto* summon=npc(guid))smartFireEvents(*summon,kLocalSmartEventJustSummoned,d.source,players); // IsSummonedBy
                break;}
            case kLocalEventCommandKillCredit:{
                // _GetScriptPlayerSourceOrTarget: the source player, else the target one.
                auto* p=sourcePlayer?sourcePlayer:targetPlayer;if(!p)break;
                if(!(s.datalong2&1u)){npcKillCredit(*p,s.datalong);break;}
                // RewardPlayerAndGroupAtEvent: the living party members within the group reward distance.
                const auto group=partyOf(p->guid);
                for(auto* member:players)if(member&&(member==p||(group&&partyOf(member->guid)==group&&!member->dead&&member->mapId==p->mapId&&
                    member->instanceId==p->instanceId&&distance2(member->x,member->y,member->z,p->x,p->y,p->z)<=74.f*74.f)))npcKillCredit(*member,s.datalong);
                break;}
            case kLocalEventCommandQuestExplored:{
                // The target player and the source as the other object, else the source player and the target.
                LocalRealmPlayer* p=targetPlayer;const LocalRealmPlayer* otherPlayer=nullptr;const LocalRealmNpc* otherNpc=nullptr;
                if(p){otherPlayer=sourcePlayer;otherNpc=sourceNpc;}
                else{p=sourcePlayer;otherPlayer=targetPlayer;otherNpc=targetNpc;}
                const bool object=p==sourcePlayer&&!otherPlayer&&!otherNpc&&d.objectTarget; // the goober / chest itself
                if(!p||(!otherPlayer&&!otherNpc&&!object))break;
                const float ox=object?d.tx:otherNpc?otherNpc->x:otherPlayer->x,oy=object?d.ty:otherNpc?otherNpc->y:otherPlayer->y,oz=object?d.tz:otherNpc?otherNpc->z:otherPlayer->z;
                const bool alive=!otherNpc||!otherNpc->dead;
                const bool near=!s.datalong2||distance2(ox,oy,oz,p->x,p->y,p->z)<=float(s.datalong2)*float(s.datalong2);
                if(!alive||!near){gossipFailQuest(*p,s.datalong);break;}
                // GroupEventHappens: the party members at the group reward distance of the object.
                const auto group=partyOf(p->guid);
                for(auto* member:players)if(member&&(member==p||(group&&partyOf(member->guid)==group&&member->mapId==p->mapId&&member->instanceId==p->instanceId&&
                    distance2(member->x,member->y,member->z,ox,oy,oz)<=74.f*74.f)))
                    pendingScriptCommits.push_back({member->guid,kLocalPendingQuestEvent|(s.datalong&~kLocalPendingQuestEvent),0,1});
                break;}
            case kLocalEventCommandRespawnGameObject:{
                // 4.1165 _FindGameObject(source, guid) in the source's map: a spawn not spawned
                // (spawned by its script) appears for its seconds (SetRespawnTime, AddToMap).
                if((!sourcePlayer&&!sourceNpc)||s.map!=d.mapId)break;
                const auto key=std::make_pair(d.instanceId,s.datalong);
                if(const auto it=eventRespawnedObjects.find(key);it!=eventRespawnedObjects.end()&&transientObject(it->second))break; // isSpawned
                const ObjectSummoner by{0,0,d.mapId,d.instanceId,0};
                if(auto* placed=placeObject(by,s.dataint,s.x,s.y,s.z,s.o,s.datalong2*1000u,false,0,0,players))eventRespawnedObjects[key]=placed->guid;
                break;}
            case kLocalEventCommandRemoveAura:{
                // SCRIPT_COMMAND_REMOVE_AURA: Unit::RemoveAurasDueToSpell(datalong) on the target, or the source with
                // SF_REMOVEAURA_REVERSE (datalong2 1) - the creature's buffs, or the character's phase, periodic and stat auras
                // of the spell (as SmartAI's REMOVEAURASFROMSPELL).
                const bool reverse=(s.datalong2&1u)!=0;
                auto* p=reverse?sourcePlayer:targetPlayer;auto* m=reverse?sourceNpc:targetNpc;
                if(m)npcEraseBuffs(*m,[&](const auto& b){return b.spellId==s.datalong;});
                if(p) {
                    removePlayerPhaseAura(*p,s.datalong);
                    std::erase_if(npcPeriodic,[&](const auto& a){const bool gone=a.target==p->guid&&a.spell==s.datalong;if(gone){npcControlEnded(a,p);npcAuraRemoved(a);}return gone;});
                    if(std::erase_if(p->statAuras,[&](const LocalStatAura& a){return a.spellId==s.datalong;}))stats(*p,*content,false);
                }
                break;}
            default:break;
        }
    }
    // ------------------------------------------------------------- ground effects
    /// The dynamic object of a persistent area aura at impact.
    void npcSpellGroundEffect(LocalRealmNpc& n,const LocalSpellDefinition& d,uint64_t primaryGuid,const std::vector<LocalRealmPlayer*>& players) {
        if(!d.npcGroundAura||!d.durationMs||npcGroundEffects.size()>=kLocalMaxNpcGroundEffects)return;
        NpcGroundEffect gnd;gnd.id=nextNpcGroundEffectId++;if(!nextNpcGroundEffectId)nextNpcGroundEffectId=1;
        if(d.npcGroundValueSet)gnd.value=int32_t(d.periodicDamage); // P14 F2r6
        gnd.caster=n.guid;gnd.spellId=d.id;gnd.mapId=n.mapId;gnd.instanceId=n.instanceId;gnd.remainingMs=d.durationMs;gnd.radius=d.npcGroundRadius;
        float o;npcDestPosition(n,d.npcGroundDest,d.npcGroundRadius,player(primaryGuid,players),npc(primaryGuid),gnd.x,gnd.y,gnd.z,o,&d);
        npcGroundEffects.push_back(gnd);
        LOG_INFO("[LOCAL_GROUND] spell=",d.id," caster=",n.guid," at=",gnd.x,",",gnd.y,",",gnd.z," radius=",gnd.radius," durationMs=",gnd.remainingMs);
        npcGroundEffectApply(npcGroundEffects.back(),players);
    }
    /// DynObjAura::FillTargetMap + Aura::UpdateTargetMap: the living enemies
    /// of the caster within the radius (both sizes, line of sight from the
    /// object) carry the aura; anyone else loses it.
    void npcGroundEffectApply(NpcGroundEffect& gnd,const std::vector<LocalRealmPlayer*>& players) {
        auto* caster=npc(gnd.caster);const auto* d=content->spell(gnd.spellId);
        if(!caster||!d)return;
        const float reach=gnd.radius+kLocalDefaultCombatReach;
        for(auto* p:players) {
            if(!p||p->mapId!=gnd.mapId||p->instanceId!=gnd.instanceId)continue;
            // P14 DYNOBJ_NONE (npcGroundAny): AnyAttackableUnitExceptForOriginalCasterInObjectRangeCheck asks no reaction.
            const bool inside=!p->dead&&p->health&&!p->flight.active&&(d->npcGroundAny||(d->npcGroundAlly?!npcCanAttack(*p,*caster):npcCanAttack(*p,*caster)))&& // F6r4 the ally fill: the characters friendly to the caster (GERATEN: not hostile = friendly)
               
                distance2(p->x,p->y,p->z,gnd.x,gnd.y,gnd.z)<=reach*reach&&
                (d->sourceIgnoreLineOfSight||collision.isInLineOfSight(gnd.mapId,gnd.x,gnd.y,gnd.z+2,p->x,p->y,p->z+2,false));
            const bool carries=npcDebuffPresent(p->guid,gnd.spellId);
            if(inside&&!carries&&npcSpellHasAura(*d)&&!d->npcPeriodicTriggerSpellId/* R6 F3 npcGroundTrigger ticks it */) {
                // P14 F2r6 Spell::EffectTriggerSpellWithValue's value as every application's periodic damage (AuraEffect::CalculateAmount of the DynObjAura's effect).
                auto valued=*d;if(gnd.value>=0){valued.periodicDamage=valued.periodicDamageMax=uint32_t(gnd.value);valued.periodicDamagePerLevel=0.f;}
                if(npcAuraApply(*caster,*p,valued,players,false,false)!=LocalMeleeOutcome::Hit)continue;
                // One DynObjAura for everyone inside: a unit that steps in
                // shares the object's remaining duration and its periodic
                // timer (AuraEffect::Update ticks every application at once).
                auto entry=std::find_if(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){return a.caster==gnd.caster&&a.target==p->guid&&a.spell==gnd.spellId;});
                if(entry==npcPeriodic.end())continue;
                entry->remaining=std::min(entry->remaining,gnd.remainingMs);
                if(entry->interval&&d->durationMs>gnd.remainingMs) {
                    const uint32_t phase=(d->durationMs-gnd.remainingMs)%entry->interval;
                    entry->next=phase?entry->interval-phase:entry->interval;
                }
            }
            else if(!inside&&carries)npcGroundEffectRemove(gnd,*p);
        }
        npcGroundEffectApplyCreatures(gnd,*caster,*d,players);
        if(d->npcGroundAny||d->npcGroundAlly)npcGroundEffectApplyAllies(gnd,*caster,*d,players,d->npcGroundAlly);
    }
    /// P14 DynObjAura::FillTargetMap with TargetB TARGET_DEST_DYNOBJ_NONE (AnyAttackableUnitExceptForOriginalCasterInObjectRangeCheck):
    /// the creatures the caster cannot fight inside the object (its allies, both sizes, line of sight from the object) carry the
    /// aura too - put on them as their buff (npcApplyPositive with the aura alone: no hit roll, an area aura is applied) with the
    /// object's remaining duration; one that leaves, the object's expiry or its caster gone takes it off (Aura::UpdateTargetMap).
    /// Magic Dampening Field 44475: -75 % magic damage and healing taken on the Sunblade Mage Guard's allies inside.
    /// F8 includeCaster (DYNOBJ_ALLY / UNIT_DEST_AREA_ALLY: AnyFriendlyUnitInObjectRangeCheck takes the caster itself, IsFriendlyTo(self)).
    /// F6r4 the friendly characters inside carry the aura as well (npcGroundEffectApply's player loop: the character aura kinds through
    /// npcAuraApply, the percent heals by npcGroundAllyPlayerTick). GERATEN: a character is friendly when the caster cannot be attacked by it
    /// (canAttack false); AzerothCore's IsFriendlyTo asks for REP_FRIENDLY, so a neutral creature's mist would reach the characters here too.
    void npcGroundEffectApplyAllies(NpcGroundEffect& gnd,LocalRealmNpc& caster,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players,bool includeCaster=false) {
        for(auto& m:npcs) {
            const bool carries=std::find(gnd.allyCarriers.begin(),gnd.allyCarriers.end(),m.guid)!=gnd.allyCarriers.end();
            bool inside=false;
            if((includeCaster||&m!=&caster)&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==gnd.mapId&&m.instanceId==gnd.instanceId&&(&m==&caster||!npcsCanFight(caster,m))) {
                const float reach=gnd.radius+localCreatureCombatReach(content->npc(m.entry));
                inside=distance2(m.x,m.y,m.z,gnd.x,gnd.y,gnd.z)<=reach*reach&&
                    (d.sourceIgnoreLineOfSight||collision.isInLineOfSight(gnd.mapId,gnd.x,gnd.y,gnd.z+2,m.x,m.y,m.z+2,false));
            }
            if(inside&&!carries) {
                npcApplyPositive(caster,m,d,players,true);
                gnd.allyCarriers.push_back(m.guid);
                LOG_INFO("[LOCAL_GROUND] ally spell=",gnd.spellId," caster=",gnd.caster," holder=",m.guid);
            }
            else if(!inside&&carries)npcGroundEffectRemoveAlly(gnd,m.guid);
            if(inside)for(auto& b:m.npcBuffs)if(b.spellId==gnd.spellId&&b.casterGuid==gnd.caster){b.remainingMs=std::min(b.remainingMs,gnd.remainingMs);b.indefinite=false;}
        }
    }
    /// F6r4 AuraEffect::HandlePeriodicHealAurasTick (OBS_MOD_HEALTH: CountPctFromMaxHealth through the healing taken mods) and
    /// HandleObsModPowerAuraTick (POWER_MANA: amount % of the maximum, a character without mana has none) on every friendly living
    /// character inside the object (both sizes, line of sight from the object) - Refreshing Mist 38730.
    void npcGroundAllyPlayerTick(NpcGroundEffect& gnd,LocalRealmNpc& caster,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        const float reach=gnd.radius+kLocalDefaultCombatReach;
        for(auto* p:players) {
            if(!p||p->mapId!=gnd.mapId||p->instanceId!=gnd.instanceId||p->dead||!p->health||p->flight.active||npcCanAttack(*p,caster)||
               distance2(p->x,p->y,p->z,gnd.x,gnd.y,gnd.z)>reach*reach||
               (!d.sourceIgnoreLineOfSight&&!collision.isInLineOfSight(gnd.mapId,gnd.x,gnd.y,gnd.z+2,p->x,p->y,p->z+2,false)))continue;
            if(d.npcObsModHealthPct>0&&p->health<p->maxHealth) {
                const uint32_t amount=localPlayerHealingTaken(*p,*content,uint32_t(std::min<uint64_t>(1000000,uint64_t(p->maxHealth)*uint32_t(d.npcObsModHealthPct)/100)));
                const auto before=p->health;
                p->health=uint32_t(std::min<uint64_t>(p->maxHealth,uint64_t(p->health)+healAbsorb(*p,amount)));
                LocalCombatEvent heal{0,caster.guid,p->guid,d.id,p->mapId,p->instanceId,amount,p->health-before,0,LocalCombatEventKind::PeriodicHeal};
                heal.attackType=LocalCombatAttackType::Magic;heal.spellTypeMask=2;heal.positiveSpell=true;emitCombatEvent(heal,players);
            }
            if(d.npcObsModPowerPct>0&&p->resourceType==LocalResourceType::Mana&&p->maxMana&&p->mana<p->maxMana) {
                const uint32_t gain=uint32_t(uint64_t(p->maxMana)*uint32_t(d.npcObsModPowerPct)/100);
                const auto before=p->mana;p->mana=uint32_t(std::min<uint64_t>(p->maxMana,uint64_t(p->mana)+gain));
                energizeLog(caster.guid,*p,d.id,gain,p->mana-before,true,players);
            }
        }
    }
    void npcGroundEffectRemoveAlly(NpcGroundEffect& gnd,uint64_t guid) {
        std::erase(gnd.allyCarriers,guid);
        if(auto* m=npc(guid))npcEraseBuffs(*m,[&](const LocalNpcBuff& b){return b.spellId==gnd.spellId&&b.casterGuid==gnd.caster;});
    }
    /// 4.1815 DynObjAura::FillTargetMap selects every enemy unit of the caster inside the object (Unit::IsValidAttackTarget),
    /// creatures too: AuraEffect::HandlePeriodicDamageAurasTick, the controls and the slow land on a hostile creature
    /// through the creature-against-creature path (npcHostileSpellOnNpc with the aura alone: no hit roll - an area aura is
    /// applied, not cast - but the victim's immunities), one shared periodic timer and the object's remaining duration;
    /// Aura::UpdateTargetMap takes it off a creature that leaves, the object's expiry off all of them.
    /// Deviation (as for every creature area spell here, local_npc_vs_npc_spells.inc): only the creatures the caster
    /// already fights (its victim and its threat list) are selected, not every hostile creature that walks in.
    void npcGroundEffectApplyCreatures(NpcGroundEffect& gnd,LocalRealmNpc& caster,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        if(!npcSpellHasAura(d)||d.npcPositive||d.npcGroundAlly||d.npcPeriodicTriggerSpellId)return; // R6 F3 a trigger ground has no carriers; F8 the ally fill has no enemies
        std::vector<uint64_t> fought;
        if(caster.targetGuid)fought.push_back(caster.targetGuid);
        for(const auto& e:caster.threat)if(e.guid)fought.push_back(e.guid);
        for(const uint64_t guid:gnd.creatureCarriers)fought.push_back(guid);
        std::sort(fought.begin(),fought.end());fought.erase(std::unique(fought.begin(),fought.end()),fought.end()); // the same order on every peer
        LocalSpellDefinition aura=d; // the aura alone: the impact's direct part already landed with the cast
        aura.damage=0;aura.npcWeaponEffect=false;aura.npcWeaponPercent=0;aura.npcPctMaxHealthDamage=0;aura.npcLeaveHealthPct=0;
        for(const uint64_t guid:fought) {
            auto* m=npc(guid);
            const bool carries=std::find(gnd.creatureCarriers.begin(),gnd.creatureCarriers.end(),guid)!=gnd.creatureCarriers.end();
            bool inside=false;
            if(m&&m!=&caster&&!m->dead&&m->health&&!m->npcDespawned&&!m->npcUnsummoned&&m->mapId==gnd.mapId&&m->instanceId==gnd.instanceId&&npcsCanFight(caster,*m)) {
                const float reach=gnd.radius+localCreatureCombatReach(content->npc(m->entry));
                inside=distance2(m->x,m->y,m->z,gnd.x,gnd.y,gnd.z)<=reach*reach&&
                    (d.sourceIgnoreLineOfSight||collision.isInLineOfSight(gnd.mapId,gnd.x,gnd.y,gnd.z+2,m->x,m->y,m->z+2,false));
            }
            if(inside&&!carries) {
                // Unit::IsImmunedToSpell: an immune creature is never selected (no immune message every update).
                if(const auto* vd=content->npc(m->entry);!vd||localNpcImmuneToSpell(*vd,*m,aura,false))continue;
                const auto o=npcHostileSpellOnNpc(caster,aura,*m,players,1.f,false);
                if(localOutcomeNullifiesDamage(o))continue;
                gnd.creatureCarriers.push_back(guid);
                for(auto& t:npcNpcDots)if(t.victim==guid&&t.caster==gnd.caster&&t.spell==gnd.spellId) {
                    t.remainingMs=std::min(t.remainingMs,gnd.remainingMs);
                    if(t.interval&&d.durationMs>gnd.remainingMs){const uint32_t phase=(d.durationMs-gnd.remainingMs)%t.interval;t.tickMs=phase?t.interval-phase:t.interval;}
                }
                for(auto& a:m->controls)if(a.spellId==gnd.spellId&&a.casterGuid==gnd.caster)a.remainingMs=std::min(a.remainingMs,gnd.remainingMs);
                for(auto& a:m->snares)if(a.spellId==gnd.spellId&&a.casterGuid==gnd.caster)a.remainingMs=std::min(a.remainingMs,gnd.remainingMs);
                LOG_INFO("[LOCAL_GROUND] creature spell=",gnd.spellId," caster=",gnd.caster," victim=",guid);
            }
            else if(!inside&&carries)npcGroundEffectRemoveCreature(gnd,guid);
        }
    }
    void npcGroundEffectRemoveCreature(NpcGroundEffect& gnd,uint64_t guid) {
        std::erase(gnd.creatureCarriers,guid);
        std::erase_if(npcNpcDots,[&](const auto& t){return t.victim==guid&&t.caster==gnd.caster&&t.spell==gnd.spellId;});
        if(auto* m=npc(guid)) {
            std::erase_if(m->controls,[&](const auto& a){return a.spellId==gnd.spellId&&a.casterGuid==gnd.caster;});
            std::erase_if(m->snares,[&](const auto& a){return a.spellId==gnd.spellId&&a.casterGuid==gnd.caster;});
        }
    }
    void npcGroundEffectRemove(const NpcGroundEffect& gnd,LocalRealmPlayer& p) {
        std::erase_if(npcPeriodic,[&](const auto& a){const bool gone=a.target==p.guid&&a.spell==gnd.spellId&&a.caster==gnd.caster;if(gone){npcControlEnded(a,&p);npcAuraRemoved(a);}return gone;});
    }
    /// DynamicObject::Update: the lifetime, the 500 ms target map, the removal
    /// of the aura from everyone when the object expires or its caster leaves.
    /// R6 F3 one tick of a ground aura's periodic trigger: the caster casts the triggered spell (HandlePeriodicTriggerSpellAuraTick) while an enemy stands inside.
    /// GERATEN: AC ticks once per carrier at that unit; one cast per tick at the first enemy character inside (or at the caster for a self spell) stands for it (~80 %).
    void npcGroundTrigger(NpcGroundEffect& gnd,LocalRealmNpc& caster,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        const auto* triggered=content->spell(d.npcPeriodicTriggerSpellId);
        if(!triggered||!npcSpellUsable(triggered,1)||caster.dead)return;
        uint64_t first=0;
        const float reach=gnd.radius+kLocalDefaultCombatReach;
        for(auto* p:players) {
            if(!p||p->dead||!p->health||p->mapId!=gnd.mapId||p->instanceId!=gnd.instanceId||!npcCanAttack(*p,caster))continue;
            if(distance2(p->x,p->y,p->z,gnd.x,gnd.y,gnd.z)>reach*reach)continue;
            if(!d.sourceIgnoreLineOfSight&&!collision.isInLineOfSight(gnd.mapId,gnd.x,gnd.y,gnd.z+2,p->x,p->y,p->z+2,false))continue;
            first=p->guid;break;
        }
        if(!first)return;
        emitCombatEvent(localNpcSpellPhase(caster,*triggered,LocalCombatEventKind::SpellCast,first),players);
        npcSpellEffects(caster,*triggered,triggered->npcTargetShape==1?caster.guid:first,players,false,false,0,1);
        emitCombatEvent(localNpcSpellPhase(caster,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
    }
    bool npcGroundEffectsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(npcGroundEffects.empty())return false;
        for(auto& gnd:npcGroundEffects) {
            const auto* caster=npc(gnd.caster);
            if(!caster||caster->npcUnsummoned||gnd.remainingMs<=elapsedMs){gnd.remainingMs=0;continue;}
            gnd.remainingMs-=elapsedMs;gnd.checkMs+=elapsedMs;
            if(gnd.checkMs>=500){gnd.checkMs=0;npcGroundEffectApply(gnd,players);}
            // F6r4 DynObjAura's OBS_MOD_HEALTH / OBS_MOD_POWER ticks on the friendly characters inside (AuraEffect::PeriodicTick every amplitude).
            // GERATEN: one timer per object (AzerothCore runs one per carrier, from the moment it stepped in).
            // R6 F3 DynObjAura's PERIODIC_TRIGGER_SPELL (Zephyr 50215, Lapsing Dream 51922): the triggered spell is cast by the caster at each amplitude.
            if(const auto* gd=content->spell(gnd.spellId);gd&&gd->npcPeriodicTriggerSpellId&&gd->npcPeriodicTriggerIntervalMs) {
                gnd.trigMs+=elapsedMs;
                if(gnd.trigMs>=gd->npcPeriodicTriggerIntervalMs){gnd.trigMs%=gd->npcPeriodicTriggerIntervalMs;npcGroundTrigger(gnd,*const_cast<LocalRealmNpc*>(caster),*gd,players);}
            }
            if(const auto* gd=content->spell(gnd.spellId);gd&&gd->npcGroundAlly&&(gd->npcObsModHealthPct||gd->npcObsModPowerPct)) {
                const uint32_t interval=gd->npcObsModHealthPct?gd->npcObsModHealthIntervalMs:gd->npcObsModPowerIntervalMs;
                gnd.healMs+=elapsedMs;
                if(interval&&gnd.healMs>=interval){gnd.healMs%=interval;npcGroundAllyPlayerTick(gnd,*const_cast<LocalRealmNpc*>(caster),*gd,players);}
            }
        }
        for(auto& gnd:npcGroundEffects)if(!gnd.remainingMs) {
            for(auto* p:players)if(p)npcGroundEffectRemove(gnd,*p);
            for(const uint64_t guid:std::vector<uint64_t>(gnd.creatureCarriers))npcGroundEffectRemoveCreature(gnd,guid); // 4.1815
            for(const uint64_t guid:std::vector<uint64_t>(gnd.allyCarriers))npcGroundEffectRemoveAlly(gnd,guid); // P14
        }
        std::erase_if(npcGroundEffects,[](const auto& gnd){return !gnd.remainingMs;});
        return true;
    }
    // ------------------------------------------------------------- movement
    /// The creature's run or walk speed for its own movement (Unit::UpdateSpeed:
    /// 7 yd/s run, 2.5 yd/s walk, the creature's speed auras and DISABLE_MOVE).
    float npcMoveSpeed(const LocalRealmNpc& n,bool walk) const {
        const float speed=(walk?kLocalNpcWalkSpeed*n.npcWalkSpeedRate:kLocalNpcRunSpeed*n.npcRunSpeedRate)*npcSpeedMultiplier(n);
        const auto cap=npcNormalSpeedCap(n); // 4.44 USE_NORMAL_MOVEMENT_SPEED (Judgement of Justice)
        return cap?std::min(speed,float(cap)):speed;
    }
    /// 2.41 Unit::IsMovementPreventedByCasting: a channel holds the creature's
    /// movement only when its ChannelInterruptFlags name MOVE or TURNING.
    bool npcChannelHoldsMovement(const LocalRealmNpc& n) const {
        const auto* spell=content?content->spell(n.npcCastingSpellId):nullptr;
        return !spell||spell->npcChannelHoldsMovement;
    }
    bool npcMovementHeld(const LocalRealmNpc& n) const {
        return n.dead||n.npcRooted||localCreatureTemplateRooted(n.entry)||localNpcRootedByControl(n)||localNpcStunned(n)||(npcUnitFlags(n)&(kLocalUnitFlagStunned|kLocalUnitFlagDisableMove))||
            localNpcPursuitDistance(n,1000)<0.1f||(n.npcCastingSpellId&&(!n.npcSpellLaunched||(n.npcChanneling&&npcChannelHoldsMovement(n))));
    }
    /// MotionMaster::MovePoint (MOVE_TO_POS, MOVE_FORWARD, the escort's return).
    void npcMovePoint(LocalRealmNpc& n,uint32_t id,float x,float y,float z) {
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return;
        n.npcMotion=1;n.npcMotionId=id;n.npcMotionX=x;n.npcMotionY=y;n.npcMotionZ=z;n.npcMotionSpeed=0;
        LOG_INFO("[LOCAL_MOVE] point npc=",n.guid," id=",id," to=",x,",",y,",",z);
    }
    /// MotionMaster::MoveJump: an arc at speedXY towards the point
    /// (EFFECT_MOTION_TYPE, id 0 at MovementInform).
    void npcMoveJump(LocalRealmNpc& n,float x,float y,float z,float speedXY) {
        if(speedXY<=0.1f||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return;
        n.npcMotion=5;n.npcMotionId=0;n.npcMotionX=x;n.npcMotionY=y;n.npcMotionZ=z;n.npcMotionSpeed=speedXY;
    }
    /// 3.75 MotionMaster::MoveKnockbackFrom (Unit::KnockbackFrom of a creature):
    /// nothing at a horizontal speed of 0.1 or less; the flight's half time is
    /// speedZ / Movement::gravity, its reach twice that at speedXY, away from
    /// the source (GetRelativeAngle + pi), to the first collision
    /// (MovePositionToFirstCollision: the static hit less CONTACT_DISTANCE);
    /// the arc at speedXY is the EFFECT_MOTION_TYPE movement npcMoveJump runs.
    void npcKnockbackFrom(LocalRealmNpc& n,float srcX,float srcY,float speedXY,float speedZ) {
        constexpr float kGravity=19.29110527038574f,kContactDistance=0.5f;
        if(speedXY<=0.1f||!std::isfinite(speedXY)||!std::isfinite(speedZ))return;
        const float moveTimeHalf=speedZ/kGravity;
        float dist=2.f*moveTimeHalf*speedXY;
        if(!std::isfinite(dist)||dist<=0.f)return;
        const float angle=std::atan2(n.y-srcY,n.x-srcX);
        const float tx=n.x+dist*std::cos(angle),ty=n.y+dist*std::sin(angle);
        const float hit=collision.firstHitDistance(n.mapId,n.x,n.y,n.z+1,tx,ty,n.z+1,false);
        if(hit<dist)dist=std::max(0.f,hit-kContactDistance);
        npcMoveJump(n,n.x+dist*std::cos(angle),n.y+dist*std::sin(angle),n.z,speedXY);
        LOG_INFO("[LOCAL_KNOCKBACK] npc=",n.guid," from=",srcX,",",srcY," dist=",dist," speedXY=",speedXY," speedZ=",speedZ);
    }
    /// MotionMaster::MoveIdle / StopMoving.
    /// MotionMaster::MoveIdle / the active generator expiring: the default
    /// generator resumes (DoReset: the random timer re-armed, a patrol
    /// relaunched to its node).
    void npcMoveIdle(LocalRealmNpc& n){
        n.npcMotion=0;n.npcMotionId=0;n.npcMotionSpeed=0;
        if(n.npcDefaultMotion==1){n.npcRandomMoving=false;n.npcRandomNextMoveMs=1+meleeRoll(5000);}
        if(n.npcDefaultMotion==2)n.patrolMoving=false;
    }
    // ------------------------------------------------------------- 2.39 default movement
    /// The waypoint_data paths in use (Creature::LoadPath), from the content's
    /// own table (tests) or the catalog's paths.pack; an unknown path caches
    /// as empty so the disk is asked once.
    std::map<uint32_t,std::shared_ptr<const std::vector<LocalWaypointNode>>> patrolPaths;
    const std::vector<LocalWaypointNode>* patrolPath(uint32_t pathId) {
        if(!pathId)return nullptr;
        auto it=patrolPaths.find(pathId);
        if(it!=patrolPaths.end())return it->second->empty()?nullptr:it->second.get();
        if(patrolPaths.size()>=512)prunePatrolPaths();
        std::vector<LocalWaypointNode> nodes;
        if(content) {
            const auto own=content->waypointPaths.find(pathId);
            if(own!=content->waypointPaths.end())nodes=own->second;
            else if(content->catalog){std::string error;if(!content->catalog->waypointPath(pathId,nodes,error)&&!error.empty())LOG_WARNING("[LOCAL_PATROL] path ",pathId,": ",error);}
        }
        if(nodes.size()>1024)nodes.clear();
        auto stored=std::make_shared<const std::vector<LocalWaypointNode>>(std::move(nodes));
        patrolPaths.emplace(pathId,stored);
        return stored->empty()?nullptr:stored.get();
    }
    void prunePatrolPaths() {
        std::erase_if(patrolPaths,[&](const auto& entry){
            return std::none_of(npcs.begin(),npcs.end(),[&](const auto& n){return n.patrolPathId==entry.first||n.patrolLoadedPath==entry.first;});});
    }
    /// RandomMovementGenerator (the pin): twelve destination points around the
    /// initial position at 0.5-1.0 of the wander distance (rolled once), the
    /// links from each point to the seven opposite ones, a walk to a random
    /// linked point in line of sight, and after 10 % + 25 % per move a pause
    /// of 4-8 s (else the next move at once). The z stays the initial one
    /// (the reference asks the map height); the client snaps the model to
    /// its floor.
    void npcRandomInitialize(LocalRealmNpc& n,float distance) {
        n.npcRandomInit=true;n.npcRandomCenterX=n.x;n.npcRandomCenterY=n.y;n.npcRandomCenterZ=n.z;n.npcRandomPoint=12;n.npcRandomMoveCount=0;n.npcRandomMoving=false;
        for(auto& f:n.npcRandomFactors)f=uint8_t(meleeRoll(256));
        n.npcRandomNextMoveMs=n.spawnId?1+meleeRoll(5000):0;
        (void)distance;
    }
    void npcRandomDestination(const LocalRealmNpc& n,uint8_t point,float distance,float& x,float& y) const {
        const float angle=(2.f*3.14159265f/12.f)*float(point),factor=0.5f+float(n.npcRandomFactors[point%12])/510.f;
        x=n.npcRandomCenterX+distance*std::cos(angle)*factor;y=n.npcRandomCenterY+distance*std::sin(angle)*factor;
    }
    bool npcRandomStep(LocalRealmNpc& n,float distance,uint32_t elapsedMs) {
        // MIN_WANDER_DISTANCE_GROUND for a spawned creature outside an instance.
        if(!n.npcRandomInit)npcRandomInitialize(n,distance);
        if(distance<1.f&&!n.instanceId)distance=1.f;
        if(npcMovementHeld(n)) {
            // UNIT_STATE_NOT_MOVE / casting / DISABLE_MOVE: the timer expires, the creature stops.
            const bool moved=n.npcRandomMoving;n.npcRandomMoving=false;n.npcRandomNextMoveMs=0;return moved;
        }
        if(n.npcRandomMoving) {
            const float step=npcMoveSpeed(n,true)*float(elapsedMs)/1000.f;
            // RandomMovementGenerator walks PathGenerator's path; a point it cannot reach ends the move.
            const int pathed=npcPathStep(n,n.npcMotionX,n.npcMotionY,n.npcMotionZ,step,1);
            if(pathed<0){if(npcStepTowards(n,n.npcMotionX,n.npcMotionY,n.npcMotionZ,step))n.npcRandomMoving=false;}
            else if(pathed!=0){n.npcRandomMoving=false;npcPaths.erase(n.guid);}
            return true;
        }
        if(n.npcRandomNextMoveMs>elapsedMs){n.npcRandomNextMoveMs-=elapsedMs;return false;}
        n.npcRandomNextMoveMs=0;
        // _setRandomLocation: a linked point (any from the initial position).
        uint8_t next;
        if(n.npcRandomPoint>=12)next=uint8_t(meleeRoll(12));
        else next=uint8_t((n.npcRandomPoint+meleeRoll(7)+3)%12);
        float x,y;npcRandomDestination(n,next,distance,x,y);const float z=n.npcRandomCenterZ;
        if(!std::isfinite(x)||!std::isfinite(y)||!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2.f,x,y,z+2.f,false)){n.npcRandomNextMoveMs=1000;return false;}
        n.npcRandomPoint=next;n.npcMotionX=x;n.npcMotionY=y;n.npcMotionZ=z;n.npcRandomMoving=true;
        ++n.npcRandomMoveCount;
        if(meleeRoll(100)<uint32_t(n.npcRandomMoveCount)*25u+10u){n.npcRandomMoveCount=0;n.npcRandomNextMoveMs=4000+meleeRoll(4001);}
        return true;
    }
    /// WaypointMovementGenerator (waypoint_data, the pin): node by node at the
    /// node's walk / run, the delay at a node, the home position following the
    /// creature, the facing of a delayed node, MovementInform(WAYPOINT, id) and
    /// WaypointReached(id, path) at every node (both raise WAYPOINT_REACHED),
    /// PathEndReached + WaypointPathEnded (both raise WAYPOINT_ENDED) when a
    /// non-repeating path ends; a pause (MOVEMENT_PAUSE) and a stall stop it.
    bool npcPatrolAllowed(const LocalRealmNpc& n) const {
        return !n.patrolStalled&&!n.patrolDone&&!n.patrolPaused&&!npcMovementHeld(n);
    }
    void npcPatrolStart(LocalRealmNpc& n,uint32_t pathId,bool repeat,uint16_t node) {
        n.npcDefaultMotion=2;n.patrolPathId=n.patrolLoadedPath=pathId;n.patrolRepeat=repeat;n.patrolNode=node;
        n.patrolDone=false;n.patrolReached=true;n.patrolMoving=false;n.patrolStalled=false;n.patrolPaused=false;n.patrolPauseMs=0;n.patrolDelayMs=0;n.patrolHasBeenStalled=false;
        if(n.npcMotion==3||n.npcMotion==1||n.npcMotion==5)n.npcMotion=0;
        LOG_INFO("[LOCAL_PATROL] start npc=",n.guid," entry=",n.entry," path=",pathId," repeat=",repeat," node=",node);
    }
    void npcPatrolArrived(LocalRealmNpc& n,const std::vector<LocalWaypointNode>& path,const std::vector<LocalRealmPlayer*>& players) {
        const auto& node=path[n.patrolNode%path.size()];
        n.patrolMoving=false;
        if(node.delayMs)n.patrolDelayMs=node.delayMs;
        const bool pathEnded=n.patrolNode+1u>=path.size()&&!n.patrolRepeat&&!n.patrolDone;
        if(pathEnded)n.patrolDone=true;
        n.homeX=node.x;n.homeY=node.y;n.homeZ=node.z;
        if(node.hasOrientation&&node.delayMs)n.orientation=node.orientation;
        const uint32_t waypointId=node.id,pathId=n.patrolPathId;
        // SmartAI::MovementInform(WAYPOINT_MOTION_TYPE, id): WAYPOINT_REACHED
        // (id, no path) and MOVEMENTINFORM; then WaypointReached(id, path).
        smartMovementInform(n,kLocalMotionWaypoint,waypointId,players);
        smartFireEvents(n,kLocalSmartEventWaypointReached,0,players,waypointId,pathId);
        if(pathEnded) {
            // PathEndReached: WAYPOINT_ENDED (0, the loaded path), LoadPath(0);
            // WaypointPathEnded: WAYPOINT_ENDED (id, path). 3.26 a port's
            // PathEndReached(path).
            creatureAIPathEndReached(n,pathId,players);
            smartFireEvents(n,kLocalSmartEventWaypointEnded,0,players,0,n.patrolLoadedPath);
            n.patrolLoadedPath=0;
            smartFireEvents(n,kLocalSmartEventWaypointEnded,0,players,waypointId,pathId);
            LOG_INFO("[LOCAL_PATROL] end npc=",n.guid," path=",pathId," node=",waypointId);
        }
        n.patrolNode=uint16_t((n.patrolNode+1)%path.size());
        n.patrolReached=true;
    }
    bool npcPatrolStep(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(n.patrolDone)return false;
        const auto* path=patrolPath(n.patrolPathId);
        if(!path||path->empty()){n.patrolDone=true;return false;}
        if(n.patrolNode>=path->size())n.patrolNode=0;
        if(n.patrolMoving&&!npcPatrolAllowed(n)){n.patrolMoving=false;n.patrolHasBeenStalled=true;}
        // The walk along the nodes within the tick's time. A node reached
        // inside the tick hands the rest of the tick to the next one
        // (DoUpdate: ProcessWaypointArrival, then StartMove in the same
        // update) unless the node's delay, a pause, the path's end or a stall
        // keeps the creature there. The home follows the creature.
        const auto walk=[&](float budgetMs) {
            for(int guard=0;guard<64&&n.patrolMoving&&path&&n.patrolNode<path->size();++guard) {
                const auto& node=(*path)[n.patrolNode];
                const bool run=node.moveType==1||(node.moveType>=2&&!n.npcWalking);
                const float speed=std::max(0.01f,npcMoveSpeed(n,!run));
                const float dx=node.x-n.x,dy=node.y-n.y,dz=node.z-n.z;const float length=std::sqrt(dx*dx+dy*dy+dz*dz);
                // WaypointMovementGenerator::StartMove's MoveTo with generatePath: PathGenerator's path to the node.
                // The node reached on the path takes the rest of the tick only when it was the path's whole length.
                if(pathSampler) {
                    const float before=localPathRemaining(n,node);
                    const int pathed=npcPathStep(n,node.x,node.y,node.z,speed*budgetMs/1000.f,0);
                    if(pathed==0){n.homeX=n.x;n.homeY=n.y;n.homeZ=n.z;return;}
                    if(pathed==1) {
                        npcPaths.erase(n.guid);
                        budgetMs=std::max(0.f,budgetMs-before/speed*1000.f);
                        n.homeX=n.x;n.homeY=n.y;n.homeZ=n.z;
                        npcPatrolArrived(n,*path,players);
                        path=patrolPath(n.patrolPathId);
                        if(!path||path->empty()||n.patrolNode>=path->size()||n.patrolDelayMs||budgetMs<=0.f||!npcPatrolAllowed(n))return;
                        continue;
                    }
                }
                const float neededMs=length/speed*1000.f;
                if(neededMs>budgetMs){npcStepTowards(n,node.x,node.y,node.z,speed*budgetMs/1000.f);n.homeX=n.x;n.homeY=n.y;n.homeZ=n.z;return;}
                budgetMs-=neededMs;
                npcStepTowards(n,node.x,node.y,node.z,length+1.f);
                n.homeX=n.x;n.homeY=n.y;n.homeZ=n.z;
                npcPatrolArrived(n,*path,players);
                // The rows at the node may have started another path or a pause.
                path=patrolPath(n.patrolPathId);
                if(!path||path->empty()||n.patrolNode>=path->size()||n.patrolDelayMs||budgetMs<=0.f||!npcPatrolAllowed(n))return;
                n.patrolMoving=true;n.patrolReached=false;n.patrolHasBeenStalled=false;
            }
        };
        if(n.patrolMoving){walk(float(elapsedMs));return true;}
        bool changed=false;uint32_t budgetMs=elapsedMs;
        if(n.patrolDelayMs){const auto used=std::min(n.patrolDelayMs,budgetMs);n.patrolDelayMs-=used;budgetMs-=used;changed=true;if(n.patrolDelayMs)return changed;}
        if(n.patrolPaused){const auto used=std::min(n.patrolPauseMs,budgetMs);n.patrolPauseMs-=used;budgetMs-=used;changed=true;if(n.patrolPauseMs)return changed;n.patrolPaused=false;}
        if(npcPatrolAllowed(n)&&(n.patrolReached||n.patrolHasBeenStalled)) {
            // StartMove: the next node, at its own speed, with what is left of the tick.
            n.patrolMoving=true;n.patrolReached=false;n.patrolHasBeenStalled=false;changed=true;
            if(budgetMs)walk(float(budgetMs));
        }
        return changed;
    }
    /// Unit::PauseMovement / ResumeMovement / StopMoving on the active or
    /// default generator (MOVEMENT_PAUSE / RESUME / STOP).
    void npcMovementPause(LocalRealmNpc& n,uint32_t timerMs) {
        if(n.npcDefaultMotion==2||n.patrolPathId) {
            n.patrolStalled=timerMs==0;n.patrolHasBeenStalled=!n.patrolReached;n.patrolPaused=timerMs!=0;n.patrolPauseMs=timerMs;
        }
        npcStopMoving(n);
    }
    void npcMovementResume(LocalRealmNpc& n,uint32_t timerMs) {
        if(n.npcDefaultMotion==2||n.patrolPathId) {
            n.patrolHasBeenStalled=!n.patrolReached;n.patrolStalled=false;
            if(timerMs){n.patrolPaused=true;n.patrolPauseMs=timerMs;}
        }
    }
    /// Unit::StopMoving: the current spline ends where the creature stands;
    /// the generators relaunch on their own terms.
    void npcStopMoving(LocalRealmNpc& n) {
        if(n.npcMotion==1||n.npcMotion==5)npcMoveIdle(n);
        n.npcRandomMoving=false;
        if(n.patrolMoving){n.patrolMoving=false;n.patrolHasBeenStalled=!n.patrolReached;}
    }
    /// The default generator's update when nothing sits on the active slot.
    bool npcDefaultMotionStep(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        // 2.82: a character drives the vehicle (Unit::SetCharmedBy on the
        // controlled vehicle stops its own movement generators).
        for(const auto* p:players)if(p&&p->vehicleGuid==n.guid&&p->vehicleControl)return false;
        if(n.npcDefaultMotion==1)return npcRandomStep(n,n.npcWanderDistance,elapsedMs);
        if(n.npcDefaultMotion==2)return npcPatrolStep(n,elapsedMs,players);
        return false;
    }
    /// A step of `distance` towards the goal; true when the goal is reached.
    bool npcStepTowards(LocalRealmNpc& n,float gx,float gy,float gz,float distance) {
        const float dx=gx-n.x,dy=gy-n.y,dz=gz-n.z;const float len=std::sqrt(dx*dx+dy*dy+dz*dz);
        if(len<=distance||len<0.05f){n.x=gx;n.y=gy;n.z=gz;if(len>0.05f)n.orientation=std::atan2(dy,dx);return true;}
        n.x+=dx/len*distance;n.y+=dy/len*distance;n.z+=dz/len*distance;n.orientation=std::atan2(dy,dx);
        return false;
    }
    /// 4.1899 a step along PathGenerator's path to (gx, gy, gz) instead of the straight line (local_navmesh.hpp).
    /// kind 0: MovePoint (MoveSplineInit::MoveTo with generatePath: PATHFIND_NOPATH falls back to the straight line);
    /// kind 1: following (FollowMovementGenerator::DoUpdate: NOPATH stops); kind 2: the chase
    /// (ChaseMovementGenerator::DispatchSplineToPosition: NOPATH stops and SetCannotReachTarget, see npcPathNoPath).
    /// The path is made again when the target moved (more than 0.5 yd) or the creature was moved by something else.
    /// `stop` keeps that much of the path's end (the chase distance; ShortenPathUntilDist's role).
    /// Returns -1 when no path is used (the caller takes its straight step), 0 moved, 1 arrived, 2 held.
    int npcPathStep(LocalRealmNpc& n,float gx,float gy,float gz,float distance,int kind,float stop=0.f,uint64_t victim=0) {
        if(!pathSampler||n.transportEntry||n.vehicleId||distance<=0.f)return -1;
        const auto mobility=localCreatureMobilityTemplate(n.entry);
        if(mobility.flight&&!mobility.ground)return -1; // a creature that only flies: PATHFIND_NOT_USING_PATH
        if(npcPaths.size()>4096)npcPaths.clear();
        auto& st=npcPaths[n.guid];
        const auto far=[](const LocalPathPoint& a,float x,float y,float z,float r){const float dx=a.x-x,dy=a.y-y,dz=a.z-z;return dx*dx+dy*dy+dz*dz>r*r;};
        if(st.points.size()<2||st.mapId!=n.mapId||st.next>=st.points.size()||far(st.target,gx,gy,gz,.5f)||far(st.from,n.x,n.y,n.z,1.f)) {
            LocalNavPathOptions options;options.canFly=mobility.flight;// 4.1899 CreateFilter (Creature::CanEnterWater)
            {LocalCreatureMobility cm;cm.ground=mobility.ground;cm.swim=mobility.swim;cm.flight=mobility.flight;cm.unitFlags=npcUnitFlags(n);
            options.canEnterWater=localCreatureCanEnterWater(cm);}
            auto path=pathSampler(n.mapId,n.x,n.y,n.z,gx,gy,gz,options);
            st.mapId=n.mapId;st.target={gx,gy,gz};st.victim=victim;st.next=1;st.from={n.x,n.y,n.z};
            st.noPath=(path.type&kLocalPathNoPath)!=0;
            if(st.noPath){st.points.clear();return kind==0?-1:2;}
            if(!path.usable()){st.points.clear();return -1;}
            st.points=std::move(path.points);
        }
        float remaining=0;
        {float px=n.x,py=n.y,pz=n.z;for(size_t i=st.next;i<st.points.size();++i){const auto& p=st.points[i];remaining+=std::sqrt((p.x-px)*(p.x-px)+(p.y-py)*(p.y-py)+(p.z-pz)*(p.z-pz));px=p.x;py=p.y;pz=p.z;}}
        float budget=std::min(distance,std::max(0.f,remaining-stop));
        if(budget<=0.f){st.from={n.x,n.y,n.z};return stop>0.f?2:1;}
        while(budget>0.f&&st.next<st.points.size()) {
            const auto& p=st.points[st.next];
            const float dx=p.x-n.x,dy=p.y-n.y,dz=p.z-n.z,len=std::sqrt(dx*dx+dy*dy+dz*dz);
            if(len>0.05f)n.orientation=std::atan2(dy,dx);
            if(len<=budget){n.x=p.x;n.y=p.y;n.z=p.z;budget-=len;++st.next;}
            else{n.x+=dx/len*budget;n.y+=dy/len*budget;n.z+=dz/len*budget;budget=0.f;}
        }
        st.from={n.x,n.y,n.z};
        return st.next>=st.points.size()?1:0;
    }
    /// 4.1899 how far the creature still has to go to a point: along its cached path when it leads there, else straight.
    template<class P> float localPathRemaining(const LocalRealmNpc& n,const P& to) const {
        const auto it=npcPaths.find(n.guid);
        if(it!=npcPaths.end()&&it->second.points.size()>=2&&it->second.next<it->second.points.size()) {
            const auto& t=it->second.target;
            if((t.x-to.x)*(t.x-to.x)+(t.y-to.y)*(t.y-to.y)+(t.z-to.z)*(t.z-to.z)<=.25f) {
                float total=0,px=n.x,py=n.y,pz=n.z;
                for(size_t i=it->second.next;i<it->second.points.size();++i){const auto& q=it->second.points[i];total+=std::sqrt((q.x-px)*(q.x-px)+(q.y-py)*(q.y-py)+(q.z-pz)*(q.z-pz));px=q.x;py=q.y;pz=q.z;}
                return total;
            }
        }
        return std::sqrt((to.x-n.x)*(to.x-n.x)+(to.y-n.y)*(to.y-n.y)+(to.z-n.z)*(to.z-n.z));
    }
    /// 4.1899 the chase's last path answered PATHFIND_NOPATH for this victim standing where it still stands
    /// (ChaseMovementGenerator: SetCannotReachTarget until a new path reaches it).
    bool npcPathNoPath(const LocalRealmNpc& n,uint64_t victim,float vx,float vy,float vz) const {
        const auto it=npcPaths.find(n.guid);
        if(it==npcPaths.end()||!it->second.noPath||it->second.victim!=victim||it->second.mapId!=n.mapId)return false;
        const auto& t=it->second.target;
        return (t.x-vx)*(t.x-vx)+(t.y-vy)*(t.y-vy)+(t.z-vz)*(t.z-vz)<=.25f;
    }
    /// The active movement generator's step (MotionMaster::UpdateMotion) for a
    /// creature that is not chasing: point / jump movement (also in combat,
    /// where MovePoint replaces the chase until it ends), the escort path,
    /// random movement and following out of combat. Returns true when it moved
    /// or something else changed.
    /// 4.1666 `hull`: a vehicle hull its ported AI moves (the hull tick's own call).
    bool npcMotionStep(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,bool engaged,bool hull=false) {
        if(n.dead||n.npcUnsummoned||n.escortOwner||n.transportEntry||(n.vehicleId&&!hull))return false;
        // DistractMovementGenerator on the controlled slot: the creature
        // stands until it runs out; combat ends it.
        if(n.distractMs){if(engaged)n.distractMs=0;else{n.distractMs-=std::min(n.distractMs,elapsedMs);return false;}}
        bool changed=false;
        if(n.npcMotion==1||n.npcMotion==5) {
            if(npcMovementHeld(n))return false;
            const float speed=n.npcMotion==5?n.npcMotionSpeed:npcMoveSpeed(n,n.npcWalking&&n.npcMotionId!=kLocalSmartRandomPoint?true:n.npcWalking);
            const float step=speed*float(elapsedMs)/1000.f;
            // MovePoint walks PathGenerator's path (MoveSplineInit::MoveTo with generatePath); a jump does not.
            const int pathed=n.npcMotion==1?npcPathStep(n,n.npcMotionX,n.npcMotionY,n.npcMotionZ,step,0):-1;
            const bool arrived=pathed>=0?pathed==1:npcStepTowards(n,n.npcMotionX,n.npcMotionY,n.npcMotionZ,step);
            changed=true;
            if(arrived) {
                if(pathed>=0)npcPaths.erase(n.guid);
                const uint32_t type=n.npcMotion==5?kLocalMotionEffect:kLocalMotionPoint;const uint32_t id=n.npcMotionId;
                npcMoveIdle(n);
                // PointMovementGenerator::Finalize -> MovementInform(POINT_MOTION_TYPE, id).
                smartMovementInform(n,type,id,players);
            }
            return changed;
        }
        if(engaged)return false;
        if(n.escortActive)return npcEscortStep(n,elapsedMs,players);
        if(n.npcMotion==4)return npcFollowStep(n,elapsedMs,players);
        // RANDOM_MOVE's own RandomMovementGenerator on the active slot (the
        // distance the row gave, around the position it was started at).
        if(n.npcMotion==3)return npcRandomStep(n,float(n.npcRandomDistance),elapsedMs);
        // 2.39: the default generator (creature.MovementType).
        if(n.npcMotion==0)return npcDefaultMotionStep(n,elapsedMs,players);
        return false;
    }
    /// SmartAI::MovementInform: the MOVEMENTINFORM rows (type, id).
    void smartMovementInform(LocalRealmNpc& n,uint32_t type,uint32_t id,const std::vector<LocalRealmPlayer*>& players) {
        smartFireEvents(n,kLocalSmartEventMovementInform,0,players,type,id);
        creatureAIMovementInform(n,type,id,players); // 3.03
    }
    // ------------------------------------------------------------- escort paths
    /// SmartAI::StartPath: the path loaded, the first point taken, the
    /// ESCORT_START rows (point 1, the path).
    void smartEscortStart(LocalRealmNpc& n,uint8_t movement,uint32_t path,bool repeat,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players) {
        if(n.escortActive)smartEscortStop(n,0,0,false,players);
        const auto range=localNpcWaypointPath(path);
        if(range.first==range.second)return;
        n.escortPathId=path;n.escortIndex=1;n.escortActive=true;n.escortPaused=false;n.escortForcedPause=false;n.escortReached=false;
        n.escortRepeat=repeat;n.escortMovement=movement;n.escortReturning=false;n.escortPauseMs=0;n.escortInvokerCheckMs=1000;
        n.npcMotion=2;
        (void)invoker;
        LOG_INFO("[LOCAL_ESCORT] start npc=",n.guid," entry=",n.entry," path=",path," points=",range.second-range.first," repeat=",repeat);
        smartFireEvents(n,kLocalSmartEventEscortStart,0,players,1,path);
    }
    /// SmartAI::PausePath: the pause timer; a pause between two points
    /// (forced) stops the creature where it stands.
    void smartEscortPause(LocalRealmNpc& n,uint32_t delayMs,bool forced,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.escortActive||n.escortPaused)return;
        n.escortPaused=true;n.escortPauseMs=delayMs;
        if(forced&&!n.escortReached)n.escortForcedPause=true;
        smartFireEvents(n,kLocalSmartEventEscortPaused,0,players,n.escortIndex,n.escortPathId);
    }
    /// SmartAI::StopPath: the quest, the despawn time, ESCORT_STOPPED, EndPath.
    void smartEscortStop(LocalRealmNpc& n,uint32_t despawnMs,uint32_t quest,bool fail,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.escortActive)return;
        if(quest)n.escortQuestId=quest;
        n.escortRepeat=false;
        smartSetDespawnTime(n,despawnMs);
        smartFireEvents(n,kLocalSmartEventEscortStopped,0,players,n.escortIndex,n.escortPathId);
        smartEscortEnd(n,fail,players);
    }
    /// SmartAI::EndPath: the escort state cleared (a failed escort processes
    /// nothing more); ESCORT_ENDED, the repeat, the armed despawn. 4.1302 the
    /// escort quest (WP_START's quest): the stored escort players - a single
    /// one's party on the map - within the group reward distance and alive gain
    /// AreaExploredOrEventHappens; a failed escort fails it where incomplete.
    void smartEscortEnd(LocalRealmNpc& n,bool fail,const std::vector<LocalRealmPlayer*>& players) {
        const uint32_t path=n.escortPathId,index=n.escortIndex;
        if(const uint32_t quest=n.escortQuestId) {
            const std::vector<uint64_t>* stored=nullptr;
            for(const auto& s:n.smartStoredTargets)if(s.first==kLocalSmartEscortTargets)stored=&s.second;
            std::vector<LocalRealmPlayer*> who;
            if(stored) {
                std::vector<LocalRealmPlayer*> listed;for(const auto guid:*stored)if(auto* p=player(guid,players))listed.push_back(p);
                if(stored->size()==1&&listed.size()==1) {
                    if(const auto group=partyOf(listed[0]->guid)){for(auto* m:players)if(m&&partyOf(m->guid)==group&&m->mapId==n.mapId&&m->instanceId==n.instanceId)who.push_back(m);}
                    else who=listed;
                } else who=listed;
            }
            constexpr float kGroupRewardDist=74.f;
            for(auto* p:who) {
                const bool open=std::any_of(p->quests.begin(),p->quests.end(),[&](const auto& q){return q.id==quest&&q.status==LocalQuestStatus::Active;});
                if(!fail&&!p->dead&&!p->ghost&&p->mapId==n.mapId&&distance2(*p,n)<=kGroupRewardDist*kGroupRewardDist)
                    pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|quest,0,1});
                else if(fail&&open)pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|quest,0,1});
            }
            n.escortQuestId=0;
        }
        n.escortActive=false;n.escortPaused=false;n.escortForcedPause=false;n.escortReturning=false;n.escortPauseMs=0;n.escortReached=false;
        if(n.npcMotion==2)npcMoveIdle(n);
        LOG_INFO("[LOCAL_ESCORT] end npc=",n.guid," path=",path," point=",index," fail=",fail);
        if(fail){n.escortIndex=0;return;}
        smartFireEvents(n,kLocalSmartEventEscortEnded,0,players,index,path);
        n.escortIndex=0;
        if(n.escortRepeat)smartEscortStart(n,n.escortMovement,path,true,0,players);
        else n.escortPathId=0;
        if(n.smartDespawnState==1)smartStartDespawn(n);
    }
    /// SmartAI::IsEscortInvokerInRange: a player of the escort's stored
    /// targets (or its party) within 60 yd; no stored player - no check.
    bool smartEscortInvokerInRange(const LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        const std::vector<uint64_t>* stored=nullptr;
        for(const auto& s:n.smartStoredTargets)if(s.first==kLocalSmartEscortTargets)stored=&s.second;
        if(!stored)return true;
        bool anyPlayer=false;
        for(const auto guid:*stored)if(auto* p=player(guid,players)) {
            anyPlayer=true;
            if(p->mapId==n.mapId&&p->instanceId==n.instanceId&&distance2(*p,n)<=kLocalEscortMaxPlayerDist*kLocalEscortMaxPlayerDist)return true;
            if(stored->size()==1)if(const auto group=partyOf(p->guid))for(auto* member:players)
                if(member&&partyOf(member->guid)==group&&member->mapId==n.mapId&&member->instanceId==n.instanceId&&distance2(*member,n)<=kLocalEscortMaxPlayerDist*kLocalEscortMaxPlayerDist)return true;
        }
        return !anyPlayer;
    }
    /// SmartAI::UpdatePath + MovepointReached: the invoker check each second
    /// (out of range: the escort fails, the DEATH rows run and the creature
    /// despawns), the pause, the return after combat, then the walk to the
    /// current point; at each point the ESCORT_REACHED rows, the home moved
    /// there, the next point or EndPath.
    bool npcEscortStep(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.escortActive)return false;
        if(n.escortInvokerCheckMs<=elapsedMs) {
            n.escortInvokerCheckMs=1000;
            if(!smartEscortInvokerInRange(n,players)) {
                smartEscortStop(n,0,n.escortQuestId,true,players);
                smartFireEvents(n,kLocalSmartEventDeath,0,players);
                if(n.npcSummonType)npcUnsummon(n,players);else{n.npcDespawnPending=true;n.npcDespawnDelayMs=1;}
                return true;
            }
        } else n.escortInvokerCheckMs-=elapsedMs;
        if(n.escortPaused) {
            if(n.escortPauseMs<=elapsedMs) {
                if(!n.escortReturning&&(n.escortReached||n.escortForcedPause)) {
                    smartFireEvents(n,kLocalSmartEventEscortResumed,0,players,n.escortIndex,n.escortPathId);
                    n.escortPaused=false;n.escortForcedPause=false;n.escortPauseMs=0;
                    if(!n.escortActive)return true; // a row ended the escort
                }
            } else n.escortPauseMs-=elapsedMs;
        }
        if(n.escortReturning){n.escortReturning=false;n.escortReached=false;}
        if(n.escortPaused||npcMovementHeld(n))return false;
        const auto range=localNpcWaypointPath(n.escortPathId);
        const size_t count=size_t(range.second-range.first);
        if(!count||!n.escortIndex){smartEscortEnd(n,true,players);return true;}
        if(n.escortReached) {
            // The point was reached during a pause that has now ended.
            n.escortReached=false;
            if(n.escortIndex>=count){smartEscortEnd(n,false,players);return true;}
            ++n.escortIndex;
        }
        const auto& wp=range.first[std::min<size_t>(n.escortIndex,count)-1];
        const bool walk=n.escortMovement==1||(n.escortMovement==0&&n.npcWalking);
        const float step=npcMoveSpeed(n,walk)*float(elapsedMs)/1000.f;
        // WaypointMovementGenerator's MoveTo with generatePath: PathGenerator's path to the point.
        {const int pathed=npcPathStep(n,wp.x,wp.y,wp.z,step,0);
        if(pathed==0)return true;
        if(pathed<0&&!npcStepTowards(n,wp.x,wp.y,wp.z,step))return true;
        if(pathed==1)npcPaths.erase(n.guid);}
        // MovepointReached: ESCORT_REACHED, the home position, then the next point.
        n.escortReached=true;n.homeX=n.x;n.homeY=n.y;n.homeZ=n.z;
        const uint32_t reached=n.escortIndex;
        smartMovementInform(n,kLocalMotionEscort,reached-1,players);
        smartFireEvents(n,kLocalSmartEventEscortReached,0,players,reached,n.escortPathId);
        if(!n.escortActive)return true;
        if(n.escortPaused)return true; // a row paused at this point: wait here
        n.escortReached=false;
        if(reached>=count)smartEscortEnd(n,false,players);
        else n.escortIndex=uint16_t(reached+1);
        return true;
    }
    // ------------------------------------------------------------- despawn timer
    /// SmartAI::SetDespawnTime / StartDespawn / UpdateDespawn: the creature
    /// hides after the time and leaves 5 s later (DespawnOrUnsummon).
    void smartSetDespawnTime(LocalRealmNpc& n,uint32_t ms){n.smartDespawnMs=ms;n.smartDespawnState=ms?1:0;}
    void smartStartDespawn(LocalRealmNpc& n){n.smartDespawnState=2;}
    bool smartUpdateDespawn(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(n.smartDespawnState<2||n.smartDespawnState>3)return false;
        if(n.smartDespawnMs>elapsedMs){n.smartDespawnMs-=elapsedMs;return false;}
        if(n.smartDespawnState==2){n.npcHidden=true;n.smartDespawnMs=5000;n.smartDespawnState=3;return true;}
        n.smartDespawnState=0;n.smartDespawnMs=0;
        if(n.npcSummonType)npcUnsummon(n,players);else{n.npcDespawnPending=true;n.npcDespawnDelayMs=1;}
        return true;
    }
    // ------------------------------------------------------------- follow
    /// SmartAI::SetFollow / StopFollow: the creature follows the unit at the
    /// distance and angle; near a creature of the arrival entry (5.5 yd) the
    /// follow completes with the credit (a kill credit, or a quest event
    /// outside the catalog), a 5 s despawn and the FOLLOW_COMPLETED rows; a
    /// player more than 60 yd away ends it with a despawn.
    void smartSetFollow(LocalRealmNpc& n,uint64_t target,float dist,float angle,uint32_t credit,uint32_t endEntry,uint8_t creditType,bool aliveState) {
        if(!target)return;
        n.followGuid=target;n.followDistance=dist;n.followAngle=angle;n.followArrivedTimerMs=1000;n.followCheckMs=0;n.followCredit=credit;
        n.followEndEntry=endEntry;n.followArrivedAlive=!aliveState;n.followCreditType=creditType;
        n.npcMotion=4;
        LOG_INFO("[LOCAL_FOLLOW] npc=",n.guid," target=",target," dist=",dist," end=",endEntry," credit=",credit);
    }
    void smartStopFollow(LocalRealmNpc& n,bool complete,const std::vector<LocalRealmPlayer*>& players) {
        if(complete) {
            auto* p=player(n.followGuid,players);
            if(p&&n.followCredit&&n.followCreditType==0) {
                // Player::RewardPlayerAndGroupAtEvent(credit, me): the kill credit for the player and its party nearby.
                const auto group=partyOf(p->guid);
                for(auto* member:players)if(member&&(member==p||(group&&partyOf(member->guid)==group&&!member->dead&&member->mapId==p->mapId&&member->instanceId==p->instanceId&&distance2(member->x,member->y,member->z,p->x,p->y,p->z)<=74*74)))
                    npcKillCredit(*member,n.followCredit);
            }
            smartSetDespawnTime(n,5000);smartStartDespawn(n);
            smartFireEvents(n,kLocalSmartEventFollowCompleted,p?p->guid:0,players);
        }
        n.followGuid=0;n.followDistance=0;n.followAngle=0;n.followCredit=0;n.followArrivedTimerMs=1000;n.followEndEntry=0;n.followCreditType=0;n.followMoving=false;
        if(n.npcMotion==4)npcMoveIdle(n);
    }
    bool npcFollowStep(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.followGuid)return false;
        // UpdateFollow: the arrival check each second, the range check on a player.
        if(n.followArrivedTimerMs<=elapsedMs) {
            n.followArrivedTimerMs=1000;
            if(n.followEndEntry)for(const auto& m:npcs)if(&m!=&n&&m.entry==n.followEndEntry&&!m.npcUnsummoned&&!m.npcDespawned&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&
                (n.followArrivedAlive?!m.dead:true)&&distance2(n.x,n.y,n.z,m.x,m.y,m.z)<=kLocalInteractionDistance*kLocalInteractionDistance){smartStopFollow(n,true,players);return true;}
        } else n.followArrivedTimerMs-=elapsedMs;
        auto* p=player(n.followGuid,players);auto* m=p?nullptr:npc(n.followGuid);
        if(n.followCheckMs<=elapsedMs) {
            n.followCheckMs=1000;
            if(!p&&!m){smartStopFollow(n,false,players);return true;}
            if(p&&(p->mapId!=n.mapId||p->instanceId!=n.instanceId||distance2(*p,n)>kLocalEscortMaxPlayerDist*kLocalEscortMaxPlayerDist)) {
                smartStopFollow(n,false,players);
                if(n.npcSummonType)npcUnsummon(n,players);else{n.npcDespawnPending=true;n.npcDespawnDelayMs=1;}
                return true;
            }
        } else n.followCheckMs-=elapsedMs;
        if(npcMovementHeld(n))return false;
        float tx,ty,tz,to;
        if(p){tx=p->x;ty=p->y;tz=p->z;to=p->orientation;}else if(m){tx=m->x;ty=m->y;tz=m->z;to=m->orientation;}else return false;
        // FollowMovementGenerator: the spot at followDistance behind the target
        // at the angle (PET_FOLLOW_DIST by default), both sizes added.
        const float dist=(n.followDistance>0?n.followDistance:2.f)+localCreatureCombatReach(content->npc(n.entry))+kLocalDefaultCombatReach;
        const float angle=to+n.followAngle;
        const float gx=tx+dist*std::cos(angle),gy=ty+dist*std::sin(angle);
        const float d2=distance2(n.x,n.y,n.z,gx,gy,tz);
        if(d2<=1.f) {
            // FollowMovementGenerator::MovementInform: the move to the
            // spot finished (FOLLOW_MOTION_TYPE, the target's guid counter).
            if(n.followMoving){n.followMoving=false;smartMovementInform(n,kLocalMotionFollow,uint32_t(n.followGuid),players);}
            return false;
        }
        const float step=npcMoveSpeed(n,n.npcWalking)*float(elapsedMs)/1000.f;
        // FollowMovementGenerator walks PathGenerator's path; PATHFIND_NOPATH stops it.
        const int pathed=npcPathStep(n,gx,gy,tz,step,1);
        if(pathed<0)npcStepTowards(n,gx,gy,tz,step);
        else if(pathed==2)return false;
        n.followMoving=true;
        return true;
    }
    // ------------------------------------------------------------- text timer
    /// SmartScript::UpdateTimers' text timer: the TEXT_OVER rows (group, the
    /// talker's entry) when the last TALK's duration ran out; then the delayed
    /// talks (CreatureAI::Talk with a delay).
    bool smartTextTimers(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        bool changed=false;
        if(n.smartTextTimerActive) {
            if(n.smartTextTimerMs<elapsedMs||!n.smartTextTimerMs) {
                const uint32_t group=n.smartTextGroup,entry=n.smartTalkerEntry;
                n.smartTextGroup=0;n.smartTalkerEntry=0;n.smartTextTimerMs=0;n.smartTextTimerActive=false;
                smartFireEvents(n,kLocalSmartEventTextOver,0,players,group,entry);
            } else n.smartTextTimerMs-=elapsedMs;
            changed=true;
        }
        if(!n.smartPendingTalks.empty()) {
            std::vector<LocalRealmNpc::SmartPendingTalk> due;
            for(auto& talk:n.smartPendingTalks){if(talk.delayMs<=elapsedMs){talk.delayMs=0;due.push_back(talk);}else talk.delayMs-=elapsedMs;}
            std::erase_if(n.smartPendingTalks,[](const auto& talk){return !talk.delayMs;});
            // (a delayed line waits on SmartAI's update, which a dead creature no longer runs)
            for(const auto& talk:due)if(const auto* talker=npc(talk.talker);talker&&!talker->dead)smartSpeak(talk.talker,talk.group,talk.target,players);
            changed=true;
        }
        return changed;
    }
    /// The talker's text group spoken to the talk target (CreatureAI::Talk).
    void smartSpeak(uint64_t talkerGuid,uint8_t group,uint64_t targetGuid,const std::vector<LocalRealmPlayer*>& players) {
        const auto* talker=npc(talkerGuid);
        // CreatureTextMgr::SendChat asks no life of the speaker: a death
        // line (JustDied's Talk, a DEATH row's TALK) is heard from the corpse.
        if(!talker||talker->npcUnsummoned||talker->npcDespawned)return;
        const auto* text=content->creatureText(talker->entry,group);
        if(!text)return;
        LocalCreatureTalkRule rule;rule.lines=text->lines;
        speak(*talker,rule,player(targetGuid,players),players);
        LOG_INFO("[LOCAL_SMART] talk npc=",talker->guid," entry=",talker->entry," group=",unsigned(group));
    }
    // ------------------------------------------------------------- zone combat
    /// SMART_ACTION_SET_IN_COMBAT_WITH_ZONE: in an instance every living
    /// player of it, elsewhere the players within the row's range, engage the
    /// creature (Creature::SetInCombatWithZone / EngageWithTarget).
    void smartSetInCombatWithZone(LocalRealmNpc& n,float range,const std::vector<LocalRealmPlayer*>& players) {
        if(n.dead)return;
        const bool instance=n.instanceId!=0;
        for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&npcCanAttack(*p,n)) {
            if(!instance&&(range<=0||distance2(*p,n)>range*range))continue;
            if(!std::any_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==p->guid;}))addThreat(n,p->guid,1);
            if(!n.targetGuid)n.targetGuid=p->guid;
        }
    }
