// the remaining open-world quest scripts (included right after local_creature_ports_events.inc; makeCreatureAI
// dispatches them).

// port 36856 npc_shandy_dalaran Northrend/zone_dalaran.cpp
// A Suitable Disguise (20438 / 24556): with either quest incomplete Shandy Glossgleam's page is her quest list and
// the team's tabard option (menu 10854: 0 Alliance, 1 Horde); its choice closes the page, takes her npc flags and starts the
// laundry: her intro line, then every 15 s (10 s after a task done, 4 s for the unmentionables) a task - water (the 2nd and
// 5th) or a random one of shirts / pants / unmentionables - that the laundry objects' gossip (SmartGameObjectAI: the
// character casts 69542-69548 at Aquanos, whose SPELLHIT rows SetData the task on her) completes. After the eighth task
// her two lines and the Clean Laundry (201384) at the tub, then she walks to it and, 30 s on (10 min after the start at
// the latest), goes home with her gossip flag back. Aquanos' Evocation visual (69659, a scripted spell) is not kept.
struct PortShandyGlossgleam : LocalCreatureAI {
    enum : uint32_t { kQuestA=20438, kQuestH=24556, kAquanos=36851, kCleanLaundry=201384, kMenu=10854,
                      kIntro=0, kWater=1, kShirts=2, kPants=3, kUnmentionables=4,
                      kDH1=1, kDH2=2, kDH3=3, kDH4=4, kDH5=5, kDH6=6, kOutro=7 };
    struct Event { uint32_t id, ms; };
    std::vector<Event> events; // EventMap
    uint64_t aquanosGuid=0;uint32_t lCount=0,lSource=0;bool canWash=false;
    using LocalCreatureAI::LocalCreatureAI;
    void schedule(uint32_t id,uint32_t ms){events.push_back({id,ms});}
    void cancel(uint32_t id){std::erase_if(events,[&](const Event& e){return e.id==id;});}
    void reset() override {events.clear();aquanosGuid=0;}
    void justEngagedWith(uint64_t) override {}
    static bool incomplete(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return (q.id==kQuestA||q.id==kQuestH)&&q.status==LocalQuestStatus::Active;});
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        const uint32_t text=g.gossipTextId(*p,*self,g.npcGossipMenuId(*self));
        if(incomplete(*p))sendGossipPage(*p,kMenu,{uint16_t(localPlayerAlliance(*p)?0:1)},text,true);
        else sendGossipPage(*p,kMenu,{},text,true);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        setNpcFlags(0); // ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE)
        setData(kIntro,0);
    }
    void setData(uint32_t type,uint32_t) override {
        if(type==kIntro) {
            if(auto* aquanos=findNearestCreature(kAquanos,30.f))aquanosGuid=aquanos->guid;
            events.clear();lCount=0;lSource=0;canWash=false;
            talk(0);
            schedule(kDH1,5000);schedule(kOutro,600000);
            return;
        }
        if(lSource==type&&canWash) {
            canWash=false;
            schedule(kDH2,type==kUnmentionables?4000:10000);
            talk(1);
        }
    }
    void rollTask() {
        lSource=urand(kShirts,kUnmentionables);
        if(lCount==1||lCount==4)lSource=kWater;
        talk(uint8_t(3+lSource-1));
        canWash=true;
    }
    void updateAI(uint32_t diff) override {
        uint32_t due=0;
        for(auto& e:events)e.ms=e.ms>diff?e.ms-diff:0;
        for(auto it=events.begin();it!=events.end();++it)if(!it->ms){due=it->id;events.erase(it);break;} // EventMap::ExecuteEvent: one per update
        switch(due) {
            case kDH1:talk(2);schedule(kDH2,15000);break;
            case kDH2:
                if(lCount++>6)schedule(kDH3,6000);
                else rollTask();
                break;
            case kDH3:talk(7);schedule(kDH4,20000);break;
            case kDH4:talk(8);schedule(kDH5,3000);break;
            case kDH5:
                summonGameObject(kCleanLaundry,5798.74f,693.19f,657.94f,0.91f,smartObjectDespawnMs(90000000));
                schedule(kDH6,1000);
                break;
            case kDH6:
                self->npcWalking=true;
                movePoint(0,5797.55f,691.97f,657.94f);
                cancel(kOutro);schedule(kOutro,30000);
                break;
            case kOutro:
                self->npcWalking=false;
                movePoint(0,self->homeX,self->homeY,self->homeZ); // MoveTargetedHome
                setNpcFlags(g.npcEffectiveFlags(me())|1u); // SetNpcFlag(UNIT_NPC_FLAG_GOSSIP)
                events.clear();
                break;
            default:break;
        }
    }
};

// port 28054 spell_q12589_shoot_rjr Northrend/zone_sholazar_basin.cpp
// Kick, What Kick? (12589): the RJR Rifle's Shoot RJR (51330; its check allows only Lucky Wilhelm) rolls at the hit:
// half the shots miss (Wilhelm's line 0, Drostan's line 0), a third hit the apple (Wilhelm's line 1 and the shooter's
// KilledMonsterCredit(28053)), the rest hit the Thickbird (28093) when it and Crunchy (28346) are within 30 yd of the
// shooter - both lines, the bird dies and Crunchy walks to it - else they miss. Drostan must be within 30 yd of the shooter.
// The apple is Wilhelm's vehicle accessory (not placed here): it stands for itself while Wilhelm lives. The miss and hit
// visuals (51331, 51332, 51366, 51369, 51371) are not kept.
struct PortLuckyWilhelm : LocalCreatureAI {
    enum : uint32_t { kShootRjr=51330, kApple=28053, kDrostan=28328, kCrunchy=28346, kThickbird=28093 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    static LocalRealmNpc* nearestTo(Impl& g,const LocalRealmPlayer& p,uint32_t entry_,float range) {
        LocalRealmNpc* best=nullptr;float bestD=range*range;
        for(auto& m:g.npcs) {
            if(m.entry!=entry_||m.dead||m.npcDespawned||m.npcUnsummoned||m.mapId!=p.mapId||m.instanceId!=p.instanceId)continue;
            const float d=distance2(m.x,m.y,m.z,p.x,p.y,p.z);if(d<=bestD){bestD=d;best=&m;}
        }
        return best;
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kShootRjr)return;
        auto* p=playerUnit(caster);if(!p)return;
        const uint32_t roll=urand(1,100);
        auto* drostan=nearestTo(g,*p,kDrostan,30.f);
        if(!drostan)return;
        if(roll>83) {
            auto* crunchy=nearestTo(g,*p,kCrunchy,30.f);auto* bird=nearestTo(g,*p,kThickbird,30.f);
            if(bird&&crunchy) {
                talk(0);talkOf(*drostan,0);
                const float x=bird->x,y=bird->y,z=bird->z;
                g.npcKillSelf(*bird,players()); // Unit::Kill(bird, bird)
                g.npcMovePoint(*crunchy,0,x,y,z);
                return;
            }
        }
        if(roll<=50||roll>83) {talk(0);talkOf(*drostan,0);return;} // EVENT_MISS
        talk(1);
        g.npcKillCredit(*p,kApple);
    }
};
