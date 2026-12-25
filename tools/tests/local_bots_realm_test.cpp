// Playerbots through the realm's own command path (LocalGameplay::execute, as LocalRealm wires LocalBotDirector::tick):
// a bot kills with its class spell, loots the corpse (money and item into its bags, the corpse no longer lootable),
// takes and hands in a kill quest at its giver, sells its gray items and repairs at the vendor of its town trip, at
// the price AzerothCore's Player::DurabilityRepair computes.
#include "local_group_rewards_fixture.hpp"
#include "game/local_bots.hpp"
#include "game/local_spirit.hpp"
#include "game/loot_display.hpp"
#include "game/local_bot_avoidance.hpp"
#include "game/local_item_durability.hpp"
#include <cmath>
#include <iostream>

static uint32_t carried(const LocalRealmPlayer& p, uint32_t id) {
    uint32_t n = 0; for (const auto& s : p.inventory) if (s.itemId == id) n += s.count; return n;
}

int main() {
    {
        LocalGameplay world;world.useContent(rewardContent());
        std::string why;
        assert(world.setGraveyards({{1,0,0,7,100,0,30,0}},why));
        auto p=rewardPlayer(1);
        p.race=1;p.zoneId=7;p.dead=true;p.health=0;p.deadTimer=1.22f;p.x=20;p.y=30;p.z=40;
        std::vector<LocalRealmPlayer*> actors{&p};
        auto release=[&]{return world.execute(p,{LocalAction::Respawn},actors,why);};
        assert(localReleaseSpirit(p,release) && p.ghost && p.corpseValid && p.x==100 && p.corpseX==20);
        assert(!world.execute(p,{LocalAction::ReclaimCorpse},actors,why));
        p.x=p.corpseX;p.y=p.corpseY;p.z=p.corpseZ;p.ghostTime=0;
        assert(world.execute(p,{LocalAction::ReclaimCorpse},actors,why) && !p.ghost && !p.dead && p.health);
        p.dead=true;p.health=0;p.outOfBounds=true;p.z=-1156.82f;
        assert(localRecoverVoidBody(p,release) && !p.dead && !p.ghost && p.z==30 && p.health==p.maxHealth/2);
        assert(!localRecoverVoidBody(p,release));
        std::cerr<<"PASS early release, distant refusal, reclaim, void recovery\n";
    }
    {
        struct Item {unsigned slotIndex;};
        struct Loot {unsigned lootGuid,gold;std::vector<Item> items;};
        Loot first{23,8,{{0},{5},{12}}},live{23,0,{{5},{12}}};
        assert(lootDisplaySlot(first,5)==3 && !lootDisplayItem(first,live,1) && !lootDisplayItem(first,live,2));
        assert(lootDisplayItem(first,live,4)->slotIndex==12);
        live.lootGuid=44;assert(!lootDisplayItem(first,live,3));
        std::cerr<<"PASS manual loot, removed coin, sparse slots and changed corpse\n";
    }
    {
        auto c=rewardContent();auto human=rewardPlayer(7);human.level=10;
        LocalBotDirector crowd;
        const LocalGroundSampler ground=[](uint32_t,float,float,float,float){LocalGroundSample g;g.grid=1.f;return g;};
        crowd.setGround(&ground);
        crowd.setEnabled(true);crowd.setBotCount(10);
        std::vector<LocalRealmPlayer> roster;crowd.populate(*c,human,roster);
        assert(roster.size()==10);
        for(const auto& b:roster)assert(b.z==1.f);
        std::cerr<<"PASS ten bots on sampled floor\n";
    }
    {
        auto c=rewardContent();auto leader=rewardPlayer(7);leader.level=10;
        auto hard=c->spells.front();hard.id=2;hard.castTimeMs=2000;hard.damage=100;c->spells.push_back(hard);
        auto channel=hard;channel.id=3;channel.channelProfile=1;channel.castTimeMs=0;c->spells.push_back(channel);
        LocalBotDirector squad;
        std::vector<LocalRealmPlayer> roster;
        const auto id=squad.addCompanion(leader,roster,8,LocalBotRole::Dps);
        assert(id && roster.size()==1);
        squad.setGroups({{1,{leader.guid,id}}});
        auto& mage=roster.front();mage=rewardPlayer(id);mage.classId=8;mage.knownSpells={1,2,3};
        auto mob=rewardNpc(77);mob.x=17;mob.targetGuid=leader.guid;leader.attackTarget=77;
        std::vector<LocalRealmNpc> enemies{mob};
        LocalBotCompanionPath path;
        std::vector<LocalRealmPlayer*> people{&leader,&mage};path.everyone=&people;
        path.hazards={{1,0,7,0,0,0,20},{0,0,8,0,0,15,16}};
        assert(botnav::safe(path.hazards,mage,0,0,1.f));
        path.hazards.push_back({0,0,9,0,0,0,4});
        path.hazards.push_back({0,0,10,2,0,0,4});
        float x=0,y=0;
        assert(botnav::exitPoint(path.hazards,mage,0,x,y,[](float a,float){return a<0;}));
        assert(x<0 && botnav::safe(path.hazards,mage,x,y,1.f));
        assert(!botnav::clearPath(path.hazards,mage,-10,0,10,0));
        auto puddles=path.hazards;path.hazards.clear();
        unsigned instant=0,interrupted=0;
        const LocalBotCommandPath cast=[&](LocalRealmPlayer& b,const LocalRealmCommand& action,std::string&){
            if(action.action==LocalAction::CancelCast){++interrupted;b.castingSpellId=0;return true;}
            if(action.action!=LocalAction::CastSpell)return false;
            if(!path.hazards.empty() && !botnav::safe(path.hazards,b,b.x,b.y,.9f)){
                assert(action.id==1 && action.target==77 && !b.globalCooldownMs);
                ++instant;b.globalCooldownMs=1500;
            }
            return true;
        };
        const auto beat=[&]{squad.tick(.1f,*c,roster,&enemies,&cast,nullptr,&path);};
        beat();assert(squad.state(id)->victim==77);mage.castingSpellId=2;
        path.hazards=puddles;
        for(unsigned i=0;i<23;++i)beat();
        assert(interrupted==1 && instant==1 && botnav::safe(path.hazards,mage,mage.x,mage.y,.5f));
        assert(squad.state(id)->victim==77 && !squad.state(id)->evading);
        std::cerr<<"PASS overlapping hazards, wall, instant DPS, cast interruption, target lock and no re-entry\n";
    }

    {
        auto c=rewardContent();
        auto health=c->spells.front();health.id=2;health.damage=0;health.heal=30;health.range=38;c->spells.push_back(health);
        auto leader=rewardPlayer(7);leader.level=10;leader.classId=4;
        LocalBotDirector director;
        std::vector<LocalRealmPlayer> roster;
        const auto tank=director.addCompanion(leader,roster,1,LocalBotRole::Tank);
        const auto medic=director.addCompanion(leader,roster,5,LocalBotRole::Healer);
        const auto mage=director.addCompanion(leader,roster,8,LocalBotRole::Dps);
        const auto rogue=director.addCompanion(leader,roster,4,LocalBotRole::Dps);
        assert(tank && medic && mage && rogue);
        director.setGroups({{1,{leader.guid,tank,medic,mage,rogue}}});
        LocalBotCompanionPath path;path.assistPulls=true;
        std::vector<LocalRealmPlayer*> people{&leader};path.everyone=&people;
        leader.instanceId=3;leader.mapId=36;
        for(auto& b:roster){
            const auto k=b.classId;
            b=rewardPlayer(b.guid);b.classId=k;b.level=10;b.mapId=36;b.instanceId=3;
            if(b.guid==medic)b.knownSpells={2};
            people.push_back(&b);
        }
        std::vector<LocalRealmNpc> npcs;
        for(int i=0;i<4;++i){
            auto n=rewardNpc(101+i,0);n.mapId=36;n.instanceId=3;n.homeX=n.x=10.f+i;
            npcs.push_back(n);
        }
        bool healed=false;
        const LocalBotCommandPath cast=[&](LocalRealmPlayer& b,const LocalRealmCommand& action,std::string&){
            if(action.action!=LocalAction::CastSpell)return false;
            if(b.guid==medic && action.target==rogue && action.id==2)healed=true;
            return true;
        };
        auto beat=[&]{director.tick(.1f,*c,roster,&npcs,&cast,nullptr,&path);};
        for(int i=0;i<13;++i)beat();
        assert(!director.state(tank)->victim);
        npcs.resize(1);
        for(int i=0;i<20 && !director.state(tank)->victim;++i)beat();
        assert(director.state(tank)->victim==101 && !director.state(mage)->victim);
        npcs[0].targetGuid=tank;roster.back().health=20;
        for(int i=0;i<7;++i)beat();
        assert(director.state(mage)->victim==101 && healed);
        std::cerr<<"PASS avoid overpull, wait on tank, assist engaged target and heal a wounded party member\n";
    }
    auto content = rewardContent();
    content->items[0].quality = 1; content->items[0].value = 40;                   // 117: the creature's drop, kept
    LocalItemDefinition fang; fang.id = 118; fang.name = "Broken Fang"; fang.stack = 20; fang.quality = 0; fang.value = 9;
    content->items.push_back(fang);                                                  // 118: gray, sold
    LocalItemDefinition blade; blade.id = 25; blade.name = "Worn Shortsword"; blade.stack = 1; blade.quality = 1; blade.value = 7;
    content->items.push_back(blade);
    std::sort(content->items.begin(), content->items.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    LocalNpcDefinition quartermaster; quartermaster.id = 60; quartermaster.name = "Quartermaster"; quartermaster.health = 100;
    content->npcs.push_back(quartermaster);
    auto& quest = content->quests[0];                                                // 1: kill one Reward enemy
    quest.giverEntry = quest.turnInEntry = 60; quest.objectives = {{LocalQuestObjective::Type::Kill, 50, 1}};
    quest.rewardChoices = {{118, 2}};quest.xp=450;
    LocalGameplay game; game.useContent(content);
    const auto& c = game.content();

    LocalBotDirector director; director.setEnabled(true); director.setBotCount(1); director.setSeed(31);
    LocalRealmPlayer reference = rewardPlayer(7); reference.level = 1;
    std::vector<LocalRealmPlayer> bots;
    director.populate(c, reference, bots);
    assert(bots.size() == 1);
    auto& bot = bots[0];
    const auto home = director.bots()[0];
    { const auto keep = bot; bot = rewardPlayer(keep.guid); bot.name = keep.name; bot.x = keep.x; bot.y = keep.y; bot.z = keep.z; }
    bot.quests.clear(); bot.level = 1; bot.money = 100;
    LocalItemStack worn{25, 1}; worn.instance.curDurability = 2; worn.instance.maxDurability = 20;
    bot.inventory = {{118, 3}, worn};
    bot.equipment[15] = 25;
    const uint32_t repairCost = localDurabilityRepairCost(25, 2, 20, 1.0f);
    assert(repairCost > 0);

    auto enemy = rewardNpc(10, 0); enemy.x = home.homeX + 25; enemy.y = home.homeY; enemy.z = bot.z; enemy.homeX = enemy.x; enemy.homeY = enemy.y;
    auto giver = rewardNpc(20, 0); giver.entry = 60; giver.name = "Quartermaster"; giver.hostile = giver.aggressive = false;
    giver.questGiver = giver.vendor = giver.repairer = true; giver.x = home.homeX - 12; giver.y = home.homeY + 6; giver.z = bot.z;
    game.setRemoteNpcs({enemy, giver});

    std::vector<LocalRealmPlayer*> all{&bot};
    std::vector<std::pair<LocalAction, bool>> log;
    const LocalBotCommandPath path = [&](LocalRealmPlayer& p, const LocalRealmCommand& cmd, std::string& why) {
        const bool done = game.execute(p, cmd, all, why);
        log.emplace_back(cmd.action, done);
        return done;
    };
    const auto ran = [&](LocalAction a) { return std::any_of(log.begin(), log.end(), [&](const auto& e) { return e.first == a && e.second; }); };
    const auto npc = [&](uint64_t guid) -> const LocalRealmNpc& {
        for (const auto& n : game.npcs()) if (n.guid == guid) return n;
        assert(false); return game.npcs()[0];
    };
    float t = 0;
    const auto tick = [&] { director.tick(.25f, c, bots, &game.npcs(), &path); t += .25f; };

    // The quest first: the giver in its town offers a kill quest of the creatures of its zone.
    for (int i = 0; i < 400 && !ran(LocalAction::AcceptQuest); ++i) tick();
    assert(ran(LocalAction::AcceptQuest) && bot.quests.size() == 1 && bot.quests[0].id == 1 && director.bots()[0].quest == 1);
    // The kill: its spell through the cast path; the realm credits the quest and reserves the loot to it.
    for (int i = 0; i < 400 && !npc(10).dead; ++i) tick();
    assert(npc(10).dead && npc(10).lootOwner == bot.guid && npc(10).lootable && ran(LocalAction::CastSpell));
    assert(bot.quests[0].status == LocalQuestStatus::Complete);
    // The loot: the corpse's money and item into its bags, the corpse emptied (Creature::AllLootRemovedFromCorpse).
    const uint32_t money = bot.money;
    for (int i = 0; i < 200 && !ran(LocalAction::Loot); ++i) tick();
    assert(ran(LocalAction::Loot) && bot.money == money + 7 && carried(bot, 117) == 1 && !npc(10).lootable);
    std::string why;
    assert(!game.execute(bot, {LocalAction::Loot, 10}, all, why));   // nothing left on it
    std::cout << "PASS realm bot: kills with its spell, loots money and item through the loot path, corpse emptied\n";
    // The hand-in at the giver: the reward choice into its bags, the quest rewarded.
    for (int i = 0; i < 400 && !ran(LocalAction::TurnInQuest); ++i) tick();
    assert(ran(LocalAction::TurnInQuest) && director.bots()[0].quest == 0 && carried(bot, 118) == 5);
    assert(bot.level>1);
    assert(std::binary_search(bot.completedQuestIds.begin(), bot.completedQuestIds.end(), 1u));
    std::cout << "PASS realm bot: accepts the kill quest at its giver, the kill completes it, hands it in for the reward choice\n";
    // Worn gear sends it to town early: the gray items sold (SellPrice x count), the drop kept, the gear repaired.
    const uint32_t before = bot.money;
    for (int i = 0; i < 2400 && !ran(LocalAction::RepairEquipment); ++i) tick();
    assert(ran(LocalAction::SellToVendor) && ran(LocalAction::RepairEquipment));
    assert(carried(bot, 118) == 0 && carried(bot, 117) == 1 && carried(bot, 25) == 1);
    for (const auto& s : bot.inventory) if (s.itemId == 25) assert(s.instance.curDurability == 20);
    assert(bot.money == before + 5 * 9 - repairCost);
    std::cout << "PASS realm bot: sells gray items and repairs (" << repairCost << " copper) at its vendor through the merchant path\n";

    // Third pass through the realm: a collect quest whose item the zone's creature drops (the catalog's loot; the
    // generated loot index answers for real entries), looted and handed in; an ore vein mined through GameObject::Use.
    assert(localCreatureDropsItem(113, 769) && !localCreatureDropsItem(113, 999999) && !localCreatureDropsItem(0, 769));
    {
        auto world = rewardContent();
        world->items[0].quality = 1; world->items[0].value = 40;
        LocalItemDefinition ore; ore.id = 2770; ore.name = "Copper Ore"; ore.stack = 20; ore.quality = 1; ore.value = 5;
        world->items.push_back(ore);
        std::sort(world->items.begin(), world->items.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        world->npcs.push_back(quartermaster);
        LocalQuestDefinition collect; collect.id = 2; collect.title = "Reward items"; collect.giverEntry = collect.turnInEntry = 60;
        collect.objectives = {{LocalQuestObjective::Type::Collect, 117, 1}};
        world->quests = {collect};
        LocalBotDirector second; second.setEnabled(true); second.setBotCount(1); second.setSeed(77);
        second.setDropCheck(&localCreatureDropsItem);
        std::vector<LocalRealmPlayer> roster;
        second.populate(*world, reference, roster);
        auto& miner = roster[0];
        const auto spot = second.bots()[0];
        { const auto keep = miner; miner = rewardPlayer(keep.guid); miner.name = keep.name; miner.x = keep.x; miner.y = keep.y; miner.z = keep.z; }
        miner.quests.clear(); miner.level = 1;
        miner.professions = {{186, 30, 75, 0}};
        LocalGameObject vein; vein.id = 900; vein.entry = 1731; vein.mapId = 0; vein.name = "Copper Vein"; vein.kind = LocalGameObjectKind::Resource;
        vein.requiredSkillId = 186; vein.requiredSkill = 1; vein.loot = {{2770, 2}}; vein.respawnMs = 60000;
        vein.x = spot.homeX - 15; vein.y = spot.homeY - 10; vein.z = miner.z;
        world->gameObjects = {vein};
        LocalGameplay realm; realm.useContent(world);
        const auto& rc = realm.content();
        auto foe = rewardNpc(10, 0); foe.x = spot.homeX + 25; foe.y = spot.homeY; foe.z = miner.z; foe.homeX = foe.x; foe.homeY = foe.y;
        auto master = rewardNpc(20, 0); master.entry = 60; master.name = "Quartermaster"; master.hostile = master.aggressive = false;
        master.questGiver = true; master.x = spot.homeX - 12; master.y = spot.homeY + 6; master.z = miner.z;
        realm.setRemoteNpcs({foe, master});
        std::vector<LocalRealmPlayer*> everyone{&miner};
        std::vector<std::pair<LocalAction, bool>> done;
        const LocalBotCommandPath command = [&](LocalRealmPlayer& p, const LocalRealmCommand& cmd, std::string& why) {
            const bool ok = realm.execute(p, cmd, everyone, why);
            done.emplace_back(cmd.action, ok);
            return ok;
        };
        const auto did = [&](LocalAction a) { return std::any_of(done.begin(), done.end(), [&](const auto& e) { return e.first == a && e.second; }); };
        const auto state = [&] { return *realm.gameObjectState(900); };
        const auto beat = [&] { second.tick(.25f, rc, roster, &realm.npcs(), &command, &realm.gameObjectStates()); };
        assert(state().status == kLocalGameObjectReady);
        for (int i = 0; i < 400 && !did(LocalAction::UseGameObject); ++i) beat();
        assert(did(LocalAction::UseGameObject) && carried(miner, 2770) == 2 && state().status == kLocalGameObjectDepleted);
        assert(second.bots()[0].gathered.size() == 1 && second.bots()[0].gathered[0] == 2770);
        std::cout << "PASS realm bot: mines the ore vein near it through GameObject::Use, the vein depleted for everyone\n";
        for (int i = 0; i < 1200 && !did(LocalAction::TurnInQuest); ++i) beat();
        assert(did(LocalAction::AcceptQuest) && did(LocalAction::Loot) && did(LocalAction::TurnInQuest));
        assert(std::binary_search(miner.completedQuestIds.begin(), miner.completedQuestIds.end(), 2u) && carried(miner, 117) == 0);
        std::cout << "PASS realm bot: takes the collect quest for its zone's drop, loots the item from its kill, hands it in\n";
    }
    return 0;
}
