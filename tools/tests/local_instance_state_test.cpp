// 2.96 Package 16: instance state - encounter credit, the instance creatures'
// respawn times, rolled boss loot, Player::ResetInstances, Save48.
// 2.97: the instance maps' doors and buttons - per-instance state, by hand
// and by creature scripts, auto-close, reset, Save49 and the LAN114 deck.
// 2.98: the instance scripts' boss states (BossAI) and their doors (DoorData),
// Save50.
//
// Reference (AzerothCore at the pinned commit): KillRewarder::Reward ->
// Map::UpdateEncounterState (DungeonEncounter.dbc bit), ObjectMgr::
// LoadInstanceEncounters, Map::SaveCreatureRespawnTime, LootTemplate::Process /
// LootGroup::Roll / LootGroupInvalidSelector / Loot::AddItem (LootMgr.cpp),
// Player::ResetInstances(INSTANCE_RESET_ALL) and InstanceMap::Reset;
// GameObject::Use / UseDoorOrButton / ResetDoorOrButton / Update (GO_ACTIVATED)
// and SmartScript SMART_ACTION_ACTIVATE_GOBJECT; InstanceScript::SetBossState /
// UpdateDoorState / LoadDoorData, BossAI::_JustEngagedWith / _JustDied /
// _EnterEvadeMode / CanRespawn, ReadSaveDataBossStates.
#include "game/local_instance_content.hpp"
#include "game/local_creature_loot.hpp"
#include "game/local_creature_movement.hpp"
#include <set>
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_npc_spell_profiles.hpp"
#include "pipeline/dbc_loader.hpp"
#include <filesystem>
#include <fstream>
#include <cassert>
#include <iostream>
#include <map>
#include <random>
using namespace wowee::game;

namespace {
// Edwin VanCleef (639), the Deadmines (36): DungeonEncounter 167, bit 6; his
// spawn 79336 comes back after creature.spawntimesecs 86400.
constexpr uint32_t kVanCleef=639,kDeadmines=36,kVanCleefSpawn=79336;
constexpr uint32_t kSword=5191,kOre=2771,kTrinket=5196,kQuestNote=2874;
constexpr uint64_t kPlayer=1;
// 2.97: a usable portcullis (10 s auto-close), a usable seal without one, and a
// locked gate only scripts open - all in the Deadmines.
constexpr uint32_t kDoor=kLocalInstanceObjectIdBit|1,kSeal=kLocalInstanceObjectIdBit|2,kGate=kLocalInstanceObjectIdBit|3;
// 2.98 Blackwing Lair (469, SetBossNumber 8): Razorgore the Untamed (12435)
// is boss 0; DoorData: 176964 ROOM and 175946 PASSAGE on boss 0, 179117
// PASSAGE on boss 6 and ROOM on boss 7.
constexpr uint32_t kBlackwingLair=469,kRazorgore=12435,kRazorgoreSpawn=900469;
constexpr uint32_t kRoomDoor=kLocalInstanceObjectIdBit|11,kPassageDoor=kLocalInstanceObjectIdBit|12,kPairDoor=kLocalInstanceObjectIdBit|13;
// Rhahk'Zor (644, spawn 79168) opens the Factory Door (gameobject guid 30533).
constexpr uint32_t kRhahkZor=644,kRhahkZorSpawn=79168,kFactoryDoor=kLocalInstanceObjectIdBit|30533;
constexpr uint32_t kOmokk=9196; // 2.99: Highlord Omokk, boss 0 of Blackrock Spire (229)
namespace net=wowee::net;
sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
std::vector<std::vector<uint8_t>> drain(socket_t socket){
    std::vector<std::vector<uint8_t>> packets;
    for(;;){std::array<uint8_t,MaxPacket+1> buffer{};const auto n=::recvfrom(socket,reinterpret_cast<char*>(buffer.data()),buffer.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}assert(size_t(n)<=MaxPacket);packets.emplace_back(buffer.begin(),buffer.begin()+n);}
    return packets;
}
void deliver(LocalRealm::Impl& guest,const std::vector<uint8_t>& bytes){
    Reader r(bytes.data(),bytes.size());assert(r.u32()==WireMagic && r.u8()==WireByte);const auto type=Message(r.u8());assert(r.u16()==bytes.size());
    const auto seq=r.u32();const auto token=r.u64();guest.handleClient(type,r,guest.host,token,seq);
}

std::shared_ptr<LocalWorldContent> instanceContent() {
    auto c=rewardContent();
    for(auto [id,type]:{std::pair{kSword,13u},std::pair{kOre,0u},std::pair{kTrinket,12u},std::pair{kQuestNote,0u}}) {
        LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;item.inventoryType=uint8_t(type);c->items.push_back(item);
    }
    // 4.1797 Creature::generateLoot rolls VanCleef's own creature_loot_template (4.1057: the generated table wins over the
    // definition's), so the items his table and its references reach need definitions for the looter to take them.
    {
        std::vector<LocalGameObjectLootRow> rows;std::map<uint32_t,std::vector<LocalGameObjectLootRow>> refs;
        assert(localCreatureLoot(kVanCleef,rows,refs));
        std::set<uint32_t> ids;for(const auto& r:rows)if(r.itemId)ids.insert(r.itemId);
        for(const auto& [ref,list]:refs)for(const auto& r:list)if(r.itemId)ids.insert(r.itemId);
        for(const auto id:ids)if(std::none_of(c->items.begin(),c->items.end(),[&](const auto& i){return i.id==id;})) {
            LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;c->items.push_back(item);
        }
    }
    std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalNpcDefinition boss;boss.id=kVanCleef;boss.name="Edwin VanCleef";boss.health=10;boss.hostile=true;boss.xp=100;boss.money=500;boss.respawnSeconds=300;
    // An ungrouped sure row, a group of one equal-chanced pair, and a sure
    // reference processed twice (its own group: one of two items each time).
    boss.lootTable={{kOre,100,0,2,2,false,0},{kSword,0,1,1,1,false,0},{kTrinket,0,1,1,1,false,0},{0,100,0,1,2,false,9000},
                    {kQuestNote,100,0,1,1,true,0}};
    boss.lootRefs[9000]={{kSword,0,1,1,1,false,0},{kTrinket,0,1,1,1,false,0}};
    assert(validLocalCreatureLootTable(boss.lootTable,boss.lootRefs));
    c->npcs.push_back(boss);
    LocalGameObject door;door.id=kDoor;door.entry=900001;door.name="Portcullis";door.displayId=1;door.kind=LocalGameObjectKind::Door;
    door.mapId=kDeadmines;door.x=2;door.instanceObject=door.playerUsable=door.blocking=true;door.autoCloseMs=10000;
    auto seal=door;seal.id=kSeal;seal.entry=900002;seal.name="Seal";seal.kind=LocalGameObjectKind::Button;seal.x=0;seal.y=2;seal.autoCloseMs=0;seal.blocking=false;
    auto gate=door;gate.id=kGate;gate.entry=900003;gate.name="Gate";gate.x=0;gate.y=-3;gate.playerUsable=false;gate.flags=kLocalGoFlagLocked|0x20;gate.autoCloseMs=0;
    // 2.98: three Blackwing Lair doors (all spawned open: the rules decide).
    auto room=door;room.id=kRoomDoor;room.entry=176964;room.name="Room door";room.mapId=kBlackwingLair;room.x=3;room.y=0;
    room.initialOpen=true;room.playerUsable=false;room.autoCloseMs=0;
    auto passage=room;passage.id=kPassageDoor;passage.entry=175946;passage.name="Passage door";passage.x=-3;
    auto pair=room;pair.id=kPairDoor;pair.entry=179117;pair.name="Pair door";pair.y=3;
    c->gameObjects={door,seal,gate,room,passage,pair};
    LocalNpcDefinition razorgore;razorgore.id=kRazorgore;razorgore.name="Razorgore the Untamed";razorgore.health=10;razorgore.hostile=true;
    razorgore.respawnSeconds=5;razorgore.damage=0;c->npcs.push_back(razorgore);
    std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalSpellDefinition poke;poke.id=2;poke.name="Poke";poke.damage=1;poke.range=100;c->spells.push_back(poke);
    return c;
}
LocalRealmNpc bossNpc(uint32_t instanceId) {
    LocalRealmNpc n;n.guid=0xf130000000000000ULL|(uint64_t(instanceId)<<32)|kVanCleefSpawn;n.entry=kVanCleef;n.spawnId=kVanCleefSpawn;
    n.name="Edwin VanCleef";n.health=n.maxHealth=10;n.hostile=true;n.mapId=kDeadmines;n.instanceId=instanceId;
    n.x=n.y=n.z=n.homeX=n.homeY=n.homeZ=0;n.lootOwner=kPlayer;return n;
}
}

