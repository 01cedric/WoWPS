// the vehicle quests' creature ports (included right after local_creature_ports.inc; makeCreatureAI dispatches them).

// port 27788 npc_injured_7th_legion_soldier Northrend/zone_dragonblight.cpp
// The Chain Gun And You (12457): the soldier the chain gun's Call Out Injured Soldier summons runs (SetWalk(false))
// one of its ten paths - entry * 10 + urand(0, 4), five more north of y -1150 - and at point 9 thanks its rescuer
// (Talk 0), loses its auras and goes; its summoner's RewardPlayerAndGroupAtEvent(27788). The Fear Aura With Cower
// (49774) it casts at Reset is a visual the realm does not show; the Mindless Ghouls (npc_mindless_ghoul: they attack
// only the soldiers) are not ported - the soldiers are not chased. The group share of the credit is the summoner's alone.
struct PortInjured7thLegionSoldier : LocalCreatureAI {
    enum : uint32_t { kPathBase=277880, kFinalPoint=9 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        uint32_t path=kPathBase+g.meleeRoll(4);
        if(me().y>-1150.0f)path+=5;
        moveWaypoint(path,false);
    }
    void movementInform(uint32_t type,uint32_t pointId) override {
        if(type!=kLocalMotionWaypoint||pointId!=kFinalPoint)return;
        talk(0,self->npcSummoner);
        if(auto* rescuer=playerUnit(self->npcSummoner))g.npcKillCredit(*rescuer,entry);
        despawnOrUnsummon(me());
    }
    void updateAI(uint32_t) override {}
};
