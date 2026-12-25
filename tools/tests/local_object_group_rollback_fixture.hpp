#pragma once
// Included after the real Realm implementation by the LAN integration runner.
static void objectGroupSaveRollback(const std::string& directory) {
#if defined(WOWPS_TEST_STATUE_TRANSACTION)
    auto content=rewardContent();
    content->npcs.front().id=21039;
    content->quests.front().objectives.front().entry=21039;
    LocalGameObject object;object.id=kLocalInstanceObjectIdBit|902u;
    object.entry=142487;object.mapId=109;object.instanceObject=true;
    object.kind=LocalGameObjectKind::QuestGiver;object.playerUsable=true;
    content->gameObjects.push_back(object);
    LocalQuestDefinition quest;quest.id=7;quest.title="Group callback save rollback";
    quest.giverObject=quest.turnInObject=object.entry;quest.money=7;
    content->quests.push_back(quest);
    LocalMapDefinition map;map.id=109;map.instanceType=1;
    LocalRealm::Impl realm;realm.state=LocalRealmState::Hosting;realm.realmId=123;
    realm.directory=directory+"/object-group";std::filesystem::create_directory(realm.directory);
    realm.self=rewardPlayer(100);realm.self.mapId=realm.self.instanceId=109;
    auto member=rewardPlayer(200);member.mapId=member.instanceId=109;
    realm.saved={{{100,110},realm.self},{{200,210},member}};
    LocalRealm::Impl::Peer peer;peer.guid=200;peer.identity={200,210};peer.loading=false;
    realm.peers.push_back(peer);realm.gameplay.useContent(content);
    std::string error,result;
    assert(realm.gameplay.setClientMaps({map},error));
    assert(realm.gameplay.restoreInstances({{109,109,109,0,{},0,{},{}}},error));
    assert(realm.gameplay.setPartyMembership({LocalParty{1,{100,200}}}));
    const auto target=localGameObjectGuid(object.id);
    assert(realm.runCommand(realm.self,{LocalAction::AcceptQuest,target,7},result));
    const auto money=realm.self.money;
    const auto validDirectory=realm.directory;realm.directory+="/missing/save";
    assert(!realm.runCommand(realm.self,{LocalAction::TurnInQuest,target,7},result));
    assert(result.find("not saved")!=std::string::npos);
    assert(realm.self.money==money);
    assert(realm.self.quests.front().progress.front()==0);
    assert(realm.saved[1].player.quests.front().progress.front()==0);
    assert(std::find(realm.self.completedQuestIds.begin(),realm.self.completedQuestIds.end(),7)==realm.self.completedQuestIds.end());
    realm.directory=validDirectory;
    assert(realm.runCommand(realm.self,{LocalAction::TurnInQuest,target,7},result));
    assert(realm.self.money==money+7);
    assert(realm.self.quests.front().progress.front()==1);
    assert(realm.saved[1].player.quests.front().progress.front()==1);
    assert(!realm.runCommand(realm.self,{LocalAction::TurnInQuest,target,7},result));
    assert(realm.self.money==money+7&&realm.saved[1].player.quests.front().progress.front()==1);
    LocalRealm::Impl loaded;loaded.gameplay.useContent(content);
    assert(loaded.parseSave(realm.directory+"/realm.wprs"));
    assert(loaded.saved.size()==2);
    for(const auto& record:loaded.saved)assert(record.player.quests.front().progress.front()==1);
    std::cout<<"PASS actual object reward group rollback: failed save restores both players, retry credits once, disk reload\n";
#endif
}
