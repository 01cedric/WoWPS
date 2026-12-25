// npc_escortAI (src/server/game/AI/ScriptedAI/ScriptedEscortAI.cpp): the creature walks its script_waypoint
// path (local_script_waypoints.hpp) with a character - WaypointStart / WaypointReached at the points, the wait
// times, the pause, the return to the last point after combat, the character's check each second (out of
// MaxPlayerDistance: the creature goes), the despawn at the end and the quest failed at its death. The path is
// walked point by point (MovePoint) where the reference sends one spline through the points without a wait.
struct LocalEscortAI : LocalCreatureAI {
    static constexpr uint32_t kPointLastPoint=0xFFFFFF, kPointHome=0xFFFFFE, kPointEscort=0xFFFFFD;
    static constexpr float kDefaultMaxPlayerDistance=100.f; // DEFAULT_MAX_PLAYER_DISTANCE
    enum : uint32_t { kStateNone=0, kStateEscorting=1, kStateReturning=2, kStatePaused=4 };
    uint32_t escortState=kStateNone, wpWaitTimer=1000, playerCheckTimer=0;
    float maxPlayerDistance=kDefaultMaxPlayerDistance;
    uint64_t escortPlayer=0; uint32_t questForEscort=0;
    bool activeAttacker=true, canInstantRespawn=false, canReturnToStart=false, despawnAtEnd=true, despawnAtFar=true, hadImmuneToNpc=false;
    std::vector<LocalScriptWaypoint> waypointList; size_t currentWP=0;
    using LocalCreatureAI::LocalCreatureAI;
    bool hasEscortState(uint32_t s) const {return (escortState&s)!=0;}
    void addEscortState(uint32_t s){escortState|=s;}
    void removeEscortState(uint32_t s){escortState&=~s;}
    virtual void waypointReached(uint32_t /*pointId*/){}
    virtual void waypointStart(uint32_t /*pointId*/){}
    /// npc_escortAI::UpdateEscortAI: the victim, then the melee swing.
    virtual void updateEscortAI(uint32_t /*diff*/){if(!updateVictim())return;doMeleeAttackIfReady();}
    LocalRealmPlayer* playerForEscort(){return playerUnit(escortPlayer);}
    void setWalk(bool walk){self->npcWalking=walk;}
    void setEscortPaused(bool on){if(!hasEscortState(kStateEscorting))return;if(on)addEscortState(kStatePaused);else removeEscortState(kStatePaused);}
    void setStandState(uint8_t state) {
        if(!self->npcBytes1Set){const auto* addon=localCreatureAddon(self->spawnId,self->entry);self->npcBytes1=addon?addon->standState:0u;self->npcBytes1Set=true;}
        self->npcBytes1=(self->npcBytes1&~0xFFu)|state;
    }
    /// npc_escortAI::Start: not in combat nor escorting, the path loaded; the npc flags cleared,
    /// IMMUNE_TO_NPC lifted (kept to restore at the evade), the first point after the wait.
    void start(bool isActiveAttacker,uint64_t player,uint32_t quest,bool instantRespawn=false,bool canLoopPath=false) {
        if(self->targetGuid||hasEscortState(kStateEscorting))return;
        const auto path=localScriptWaypoints(entry);
        waypointList.assign(path.first,path.second);
        if(waypointList.empty())return;
        activeAttacker=isActiveAttacker;escortPlayer=player;questForEscort=quest;canInstantRespawn=instantRespawn;canReturnToStart=canLoopPath;
        if(self->npcDefaultMotion==2){self->npcDefaultMotion=0;self->patrolPathId=0;}
        g.npcMoveIdle(*self);
        g.npcSetFlags(*self,0); // ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE)
        if(g.npcUnitFlags(*self)&kLocalUnitFlagImmuneToNpc){hadImmuneToNpc=true;setUnitFlag(kLocalUnitFlagImmuneToNpc,false);}
        currentWP=0;addEscortState(kStateEscorting);
        LOG_INFO("[LOCAL_ESCORT_AI] start npc=",guid," entry=",entry," player=",player," quest=",quest," points=",waypointList.size());
    }
    bool playerOrGroupInRange() {
        auto* p=playerForEscort();if(!p)return false;
        const auto near=[&](const LocalRealmPlayer& m){return m.mapId==self->mapId&&m.instanceId==self->instanceId&&
            distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=maxPlayerDistance*maxPlayerDistance;};
        if(const auto group=g.partyOf(p->guid)){for(const auto* m:players())if(m&&g.partyOf(m->guid)==group&&near(*m))return true;return false;}
        return near(*p);
    }
    void justDied(uint64_t /*killer*/) override {
        if(!hasEscortState(kStateEscorting)||!escortPlayer||!questForEscort)return;
        auto* p=playerForEscort();if(!p)return;
        const auto fail=[&](const LocalRealmPlayer& m){
            if(std::any_of(m.quests.begin(),m.quests.end(),[&](const LocalQuestProgress& q){return q.id==questForEscort&&q.status==LocalQuestStatus::Active;}))
                g.pendingScriptCommits.push_back({m.guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|questForEscort,0,1});};
        if(const auto group=g.partyOf(p->guid)){for(const auto* m:players())if(m&&g.partyOf(m->guid)==group&&m->mapId==p->mapId&&m->instanceId==p->instanceId)fail(*m);}
        else fail(*p);
    }
    void enterEvadeMode() override {
        if(hasEscortState(kStateEscorting)){addEscortState(kStateReturning);movePoint(kPointLastPoint,self->homeX,self->homeY,self->homeZ);return;}
        if(hadImmuneToNpc)setUnitFlag(kLocalUnitFlagImmuneToNpc,true);
        reset();
    }
    void moveToCurrent(){const auto& wp=waypointList[currentWP];movePoint(kPointEscort,wp.x,wp.y,wp.z);}
    void updateAI(uint32_t diff) override {
        // npc_escortAI::AttackStart: the escort or point movement ends for the chase.
        if(self->targetGuid&&self->npcMotion==1&&self->npcMotionId==kPointEscort)g.npcMoveIdle(*self);
        if(hasEscortState(kStateEscorting)&&!self->targetGuid&&wpWaitTimer&&!hasEscortState(kStateReturning)) {
            if(wpWaitTimer<=diff) {
                if(currentWP>=waypointList.size()) {
                    if(despawnAtEnd) {
                        if(canReturnToStart){movePoint(kPointHome,self->spawnX,self->spawnY,self->spawnZ);wpWaitTimer=0;return;}
                        despawnOrUnsummon(me());
                    }
                    removeEscortState(kStateEscorting);
                    return;
                }
                if(!hasEscortState(kStatePaused)){if(!(self->npcMotion==1&&self->npcMotionId==kPointEscort))moveToCurrent();waypointStart(waypointList[currentWP].point);wpWaitTimer=0;}
            } else wpWaitTimer-=diff;
        }
        if(hasEscortState(kStateEscorting)&&escortPlayer&&!self->targetGuid&&!hasEscortState(kStateReturning)) {
            playerCheckTimer+=diff;
            if(playerCheckTimer>1000) {
                if(despawnAtFar&&!playerOrGroupInRange()){despawnOrUnsummon(me());return;}
                playerCheckTimer=0;
            }
        }
        updateEscortAI(diff);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(!hasEscortState(kStateEscorting)||type!=kLocalMotionPoint)return;
        if(id==kPointLastPoint){removeEscortState(kStateReturning);if(!wpWaitTimer)wpWaitTimer=1;return;}
        if(id==kPointHome){currentWP=0;wpWaitTimer=1;return;}
        if(id==kPointEscort&&wpWaitTimer<=1&&!hasEscortState(kStatePaused)&&currentWP<waypointList.size()) {
            const auto& wp=waypointList[currentWP];
            self->x=wp.x;self->y=wp.y;self->z=wp.z;setHomeHere();
            const uint32_t reached=wp.point,wait=wp.waitMs;
            waypointReached(reached);
            wpWaitTimer=wait+1;++currentWP;
        }
    }
};
// FollowerAI (src/server/game/AI/ScriptedAI/ScriptedFollowerAI.cpp): the creature follows a character
// (MoveFollow at PET_FOLLOW_DIST / PET_FOLLOW_ANGLE) - the leader passed on to a living party member in reach
// when it dies, the check each second (no party member within 100 yd: the creature goes), the pause, the
// completion (it goes at the next check unless a post event runs) and the quest failed at its death.
struct LocalFollowerAI : LocalCreatureAI {
    static constexpr float kMaxPlayerDistance=100.f, kPetFollowDist=2.f, kPetFollowAngle=3.14159265f/2;
    static constexpr uint32_t kPointCombatStart=0xFFFFFF;
    enum : uint32_t { kFollowNone=0, kFollowInProgress=1, kFollowReturning=2, kFollowPaused=4, kFollowComplete=8, kFollowPostEvent=0x20 };
    uint32_t followState=kFollowNone, updateFollowTimer=2500;
    uint64_t leaderGuid=0; uint32_t questForFollow=0;
    using LocalCreatureAI::LocalCreatureAI;
    bool hasFollowState(uint32_t s) const {return (followState&s)!=0;}
    void addFollowState(uint32_t s){followState|=s;}
    void removeFollowState(uint32_t s){followState&=~s;}
    virtual void updateFollowerAI(uint32_t /*diff*/){if(!updateVictim())return;doMeleeAttackIfReady();}
    void setStandState(uint8_t state) {
        if(!self->npcBytes1Set){const auto* addon=localCreatureAddon(self->spawnId,self->entry);self->npcBytes1=addon?addon->standState:0u;self->npcBytes1Set=true;}
        self->npcBytes1=(self->npcBytes1&~0xFFu)|state;
    }
    void stopFollowMotion(){if(self->followGuid)g.smartStopFollow(*self,false,players());g.npcMoveIdle(*self);}
    LocalRealmPlayer* leaderForFollower() {
        auto* p=playerUnit(leaderGuid);if(!p)return nullptr;
        if(!p->dead&&!p->ghost)return p;
        if(const auto group=g.partyOf(p->guid))for(auto* m:players())
            if(m&&g.partyOf(m->guid)==group&&!m->dead&&!m->ghost&&m->mapId==self->mapId&&m->instanceId==self->instanceId&&
               distance2(m->x,m->y,m->z,self->x,self->y,self->z)<=kMaxPlayerDistance*kMaxPlayerDistance){leaderGuid=m->guid;return m;}
        return nullptr;
    }
    /// FollowerAI::StartFollow: not in combat nor following; the faction, the npc flags cleared, the follow.
    void startFollow(uint64_t player,uint32_t factionForFollower,uint32_t quest) {
        if(self->targetGuid||hasFollowState(kFollowInProgress))return;
        leaderGuid=player;
        if(factionForFollower)setFaction(factionForFollower);
        questForFollow=quest;
        if(self->npcDefaultMotion==2){self->npcDefaultMotion=0;self->patrolPathId=0;g.npcMoveIdle(*self);}
        g.npcSetFlags(*self,0);
        addFollowState(kFollowInProgress);
        moveFollow(player,kPetFollowDist,kPetFollowAngle);
        LOG_INFO("[LOCAL_FOLLOWER_AI] start npc=",guid," entry=",entry," player=",player," quest=",quest);
    }
    void setFollowComplete(bool withEndEvent=false) {
        stopFollowMotion();
        if(withEndEvent)addFollowState(kFollowPostEvent);else removeFollowState(kFollowPostEvent);
        addFollowState(kFollowComplete);
    }
    void setFollowPaused(bool paused) {
        if(!hasFollowState(kFollowInProgress)||hasFollowState(kFollowComplete))return;
        if(paused){addFollowState(kFollowPaused);stopFollowMotion();}
        else{removeFollowState(kFollowPaused);if(auto* leader=leaderForFollower())moveFollow(leader->guid,kPetFollowDist,kPetFollowAngle);}
    }
    void justDied(uint64_t) override {
        if(!hasFollowState(kFollowInProgress)||!leaderGuid||!questForFollow)return;
        auto* p=leaderForFollower();if(!p)return;
        const auto fail=[&](const LocalRealmPlayer& m){
            if(std::any_of(m.quests.begin(),m.quests.end(),[&](const LocalQuestProgress& q){return q.id==questForFollow&&q.status==LocalQuestStatus::Active;}))
                g.pendingScriptCommits.push_back({m.guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|questForFollow,0,1});};
        if(const auto group=g.partyOf(p->guid)){for(const auto* m:players())if(m&&g.partyOf(m->guid)==group&&m->mapId==p->mapId&&m->instanceId==p->instanceId)fail(*m);}
        else fail(*p);
    }
    /// FollowerAI::EnterEvadeMode: following, back to the follow (the realm's evade keeps a following creature
    /// where it stands); else home. Then Reset.
    void enterEvadeMode() override {
        if(hasFollowState(kFollowInProgress))movePoint(kPointCombatStart,self->x,self->y,self->z);
        reset();
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||!hasFollowState(kFollowInProgress))return;
        if(id==kPointCombatStart){if(leaderForFollower()){if(!hasFollowState(kFollowPaused))addFollowState(kFollowReturning);}else despawnOrUnsummon(me());}
    }
    void updateAI(uint32_t diff) override {
        if(hasFollowState(kFollowInProgress)&&!self->targetGuid) {
            if(updateFollowTimer<=diff) {
                if(hasFollowState(kFollowComplete)&&!hasFollowState(kFollowPostEvent)){despawnOrUnsummon(me());return;}
                bool exceeded=true;
                if(auto* p=leaderForFollower()) {
                    if(hasFollowState(kFollowReturning)){removeFollowState(kFollowReturning);moveFollow(p->guid,kPetFollowDist,kPetFollowAngle);return;}
                    const auto near=[&](const LocalRealmPlayer& m){return m.mapId==self->mapId&&m.instanceId==self->instanceId&&
                        distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=kMaxPlayerDistance*kMaxPlayerDistance;};
                    if(const auto group=g.partyOf(p->guid)){for(const auto* m:players())if(m&&g.partyOf(m->guid)==group&&near(*m)){exceeded=false;break;}}
                    else exceeded=!near(*p);
                }
                if(exceeded){despawnOrUnsummon(me());return;}
                updateFollowTimer=1000;
            } else updateFollowTimer-=diff;
        }
        updateFollowerAI(diff);
    }
};