int main(int argc,char** argv) {
    // ---- The generated tables.
    const auto* encounter=localInstanceEncounter(kDeadmines,0,kLocalEncounterCreditKill,kVanCleef);
    assert(encounter&&encounter->id==167&&encounter->bit==6);
    assert(!localInstanceEncounter(kDeadmines,1,kLocalEncounterCreditKill,kVanCleef));
    assert(!localInstanceEncounter(kDeadmines,0,kLocalEncounterCreditKill,6));
    assert(localInstanceRespawnSeconds(kVanCleefSpawn)==86400&&!localInstanceRespawnSeconds(1));
    std::cout<<"PASS encounter and respawn tables: VanCleef is DungeonEncounter 167 bit 6 of the Deadmines; his spawn returns after 86400 s\n";

    // ---- LootTemplate::Process.
    {
        const auto content=instanceContent();const auto* boss=[&]{for(const auto& n:content->npcs)if(n.id==kVanCleef)return &n;return (const LocalNpcDefinition*)nullptr;}();
        const auto equippable=[&](uint32_t id){return id==kSword||id==kTrinket;};
        std::map<uint32_t,unsigned> seen;
        for(uint32_t seed=1;seed<=400;++seed) {
            std::mt19937 rng(seed);
            const auto loot=localRollCreatureLoot(boss->lootTable,boss->lootRefs,rng,[](uint32_t){return false;},equippable);
            std::map<uint32_t,uint32_t> count;for(const auto& s:loot)count[s.itemId]+=s.count;
            // The sure ore (2), no quest note for a looter without the quest.
            // Group 1 is asked three times (two reference passes, then the
            // top group), but LootGroupInvalidSelector counts an item per
            // (item, group) across references: each equippable item drops
            // once, the third pass finds nothing left.
            assert(count[kOre]==2&&!count.count(kQuestNote));
            assert(count[kSword]==1&&count[kTrinket]==1);
            ++seen[loot.size()];
            std::mt19937 again(seed);
            const auto quest=localRollCreatureLoot(boss->lootTable,boss->lootRefs,again,[](uint32_t id){return id==kQuestNote;},equippable);
            assert(std::count_if(quest.begin(),quest.end(),[](const auto& s){return s.itemId==kQuestNote;})==1);
        }
        assert(seen.size()==1&&seen.begin()->first==3);
        // A non-equippable item is limited to three per group: a reference
        // with one group of two equal-chanced ores, processed eight times.
        {
            std::vector<LocalGameObjectLootRow> rows={{0,100,0,1,8,false,9100}};
            LocalLootReferences refs;refs[9100]={{kOre,0,2,1,1,false,0},{kQuestNote,0,2,1,1,false,0}};
            assert(validLocalCreatureLootTable(rows,refs));
            std::mt19937 rng(7);
            const auto loot=localRollCreatureLoot(rows,refs,rng,[](uint32_t){return true;},[](uint32_t){return false;});
            std::map<uint32_t,uint32_t> count;for(const auto& s:loot)count[s.itemId]+=s.count;
            assert(count[kOre]==3&&count[kQuestNote]==3);
        }
        auto broken=boss->lootTable;broken[3].reference=9001;assert(!validLocalCreatureLootTable(broken,boss->lootRefs));
        broken=boss->lootTable;broken[0].group=0;broken[0].chance=0;assert(!validLocalCreatureLootTable(broken,boss->lootRefs));
        std::cout<<"PASS LootTemplate::Process: sure rows, one pick per group, a reference processed maxcount times, LootGroupInvalidSelector's per-group limits (an equippable item once, others three times), quest rows only for a looter who needs them\n";
    }

    // ---- Boss kill in an instance: encounter bit, respawn time, rolled loot.
    const auto content=instanceContent();
    LocalGameplay game;game.useContent(content);std::string error;
    assert(game.restoreInstances({{1,kDeadmines,kPlayer}},error));
    auto p=rewardPlayer(kPlayer);p.mapId=kDeadmines;p.instanceId=1;
    rewardKill(game,p,{&p},bossNpc(1));
    assert(game.instances()[0].completedEncounters==(1u<<6));
    const auto& corpse=game.npcs()[0];
    // 4.1797 Creature::setDeathState(JUST_DIED): m_respawnTime = now + m_respawnDelay + m_corpseDelay - the spawn's
    // 86400 s count from the corpse's removal (4.1033), VanCleef an elite (CORPSE_DECAY_ELITE 300 s).
    constexpr uint32_t kEliteCorpseSeconds=300;
    assert(corpse.dead&&corpse.respawnTimer==float(86400+kEliteCorpseSeconds)&&corpse.lootable&&!corpse.rolledLoot.empty());
    const auto rolled=corpse.rolledLoot;
    const auto respawns=game.instanceRespawns();
    assert(respawns.size()==1&&respawns[0].instanceId==1&&respawns[0].spawnId==kVanCleefSpawn&&respawns[0].remainingSeconds==86400+kEliteCorpseSeconds);
    std::string why;assert(game.execute(p,{LocalAction::Loot,corpse.guid,0},{&p},why)&&why=="Loot received");
    for(const auto& s:rolled)assert(std::count_if(p.inventory.begin(),p.inventory.end(),[&](const auto& st){return st.itemId==s.itemId;}));
    assert(!game.execute(p,{LocalAction::Loot,corpse.guid,0},{&p},why));
    // Outside an instance no instance respawn is kept: the spawn's own spawntimesecs (4.1032, creature.spawntimesecs -
    // VanCleef's row carries 86400 too, not the definition's 300) plus the elite corpse.
    {
        LocalGameplay open;open.useContent(content);auto q=rewardPlayer(kPlayer);q.mapId=kDeadmines;auto n=bossNpc(0);n.instanceId=0;n.guid=0xf130000000000000ULL|kVanCleefSpawn;
        const auto* own=localWorldRespawn(kVanCleefSpawn);assert(own);
        rewardKill(open,q,{&q},n);assert(open.npcs()[0].respawnTimer==float(std::max<uint32_t>(own->seconds,1)+kEliteCorpseSeconds)&&open.instanceRespawns().empty());
    }
    std::cout<<"PASS boss kill: VanCleef credits bit 6 of instance 1, stays dead for his 86400 s after his 300 s corpse, and hands his looter the rolled table\n";

    // ---- 2.97 instance doors and buttons: GameObject::Use -> UseDoorOrButton,
    // the auto-close of GameObject::Update, the locks, InstanceMap::Reset.
    {
        LocalGameplay doors;doors.useContent(content);
        assert(doors.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,2}},error));
        auto a=rewardPlayer(kPlayer);a.mapId=kDeadmines;a.instanceId=1;
        auto b=rewardPlayer(2);b.mapId=kDeadmines;b.instanceId=2;
        const auto* door=doors.content().gameObject(kDoor);assert(door&&door->instanceObject&&door->blocking);
        // Every copy of the map shows it, the open world does not.
        auto outside=a;outside.instanceId=0;
        assert(localGameObjectVisible(*door,a)&&localGameObjectVisible(*door,b)&&!localGameObjectVisible(*door,outside));
        auto s=doors.instanceObjectState(1,kDoor);assert(!s.open&&!s.activated&&s.revision==1&&doors.instanceObjectStates().empty());
        const auto* near=doors.nearbyGameObject(a);assert(near&&(near->id==kDoor||near->id==kSeal));
        LocalRealmCommand use{LocalAction::UseGameObject,localGameObjectGuid(kDoor),kDoor};use.bid=s.revision;
        assert(doors.execute(a,use,{&a,&b},why)&&why=="Opened Portcullis");
        s=doors.instanceObjectState(1,kDoor);assert(s.open&&s.activated&&s.remainingMs==10000&&s.revision==2);
        assert(!doors.instanceObjectState(2,kDoor).open&&doors.instanceObjectStates().size()==1);
        // The state the client saw has changed; the activated door is not ready.
        assert(!doors.execute(a,use,{&a},why)&&why=="Object state changed; try again");
        use.bid=2;assert(!doors.execute(a,use,{&a},why)&&why=="Object is not ready yet");
        // GameObject::Update: after its 10 s the door closes and is ready again.
        for(unsigned t=0;t<39;++t)doors.tick(.25f,{&a});
        assert(doors.instanceObjectState(1,kDoor).open);
        for(unsigned t=0;t<2;++t)doors.tick(.25f,{&a});
        s=doors.instanceObjectState(1,kDoor);assert(!s.open&&!s.activated&&!s.remainingMs&&s.revision==3);
        use.bid=3;assert(doors.execute(a,use,{&a},why)&&doors.instanceObjectState(1,kDoor).open);
        // Without an auto-close time the seal stays activated.
        LocalRealmCommand press{LocalAction::UseGameObject,localGameObjectGuid(kSeal),kSeal};press.bid=1;
        assert(doors.execute(b,press,{&b},why)&&why=="Opened Seal");
        for(unsigned t=0;t<80;++t)doors.tick(.25f,{&b});
        s=doors.instanceObjectState(2,kSeal);assert(s.open&&s.activated&&!s.remainingMs);
        assert(!doors.instanceObjectState(1,kSeal).open);
        // A gate only scripts open, and a door a script locked, refuse a hand.
        LocalRealmCommand gate{LocalAction::UseGameObject,localGameObjectGuid(kGate),kGate};gate.bid=1;
        assert(!doors.execute(a,gate,{&a},why)&&why=="It's locked.");
        assert(doors.content().instanceObjectsNear(kDeadmines,0,0,50).size()==3);
        for(auto at:{a,[&]{auto p=a;p.y=-3;return p;}()})if(const auto* n=doors.nearbyGameObject(at))assert(n->id!=kGate);
        assert(doors.restoreInstanceObjectStates({{1,kDoor,7,false,false,kLocalGoFlagLocked,0}},error));
        use.bid=7;assert(!doors.execute(a,use,{&a},why)&&why=="It's locked.");
        assert(!doors.nearbyGameObject(a)||doors.nearbyGameObject(a)->id!=kDoor);
        // Invalid rows: an unbound instance, a countdown without activation or
        // an auto-close time, a repeated object, a non-door.
        assert(!doors.restoreInstanceObjectStates({{9,kDoor,1,true,true,0,0}},error));
        assert(!doors.validInstanceObjectStates({{1,kDoor,1,true,false,0,500}},true)&&!doors.validInstanceObjectStates({{1,kSeal,1,true,true,0,500}},true));
        assert(!doors.validInstanceObjectStates({{1,kDoor,1,true,true,0,0},{1,kDoor,2,true,true,0,0}},true));
        assert(!doors.validInstanceObjectStates({{1,kDoor,0,true,true,0,0}},true)&&doors.validInstanceObjectStates({{9,kDoor,1,true,true,0,0}},false));
        // InstanceMap::Reset: the reset instances' objects return to their spawns.
        assert(doors.restoreInstanceObjectStates({{1,kDoor,4,true,true,0,3000},{2,kSeal,2,true,true,0,0}},error));
        a.mapId=0;a.instanceId=0;
        assert(doors.execute(a,{LocalAction::ResetInstances},{&a,&b},why));
        assert(doors.instances().size()==1&&doors.instances()[0].id==2);
        const auto kept=doors.instanceObjectStates();assert(kept.size()==1&&kept[0].instanceId==2&&kept[0].id==kSeal);
        assert(!doors.instanceObjectState(1,kDoor).open);
        std::cout<<"PASS instance doors: each instance keeps its own state; a hand opens a usable door with the revision it saw, it closes after its auto-close time, a seal without one stays activated, locks and script-only gates refuse, a reset returns the spawns\n";
    }

    // ---- 2.98 InstanceScript boss states and DoorData.
    {
        assert(localInstanceBossCount(kBlackwingLair)==8&&localInstanceBossCount(229)==23&&!localInstanceBossCount(kDeadmines));
        const auto* boss=localInstanceBoss(kBlackwingLair,kRazorgore);
        // 3.02: his JustSummoned keeps summons.Summon but zones no summon.
        assert(boss&&boss->bossId==0&&boss->flags==(kLocalBossFlagEngage|kLocalBossFlagDeath|kLocalBossFlagEvade|kLocalBossFlagSummonTrack));
        const auto pairRules=localInstanceDoorRules(kBlackwingLair,179117);assert(pairRules.second-pairRules.first==2);
        uint8_t states[8]{};const auto at=[&](uint32_t b){return states[b];};
        assert(!localInstanceDoorOpen(pairRules,at));                          // passage boss 6 not done
        states[6]=kLocalBossDone;assert(localInstanceDoorOpen(pairRules,at));
        states[7]=kLocalBossInProgress;assert(!localInstanceDoorOpen(pairRules,at)); // room boss 7 fighting
        LocalGameplay bwl;bwl.useContent(content);
        assert(bwl.restoreInstances({{1,kBlackwingLair,kPlayer}},error));
        // AddDoor -> UpdateDoorState: every door as its bosses say (the spawn
        // said open); the viewer's rows carry the doors the rules moved.
        assert(bwl.instanceObjectState(1,kRoomDoor).open&&!bwl.instanceObjectState(1,kPassageDoor).open&&!bwl.instanceObjectState(1,kPairDoor).open);
        auto rows=bwl.instanceObjectStatesFor(1);
        assert(rows.size()==2&&bwl.instanceObjectStates().empty());
        auto p=rewardPlayer(kPlayer);p.mapId=kBlackwingLair;p.instanceId=1;p.knownSpells={1,2};
        LocalRealmNpc razor;razor.guid=0xf130000000000000ULL|(1ULL<<32)|kRazorgoreSpawn;razor.entry=kRazorgore;razor.spawnId=kRazorgoreSpawn;
        razor.name="Razorgore the Untamed";razor.health=razor.maxHealth=10;razor.hostile=true;razor.mapId=kBlackwingLair;razor.instanceId=1;
        // 4.1797 40 yd off, not 5: Razorgore swings with his own creature_template damage (a level 63 boss), and a swing
        // that landed within the second killed the level 1 fixture character (60 health) - his evade reopened the door.
        // From 40 yd his chase does not reach melee in the second the test ticks (a dungeon has no leash).
        razor.x=razor.y=razor.z=razor.homeX=razor.homeY=razor.homeZ=0;razor.x=razor.homeX=40;
        bwl.setRemoteNpcs({razor});
        // BossAI::_JustEngagedWith: IN_PROGRESS closes the room door.
        assert(bwl.execute(p,{LocalAction::CastSpell,razor.guid,2},{&p},why));
        for(unsigned t=0;t<4;++t)bwl.tick(.25f,{&p});
        assert(bwl.npcs().size()==1&&!bwl.npcs()[0].dead&&bwl.npcs()[0].targetGuid==kPlayer);
        assert(bwl.instanceBossState(1,0)==kLocalBossInProgress&&!bwl.instanceObjectState(1,kRoomDoor).open);
        const auto closed=bwl.instanceObjectState(1,kRoomDoor);assert(closed.revision==2&&bwl.instanceObjectStates().size()==1);
        // BossAI::_EnterEvadeMode: the fight ends (the character died), NOT_STARTED opens it again.
        p.dead=true;p.health=0;
        for(unsigned t=0;t<4;++t)bwl.tick(.25f,{&p});
        assert(bwl.instanceBossState(1,0)==kLocalBossNotStarted&&bwl.instanceObjectState(1,kRoomDoor).open);
        p.dead=false;p.health=p.maxHealth;
        // BossAI::_JustDied: DONE opens the passage; the room stays open.
        p.globalCooldownMs=0;p.cooldowns.clear();
        assert(bwl.execute(p,{LocalAction::CastSpell,razor.guid,1},{&p},why)&&bwl.npcs()[0].dead);
        assert(bwl.instanceBossState(1,0)==kLocalBossDone&&bwl.instanceObjectState(1,kPassageDoor).open&&bwl.instanceObjectState(1,kRoomDoor).open);
        assert(bwl.instances()[0].bossStates.size()==1&&bwl.instances()[0].bossStates[0]==kLocalBossDone);
        // BossAI::CanRespawn: a DONE boss stays dead past its respawn time.
        for(unsigned t=0;t<40;++t)bwl.tick(.25f,{&p});
        assert(!bwl.npcs().empty()&&bwl.npcs()[0].dead);
        // The pair door: passage boss 6 done opens it, room boss 7 in progress closes it.
        assert(bwl.restoreInstances({{1,kBlackwingLair,kPlayer,0,{kLocalBossDone,0,0,0,0,0,kLocalBossDone}}},error));
        assert(bwl.instanceObjectState(1,kPairDoor).open&&bwl.instanceObjectState(1,kPassageDoor).open);
        assert(bwl.restoreInstances({{1,kBlackwingLair,kPlayer,0,{kLocalBossDone,0,0,0,0,0,kLocalBossDone,kLocalBossInProgress}}},error));
        assert(!bwl.instanceObjectState(1,kPairDoor).open);
        // Saved states: at most SetBossNumber, each an EncounterState.
        assert(!bwl.restoreInstances({{1,kBlackwingLair,kPlayer,0,std::vector<uint8_t>(9,0)}},error));
        assert(!bwl.restoreInstances({{1,kBlackwingLair,kPlayer,0,{5}}},error));
        assert(!bwl.restoreInstances({{1,kDeadmines,kPlayer,0,{0}}},error));
        // Save50 (InstanceScript::ReadSaveDataBossStates): DONE stays, IN_PROGRESS loads NOT_STARTED.
        {
            char saveTemp[]="/tmp/wowps-0298-XXXXXX";auto* saveDir=mkdtemp(saveTemp);assert(saveDir);
            LocalRealm realm;auto& r=*realm.impl_;r.state=LocalRealmState::SinglePlayer;r.realmId=98;r.directory=saveDir;
            r.gameplay.useContent(content);
            assert(r.gameplay.restoreInstances({{4,kBlackwingLair,kPlayer,0,{kLocalBossDone,kLocalBossInProgress}}},error));
            auto self=rewardPlayer(kPlayer);self.mapId=0;self.instanceId=0;r.self=self;r.saved={{{1,11},self}};r.refreshPlayers();
            assert(r.saveRealm());
            LocalRealm::Impl loaded;loaded.gameplay.useContent(content);assert(loaded.parseSave(std::string(saveDir)+"/realm.wprs"));
            assert(loaded.restoredInstances.size()==1&&(loaded.restoredInstances[0].bossStates==std::vector<uint8_t>{kLocalBossDone,kLocalBossNotStarted}));
            assert(loaded.gameplay.restoreInstances(loaded.restoredInstances,error)&&loaded.gameplay.instanceObjectState(4,kPassageDoor).open);
            // The host's deck for a viewer in the instance carries the doors the bosses moved.
            auto viewer=rewardPlayer(2);viewer.mapId=kBlackwingLair;viewer.instanceId=4;
            const auto deck=r.instanceObjectsFor(viewer);
            assert(std::any_of(deck.begin(),deck.end(),[](const auto& o){return o.id==kPairDoor&&!o.open;}));
            assert(std::none_of(deck.begin(),deck.end(),[](const auto& o){return o.id==kPassageDoor;})); // open = its spawn
        }
        std::cout<<"PASS boss states and DoorData: Razorgore's engage closes his room door, the evade opens it, his death opens the passage and he stays dead; a door of two rules needs both; saved states are bounded by SetBossNumber and reload as ReadSaveDataBossStates; the viewer's deck carries the doors the bosses moved\n";
    }

    // ---- Save48, Player::ResetInstances, and its atomic save.
    char temp[]="/tmp/wowps-0296-XXXXXX";auto* dir=mkdtemp(temp);assert(dir);
    LocalRealm realm;auto& h=*realm.impl_;
    h.state=LocalRealmState::SinglePlayer;h.realmId=77;h.directory=dir;
    h.gameplay.useContent(content);
    assert(h.gameplay.restoreInstances({{1,kDeadmines,kPlayer,1u<<6},{2,33,kPlayer}},error));
    assert(h.gameplay.restoreInstanceRespawns({{1,kVanCleefSpawn,86400},{2,77,600}},error));
    const LocalInstanceObjectState portcullis{1,kDoor,3,true,true,0,4000};
    assert(h.gameplay.restoreInstanceObjectStates({portcullis},error)); // 2.97 Save49
    auto self=rewardPlayer(kPlayer);self.mapId=0;self.instanceId=0;h.self=self;
    h.saved={{{1,11},self}};h.refreshPlayers();
    assert(h.saveRealm());
    {
        LocalRealm::Impl loaded;loaded.gameplay.useContent(content);assert(loaded.parseSave(std::string(dir)+"/realm.wprs"));
        assert(loaded.restoredInstances.size()==2&&loaded.restoredInstances[0].completedEncounters==(1u<<6)&&!loaded.restoredInstances[1].completedEncounters);
        assert(loaded.gameplay.restoreInstances(loaded.restoredInstances,error)&&loaded.gameplay.restoreInstanceRespawns(loaded.restoredInstanceRespawns,error));
        const auto back=loaded.gameplay.instanceRespawns();
        assert(back.size()==2&&back[0].spawnId==kVanCleefSpawn&&back[0].remainingSeconds==86400&&back[1].instanceId==2&&back[1].remainingSeconds==600);
        assert(loaded.restoredInstanceObjects.size()==1&&loaded.restoredInstanceObjects[0]==portcullis);
        assert(loaded.gameplay.restoreInstanceObjectStates(loaded.restoredInstanceObjects,error)&&loaded.gameplay.instanceObjectState(1,kDoor)==portcullis);
    }
    // 3.00 Save51: a raid save's reset day and permanent binds, the hourly entries.
    {
        char saveTemp[]="/tmp/wowps-0300-XXXXXX";auto* saveDir=mkdtemp(saveTemp);assert(saveDir);
        LocalRealm raidRealm;auto& r=*raidRealm.impl_;r.state=LocalRealmState::SinglePlayer;r.realmId=300;r.directory=saveDir;
        r.gameplay.useContent(content);
        LocalInstanceState raid{5,kBlackwingLair,kPlayer};raid.resetDay=20006;raid.permanentPlayers={kPlayer,2};
        // 3.01 Save52: Blackrock Depths saves its Tomb of the Seven (4) and
        // turns IN_PROGRESS into NOT_STARTED on load; the Karazhan type 35 is not saved.
        LocalInstanceState brd{7,230,kPlayer};brd.data={{2,kLocalBossDone},{4,kLocalBossInProgress}};
        LocalInstanceState kara{8,532,kPlayer};kara.data={{35,7}};
        assert(r.gameplay.restoreInstances({raid,{6,kDeadmines,kPlayer},brd,kara},error));
        assert(r.gameplay.restoreInstanceEntryTimes({{kPlayer,6,1200},{kPlayer,3,300}},error));
        auto me=rewardPlayer(kPlayer);me.mapId=0;me.instanceId=0;r.self=me;r.saved={{{1,11},me}};r.refreshPlayers();
        assert(r.saveRealm());
        LocalRealm::Impl loaded;loaded.gameplay.useContent(content);assert(loaded.parseSave(std::string(saveDir)+"/realm.wprs"));
        assert(loaded.restoredInstances.size()==4&&loaded.restoredInstances[0].resetDay==20006&&
               (loaded.restoredInstances[0].permanentPlayers==std::vector<uint64_t>{kPlayer,2})&&loaded.restoredInstances[1].permanentPlayers.empty());
        assert((loaded.restoredInstances[2].data==std::vector<std::pair<uint32_t,uint32_t>>{{2,kLocalBossDone},{4,kLocalBossNotStarted}}));
        assert(loaded.restoredInstances[3].data.empty());
        assert((loaded.restoredInstanceEntries==std::vector<LocalInstanceEntryTime>{{kPlayer,6,1200},{kPlayer,3,300}}));
        assert(loaded.gameplay.restoreInstances(loaded.restoredInstances,error)&&loaded.gameplay.restoreInstanceEntryTimes(loaded.restoredInstanceEntries,error));
    }
    // Invalid respawns are refused: an unknown instance, a zero or too long delay.
    assert(!h.gameplay.restoreInstanceRespawns({{9,1,10}},error)&&!h.gameplay.restoreInstanceRespawns({{1,1,0}},error)&&
           !h.gameplay.restoreInstanceRespawns({{1,1,kLocalMaxInstanceRespawnSeconds+1}},error));
    // Someone inside instance 2 keeps it; a failed write keeps both.
    auto inside=rewardPlayer(2);inside.mapId=33;inside.instanceId=2;
    auto& saved=h.saved[0].player;
    h.gameplay.setPartyMembership({});
    const auto good=h.directory;h.directory+="/missing";
    assert(!h.runCommand(saved,{LocalAction::ResetInstances},why)&&h.gameplay.instances().size()==2&&h.gameplay.instanceRespawns().size()==2);
    assert(h.gameplay.instanceObjectStates().size()==1&&h.gameplay.instanceObjectState(1,kDoor)==portcullis);
    h.directory=good;
    assert(h.gameplay.execute(saved,{LocalAction::ResetInstances},{&saved,&inside},why));
    assert(why.find("has been reset.")!=std::string::npos&&why.find("There are players still inside the instance.")!=std::string::npos);
    assert(h.gameplay.instances().size()==1&&h.gameplay.instances()[0].id==2);
    assert(h.gameplay.instanceRespawns().size()==1&&h.gameplay.instanceRespawns()[0].instanceId==2);
    assert(h.gameplay.instanceObjectStates().empty()&&!h.gameplay.instanceObjectState(1,kDoor).open);
    // With nobody inside the reset clears the rest and is saved atomically.
    assert(h.runCommand(saved,{LocalAction::ResetInstances},why)&&h.gameplay.instances().empty()&&h.gameplay.instanceRespawns().empty());
    {LocalRealm::Impl loaded;loaded.gameplay.useContent(content);assert(loaded.parseSave(good+"/realm.wprs")&&loaded.restoredInstances.empty()&&loaded.restoredInstanceRespawns.empty());}
    // A party member who does not lead cannot reset; a raid keeps its save.
    {
        LocalGameplay party;party.useContent(content);LocalParty group;group.id=5;group.members={7,kPlayer};assert(party.setPartyMembership({group}));
        auto member=rewardPlayer(kPlayer);assert(!party.execute(member,{LocalAction::ResetInstances},{&member},why)&&why=="Only the party leader can reset instances");
        LocalGameplay raid;raid.useContent(content);assert(raid.setClientMaps({{409,2,40,0,"Molten Core"}},error));
        assert(raid.restoreInstances({{3,409,kPlayer}},error));auto solo=rewardPlayer(kPlayer);
        assert(raid.execute(solo,{LocalAction::ResetInstances},{&solo},why)&&why.empty()&&raid.instances().size()==1);
    }
    std::cout<<"PASS Save48/Save49/Save51 and Player::ResetInstances: the encounter mask, respawns, door states, reset days, permanent binds, hourly entries and script data reload, a reset spares an occupied instance and raids, only a leader resets a party's, a failed write rolls the reset back\n";
    // ---- 2.97 LAN114: the host's instance object deck to a guest in the
    // instance; the guest uses the door through the revision it was shown.
    {
        char lanTemp[]="/tmp/wowps-0297-lan-XXXXXX";const auto* lanDir=mkdtemp(lanTemp);assert(lanDir);
        LocalRealm hostRealm,guestRealm;auto& host=*hostRealm.impl_;auto& guest=*guestRealm.impl_;
        host.state=LocalRealmState::Hosting;guest.state=LocalRealmState::Connected;host.realmId=guest.realmId=97;host.directory=lanDir;
        host.gameplay.useContent(content);guest.gameplay.useContent(content);
        assert(host.gameplay.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,3}},error));
        host.self=rewardPlayer(kPlayer);host.self.mapId=kDeadmines;host.self.instanceId=1;
        guest.self=rewardPlayer(2);guest.self.mapId=kDeadmines;guest.self.instanceId=1;guest.self.x=1;
        auto other=rewardPlayer(3);other.mapId=kDeadmines;other.instanceId=2;
        host.saved={{{1,11},host.self},{{2,22},guest.self},{{3,33},other}};host.refreshPlayers();guest.players=host.players;
        assert(host.openSocket(0)&&guest.openSocket(0));guest.host=loopback(host.port);guest.session=654;
        LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(guest.port);peer.session=guest.session;peer.loading=false;host.peers.push_back(peer);
        auto receiveGuest=[&]{for(const auto& packet:drain(guest.socket))deliver(guest,packet);};
        // Nothing before the deck: the guest cannot name a state it has not seen.
        assert(!guestRealm.instanceObjectState(kDoor)&&!guestRealm.useGameObject(kDoor)&&guest.actionStatus=="Waiting for shared object state");
        host.instanceObjectDeck(host.peers[0],++host.instanceObjectTick);receiveGuest();
        auto seen=guestRealm.instanceObjectState(kDoor);assert(seen&&!seen->open&&!seen->activated&&seen->revision==1);
        assert(guestRealm.useGameObject(kDoor));guestRealm.update(.21f);host.receive();receiveGuest();
        seen=guestRealm.instanceObjectState(kDoor);
        assert(seen&&seen->open&&seen->activated&&seen->revision==2&&*seen==*hostRealm.instanceObjectState(kDoor));
        assert(!host.gameplay.instanceObjectState(2,kDoor).open&&host.instanceObjectsFor(other).empty());
        // A second use with the old revision is refused by the authority.
        Writer stale;stale.u32(host.peers[0].lastCommand+1);stale.u8(uint8_t(LocalAction::UseGameObject));stale.u64(localGameObjectGuid(kDoor));stale.u32(kDoor);
        stale.u32(1);stale.u32(0);stale.u32(0);stale.u64(0);guest.send(Message::Command,guest.session,stale,guest.host);host.receive();receiveGuest();
        assert(host.gameplay.instanceObjectState(1,kDoor).revision==2);
        // The auto-close reaches the guest with the next deck.
        for(unsigned t=0;t<41;++t)host.gameplay.tick(.25f,host.activePlayers());
        host.instanceObjectDeck(host.peers[0],++host.instanceObjectTick);receiveGuest();
        seen=guestRealm.instanceObjectState(kDoor);assert(seen&&!seen->open&&!seen->activated&&seen->revision==3);
        // A deck for another instance, or an older deck, changes nothing.
        host.saved[1].player.instanceId=2;assert(host.gameplay.restoreInstanceObjectStates({{2,kDoor,5,true,true,0,0}},error));
        host.instanceObjectDeck(host.peers[0],++host.instanceObjectTick);receiveGuest();host.saved[1].player.instanceId=1;
        seen=guestRealm.instanceObjectState(kDoor);assert(seen&&!seen->open&&seen->revision==3);
        const auto older=host.instanceObjectTick-2;host.instanceObjectDeck(host.peers[0],older);receiveGuest();
        assert(guestRealm.instanceObjectState(kDoor)->revision==3);
        // Leaving the instance drops the replicated copy.
        guest.self.instanceId=0;assert(!guestRealm.instanceObjectState(kDoor));
        std::cout<<"PASS LAN114: the guest sees its instance's doors only after the host's deck, opens one with the revision it was shown, sees it close again, and ignores decks of other instances or older ticks\n";
    }
    // ---- The shipped catalog: every encounter boss it carries loads (records up
    // to LocalWorldCatalog::MaxRecordBytes) with its rolled table, and rolls.
    if(argc>=2) {
        LocalGameplay production;assert(production.loadContent(argv[1],error));
        // GOOBER gossip owners occupy their own catalog index; the Altar's
        // menu is therefore readable without colliding with creature flags.
        LocalGossipOwner altarGossip;
        assert(production.content().catalog->gameObjectGossipOwner(148836,altarGossip));
        assert(altarGossip.entry==148836&&altarGossip.menuId==1288&&!altarGossip.npcFlags);
        LocalGossipMenu altarMenu;assert(production.content().catalog->gossipMenu(altarGossip.menuId,altarMenu,error));
        assert(altarMenu.id==1288&&altarMenu.texts.size()==1&&altarMenu.options.size()==1);
        std::cout<<"PASS GOOBER gossip catalog: Altar of Hakkar resolves GO entry 148836 to pinned menu 1288 with its text and option\n";
        const auto* altarSpawn=production.content().gameObject(kLocalInstanceObjectIdBit|11922u);
        assert(altarSpawn&&altarSpawn->entry==148836&&altarSpawn->gossipMenuId==1288&&altarSpawn->instanceObject);
        LocalRealm dialogueRealm;auto& dialogue=*dialogueRealm.impl_;
        dialogue.gameplay.useContent(production.sharedContent());
        // 4.1797 an instance object's dialogue needs its instance state (LocalRealm::instanceObjectState answers only a
        // realm that runs: a single-player or hosting authority, or a connected guest) - the realm plays single-player.
        dialogue.state=LocalRealmState::SinglePlayer;
        dialogue.self.guid=7001;dialogue.self.mapId=altarSpawn->mapId;dialogue.self.instanceId=109;
        dialogue.self.x=altarSpawn->x;dialogue.self.y=altarSpawn->y;dialogue.self.z=altarSpawn->z;
        LocalRealmNpc dialoguePartner;
        assert(dialogueRealm.dialogueTarget(localGameObjectGuid(altarSpawn->id),dialoguePartner));
        assert(dialoguePartner.guid==localGameObjectGuid(altarSpawn->id)&&dialoguePartner.entry==148836&&
               dialoguePartner.mapId==altarSpawn->mapId&&dialoguePartner.name==altarSpawn->name);
        assert(!dialogueRealm.dialogueTarget(localGameObjectGuid(0xfffffffeu),dialoguePartner));
        std::cout<<"PASS Altar of Hakkar dialogueTarget preserves its GameObject GUID and authored placement\n";
        const auto& c=production.content();size_t bosses=0,tables=0,references=0;
        std::mt19937 rng(11);
        for(const auto& e:kLocalInstanceEncounters) {
            if(e.id==UINT32_MAX||e.difficulty||e.creditType!=kLocalEncounterCreditKill)continue;
            const auto* npc=c.npc(e.creditEntry);if(!npc){assert(c.catalogError.empty());continue;}++bosses;
            if(npc->lootTable.empty())continue;++tables;references+=npc->lootRefs.size();
            assert(validLocalCreatureLootTable(npc->lootTable,npc->lootRefs));
            const auto loot=localRollCreatureLoot(npc->lootTable,npc->lootRefs,rng,[](uint32_t){return false;},
                [&](uint32_t id){const auto* item=c.item(id);return item&&item->inventoryType;});
            for(const auto& s:loot)assert(c.item(s.itemId));
        }
        const auto* vanCleef=c.npc(kVanCleef);
        assert(vanCleef&&!vanCleef->lootTable.empty()&&bosses>=330&&tables>=325);
        std::cout<<"PASS shipped catalog: "<<bosses<<" normal-difficulty encounter bosses, "<<tables<<" rolled loot tables with "<<references<<" references load and roll\n";
        // 2.97: the catalog's instance objects.
        const auto* factory=c.gameObject(kFactoryDoor);
        assert(factory&&factory->instanceObject&&factory->kind==LocalGameObjectKind::Door&&factory->entry==13965&&factory->mapId==kDeadmines);
        assert(factory->blocking&&!factory->playerUsable&&(factory->flags&kLocalGoFlagLocked)&&!factory->initialOpen);
        const auto near=c.instanceObjectsNear(kDeadmines,-192.915f,-448.211f,30);
        assert(std::any_of(near.begin(),near.end(),[](const auto* o){return o->id==kFactoryDoor;}));
        std::cout<<"PASS shipped instance objects: the Factory Door is a locked, script-only, blocking door of the Deadmines\n";
    }
    // Rhahk'Zor's death row (SMART_ACTION_ACTIVATE_GOBJECT at gameobject guid
    // 30533) opens the Factory Door of his own instance only. His rows are
    // usable with the client's creature spells, as the application installs them.
    if(argc>=3) {
        LocalGameplay production;assert(production.loadContent(argv[1],error));const auto& c=production.content();
        const std::filesystem::path dir=argv[2];
        const auto bytes=[](const std::filesystem::path& path){std::ifstream in(path,std::ios::binary);return std::vector<uint8_t>{std::istreambuf_iterator<char>(in),{}};};
        static wowee::pipeline::DBCFile spellDbc,rangeDbc,castDbc,durationDbc,radiusDbc,summonDbc;
        assert(spellDbc.load(bytes(dir/"Spell.dbc"))&&rangeDbc.load(bytes(dir/"SpellRange.dbc"))&&castDbc.load(bytes(dir/"SpellCastTimes.dbc"))&&
               durationDbc.load(bytes(dir/"SpellDuration.dbc"))&&radiusDbc.load(bytes(dir/"SpellRadius.dbc"))&&summonDbc.load(bytes(dir/"SummonProperties.dbc")));
        detail::ClientSpellTables t;t.spells=&spellDbc;t.ranges=&rangeDbc;t.casts=&castDbc;t.durations=&durationDbc;t.radii=&radiusDbc;t.summons=&summonDbc;t.ready=true;
        t.buildIndex(&spellDbc,t.spellIndex);t.buildIndex(&rangeDbc,t.rangeIndex);t.buildIndex(&castDbc,t.castIndex);t.buildIndex(&durationDbc,t.durationIndex);
        t.buildIndex(&radiusDbc,t.radiusIndex);t.buildIndex(&summonDbc,t.summonIndex);
        std::vector<LocalSpellDefinition> spells;importLocalNpcSpells(t,spells);
        assert(production.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,2}},error));
        LocalSpellDefinition smite;smite.id=990097;smite.name="Test smite";smite.clientSpell=true;smite.allowableClasses=0x7ff;
        smite.damage=smite.damageMax=10000000;smite.range=100;smite.schoolMask=1;spells.push_back(smite);
        auto poke=smite;poke.id=990098;poke.name="Test poke";poke.damage=poke.damageMax=1;spells.push_back(poke);
        // 3.02: a sixth of Darkweaver Syth's health (below).
        auto chip=smite;chip.id=990099;chip.name="Test chip";chip.damage=chip.damageMax=c.npc(18472)->health/6;spells.push_back(chip);
        assert(production.setStarterSpells(spells,"instance state test",error));
        std::string why;
        {
            // The player's faction template and a hostile one for Rhahk'Zor's
            // (the client's FactionTemplate.dbc is not part of this test).
            const auto* def=c.npc(kRhahkZor);assert(def&&def->faction);
            LocalFactionTemplate mine;mine.id=1;mine.faction=1;mine.factionGroup=1;
            LocalFactionTemplate defias;defias.id=def->faction;defias.faction=def->faction;defias.enemyGroup=1;
            // 2.98: Razorgore's faction as well (Blackwing Lair below).
            const auto* razor=c.npc(kRazorgore);assert(razor&&razor->faction&&razor->faction!=def->faction);
            LocalFactionTemplate blackwing;blackwing.id=razor->faction;blackwing.faction=razor->faction;blackwing.enemyGroup=1;
            // 2.99: Highlord Omokk's faction (Lower Blackrock Spire) too.
            const auto* omokk=c.npc(kOmokk);assert(omokk&&omokk->faction);
            LocalFactionTemplate spire;spire.id=omokk->faction;spire.faction=omokk->faction;spire.enemyGroup=1;
            std::array<uint32_t,12> races{};races.fill(1);
            std::vector<LocalFactionTemplate> templates{mine,defias,blackwing};
            if(std::none_of(templates.begin(),templates.end(),[&](const auto& t){return t.id==spire.id;}))templates.push_back(spire);
            // P16 the Fires of Aku'mai's summons (Blackfathom Deeps), Grand Warlock Nethekurse (the Shattered Halls) and Archaedas (Uldaman).
            for(const uint32_t entry:{4823u,4978u,4977u,4825u,16807u,2748u})if(const auto* d=c.npc(entry);d&&d->faction&&
                std::none_of(templates.begin(),templates.end(),[&](const auto& t){return t.id==d->faction;})) {
                LocalFactionTemplate hostile;hostile.id=d->faction;hostile.faction=d->faction;hostile.enemyGroup=1;templates.push_back(hostile);
            }
            std::sort(templates.begin(),templates.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            assert(production.setFactionTemplates(templates,races,error));
        }
        LocalRealmPlayer hero;hero.guid=kPlayer;hero.name="Hero";hero.race=1;hero.classId=1;production.initializePlayer(hero,true);
        hero.mapId=kDeadmines;hero.instanceId=1;hero.x=-192.915f+6;hero.y=-448.211f;hero.z=54.434f;hero.level=80;hero.knownSpells.push_back(smite.id);
        for(unsigned t=0;t<4;++t)production.tick(.25f,{&hero});
        const auto rhahk=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==kRhahkZorSpawn&&n.instanceId==1;});
        assert(rhahk!=production.npcs().end()&&rhahk->entry==kRhahkZor&&!rhahk->dead);
        const uint64_t rhahkGuid=rhahk->guid;
        hero.globalCooldownMs=0;
        if(!production.execute(hero,{LocalAction::CastSpell,rhahkGuid,smite.id},{&hero},why)){std::cerr<<"cast: "<<why<<"\n";assert(false);}
        for(unsigned t=0;t<8;++t)production.tick(.25f,{&hero});
        const auto body=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.guid==rhahkGuid;});
        assert(body!=production.npcs().end()&&body->dead);
        const auto opened=production.instanceObjectState(1,kFactoryDoor);
        assert(opened.open&&opened.activated&&!opened.remainingMs&&opened.revision==2);
        assert(!production.instanceObjectState(2,kFactoryDoor).open);
        const auto* credit=localInstanceEncounter(kDeadmines,0,kLocalEncounterCreditKill,kRhahkZor);
        assert(credit&&(production.instances()[0].completedEncounters&(1u<<credit->bit)));
        // No hand opens it back: the door stays as the script left it.
        LocalRealmCommand shut{LocalAction::UseGameObject,localGameObjectGuid(kFactoryDoor),kFactoryDoor};shut.bid=2;
        hero.x=-191.415f;hero.y=-455.f;hero.z=54.439f;
        assert(!production.execute(hero,shut,{&hero},why));
        std::cout<<"PASS Rhahk'Zor: his death row opens the Factory Door of his instance (and credits his encounter); the other instance's door stays shut\n";
        // 2.98: Blackwing Lair's DoorData. Razorgore (spawn 84388) is boss 0:
        // his passage (Doodad_BOSSGATE01, entry 175946) opens with his death,
        // the room portcullis (176964) stands open, the next boss gate (179117,
        // passage on Chromaggus) stays shut.
        {
            constexpr uint32_t kBossGate=kLocalInstanceObjectIdBit|7230,kRoomPortcullis=kLocalInstanceObjectIdBit|75158,kChromaggusGate=kLocalInstanceObjectIdBit|75164;
            const auto* gate=c.gameObject(kBossGate);assert(gate&&gate->entry==175946&&gate->blocking&&!gate->initialOpen);
            assert(production.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,2},{3,kBlackwingLair,kPlayer}},error));
            assert(!production.instanceObjectState(3,kBossGate).open&&production.instanceObjectState(3,kRoomPortcullis).open&&!production.instanceObjectState(3,kChromaggusGate).open);
            LocalRealmPlayer raider;raider.guid=kPlayer;raider.name="Raider";raider.race=1;raider.classId=1;production.initializePlayer(raider,true);
            raider.mapId=kBlackwingLair;raider.instanceId=3;raider.x=-7570.64f+6;raider.y=-1090.02f;raider.z=413.56f;raider.level=80;raider.knownSpells.push_back(smite.id);
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&raider});
            const auto razorgore=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==84388&&n.instanceId==3;});
            assert(razorgore!=production.npcs().end()&&!razorgore->dead);
            const uint64_t razorGuid=razorgore->guid;raider.globalCooldownMs=0;
            if(!production.execute(raider,{LocalAction::CastSpell,razorGuid,smite.id},{&raider},why)){std::cerr<<"cast: "<<why<<"\n";assert(false);}
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&raider});
            assert(production.instanceBossState(3,0)==kLocalBossDone);
            assert(production.instanceObjectState(3,kBossGate).open&&production.instanceObjectState(3,kRoomPortcullis).open&&!production.instanceObjectState(3,kChromaggusGate).open);
            std::cout<<"PASS Blackwing Lair DoorData: Razorgore's death (boss 0 DONE) opens his passage gate; the room portcullis stays open, Chromaggus' gate shut\n";
        }
        // 2.99: Highlord Omokk's C++ script (boss_highlord_omokk) runs as its
        // SmartAI translation: engaged, he is boss 0 IN_PROGRESS and casts
        // Frenzy (8269) at 20 s; his death sets DONE.
        {
            assert(localNpcSpellProfile(kOmokk)!=nullptr);
            assert(production.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,2},{4,229,kPlayer}},error));
            LocalRealmPlayer tank;tank.guid=kPlayer;tank.name="Tank";tank.race=1;tank.classId=1;production.initializePlayer(tank,true);
            tank.mapId=229;tank.instanceId=4;tank.x=-22.79f+4;tank.y=-300.68f;tank.z=31.8f;tank.level=80;
            tank.knownSpells.push_back(smite.id);tank.knownSpells.push_back(poke.id);
            // The fight is about Omokk's timers, not the tank: kept alive.
            const auto sustain=[&]{tank.maxHealth=std::max(tank.maxHealth,1000000u);tank.health=tank.maxHealth;tank.dead=false;tank.ghost=false;};
            for(unsigned t=0;t<4;++t){sustain();production.tick(.25f,{&tank});}
            sustain();
            const auto found=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==43518&&n.instanceId==4;});
            assert(found!=production.npcs().end()&&!found->dead);
            const uint64_t omokkGuid=found->guid;tank.globalCooldownMs=0;
            if(!production.execute(tank,{LocalAction::CastSpell,omokkGuid,poke.id},{&tank},why)){std::cerr<<"poke: "<<why<<"\n";assert(false);}
            bool frenzy=false;
            for(unsigned t=0;t<120&&!frenzy;++t) {
                sustain();
                production.tick(.25f,{&tank});
                const auto n=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& m){return m.guid==omokkGuid;});
                assert(n!=production.npcs().end()&&!n->dead);
                frenzy=std::any_of(n->npcBuffs.begin(),n->npcBuffs.end(),[](const auto& b){return b.spellId==8269;});
            }
            if(!(frenzy&&production.instanceBossState(4,0)==kLocalBossInProgress)) {
                const auto n=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& m){return m.guid==omokkGuid;});
                std::cerr<<"omokk frenzy="<<frenzy<<" state="<<int(production.instanceBossState(4,0))<<" target="<<n->targetGuid<<" at "<<n->x<<","<<n->y
                         <<" tank "<<tank.x<<","<<tank.y<<" buffs="<<n->npcBuffs.size()<<" casting="<<n->npcCastingSpellId<<std::endl;
                for(const auto& b:tank.statAuras)std::cerr<<"tank aura "<<b.spellId<<std::endl;
                assert(false);
            }
            sustain();tank.globalCooldownMs=0;tank.cooldowns.clear();tank.castingSpellId=0;
            if(!production.execute(tank,{LocalAction::CastSpell,omokkGuid,smite.id},{&tank},why)){std::cerr<<"smite: "<<why<<"\n";assert(false);}
            assert(production.instanceBossState(4,0)==kLocalBossDone);
            std::cout<<"PASS translated C++ boss: Highlord Omokk engages (boss 0 IN_PROGRESS), casts his Frenzy on the 20 s timer of boss_highlord_omokk, and his death sets DONE\n";
        }
        // 3.01: the Shade of Eranikus (Sunken Temple, spawn 39842) sheds his
        // IMMUNE_TO_PC|IMMUNE_TO_NPC flags once GetData(TYPE_JAMMAL_AN) is
        // DONE (instance_sunken_temple stores what SetData(1) was given);
        // only in the instance whose data says so.
        {
            assert(production.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,2},{5,109,kPlayer,0,{},0,{},{},0,{{1,kLocalBossDone}}},{6,109,2}},error));
            assert(production.instanceData(5,1)==kLocalBossDone&&production.instanceData(6,1)==0&&production.instanceData(5,7)==0);
            // Only tracked types are saved, once each, sorted. Type 10 is DATA_STATUES: instance_sunken_temple's
            // WriteSaveDataMore saves _statuePhase (0..MAX_STATUE_PHASE 6), so a phase of 1 loads and 7 does not;
            // type 7 is no data type of the script.
            assert(production.restoreInstances({{5,109,kPlayer,0,{},0,{},{},0,{{10,1}}}},error)&&production.instanceData(5,10)==1);
            assert(!production.restoreInstances({{5,109,kPlayer,0,{},0,{},{},0,{{10,7}}}},error));
            assert(!production.restoreInstances({{5,109,kPlayer,0,{},0,{},{},0,{{7,1}}}},error));
            assert(!production.restoreInstances({{5,109,kPlayer,0,{},0,{},{},0,{{2,1},{1,1}}}},error));
            assert(production.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,2},{5,109,kPlayer,0,{},0,{},{},0,{{1,kLocalBossDone}}},{6,109,2}},error));
            LocalRealmPlayer a,b;a.guid=kPlayer;b.guid=2;a.name="A";b.name="B";a.race=b.race=1;a.classId=b.classId=1;
            production.initializePlayer(a,true);production.initializePlayer(b,true);
            a.mapId=b.mapId=109;a.instanceId=5;b.instanceId=6;a.x=b.x=-658.38f;a.y=b.y=-35.76f-30;a.z=b.z=-90.84f;
            for(unsigned t=0;t<32;++t)production.tick(.25f,{&a,&b});
            const auto shade=[&](uint32_t instance){return std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.spawnId==39842&&n.instanceId==instance;});};
            assert(shade(5)!=production.npcs().end()&&shade(6)!=production.npcs().end());
            assert(shade(5)->npcUnitFlagsOverride&&!(shade(5)->npcUnitFlags&768u));
            // instance_sunken_temple's OnCreatureCreate sets UNIT_FLAG_NOT_SELECTABLE on every Shade (OnUnitDeath of
            // Jammal'an clears it), so the other instance's Shade carries an override too: still IMMUNE_TO_PC|NPC.
            assert(shade(6)->npcUnitFlagsOverride&&(shade(6)->npcUnitFlags&768u)==768u&&(shade(6)->npcUnitFlags&0x02000000u));
            std::cout<<"PASS instance data: the Shade of Eranikus becomes attackable where GetData(TYPE_JAMMAL_AN) is DONE, not in another Sunken Temple; saved values are tracked types only\n";
        }
        // P16 the classic instance scripts' WriteSaveDataMore values: restored with the instance, OnGameObjectCreate reads them
        // back for the objects the instance has not changed (local_instance_ports.inc classicObjectCreate).
        {
            constexpr uint32_t B=kLocalInstanceObjectIdBit;
            using Data=std::vector<std::pair<uint32_t,uint32_t>>;
            const auto inst=[&](uint32_t id,uint32_t map,Data data,uint64_t group=kPlayer,uint8_t difficulty=0){
                LocalInstanceState s;s.id=id;s.mapId=map;s.groupId=group;s.difficulty=difficulty;s.data=std::move(data);return s;};
            for(const uint32_t o:{20835u,33785u,33241u,14394u,14393u,14411u,14422u,32682u,32930u,32610u,32045u}) {
                const auto* object=c.gameObject(B|o);if(!object){std::cerr<<"missing object "<<o<<"\n";assert(false);}
            }
            assert(!c.gameObject(B|20835)->initialOpen&&!c.gameObject(B|32682)->initialOpen);
            assert(production.restoreInstances({inst(11,33,{{0,3},{2,3}}),inst(12,70,{{0,3},{1,3}}),inst(13,48,{{0,3},{1,3},{2,3},{3,3},{4,3},{5,3}}),
                                                inst(15,129,{{148917,3}}),inst(16,33,{},2)},error));
            const auto st=[&](uint32_t instance,uint32_t guid){return production.instanceObjectState(instance,B|guid);};
            // Shadowfang Keep: TYPE_COURTYARD and TYPE_WOLF_MASTER_NANDOS DONE open their doors; Fenrus' door stays as spawned.
            assert(st(11,20835).open&&st(11,33241).open&&st(11,33785).open==c.gameObject(B|33785)->initialOpen&&!st(16,20835).open);
            // Uldaman: the Seal of Khaz'Mul and the Keystone open and unselectable, the Temple Door open, the vault shut.
            assert(st(12,14394).open&&st(12,14393).open&&(st(12,14393).flags&kLocalGoFlagNotSelectable)&&st(12,14411).open&&!st(12,14422).open);
            // Blackfathom Deeps: the fire event done - Aku'mai's door open, the fires in use and burning, the shrine selectable.
            assert(st(13,32682).open&&st(13,32930).open&&(st(13,32930).flags&kLocalGoFlagInUse)&&!(st(13,32610).flags&kLocalGoFlagNotSelectable));
            // Razorfen Downs' Gong unselectable once _gongPhase is DONE (GetData(GO_GONG) too).
            assert((st(15,32045).flags&kLocalGoFlagNotSelectable)&&production.instanceData(15,148917)==3);
            assert(production.instanceData(13,5)==3&&production.instanceData(11,1)==0);
            // The values a script of the pin can write: an EncounterState, RescueTimer up to 100 min, the progress ranges.
            assert(!production.restoreInstances({inst(11,33,{{0,6}})},error));
            assert(!production.restoreInstances({inst(18,540,{{1000,6000001}})},error)&&production.restoreInstances({inst(18,540,{{1000,6000000}})},error));
            assert(!production.restoreInstances({inst(19,650,{{1003,10}})},error)&&!production.restoreInstances({inst(19,650,{{1000,6}})},error));
            assert(production.restoreInstances({inst(19,650,{{1000,3},{1003,6}})},error)&&production.instanceData(19,1003)==6);
            assert(!production.restoreInstances({inst(20,649,{{1000,11}})},error)&&production.restoreInstances({inst(20,649,{{1000,10}})},error));
            assert(!production.restoreInstances({inst(15,129,{{152097,3}})},error)); // _firesState is not kept
            std::cout<<"PASS P16 classic saved data: Shadowfang Keep, Uldaman, Blackfathom Deeps and Razorfen Downs objects come back as their saved _encounters say; out-of-range values refused\n";
        }
        // P16 instance_deadmines (TYPE_RHAHK_ZOR: the Factory Door GO_ACTIVATED, the lever cannot close it), instance_maraudon
        // (TYPE_NOXXION: the Corruption Spewer open), instance_gnomeregan (TYPE_GRUBBIS: Blastmaster Emi Shortfuse despawned at her
        // creation) and IsEncounterInProgress of instance_halls_of_stone / instance_vault_of_archavon read from their saved values.
        {
            constexpr uint32_t B=kLocalInstanceObjectIdBit;
            using Data=std::vector<std::pair<uint32_t,uint32_t>>;
            const auto inst=[&](uint32_t id,uint32_t map,Data data,uint64_t group=kPlayer){
                LocalInstanceState s;s.id=id;s.mapId=map;s.groupId=group;s.data=std::move(data);return s;};
            for(const uint32_t o:{30533u,32906u})if(!c.gameObject(B|o)){std::cerr<<"missing object "<<o<<"\n";assert(false);}
            assert(production.restoreInstances({inst(31,36,{{0,3}}),inst(32,36,{},2),inst(33,349,{{0,3}}),inst(34,349,{},2)},error));
            const auto st=[&](uint32_t instance,uint32_t guid){return production.instanceObjectState(instance,B|guid);};
            assert(st(31,30533).activated&&!st(32,30533).activated);
            assert(st(33,32906).open&&st(34,32906).open==c.gameObject(B|32906)->initialOpen&&!c.gameObject(B|32906)->initialOpen);
            assert(production.restoreInstances({inst(35,90,{{0,3}}),inst(36,90,{},2)},error));
            LocalRealmPlayer a,b;a.guid=kPlayer;b.guid=2;a.name="A";b.name="B";a.race=b.race=1;a.classId=b.classId=1;
            production.initializePlayer(a,true);production.initializePlayer(b,true);
            a.mapId=b.mapId=90;a.instanceId=35;b.instanceId=36;a.x=b.x=-514.9f;a.y=b.y=-128.5f;a.z=b.z=-152.4f;
            for(unsigned t=0;t<16;++t)production.tick(.25f,{&a,&b});
            const auto emi=[&](uint32_t instance){return std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.spawnId==30136&&n.instanceId==instance;});};
            assert(emi(35)!=production.npcs().end()&&emi(36)!=production.npcs().end());
            assert(emi(35)->npcDespawned&&!emi(36)->dead&&!emi(36)->npcDespawned);
            std::vector<LocalRealmPlayer*> none;
            assert(production.restoreInstances({inst(37,599,{{1,1}}),inst(38,599,{{2,4},{4,1}},2),inst(39,624,{{2,1}}),inst(40,624,{{0,0},{2,3}},2)},error));
            assert(production.instanceEncounterInProgress(37,none)&&!production.instanceEncounterInProgress(38,none));
            assert(production.instanceEncounterInProgress(39,none)&&!production.instanceEncounterInProgress(40,none));
            std::cout<<"PASS P16 Deadmines' Factory Door, Maraudon's Corruption Spewer and Gnomeregan's Emi follow their saved _encounters; Halls of Stone / Vault of Archavon encounters in progress from their saved values\n";
        }
        // P16 Blastmaster Emi Shortfuse's escort (Gnomeregan, SmartAI 7998, now installed): gossip 1080's option starts her path; at
        // waypoint 11 her Explosion 12158 - INSTAKILL at every unit within 30 yd of its spell_target_position row (the cave-in) -
        // kills a character standing there whatever its health, and not the one beside her start.
        {
            LocalInstanceState gno;gno.id=41;gno.mapId=90;gno.groupId=kPlayer;
            assert(production.restoreInstances({gno},error));
            LocalRealmPlayer a,b;a.guid=kPlayer;b.guid=2;a.name="Escort";b.name="Bystander";a.race=b.race=1;a.classId=b.classId=1;
            production.initializePlayer(a,true);production.initializePlayer(b,true);a.level=b.level=80;
            a.mapId=b.mapId=90;a.instanceId=b.instanceId=41;a.x=-514.0f;a.y=-136.5f;a.z=-152.4f;b.x=-561.0f;b.y=-117.0f;b.z=-151.0f;
            const auto sustain=[&](LocalRealmPlayer& p){p.maxHealth=std::max(p.maxHealth,10000000u);if(!p.dead)p.health=p.maxHealth;};
            for(unsigned t=0;t<8;++t){sustain(a);sustain(b);production.tick(.25f,{&a,&b});}
            const auto emi=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.spawnId==30136&&n.instanceId==41;});
            assert(emi!=production.npcs().end());const uint64_t emiGuid=emi->guid;
            LocalRealmCommand hello{LocalAction::Interact,emiGuid};
            if(!production.execute(a,hello,{&a,&b},why)){std::cerr<<"emi hello: "<<why<<"\n";assert(false);}
            LocalRealmCommand pick{LocalAction::GossipSelect,emiGuid,0};pick.bid=1080;
            if(!production.execute(a,pick,{&a,&b},why)){std::cerr<<"emi gossip: "<<why<<"\n";assert(false);}
            unsigned t=0;
            for(;t<4*400&&!b.dead;++t){sustain(a);if(!b.dead)b.health=b.maxHealth;production.tick(.25f,{&a,&b});}
            if(!b.dead)std::cerr<<"bystander alive after "<<t/4<<" s\n";
            assert(b.dead&&!a.dead);
            std::cout<<"PASS P16 Gnomeregan: Blastmaster Emi Shortfuse's escort reaches the first cave-in; Explosion 12158 kills the character within 30 yd of its point ("<<t/4<<" s)\n";
        }
        // P16 instance_blackfathom_deeps' fire event: each Fire of Aku'mai's SmartAI sets TYPE_FIREn and summons its group; the
        // last summon dying with the four fires DONE opens Aku'mai's door and sets TYPE_AKU_MAI_EVENT DONE.
        {
            constexpr uint32_t B=kLocalInstanceObjectIdBit;
            LocalInstanceState bfd;bfd.id=21;bfd.mapId=48;bfd.groupId=kPlayer;
            assert(production.restoreInstances({bfd},error));
            LocalRealmPlayer p;p.guid=kPlayer;p.name="Diver";p.race=1;p.classId=1;production.initializePlayer(p,true);
            p.mapId=48;p.instanceId=21;p.x=-818.6f;p.y=-164.5f;p.z=-24.5f;p.level=80;p.knownSpells.push_back(smite.id);
            const auto sustain=[&]{p.maxHealth=std::max(p.maxHealth,1000000u);p.health=p.maxHealth;p.dead=false;};
            for(unsigned t=0;t<4;++t){sustain();production.tick(.25f,{&p});}
            const auto summons=[&]{std::vector<uint64_t> out;for(const auto& n:production.npcs())
                if(n.instanceId==21&&n.npcSummonType&&!n.dead&&!n.npcUnsummoned&&(n.entry==4823||n.entry==4978||n.entry==4977||n.entry==4825))out.push_back(n.guid);return out;};
            uint32_t fire=1;
            for(const uint32_t guid:{32930u,32932u,32933u,32931u}) { // 21118 .. 21121
                const auto* object=c.gameObject(B|guid);assert(object&&object->entry==21117u+fire);
                if(!object->playerUsable){std::cerr<<"fire "<<object->entry<<" not usable\n";assert(false);}
                p.x=object->x+1.f;p.y=object->y;p.z=object->z;
                LocalRealmCommand use{LocalAction::UseGameObject,localGameObjectGuid(B|guid),B|guid};use.bid=production.instanceObjectState(21,B|guid).revision;
                if(!production.execute(p,use,{&p},why)){std::cerr<<"fire use: "<<why<<"\n";assert(false);}
                for(unsigned t=0;t<4;++t){sustain();production.tick(.25f,{&p});}
                assert(production.instanceData(21,fire)==kLocalBossDone);
                const auto wave=summons();assert(!wave.empty());
                assert(!production.instanceObjectState(21,B|32682).open);
                for(const auto id:wave) {
                    sustain();p.globalCooldownMs=0;p.cooldowns.clear();p.castingSpellId=0;
                    if(!production.execute(p,{LocalAction::CastSpell,id,smite.id},{&p},why)){std::cerr<<"smite: "<<why<<"\n";assert(false);}
                    for(unsigned t=0;t<2;++t){sustain();production.tick(.25f,{&p});}
                }
                assert(summons().empty());
                // the door opens only with all four fires lit
                assert(production.instanceObjectState(21,B|32682).open==(fire==4)&&(production.instanceData(21,5)==kLocalBossDone)==(fire==4));
                ++fire;
            }
            std::cout<<"PASS P16 Blackfathom Deeps: the four Fires of Aku'mai set TYPE_FIRE1-4; the last summon of the fourth wave dying opens Aku'mai's door (TYPE_AKU_MAI_EVENT DONE)\n";
        }
        // P16 Razorfen Downs' Gong: its SmartAI rows run while GetData(GO_GONG) is 0 (the first wave, Tomb Fiends) - the data type the
        // script's GetData answers (the conditions read it; without it no row passed).
        {
            constexpr uint32_t B=kLocalInstanceObjectIdBit;
            LocalInstanceState rfd;rfd.id=22;rfd.mapId=129;rfd.groupId=kPlayer;
            assert(production.restoreInstances({rfd},error));
            const auto* gong=c.gameObject(B|32045);assert(gong&&gong->playerUsable);
            LocalRealmPlayer p;p.guid=kPlayer;p.name="Ringer";p.race=1;p.classId=1;production.initializePlayer(p,true);
            p.mapId=129;p.instanceId=22;p.x=gong->x+1.f;p.y=gong->y;p.z=gong->z;p.level=80;
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&p});
            LocalRealmCommand use{LocalAction::UseGameObject,localGameObjectGuid(B|32045),B|32045};use.bid=production.instanceObjectState(22,B|32045).revision;
            if(!production.execute(p,use,{&p},why)){std::cerr<<"gong: "<<why<<"\n";assert(false);}
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&p});
            const auto fiends=std::count_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.instanceId==22&&n.entry==7349&&n.npcSummonType&&!n.npcUnsummoned;});
            assert(fiends==10&&(production.instanceObjectState(22,B|32045).flags&kLocalGoFlagNotSelectable));
            std::cout<<"PASS P16 Razorfen Downs: the Gong's first ring (GetData(GO_GONG) 0) summons the ten Tomb Fiends and turns unselectable\n";
        }
        // P16 instance_shattered_halls: RescueTimer read back from the save goes on counting (25 min: Kargath's Executioner 39289 on the
        // characters inside), and the next SaveToDB (a boss state) keeps the value it has reached.
        {
            LocalInstanceState sh;sh.id=23;sh.mapId=540;sh.groupId=kPlayer;sh.data={{1000,25u*60000u+500u}};
            assert(production.restoreInstances({sh},error));
            LocalRealmPlayer p;p.guid=kPlayer;p.name="Rescuer";p.race=1;p.classId=1;production.initializePlayer(p,true);
            p.mapId=540;p.instanceId=23;p.x=375.12f-25.f;p.y=57.58f;p.z=-7.2f;p.level=80;p.knownSpells.push_back(smite.id);
            const auto sustain=[&]{p.maxHealth=std::max(p.maxHealth,1000000u);p.health=p.maxHealth;p.dead=false;};
            for(unsigned t=0;t<8;++t){sustain();production.tick(.25f,{&p});}
            if(const auto* aura=c.spell(39289);aura&&aura->unsupportedReason.empty())
                assert(std::any_of(p.statAuras.begin(),p.statAuras.end(),[](const auto& a){return a.spellId==39289;}));
            assert(production.instanceData(23,1000)==25u*60000u+500u); // not saved yet
            const auto omrogg=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.entry==16809&&n.instanceId==23;}); // Warbringer O'mrogg (boss 1)
            assert(omrogg!=production.npcs().end());
            const uint64_t id=omrogg->guid;
            p.x=omrogg->x+5.f;p.y=omrogg->y;p.z=omrogg->z;
            for(unsigned t=0;t<2;++t){sustain();production.tick(.25f,{&p});}
            sustain();p.globalCooldownMs=0;p.cooldowns.clear();p.castingSpellId=0;
            if(!production.execute(p,{LocalAction::CastSpell,id,smite.id},{&p},why)){
                const auto n=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& m){return m.guid==id;});
                std::cerr<<"smite: "<<why<<" dead="<<n->dead<<" flags="<<n->npcUnitFlags<<" faction="<<n->npcFactionOverride<<" hidden="<<n->npcHidden<<"\n";assert(false);}
            for(unsigned t=0;t<4;++t){sustain();production.tick(.25f,{&p});}
            const uint32_t saved=production.instanceData(23,1000);
            if(!(saved<25u*60000u&&saved>24u*60000u))std::cerr<<"saved rescue timer "<<saved<<" boss "<<int(production.instanceBossState(23,1))<<"\n";
            assert(saved<25u*60000u&&saved>24u*60000u);
            std::cout<<"PASS P16 Shattered Halls: the saved RescueTimer counts on past 25 min (39289) and the boss state's SaveToDB keeps the value reached\n";
        }
        // P16 the Altar of Archaedas (Uldaman, 133234 spawn 40698): its one-participant ritual casts 10340 five seconds after the use -
        // spell_uldaman_boss_agro_archaedas sets DATA_ARCHAEDAS IN_PROGRESS and wakes the nearest Archaedas (SetData(1, 1): his
        // SmartAI's Awaken visual, 4 s later the Stoned aura off and his attack).
        {
            constexpr uint32_t B=kLocalInstanceObjectIdBit;
            LocalInstanceState ul;ul.id=26;ul.mapId=70;ul.groupId=kPlayer;
            assert(production.restoreInstances({ul},error));
            const auto* altar=c.gameObject(B|40698);assert(altar&&altar->entry==133234&&altar->playerUsable);
            LocalRealmPlayer p;p.guid=kPlayer;p.name="Digger";p.race=1;p.classId=1;production.initializePlayer(p,true);
            p.mapId=70;p.instanceId=26;p.x=altar->x+1.f;p.y=altar->y;p.z=altar->z;p.level=80;
            const auto sustain=[&]{p.maxHealth=std::max(p.maxHealth,1000000u);p.health=p.maxHealth;p.dead=false;};
            for(unsigned t=0;t<4;++t){sustain();production.tick(.25f,{&p});}
            LocalRealmCommand use{LocalAction::UseGameObject,localGameObjectGuid(B|40698),B|40698};use.bid=production.instanceObjectState(26,B|40698).revision;
            if(!production.execute(p,use,{&p},why)){std::cerr<<"altar: "<<why<<"\n";assert(false);}
            for(unsigned t=0;t<16;++t){sustain();production.tick(.25f,{&p});}
            assert(production.instanceData(26,2)==0); // the ritual's 5 s
            for(unsigned t=0;t<8;++t){sustain();production.tick(.25f,{&p});}
            assert(production.instanceData(26,2)==kLocalBossInProgress);
            const auto archaedas=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.entry==2748&&n.instanceId==26;});
            assert(archaedas!=production.npcs().end());
            const uint64_t archaedasGuid=archaedas->guid;
            for(unsigned t=0;t<24;++t){sustain();production.tick(.25f,{&p});}
            const auto awake=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.guid==archaedasGuid;});
            const bool engaged=std::any_of(awake->threat.begin(),awake->threat.end(),[&](const auto& e){return e.guid==p.guid;});
            if(!engaged)std::cerr<<"archaedas target="<<awake->targetGuid<<" buffs="<<awake->npcBuffs.size()<<"\n";
            assert(engaged);
            std::cout<<"PASS P16 Uldaman: the Altar of Archaedas' ritual sets DATA_ARCHAEDAS IN_PROGRESS after 5 s and wakes Archaedas against its user\n";
        }
        // P16 the lootless chests: Spell::SendLoot's CHEST case fires the linked trap before an empty loot window, and the empty
        // chest is deactivated (WorldSession::DoLootRelease) - a Warpwood Pod (Dire Maul 179533, spawn 73485) stands a Whip Lasher
        // 13022 8 yd away (22803, spell_gen_random_target32), a Root pod (179526, spawn 73440) casts 22800 at its user, a
        // Stratholme Supply Crate (176304, spawn 29194) a Plagued Insect 10461 at the crate. And the tilted spawns carry their
        // rotation: the Shadowfang Keep wall lever (18900, spawn 32442) a quarter turn.
        {
            constexpr uint32_t B=kLocalInstanceObjectIdBit;
            LocalInstanceState dm;dm.id=27;dm.mapId=429;dm.groupId=kPlayer;
            LocalInstanceState st;st.id=28;st.mapId=329;st.groupId=kPlayer;
            assert(production.restoreInstances({dm,st},error));
            const auto use=[&](LocalRealmPlayer& p,uint32_t instance,uint32_t guid,uint32_t entry,uint32_t creature,float radius) {
                const auto* pod=c.gameObject(B|guid);assert(pod&&pod->entry==entry&&pod->kind==LocalGameObjectKind::Chest&&pod->playerUsable&&pod->lootTable.empty());
                assert(std::abs(pod->trapSummonRadius-radius)<1e-3f);
                p.mapId=pod->mapId;p.instanceId=instance;p.x=pod->x+1.f;p.y=pod->y;p.z=pod->z;p.health=p.maxHealth;p.dead=false;
                const auto items=p.inventory.size();
                LocalRealmCommand open{LocalAction::UseGameObject,localGameObjectGuid(B|guid),B|guid};open.bid=production.instanceObjectState(instance,B|guid).revision;
                if(!production.execute(p,open,{&p},why)){std::cerr<<"lootless chest "<<entry<<": "<<why<<"\n";assert(false);}
                assert(p.inventory.size()==items&&production.instanceObjectState(instance,B|guid).activated);
                if(!creature)return;
                const auto summon=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){
                    return n.entry==creature&&n.instanceId==instance&&n.npcSummonType&&!n.npcUnsummoned;});
                assert(summon!=production.npcs().end());
                const float d=std::hypot(summon->x-pod->x,summon->y-pod->y);
                if(std::abs(d-radius)>0.05f)std::cerr<<"summon "<<creature<<" at "<<d<<" yd, expected "<<radius<<"\n";
                assert(std::abs(d-radius)<0.05f);
            };
            LocalRealmPlayer p;p.guid=kPlayer;p.name="Opener";p.race=1;p.classId=1;production.initializePlayer(p,true);p.level=80;
            p.maxHealth=std::max(p.maxHealth,1000000u);
            use(p,27,73485,179533,13022,8.f);
            use(p,28,29194,176304,10461,0.f);
            use(p,27,73440,179526,0,0.f);
            assert(c.gameObject(B|73440)->chestTrapSpell==22800);
            for(unsigned t=0;t<2;++t){p.health=p.maxHealth;production.tick(.25f,{&p});}
            if(const auto* root=c.spell(22800);root&&root->unsupportedReason.empty())
                assert(std::any_of(p.statAuras.begin(),p.statAuras.end(),[](const auto& a){return a.spellId==22800;}));
            const auto* lever=c.gameObject(B|32442);assert(lever&&lever->entry==18900&&lever->hasRotation());
            const float tilt=2.f*std::asin(std::min(1.f,std::hypot(lever->rotation[0],lever->rotation[1])));
            assert(std::abs(tilt-1.5708f)<0.02f);
            assert(!c.gameObject(B|40698)->hasRotation()); // the upright Altar of Archaedas: its yaw alone
            // P16 the Karazhan Sealed Tomes carry their area trap's spell (181833 -> 181831 30765, 181841 -> 30763, 181843 -> 30766).
            for(const auto [guid,entry,spell]:{std::array<uint32_t,3>{24566,181833,30765},{24576,181841,30763},{24579,181843,30766}}) {
                const auto* tome=c.gameObject(B|guid);
                assert(tome&&tome->entry==entry&&tome->kind==LocalGameObjectKind::Chest&&tome->playerUsable&&tome->lootTable.empty()&&tome->chestTrapSpell==spell);
            }
            std::cout<<"PASS P16 lootless chests: a Warpwood Pod's Whip Lasher 8 yd away, the Root pod's 22800 at the user, a Supply Crate's Plagued Insect, the Sealed Tomes' area traps; the tilted Shadowfang lever carries its quarter-turn rotation\n";
        }
        // P16 instance_trial_of_the_champion's Load: a saved CHAMPIONS_DEAD progress (the first encounter DONE) despawns the beginning
        // vehicles (OnCreatureCreate); a new instance keeps them.
        {
            LocalInstanceState done;done.id=24;done.mapId=650;done.groupId=kPlayer;done.data={{1000,3},{1003,6}};
            LocalInstanceState fresh;fresh.id=25;fresh.mapId=650;fresh.groupId=2;
            assert(production.restoreInstances({done,fresh},error));
            LocalRealmPlayer a,b;a.guid=kPlayer;b.guid=2;a.name="A";b.name="B";a.race=b.race=1;a.classId=b.classId=1;
            production.initializePlayer(a,true);production.initializePlayer(b,true);
            a.mapId=b.mapId=650;a.instanceId=24;b.instanceId=25;a.x=b.x=748.3f;a.y=b.y=625.f;a.z=b.z=411.2f;a.level=b.level=80;
            for(unsigned t=0;t<12;++t)production.tick(.25f,{&a,&b});
            const auto mounts=[&](uint32_t instance){return std::count_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){
                return n.instanceId==instance&&(n.entry==35644||n.entry==36558)&&!n.npcSummonType&&!n.dead&&!n.npcDespawned&&!n.npcDespawnPending;});};
            if(!(mounts(24)==0&&mounts(25)>0))std::cerr<<"toc5 mounts "<<mounts(24)<<" / "<<mounts(25)<<"\n";
            assert(mounts(24)==0&&mounts(25)>0);
            assert(production.instanceData(24,1003)==6&&production.instanceData(24,1000)==3);
            std::cout<<"PASS P16 Trial of the Champion: the saved progress comes back with the announcer; past the mounted fight the beginning vehicles are gone\n";
        }
        // 3.02 BossAI's base: Darkweaver Syth (Sethekk Halls, boss 0 of 556,
        // spawn 138718) engaged draws every player of his instance into the
        // fight (DoZoneInCombat), at 90 % summons his four elementals (the
        // translated ScheduleHealthCheckEvent), and at his death the
        // elementals go with him (summons.DespawnAll in _JustDied).
        {
            assert(production.restoreInstances({{1,kDeadmines,kPlayer},{2,kDeadmines,2},{9,556,kPlayer}},error));
            LocalRealmPlayer a,b;a.guid=kPlayer;b.guid=2;a.name="A";b.name="B";a.race=b.race=1;a.classId=b.classId=1;
            production.initializePlayer(a,true);production.initializePlayer(b,true);
            a.mapId=b.mapId=556;a.instanceId=b.instanceId=9;a.x=-144.83f+4;a.y=173.56f;a.z=1.77f;b.x=-144.83f+120;b.y=173.56f;b.z=1.77f;a.level=b.level=80;
            a.knownSpells.push_back(poke.id);a.knownSpells.push_back(chip.id);a.knownSpells.push_back(smite.id);
            const auto sustain=[&]{for(auto* p:{&a,&b}){p->maxHealth=std::max(p->maxHealth,1000000u);p->health=p->maxHealth;p->dead=false;}};
            for(unsigned t=0;t<4;++t){sustain();production.tick(.25f,{&a,&b});}
            const auto syth=[&]{return std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==138718&&n.instanceId==9;});};
            assert(syth()!=production.npcs().end()&&!syth()->dead);
            const uint64_t sythGuid=syth()->guid;const uint32_t maxHealth=syth()->maxHealth;
            sustain();a.globalCooldownMs=0;
            assert(production.execute(a,{LocalAction::CastSpell,sythGuid,poke.id},{&a,&b},why));
            for(unsigned t=0;t<2;++t){sustain();production.tick(.25f,{&a,&b});}
            if(std::none_of(syth()->threat.begin(),syth()->threat.end(),[&](const auto& e){return e.guid==b.guid;})){
                for(const auto& e:syth()->threat)if(e.guid)std::cerr<<"threat "<<e.guid<<" "<<e.amount<<"\n";std::cerr<<"target "<<syth()->targetGuid<<" dead "<<syth()->dead<<"\n";}
            assert(std::any_of(syth()->threat.begin(),syth()->threat.end(),[&](const auto& e){return e.guid==b.guid;}));
            assert(production.instanceBossState(9,0)==kLocalBossInProgress);
            // Down to about 83 %: the 90 % health check summons the elementals.
            assert(maxHealth==c.npc(18472)->health);
            sustain();a.globalCooldownMs=0;a.cooldowns.clear();a.castingSpellId=0;
            if(!production.execute(a,{LocalAction::CastSpell,sythGuid,chip.id},{&a,&b},why)){std::cerr<<"chip: "<<why<<"\n";assert(false);}
            size_t summons=0;
            for(unsigned t=0;t<24&&summons<4;++t){sustain();production.tick(.25f,{&a,&b});
                summons=std::count_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.npcSummoner==sythGuid&&n.npcSummonType&&!n.npcUnsummoned;});}
            if(summons<4)std::cerr<<"syth summons "<<summons<<" health "<<syth()->health<<"/"<<maxHealth<<"\n";
            assert(summons==4);
            // The elementals joined the fight (DoZoneInCombat on the summon).
            for(const auto& n:production.npcs())if(n.npcSummoner==sythGuid&&n.npcSummonType)
                assert(std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;}));
            sustain();a.globalCooldownMs=0;a.cooldowns.clear();a.castingSpellId=0;
            if(!production.execute(a,{LocalAction::CastSpell,sythGuid,smite.id},{&a,&b},why)){std::cerr<<"smite: "<<why<<"\n";assert(false);}
            assert(syth()->dead&&production.instanceBossState(9,0)==kLocalBossDone);
            assert(std::none_of(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.npcSummoner==sythGuid&&n.npcSummonType&&!n.npcUnsummoned;}));
            std::cout<<"PASS BossAI base: Darkweaver Syth engaged draws the other player of his instance into the fight, his 90 % summons join it, and at his death the summons go\n";
        }
    }
    return 0;
}
