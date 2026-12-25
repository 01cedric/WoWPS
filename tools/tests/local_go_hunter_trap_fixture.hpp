// Included inside the runtime friend accessor.
// Synthetic control spell; this is not an original-DBC/admission proof.
static void hunterTrapLifecycle() {
    const auto* binding=localHunterTrapObject(2561);assert(binding&&binding->spell==3355);
    for(const bool catalogTemplate:{false,true})for(const uint32_t instance:{0u,7u}) {
        auto content=rewardContent();
        LocalSpellDefinition control;control.id=binding->spell;control.clientSpell=true;
        control.triggeredOnly=true;control.controlProfile=1;control.mechanic=12;
        control.durationMs=6000;content->spells.push_back(control);
        if(catalogTemplate) {
            LocalObjectTemplate trap;trap.entry=binding->entry;trap.type=kLocalObjectTypeTrap;
            trap.displayId=binding->displayId;trap.data[7]=2;
            content->objectTemplates[trap.entry]=trap;
        }
        LocalGameplay game;game.useContent(content);auto& runtime=*game.impl_;
        auto owner=rewardPlayer(1);owner.mapId=1;owner.instanceId=instance;
        std::vector<LocalRealmPlayer*> players{&owner};
        auto target=rewardNpc(10);target.mapId=1;target.instanceId=instance;target.x=20;
        auto foreign=rewardNpc(11);foreign.mapId=1;foreign.instanceId=instance?0:7;
        game.setRemoteNpcs({target,foreign});
        LocalSpellDefinition placing;placing.id=1499;placing.trapObjectEntry=binding->entry;
        placing.trapSlot=1;placing.durationMs=60000;
        assert(runtime.placeHunterTrap(owner,placing,players));
        const auto guid=runtime.transientObjects.back().guid;
        const uint32_t delay=catalogTemplate?2000:kLocalHunterTrapStartDelayMs;
        runtime.objectsTick(0,players,game);
        assert(runtime.transientObject(guid)->lootState==1);
        assert(runtime.transientObject(guid)->trapReadyInMs==delay);
        runtime.npc(10)->x=0;
        runtime.objectsTick(delay-1,players,game);
        assert(runtime.transientObject(guid)->lootState==1&&runtime.npc(10)->controls.empty());
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==2);
        assert(runtime.transientObject(guid)->lootStateUnit==10);
        assert(runtime.npc(10)->controls.empty());
        const auto selected=game.scriptActionCheckpoint();
        runtime.npc(10)->x=20;
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==3);
        assert(runtime.npc(10)->controls.size()==1);
        assert(runtime.npc(10)->controls.front().spellId==3355);
        assert(runtime.npc(10)->controls.front().casterGuid==owner.guid);
        assert(runtime.npc(11)->controls.empty());
        runtime.objectsTick(1,players,game);assert(!runtime.transientObject(guid));
        game.restoreScriptActionCheckpoint(selected);
        assert(runtime.transientObject(guid)->lootState==2);
        assert(runtime.transientObject(guid)->lootStateUnit==10);
    }
    std::cout<<"PASS hunter trap: built-in/catalog arming, separate NPC selection/control cast, full target checkpoint, instance isolation\n";
}
