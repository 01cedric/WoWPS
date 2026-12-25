#include "../../src/game/local_gameplay.cpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <iostream>
namespace wowee::game {
struct LocalGameplayRuntimeTestAccess {
#include "local_go_loot_lifecycle_fixture.hpp"
#include "local_go_trap_lifecycle_fixture.hpp"
#include "local_go_static_loot_callbacks_fixture.hpp"
#include "local_go_hunter_trap_fixture.hpp"
#include "local_go_hunter_owner_death_fixture.hpp"
    static void run() {
        auto content=rewardContent();
        LocalObjectTemplate t;t.entry=1744;t.type=kLocalObjectTypeQuestGiver;t.displayId=123;
        content->objectTemplates[t.entry]=t;
        auto callbacks=t;callbacks.entry=1745;callbacks.data[1]=100;content->objectTemplates[callbacks.entry]=callbacks;
        LocalGossipMenu menu;menu.id=100;
        LocalGossipOption option;option.id=4;option.type=1;option.npcFlag=1;option.text="Callback fixture";
        menu.options.push_back(option);content->gossipMenus[menu.id]=menu;
        LocalQuestDefinition quest;quest.id=7;quest.title="Transient callback transaction";
        quest.giverObject=quest.turnInObject=callbacks.entry;quest.money=7;content->quests.push_back(quest);
        LocalGameplay game;game.useContent(content);auto& runtime=*game.impl_;
        auto player=rewardPlayer(1);player.mapId=1;player.instanceId=7;
        std::vector<LocalRealmPlayer*> players{&player};
        LocalGameplay::Impl::ObjectSummoner source{0,0,1,7,1};
        auto* first=runtime.placeObject(source,t.entry,0,0,0,0,0,false,0,0,players);assert(first);
        const auto firstGuid=first->guid;
        auto* second=runtime.placeObject(source,t.entry,0,0,0,0,0,false,0,0,players);assert(second);
        const auto secondGuid=second->guid;
        LocalGameObject object;object.id=uint32_t(firstGuid);object.entry=t.entry;object.mapId=1;object.instanceObject=true;
        auto* a=runtime.goSmartDialogueState(7,object,players,firstGuid);assert(a&&a->transient&&a->objectId==firstGuid);
        auto* b=runtime.goSmartDialogueState(7,object,players,secondGuid);assert(b&&b!=a&&b->objectId==secondGuid);
        assert(runtime.goSmarts.size()==2);
        runtime.goSmartUsed(7,object,player,players,firstGuid);
        assert(runtime.goSmartCounter(*a,1)==1&&runtime.goSmartCounter(*b,1)==0);
        runtime.goSmartUsed(7,object,player,players,secondGuid);
        assert(runtime.goSmartCounter(*a,1)==1&&runtime.goSmartCounter(*b,1)==1);
        assert(!runtime.goSmartDialogueState(8,object,players,firstGuid));
        object.mapId=2;assert(!runtime.goSmartDialogueState(7,object,players,firstGuid));object.mapId=1;
        object.entry=1743;assert(!runtime.goSmartDialogueState(7,object,players,firstGuid));object.entry=t.entry;
        assert(!runtime.goSmartDialogueState(7,object,players,localTransientObjectGuid(9999)));
        assert(!runtime.goSmartDialogueState(7,object,players,localGameObjectGuid(object.id+1)));
        assert(runtime.goSmarts.size()==2);
        std::cout<<"PASS real SmartAI dialogue resolver: full-GUID state isolation, hello counters, map/instance/entry/GUID refusal\n";
        assert(runtime.transientObject(firstGuid)->lootState==0);
        assert(runtime.objectsTick(1,players,game));
        assert(runtime.transientObject(firstGuid)->lootState==1&&runtime.transientObject(secondGuid)->lootState==1);
        assert(runtime.pendingGoStates.empty());
        assert(runtime.goSmartCounter(*a,6)==0&&runtime.goSmartCounter(*b,6)==0);
        const auto beforeLootCallbacks=game.scriptActionCheckpoint();
        runtime.queueGoLootState(7,object,1,player.guid,firstGuid);
        runtime.queueGoLootState(7,object,1,player.guid,firstGuid);
        runtime.queueGoLootState(7,object,1,player.guid,secondGuid);
        const auto queuedLootCallbacks=runtime.pendingGoStates.size();
        runtime.queueGoLootState(8,object,1,player.guid,firstGuid);
        runtime.queueGoLootState(7,object,4,player.guid,firstGuid);
        runtime.queueGoLootState(7,object,1,player.guid,localTransientObjectGuid(9999));
        assert(runtime.pendingGoStates.size()==queuedLootCallbacks);
        assert(runtime.goSmartsTick(0,players));
        assert(runtime.goSmartCounter(*a,6)==2&&runtime.goSmartCounter(*b,6)==1);
        game.restoreScriptActionCheckpoint(beforeLootCallbacks);
        a=runtime.goSmartDialogueState(7,object,players,firstGuid);
        b=runtime.goSmartDialogueState(7,object,players,secondGuid);
        assert(runtime.goSmartCounter(*a,6)==0&&runtime.goSmartCounter(*b,6)==0);
        std::cout<<"PASS Full-GUID loot callbacks: per-object isolation, repeated same-state callbacks, invalid scope/state/GUID refusal, rollback\n";
        for(const auto instance:{7u,0u}) {
            source.instanceId=instance;player.instanceId=instance;
            const auto* placed=runtime.placeObject(source,callbacks.entry,0,0,0,0,0,false,0,0,players);assert(placed);
            const auto guid=placed->guid;
            LocalGameObject adapter;adapter.id=uint32_t(guid);adapter.entry=callbacks.entry;adapter.mapId=1;adapter.instanceObject=instance!=0;
            auto* state=runtime.goSmartDialogueState(instance,adapter,players,guid);assert(state);
            runtime.queueGoLootState(instance,adapter,1,player.guid,guid);
            assert(runtime.goSmartsTick(0,players));
            assert(runtime.goSmartCounter(*state,6)==1);
            runtime.goSmartQuest(instance,adapter,player,kLocalSmartEventAcceptedQuest,8,players,guid);
            assert(runtime.goSmartCounter(*state,2)==0);
            runtime.goSmartQuest(instance,adapter,player,kLocalSmartEventAcceptedQuest,7,players,guid);
            runtime.goSmartQuest(instance,adapter,player,kLocalSmartEventRewardQuest,7,players,guid);
            runtime.goSmartGossipSelect(instance,adapter,player,99,4,players,guid);
            assert(runtime.goSmartCounter(*state,4)==0);
            runtime.goSmartGossipSelect(instance,adapter,player,100,4,players,guid);
            runtime.goSmartUsed(instance,adapter,player,players,guid);
            assert(runtime.goSmartCounter(*state,2)==1&&runtime.goSmartCounter(*state,3)==1&&runtime.goSmartCounter(*state,4)==1);
            assert(std::find(state->data.begin(),state->data.end(),std::make_pair(5u,9u))!=state->data.end());
            LocalNpcSpellProfile selfTarget;selfTarget.target=kLocalSmartTargetSelf;
            const auto targets=runtime.goSmartTargets(*state,adapter,selfTarget,player.guid,players);
            assert(targets.size()==1&&targets.front().guid()==guid);
            const auto beforeLootAction=game.scriptActionCheckpoint();
            const auto previousGoState=runtime.transientObject(guid)->goState;
            const auto previousFlags=runtime.transientObject(guid)->flags;
            for(const auto lootState:{0u,1u,2u,3u}) {
                runtime.smartObjectLootState(instance,lootState,targets);
                assert(runtime.transientObject(guid)->lootState==lootState);
                assert(runtime.pendingGoStates.back().objectId==guid);
            }
            const auto pendingLoot=runtime.pendingGoStates.size();
            runtime.smartObjectLootState(instance,4,targets);
            assert(runtime.pendingGoStates.size()==pendingLoot&&runtime.transientObject(guid)->lootState==3);
            assert(runtime.transientObject(guid)->goState==previousGoState&&runtime.transientObject(guid)->flags==previousFlags);
            assert(runtime.goSmartsTick(0,players));
            assert(runtime.goSmartCounter(*state,6)==2);
            game.restoreScriptActionCheckpoint(beforeLootAction);
            state=runtime.goSmartDialogueState(instance,adapter,players,guid);
            assert(runtime.transientObject(guid)->lootState==0&&runtime.goSmartCounter(*state,6)==1);
            // Regression for the next Full-GUID animation implementation:
            // a transient SELF cue must not address a static object sharing
            // the low 32 bits. Test both world and instance owners.
            const auto beforeAnimation=game.scriptActionCheckpoint();
            LocalNpcSpellProfile animation;animation.chance=100;
            animation.target=kLocalSmartTargetSelf;
            animation.action=LocalGameplay::Impl::kLocalSmartActionSendGoCustomAnim;animation.a1=42;
            runtime.goSmartAction(*state,adapter,0,animation,player.guid,players,true,0);
            assert(!runtime.pendingGameObjectAnimations.empty());
            const auto& animationCue=runtime.pendingGameObjectAnimations.back();
            assert(animationCue.mapId==1&&animationCue.instanceId==instance&&animationCue.animationId==42);
            assert(uint64_t(animationCue.objectId)==guid);
            game.restoreScriptActionCheckpoint(beforeAnimation);
            state=runtime.goSmartDialogueState(instance,adapter,players,guid);
            runtime.smartObjectFlags(instance,0,0x20u,targets);
            runtime.smartObjectFlags(instance,1,kLocalGoFlagNotSelectable,targets);
            assert(game.transientObjectFlags(guid)==(0x20u|kLocalGoFlagNotSelectable));
            runtime.smartObjectFlags(instance,2,kLocalGoFlagNotSelectable,targets);
            assert(game.transientObjectFlags(guid)==0x20u);
            for(const auto goState:{0u,2u,1u}) {
                runtime.smartSetGoState(goState,targets,instance);
                const auto views=game.transientObjects();
                const auto view=std::find_if(views.begin(),views.end(),[&](const auto& v){return v.guid==guid;});
                assert(view!=views.end()&&view->goState==goState);
            }
            const auto revision=game.transientObjectsRevision();
            runtime.smartSetGoState(3,targets,instance);
            assert(game.transientObjectsRevision()==revision);
            const auto checkpoint=game.scriptActionCheckpoint();
            const auto pendingStates=runtime.pendingGoStates.size(),pendingDespawns=runtime.pendingWorldDespawns.size();
            const auto animationCount=runtime.pendingGameObjectAnimations.size(),despawnCount=runtime.worldObjectDespawns.size();
            runtime.pendingGoStates.push_back({instance,adapter.id,2,player.guid});
            runtime.pendingWorldDespawns.push_back({adapter.id,1,1000});
            runtime.worldObjectDespawns[adapter.id]=1000;
            runtime.pendingGameObjectAnimations.push_back({1,instance,adapter.id,42});
            runtime.smartObjectFlags(instance,1,kLocalGoFlagNotSelectable,targets);
            runtime.goSmartQuest(instance,adapter,player,kLocalSmartEventAcceptedQuest,7,players,guid);
            assert(runtime.goSmartCounter(*state,2)==2);
            game.restoreScriptActionCheckpoint(checkpoint);
            state=runtime.goSmartDialogueState(instance,adapter,players,guid);
            assert(runtime.goSmartCounter(*state,2)==1&&game.transientObjectFlags(guid)==0x20u);
            assert(game.transientObjectsRevision()==revision);
            assert(runtime.pendingGoStates.size()==pendingStates&&runtime.pendingWorldDespawns.size()==pendingDespawns);
            assert(runtime.pendingGameObjectAnimations.size()==animationCount&&runtime.worldObjectDespawns.size()==despawnCount);
            std::string result;const auto money=player.money;
            assert(game.execute(player,{LocalAction::Interact,guid},players,result));
            assert(player.gossip.npcGuid==guid&&player.gossip.questMenu);
            LocalRealmCommand selection{LocalAction::GossipSelect,guid,4};selection.bid=99;
            assert(!game.execute(player,selection,players,result));
            assert(runtime.goSmartCounter(*state,4)==1);
            selection.bid=100;assert(game.execute(player,selection,players,result));
            assert(runtime.goSmartCounter(*state,4)==2);
            assert(game.execute(player,{LocalAction::AcceptQuest,guid,7},players,result));
            assert(runtime.goSmartCounter(*state,2)==2);
            assert(game.execute(player,{LocalAction::TurnInQuest,guid,7},players,result));
            assert(runtime.goSmartCounter(*state,3)==2&&player.money==money+7);
            assert(!game.execute(player,{LocalAction::TurnInQuest,guid,7},players,result));
            assert(runtime.goSmartCounter(*state,3)==2&&player.money==money+7);
            // The next independent world's character has not completed this quest.
            player.completedQuestIds.clear();player.quests.erase(std::remove_if(player.quests.begin(),player.quests.end(),[](const auto& q){return q.id==7;}),player.quests.end());
            LocalNpcSpellProfile despawn;despawn.chance=100;despawn.target=kLocalSmartTargetSelf;despawn.action=kLocalSmartActionForceDespawn;despawn.a1=10;
            const auto beforeDespawn=game.scriptActionCheckpoint();
            runtime.goSmartAction(*state,adapter,0,despawn,player.guid,players,true,0);
            const auto* scheduled=runtime.transientObject(guid);
            assert(scheduled&&scheduled->timed&&scheduled->remainingMs==10);
            game.restoreScriptActionCheckpoint(beforeDespawn);
            assert(runtime.transientObject(guid)&&!runtime.transientObject(guid)->timed);
        }
        assert(runtime.goSmarts.size()==4);
        LocalGameObject staticGiver;staticGiver.id=kLocalInstanceObjectIdBit|900u;
        staticGiver.entry=1746;staticGiver.mapId=1;staticGiver.instanceObject=true;
        staticGiver.kind=LocalGameObjectKind::QuestGiver;staticGiver.playerUsable=true;
        content->gameObjects.push_back(staticGiver);
        auto staticQuest=quest;staticQuest.id=8;staticQuest.giverObject=staticQuest.turnInObject=1746;
        content->quests.push_back(staticQuest);player.instanceId=7;
        std::vector<LocalGameplay::Impl::SmartUnit> staticTargets{{nullptr,nullptr,&content->gameObjects.back()}};
        runtime.smartObjectFlags(7,0,kLocalGoFlagLocked|0x20u,staticTargets);
        assert(game.instanceObjectState(7,staticGiver.id).flags==(kLocalGoFlagLocked|0x20u));
        std::string staticResult;
        assert(!game.execute(player,{LocalAction::Interact,localGameObjectGuid(staticGiver.id)},players,staticResult));
        assert(!game.execute(player,{LocalAction::AcceptQuest,localGameObjectGuid(staticGiver.id),8},players,staticResult));
        runtime.smartObjectFlags(7,1,kLocalGoFlagNotSelectable,staticTargets);
        runtime.smartObjectFlags(7,2,kLocalGoFlagLocked|kLocalGoFlagNotSelectable,staticTargets);
        assert(game.instanceObjectState(7,staticGiver.id).flags==0x20u);
        assert(game.validInstanceObjectStates({game.instanceObjectState(7,staticGiver.id)},false));
        auto invalid=game.instanceObjectState(7,staticGiver.id);invalid.activated=true;
        assert(!game.validInstanceObjectStates({invalid},false));
        assert(game.execute(player,{LocalAction::AcceptQuest,localGameObjectGuid(staticGiver.id),8},players,staticResult));
        runtime.smartObjectFlags(7,1,kLocalGoFlagNotSelectable,staticTargets);
        assert(!game.execute(player,{LocalAction::TurnInQuest,localGameObjectGuid(staticGiver.id),8},players,staticResult));
        runtime.smartObjectFlags(7,2,kLocalGoFlagNotSelectable,staticTargets);
        assert(game.execute(player,{LocalAction::TurnInQuest,localGameObjectGuid(staticGiver.id),8},players,staticResult));
        // Widening transient cue identity must preserve authored static ids.
        auto* staticState=runtime.goSmartDialogueState(7,staticGiver,players,0);
        assert(staticState);
        const auto beforeStaticAnimation=game.scriptActionCheckpoint();
        LocalNpcSpellProfile staticAnimation;staticAnimation.chance=100;
        staticAnimation.target=kLocalSmartTargetSelf;
        staticAnimation.action=LocalGameplay::Impl::kLocalSmartActionSendGoCustomAnim;
        staticAnimation.a1=43;
        runtime.goSmartAction(*staticState,staticGiver,0,staticAnimation,player.guid,players,true,0);
        assert(!runtime.pendingGameObjectAnimations.empty());
        const auto& staticCue=runtime.pendingGameObjectAnimations.back();
        assert(staticCue.objectId==staticGiver.id&&staticCue.mapId==1&&staticCue.instanceId==7&&staticCue.animationId==43);
        game.restoreScriptActionCheckpoint(beforeStaticAnimation);
        std::cout<<"PASS static instance questgiver flags: set/add/remove, interaction/quest gate, state validation\n";
        std::cout<<"PASS custom animation identity: transient world/instance full GUID, static authored id, checkpoint rollback\n";
        std::cout<<"PASS real instance/world summon callbacks: quest filter, accept/reward, menu filter/select, self SET_DATA\n";
        lootLifecycle();
        trapLifecycle();
        staticLootCallbacks();
        hunterTrapLifecycle();
        hunterTrapOwnerDeath();
        persistentDamageCasterDeath();
    }
};
}
int main(){wowee::game::LocalGameplayRuntimeTestAccess::run();}
