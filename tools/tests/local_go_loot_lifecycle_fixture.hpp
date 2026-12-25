// Included inside the friend runtime test accessor; exercises production methods.
static void lootLifecycle() {
    auto content=rewardContent();
    LocalObjectTemplate definition;definition.entry=1745;definition.displayId=123;
    definition.type=kLocalObjectTypeQuestGiver;
    content->objectTemplates[1745]=definition;
    LocalObjectTemplate trap;trap.entry=1747;trap.displayId=123;trap.type=kLocalObjectTypeTrap;
    content->objectTemplates[1747]=trap;
    LocalGameplay game;game.useContent(content);auto& runtime=*game.impl_;
    auto player=rewardPlayer(1);player.mapId=1;player.instanceId=7;
    std::vector<LocalRealmPlayer*> players{&player};
    LocalGameplay::Impl::ObjectSummoner source{0,0,1,7,1};
    const auto create=[&](uint32_t duration=0,uint32_t spell=0) {
        const auto* object=runtime.placeObject(source,1745,0,0,0,0,duration,false,0,spell,players);
        assert(object);return object->guid;
    };
    const auto adapterFor=[&](uint64_t guid) {
        LocalGameObject adapter;adapter.id=uint32_t(guid);adapter.entry=1745;
        adapter.mapId=1;adapter.instanceObject=true;return adapter;
    };
    const auto deactivate=[&](uint64_t guid) {
        const auto adapter=adapterFor(guid);
        LocalGameplay::Impl::SmartUnit target;target.g=&adapter;target.transientGuid=guid;
        runtime.smartObjectLootState(7,3,{target});
        assert(runtime.transientObject(guid)->lootState==3);
    };
    const auto unowned=create();
    auto adapter=adapterFor(unowned);
    auto* state=runtime.goSmartDialogueState(7,adapter,players,unowned);assert(state);
    const auto checkpoint=game.scriptActionCheckpoint();
    deactivate(unowned);assert(runtime.objectsTick(1,players,game));
    assert(!runtime.transientObject(unowned));
    assert(runtime.goSmartCounter(*state,6)==1); // READY callback before retirement
    game.restoreScriptActionCheckpoint(checkpoint);
    assert(runtime.transientObject(unowned)&&runtime.transientObject(unowned)->lootState==0);
    state=runtime.goSmartDialogueState(7,adapter,players,unowned);
    assert(runtime.goSmartCounter(*state,6)==0);
    // A non-consuming goober returns READY, resets its visual state and
    // removes its linked trap without retiring its own unexpired GUID.
    content->objectTemplates[1745].type=kLocalObjectTypeGoober;
    content->objectTemplates[1745].data[12]=1747;
    const auto goober=create();
    const auto linked=std::find_if(runtime.transientObjects.begin(),runtime.transientObjects.end(),
        [&](const auto& object){return object.linkedTo==goober;});
    assert(linked!=runtime.transientObjects.end());const auto linkedGuid=linked->guid;
    runtime.transientObject(goober)->goState=2;
    deactivate(goober);runtime.objectsTick(1,players,game);
    assert(runtime.transientObject(goober)&&runtime.transientObject(goober)->lootState==1);
    assert(runtime.transientObject(goober)->goState==1&&!runtime.transientObject(linkedGuid));
    content->objectTemplates[1745].data[12]=0;
    content->objectTemplates[1745].data[5]=1;
    const auto consumed=create();deactivate(consumed);runtime.objectsTick(1,players,game);
    assert(!runtime.transientObject(consumed));
    content->objectTemplates[1745].data[5]=0;
    const auto spellExpired=create(0,99);deactivate(spellExpired);runtime.objectsTick(1,players,game);
    assert(!runtime.transientObject(spellExpired));
    const auto spellUnexpired=create(1000,99);deactivate(spellUnexpired);runtime.objectsTick(1,players,game);
    assert(runtime.transientObject(spellUnexpired)&&runtime.transientObject(spellUnexpired)->lootState==1);
    assert(runtime.transientObject(spellUnexpired)->remainingMs==999);
    runtime.objectsTick(998,players,game);
    assert(runtime.transientObject(spellUnexpired)->remainingMs==1);
    runtime.objectsTick(1,players,game);
    assert(!runtime.transientObject(spellUnexpired));
    // Player ownership has the same deactivation rule as NPC/spell ownership,
    // even when no creating spell is recorded.
    const auto playerExpired=create();
    runtime.transientObject(playerExpired)->ownerPlayer=player.guid;
    deactivate(playerExpired);runtime.objectsTick(1,players,game);
    assert(!runtime.transientObject(playerExpired));
    const auto playerUnexpired=create(1000);
    runtime.transientObject(playerUnexpired)->ownerPlayer=player.guid;
    const auto ownerCheckpoint=game.scriptActionCheckpoint();
    deactivate(playerUnexpired);runtime.objectsTick(1,players,game);
    assert(runtime.transientObject(playerUnexpired)->lootState==1);
    assert(runtime.transientObject(playerUnexpired)->remainingMs==999);
    game.restoreScriptActionCheckpoint(ownerCheckpoint);
    assert(runtime.transientObject(playerUnexpired)->lootState==0);
    assert(runtime.transientObject(playerUnexpired)->remainingMs==1000);
    assert(runtime.transientObject(playerUnexpired)->ownerPlayer==player.guid);
    std::cout<<"PASS transient loot lifecycle: callback before retirement, rollback, goober consumption/expiry, linked trap, visual READY\n";
}
