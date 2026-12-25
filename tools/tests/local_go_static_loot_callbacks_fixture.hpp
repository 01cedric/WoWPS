// Included inside the runtime friend accessor. This verifies callbacks only,
// not full static GO lifecycle/save semantics.
static void staticLootCallbacks() {
    auto content=rewardContent();
    LocalObjectTemplate definition;definition.entry=1745;
    definition.type=kLocalObjectTypeButton;definition.displayId=123;
    content->objectTemplates[definition.entry]=definition;
    LocalGameObject object;object.id=kLocalInstanceObjectIdBit|902u;
    object.entry=definition.entry;object.mapId=1;object.instanceObject=true;
    object.kind=LocalGameObjectKind::Button;content->gameObjects.push_back(object);
    LocalGameplay game;game.useContent(content);auto& runtime=*game.impl_;
    auto player=rewardPlayer(1);player.mapId=1;player.instanceId=7;
    std::vector<LocalRealmPlayer*> players{&player};
    const std::vector<LocalGameplay::Impl::SmartUnit> targets{{nullptr,nullptr,&object}};
    const auto before=game.scriptActionCheckpoint();
    const std::array<uint32_t,8> states{1,1,2,2,3,3,0,0};
    for(const auto state:states)runtime.smartObjectLootState(7,state,targets);
    assert(runtime.pendingGoStates.size()==states.size());
    for(size_t i=0;i<states.size();++i) {
        const auto& event=runtime.pendingGoStates[i];
        assert(event.instanceId==7&&event.objectId==object.id&&event.lootState==states[i]);
    }
    runtime.smartObjectLootState(7,4,targets);
    assert(runtime.pendingGoStates.size()==states.size());
    assert(runtime.goSmartsTick(0,players));
    auto* script=runtime.goSmartDialogueState(7,object,players,0);assert(script);
    assert(runtime.goSmartCounter(*script,6)==2);
    game.restoreScriptActionCheckpoint(before);
    assert(runtime.pendingGoStates.empty()&&runtime.goSmarts.empty());
    std::cout<<"PASS static GO loot callbacks: all valid/repeated states, authored identity, invalid-state refusal, rollback\n";
}
