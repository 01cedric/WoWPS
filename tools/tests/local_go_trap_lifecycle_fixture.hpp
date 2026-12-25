// Included inside the runtime friend accessor. Source contract:
// pinned AzerothCore GameObject.cpp Update: READY selects the target,
// ACTIVATED casts on the following update, JUST_DEACTIVATED retires later.
static void trapLifecycle() {
    for(const uint32_t instance:{0u,7u}) {
        auto content=rewardContent();
        auto& spell=content->spells.front();spell.clientSpell=true;spell.npcOnly=true;
        LocalObjectTemplate trap;trap.entry=1745;trap.type=kLocalObjectTypeTrap;
        trap.data[2]=10;trap.data[3]=spell.id;trap.data[4]=1;trap.data[5]=4;
        content->objectTemplates[trap.entry]=trap;
        LocalGameplay game;game.useContent(content);auto& runtime=*game.impl_;
        auto player=rewardPlayer(1);player.mapId=1;player.instanceId=instance;
        auto foreign=rewardPlayer(2);foreign.mapId=1;foreign.instanceId=instance?0:7;
        std::vector<LocalRealmPlayer*> players{&player,&foreign};
        LocalGameplay::Impl::ObjectSummoner source{0,50,1,instance,1};
        const auto* object=runtime.placeObject(source,trap.entry,0,0,0,0,0,false,0,0,players);
        assert(object);const auto guid=object->guid;
        assert(runtime.transientObject(guid)->lootState==0);
        const auto checkpoint=game.scriptActionCheckpoint();
        player.x=20;
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==1);
        assert(player.health==100);
        player.x=0;
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid));
        assert(runtime.transientObject(guid)->lootState==2);
        assert(player.health==100); // Selection is not the cast update.
        assert(std::any_of(runtime.pendingGoStates.begin(),runtime.pendingGoStates.end(),
            [&](const auto& event){return event.objectId==guid&&event.instanceId==instance&&
                event.lootState==2&&event.unit==player.guid;}));
        const auto activatedCheckpoint=game.scriptActionCheckpoint();
        // ACTIVATED uses the stored selected GUID, not a second proximity
        // search that can silently replace or lose the original target.
        player.x=20;
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid));
        assert(runtime.transientObject(guid)->lootState==3);
        assert(player.health<100);
        assert(foreign.health==100);
        player.x=0;
        runtime.objectsTick(1,players,game);
        assert(!runtime.transientObject(guid));
        // A failed transaction after selection must recover both activation
        // and its target identity, not just the visual object lifetime.
        game.restoreScriptActionCheckpoint(activatedCheckpoint);
        assert(runtime.transientObject(guid)->lootState==2);
        player.x=20;player.health=100;
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==3&&player.health<100);
        assert(foreign.health==100);
        runtime.objectsTick(1,players,game);
        assert(!runtime.transientObject(guid));
        player.x=0;
        game.restoreScriptActionCheckpoint(checkpoint);
        assert(runtime.transientObject(guid)->lootState==0);
        // Reusable traps report READY after casting and retain their GUID.
        player.health=100;runtime.transientObject(guid)->trapType=0;
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==2&&player.health==100);
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==1&&player.health<100);
        const auto health=player.health;
        runtime.objectsTick(3999,players,game);
        assert(runtime.transientObject(guid)->lootState==1&&player.health==health);
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==2&&player.health==health);
        // Bombs need no selected unit, but arm for 10 seconds and still
        // separate activation from casting and subsequent retirement.
        trap.data[4]=2;content->objectTemplates[trap.entry]=trap;
        spell.npcTargetShape=1;spell.npcAreaRadius=10;
        LocalGameplay bombGame;bombGame.useContent(content);auto& bombs=*bombGame.impl_;
        player.health=100;
        const auto* bomb=bombs.placeObject(source,trap.entry,0,0,0,0,0,false,0,0,players);
        assert(bomb);const auto bombGuid=bomb->guid;
        bombs.objectsTick(0,players,bombGame);
        assert(bombs.transientObject(bombGuid)->lootState==1&&player.health==100);
        bombs.objectsTick(9999,players,bombGame);
        assert(bombs.transientObject(bombGuid)->lootState==1&&player.health==100);
        bombs.objectsTick(1,players,bombGame);
        assert(bombs.transientObject(bombGuid)->lootState==2&&player.health==100);
        bombs.objectsTick(1,players,bombGame);
        assert(bombs.transientObject(bombGuid)->lootState==3&&player.health<100);
        assert(foreign.health==100);
        bombs.objectsTick(1,players,bombGame);
        assert(!bombs.transientObject(bombGuid));
    }
    std::cout<<"PASS transient trap lifecycle: world/instance selection-before-cast, one-shot retirement, reusable cooldown, rollback\n";
}
