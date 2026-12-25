// Solo-Balance (game/local_solo_balance.hpp): the optional single-player rebalancing "in the style of Wrathnilla 2.1".
// Off (the default, or a value without the realm's character) every number stays AzerothCore's; companion scaling
// touches only NORMAL-rank open-world creatures near a solo player with a pet and keeps their health percentage; the
// dangerous overworld pulls idle hostile creatures in radius and line of sight every 1-3 minutes (70 % / up to three
// with a pet) and never in an instance, a city or an inn, on grey creatures, while dead or on a flight; the published
// rates follow AzerothCore's SkillGain.* / MaxPrimaryTradeSkill / Rate.XP.* semantics; instance scaling sizes every
// hostile creature of a solo player's dungeon or raid for one player by MapDifficulty MaxPlayers and leaves rewards alone.
// The realm's gating (single-player only, never a LAN host or guest) is local_solo_balance_realm_test.cpp.
#include "../../src/game/local_gameplay.cpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <iostream>
namespace wowee::game {
struct LocalGameplayRuntimeTestAccess {
    // creature_template ranks from local_melee_npcs_generated.inc: 50 is absent (rank 0), 193 elite, 601 rare elite,
    // 61 rare, 1748 a world boss.
    static constexpr uint32_t kNormal=50,kElite=193,kRareElite=601,kRare=61,kBoss=1748;
    struct World {
        std::shared_ptr<LocalWorldContent> c=rewardContent();
        LocalGameplay game;LocalRealmPlayer player=rewardPlayer(1);std::vector<LocalRealmPlayer*> all{&player};
        LocalGameplay::Impl& g(){return *game.impl_;}
        explicit World(uint32_t seed=7) {
            auto base=c->npcs[0];c->npcs.clear();
            for(uint32_t id:{kNormal,kRare,kElite,kRareElite,kBoss}){auto d=base;d.id=id;d.health=1000;d.damage=100;d.level=10;d.hostile=true;d.loot.clear();c->npcs.push_back(d);}
            std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalSpellDefinition bolt;bolt.id=90001;bolt.name="Creature bolt";bolt.npcOnly=true;bolt.schoolMask=4;bolt.damage=100;bolt.damagePerLevel=1.f;bolt.range=30; // RealPointsPerLevel: no creature stats row needed
            c->spells.push_back(bolt);
            game.useContent(c);game.seedGameObjectRandom(seed);
            player.level=10;player.quests.clear();player.health=player.maxHealth=100000;
        }
        LocalRealmNpc npc(uint64_t guid,uint32_t entry,float x,float y=0) {
            auto n=rewardNpc(guid);n.entry=entry;n.level=10;n.health=n.maxHealth=1000;n.lootOwner=0;n.x=n.homeX=x;n.y=n.homeY=y;return n;
        }
        void pet(bool present) {
            if(!present){game.setRemotePets({});return;}
            LocalRealmPet pet;pet.guid=kLocalPetGuidPrefix|1;pet.ownerGuid=1;pet.kind=LocalPetKind::Controlled;pet.entry=416;pet.summonSpellId=688;
            pet.level=10;pet.health=pet.maxHealth=100;pet.react=LocalPetReact::Passive;pet.command=LocalPetCommand::Stay;pet.x=-2;
            game.setRemotePets({pet});assert(game.pets().size()==1);
        }
        void balance(bool scaling,bool danger,uint64_t who=1) {
            LocalSoloBalance b;b.enabled=true;b.companionScaling=scaling;b.dangerousOverworld=danger;b.player=who;game.setSoloBalance(b);
        }
        const LocalRealmNpc& at(size_t i){return game.npcs()[i];}
        void tick(){game.tick(0,all);}
        static bool engaged(const LocalRealmNpc& n){return n.targetGuid||std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;});}
    };

    static void offIsUnchanged() {
        // Every option ticked but the master switch off, or on without the realm's character (what any LAN session
        // gets): nothing scales, nothing is pulled, every rate is AzerothCore's default.
        for(int variant=0;variant<3;++variant) {
            World w;w.pet(true);w.game.setRemoteNpcs({w.npc(10,kNormal,5),w.npc(11,kNormal,30)});
            LocalSoloBalance b;b.companionScaling=b.dangerousOverworld=b.professionRates=b.manyProfessions=b.reducedXp=true;
            if(variant==1){b.enabled=true;b.player=0;}
            if(variant==2){b.enabled=false;b.player=1;}
            if(variant>0)w.game.setSoloBalance(b);
            for(int i=0;i<4*400;++i)w.game.tick(.25f,w.all); // 400 s: more than two whole danger windows
            for(const auto& n:w.game.npcs())assert(!n.soloScaled&&n.maxHealth==1000&&!n.soloHealthBonus);
            assert(!World::engaged(w.at(1)));
            assert(w.g().soloSkillStep()==1&&w.g().soloMaxPrimaryProfessions()==2&&w.g().soloXpRate()==1.f);
            assert(w.game.skillGainStep()==1&&w.game.maxPrimaryProfessions()==2&&w.game.experienceRate()==1.f);
            assert(w.g().npcMeleeDamage(w.at(0),100)==100);
        }
        std::cout<<"PASS solo balance off: master off or no single-player character leaves health, damage, pulls and rates unchanged\n";
    }

    static void companionScaling() {
        // Scaled: a NORMAL-rank hostile creature near the solo player with a pet; never an elite, rare elite, rare or
        // world boss, nor one beyond 100 yd that fights nobody.
        World w;w.balance(true,false);w.pet(true);
        w.game.setRemoteNpcs({w.npc(10,kNormal,5),w.npc(11,kElite,6),w.npc(12,kRareElite,7),w.npc(13,kRare,8),w.npc(14,kBoss,9),w.npc(15,kNormal,150)});
        w.tick();
        assert(w.at(0).soloScaled&&w.at(0).maxHealth==1150&&w.at(0).health==1150&&w.at(0).soloHealthBonus==150);
        for(size_t i=1;i<6;++i)assert(!w.at(i).soloScaled&&w.at(i).maxHealth==1000);
        // Damage x1.5 where the creature's melee and spell damage are computed (own value).
        {auto unscaled=w.at(0);unscaled.soloScaled=false;assert(w.g().npcMeleeDamage(w.at(0),100)==150&&w.g().npcMeleeDamage(unscaled,100)==100);}
        const auto* bolt=w.c->spell(90001);assert(bolt);
        auto unscaled=w.at(0);unscaled.soloScaled=false;
        const auto plain=w.g().npcSpellRawDamage(unscaled,*bolt),scaled=w.g().npcSpellRawDamage(w.at(0),*bolt);
        assert(plain>0&&scaled==plain*3/2);
        // A creature beyond the radius scales once it fights the player or the pet.
        {auto list=w.game.npcs();list[5].targetGuid=kLocalPetGuidPrefix|1;w.game.setRemoteNpcs(list);}w.tick();
        assert(w.at(5).soloScaled&&w.at(5).maxHealth==1150);
        // No pet: nothing scales (and what was scaled goes back).
        {World n;n.balance(true,false);n.game.setRemoteNpcs({n.npc(10,kNormal,5)});n.tick();assert(!n.at(0).soloScaled&&n.at(0).maxHealth==1000);}
        // Not in an instance (player and creature on an instanced map).
        {World n;n.balance(true,false);n.player.mapId=33;n.player.instanceId=4;n.pet(true);
         auto pet=n.game.pets()[0];pet.mapId=33;pet.instanceId=4;n.game.setRemotePets({pet});
         auto c=n.npc(10,kNormal,5);c.mapId=33;c.instanceId=4;n.game.setRemoteNpcs({c});n.tick();assert(!n.at(0).soloScaled&&n.at(0).maxHealth==1000);}
        // Not in a group: a party (a LAN or bot group) is not solo.
        {World n;n.balance(true,false);n.pet(true);n.game.setRemoteNpcs({n.npc(10,kNormal,5)});
         LocalParty party;party.id=3;party.members={1,2};assert(n.game.setPartyMembership({party}));
         n.tick();assert(!n.at(0).soloScaled&&n.at(0).maxHealth==1000);}
        // Not for another character than the realm's own (the realm hands only its own guid).
        {World n;n.balance(true,false,99);n.pet(true);n.game.setRemoteNpcs({n.npc(10,kNormal,5)});n.tick();assert(!n.at(0).soloScaled);}
        std::cout<<"PASS solo balance scaling: normal-rank open-world creatures near a solo player with a pet get x1.15 health and x1.5 melee and spell damage; elites, rares, bosses, instances, groups and other characters do not\n";
    }

    static void healthPercentKept() {
        World w;w.balance(true,false);w.pet(true);
        {auto c=w.npc(10,kNormal,5);c.health=500;c.targetGuid=1;c.threat[0]={1,1000};w.game.setRemoteNpcs({c});} // half health, mid-fight
        w.tick();assert(w.at(0).maxHealth==1150&&w.at(0).health==575);
        w.pet(false);w.tick(); // the pet is gone: back to 1000, still half
        assert(!w.at(0).soloScaled&&w.at(0).maxHealth==1000&&w.at(0).health==500);
        w.pet(true);w.tick();assert(w.at(0).maxHealth==1150&&w.at(0).health==575);
        w.game.setSoloBalance({});w.tick(); // the master switch off
        assert(!w.at(0).soloScaled&&w.at(0).maxHealth==1000&&w.at(0).health==500);
        // 1 health stays alive and is never raised to full.
        w.balance(true,false);{auto list=w.game.npcs();list[0].health=1;w.game.setRemoteNpcs(list);}w.tick();
        assert(w.at(0).maxHealth==1150&&w.at(0).health==1);
        std::cout<<"PASS solo balance health: switching the scaling on and off, or the pet appearing and leaving, keeps the health percentage and never heals\n";
    }

    static void danger() {
        // The window: every draw lies in 1-3 minutes.
        for(uint32_t seed=1;seed<64;++seed){World w(seed);w.balance(false,true);w.tick();
            assert(w.g().dangerTimerMs>=kLocalDangerMinMs&&w.g().dangerTimerMs<=kLocalDangerMaxMs);}
        // In the full tick: a creature at 40 yd (beyond its own aggro radius) is pulled once a window ends, not before
        // 60 s and not after 180 s.
        {World w(11);w.balance(false,true);w.game.setRemoteNpcs({w.npc(10,kNormal,40)});
         int pulledAt=-1;for(int i=0;i<4*200&&pulledAt<0;++i){w.game.tick(.25f,w.all);if(World::engaged(w.at(0)))pulledAt=i+1;}
         assert(pulledAt>=4*60&&pulledAt<=4*180+1);}
        const auto force=[](World& w){w.g().dangerTimerMs=1;return w.g().soloDangerTick(1,w.all);};
        const auto idleFour=[](World& w){w.game.setRemoteNpcs({w.npc(10,kNormal,10),w.npc(11,kNormal,0,20),w.npc(12,kElite,-30),w.npc(13,kNormal,0,-44)});};
        const auto pulled=[](World& w){size_t k=0;for(const auto& n:w.game.npcs())k+=World::engaged(n);return k;};
        // Alone: one creature; the next window is drawn at once (the cooldown).
        {World w;w.balance(false,true);w.tick();idleFour(w);assert(force(w)&&pulled(w)==1);
         assert(w.g().dangerTimerMs>=kLocalDangerMinMs&&w.g().dangerTimerMs<=kLocalDangerMaxMs);
         idleFour(w);assert(!w.g().soloDangerTick(kLocalDangerMinMs-1,w.all)&&pulled(w)==0);}
        // With a pet: 70 % of the windows, then three creatures each time.
        {World w(5);w.balance(false,true);w.pet(true);w.tick();
         size_t triggered=0;for(int i=0;i<400;++i){idleFour(w);if(force(w)){++triggered;assert(pulled(w)==3);}else assert(pulled(w)==0);}
         assert(triggered>=250&&triggered<=310);} // 280 expected
        // The radius: 45 yd.
        {World w;w.balance(false,true);w.tick();w.game.setRemoteNpcs({w.npc(10,kNormal,46),w.npc(11,kNormal,0,45.5f)});assert(!force(w)&&pulled(w)==0);
         w.game.setRemoteNpcs({w.npc(10,kNormal,44.9f)});assert(force(w)&&pulled(w)==1);}
        // Line of sight (Map::isInLineOfSight through the authority's sampler): a wall in front of one creature.
        {World w;w.balance(false,true);w.tick();
         w.game.setLineOfSightSampler([](uint32_t,float x1,float,float,float x2,float,float,bool)->std::optional<float>{
             return std::max(x1,x2)>15.f?std::optional<float>(0.5f):std::nullopt;});
         w.game.setRemoteNpcs({w.npc(10,kNormal,20)});assert(!force(w)&&pulled(w)==0);
         w.game.setRemoteNpcs({w.npc(10,kNormal,20),w.npc(11,kNormal,10)});assert(force(w)&&pulled(w)==1&&World::engaged(w.at(1)));}
        // Only idle creatures: one already fighting, or a passive one, is left alone.
        {World w;w.balance(false,true);w.tick();auto busy=w.npc(10,kNormal,10);busy.targetGuid=77;auto passive=w.npc(11,kNormal,12);passive.npcReactState=0;
         w.game.setRemoteNpcs({busy,passive});assert(!force(w));}
        // Never: grey creatures, a city or inn, an instance, a dead player, a flight, another character, a group.
        const auto never=[&](auto&& setup){World w;w.balance(false,true);w.tick();idleFour(w);setup(w);assert(!force(w)&&pulled(w)==0);};
        never([](World& w){w.player.level=30;}); // level 10 is grey at 30 (Acore::XP::GetGrayLevel 22)
        never([](World& w){w.player.restFlags=2;}); // REST_FLAG_IN_CITY
        never([](World& w){w.player.restFlags=1;}); // REST_FLAG_IN_TAVERN
        never([](World& w){w.player.mapId=33;w.player.instanceId=4;auto list=w.game.npcs();for(auto& n:list){n.mapId=33;n.instanceId=4;}w.game.setRemoteNpcs(list);});
        never([](World& w){w.player.dead=true;w.player.health=0;});
        never([](World& w){w.player.flight.active=true;});
        never([](World& w){w.balance(false,true,99);});
        never([](World& w){LocalParty party;party.id=3;party.members={1,2};assert(w.game.setPartyMembership({party}));});
        std::cout<<"PASS solo balance danger: a pull every 1-3 minutes within 45 yd and line of sight, one creature alone, 70 % and three with a pet, never grey, busy or passive creatures, cities, inns, instances, death, flights or groups\n";
    }

    static void rates() {
        // SkillGain.* = 5: Player::UpdateSkill(Pro) raises by `step`, capped at the maximum.
        assert(localSkillStepUp(10,75,1)==11&&localSkillStepUp(10,75,5)==15&&localSkillStepUp(73,75,5)==75&&localSkillStepUp(75,75,5)==75);
        World w;w.balance(false,false);
        {auto b=w.game.soloBalance();b.professionRates=true;b.manyProfessions=true;b.reducedXp=true;w.game.setSoloBalance(b);}
        assert(w.game.skillGainStep()==5&&w.game.maxPrimaryProfessions()==11&&w.game.experienceRate()==0.82f);
        // SkillGain.Defense through Player::UpdateCombatSkills (the chance is above 100 % this far below the cap).
        auto p=rewardPlayer(1);p.level=10;p.weaponSkills={{kLocalSkillDefense,10}};
        const auto gainOnce=[](LocalGameplay::Impl& g,LocalRealmPlayer& who){for(int i=0;i<20000;++i)if(g.combatSkillGain(who,10,true,false,0.f))return true;return false;};
        assert(gainOnce(w.g(),p)&&p.weaponSkills[0].second==15);
        p.weaponSkills={{kLocalSkillDefense,48}};{bool gained=false;for(int i=0;i<20000&&!gained;++i)gained=w.g().combatSkillGain(p,10,true,false,0.f);
         assert(gained&&p.weaponSkills[0].second==50);} // near the cap the chance is small; the gain stops at the cap
        {World off;auto q=rewardPlayer(1);q.level=10;q.weaponSkills={{kLocalSkillDefense,10}};assert(gainOnce(off.g(),q)&&q.weaponSkills[0].second==11);}
        // Rate.XP.Kill: Acore::XP::Gain's uint32(gain * xpMod), the battleground rates untouched.
        assert(localCreatureKillXp(10,kNormal,10,0,0,1000,false)==95&&localCreatureKillXp(10,kNormal,10,0,0,1000,false,0.82f)==77);
        assert(localCreatureKillXp(10,kNormal,10,0,0,1000,true,0.82f)==95);
        // Rate.XP.Explore: uint32(GetBaseXP(area_level) * rate).
        assert(localExplorationXp(10,10,0.82f)==uint32_t(float(localExplorationXp(10,10))*0.82f)&&localExplorationXp(10,10,0.82f)<localExplorationXp(10,10));
        // A kill pays the rated experience (a level-1 creature at level 1: 50, rated 41).
        for(const bool reduced:{false,true}) {
            World k;auto b=k.game.soloBalance();b.enabled=true;b.player=1;b.reducedXp=reduced;k.game.setSoloBalance(b);
            k.player.level=1;k.player.xp=0;rewardKill(k.game,k.player,k.all);
            assert(k.player.xp==(reduced?41u:50u));
        }
        std::cout<<"PASS solo balance rates: SkillGain 5 (capped), MaxPrimaryTradeSkill 11, Rate.XP 0.82 on kills and exploration as AzerothCore computes them, battleground kills unrated\n";
    }


    // --- 4. dungeons and raids -------------------------------------------------------------------------------------------
    static void instanceFactors() {
        // Own values (local_solo_balance.hpp): health 1.6 / N, damage 0.45 x (N/5)^-0.774 to 0.5 %, x1.15 with a pet.
        const auto f=[](uint32_t n,bool pet){return localSoloInstanceScale(n,pet);};
        assert((f(5,false)==LocalSoloInstanceScale{320,450}&&f(10,false)==LocalSoloInstanceScale{160,265}&&f(15,false)==LocalSoloInstanceScale{107,190}));
        assert((f(20,false)==LocalSoloInstanceScale{80,155}&&f(25,false)==LocalSoloInstanceScale{64,130}&&f(40,false)==LocalSoloInstanceScale{40,90}));
        assert((f(5,true)==LocalSoloInstanceScale{368,518}&&f(10,true)==LocalSoloInstanceScale{184,305}&&f(25,true)==LocalSoloInstanceScale{74,150}&&f(40,true)==LocalSoloInstanceScale{46,104}));
        assert(f(0,false)==f(5,false)&&f(1,false)==f(5,false)&&f(100,false)==f(40,false)); // unknown: 5; bounds 5..40
        for(uint32_t n=5;n<40;++n)assert(f(n+1,false).healthPermille<=f(n,false).healthPermille&&f(n+1,false).damagePermille<=f(n,false).damagePermille);
        assert(localSoloPermille(0,450)==0&&localSoloPermille(1,40)==1&&localSoloPermille(1000,320)==320&&localSoloPermille(100,450)==45);
        // The size of each difficulty (MapDifficulty.dbc MaxPlayers): 5-man normal and heroic, raids 10 / 25 / 10H / 25H, 15, 20, 40.
        World w;auto& g=w.g();
        const auto size=[&](uint32_t map,uint8_t difficulty){g.instances.clear();LocalInstanceState i;i.id=4;i.mapId=map;i.difficulty=difficulty;g.instances.push_back(i);return g.soloInstancePlayers(map,4);};
        assert(size(36,0)==5&&size(632,0)==5&&size(632,1)==5&&size(574,1)==5);         // Deadmines, Forge of Souls (and heroic), Utgarde Keep heroic
        assert(size(631,0)==10&&size(631,1)==25&&size(631,2)==10&&size(631,3)==25);    // Icecrown Citadel 10 / 25 / 10H / 25H
        assert(size(603,0)==10&&size(603,1)==25&&size(533,1)==25&&size(249,0)==10);    // Ulduar, Naxxramas 25, Onyxia 10
        assert(size(409,0)==40&&size(309,0)==20&&size(229,0)==15&&size(532,0)==10&&size(564,0)==25); // Molten Core, Zul'Gurub, UBRS, Karazhan, Black Temple
        // Which maps: a dungeon or raid by Map.dbc; never a battleground or an arena, never without an instance.
        std::string error;assert(w.game.setClientMaps({{36,1,10,0,"Deadmines"},{489,3,10,0,"Warsong Gulch"},{559,4,0,1,"Nagrand Arena"},{631,2,0,2,"Icecrown Citadel"}},error));
        assert(g.soloInstanceMap(36,4)&&g.soloInstanceMap(631,4)&&!g.soloInstanceMap(489,4)&&!g.soloInstanceMap(559,4)&&!g.soloInstanceMap(36,0)&&!g.soloInstanceMap(0,4));
        assert(g.soloInstanceMap(632,4)&&!g.soloInstanceMap(30,4)); // no Map.dbc row: a MapDifficulty map for players (Alterac Valley holds none)
        std::cout<<"PASS solo balance instance factors: health 1.6/N and damage 0.45(N/5)^-0.774 per MapDifficulty size (5/10/15/20/25/40, heroic by its own size), x1.15 with a pet; dungeons and raids only\n";
    }
    struct Dungeon : World {
        explicit Dungeon(uint32_t map=36,uint8_t difficulty=0,bool instances=true,bool master=true) {
            std::string error;assert(game.setClientMaps({{36,1,10,0,"Deadmines"},{489,3,10,0,"Warsong Gulch"},{631,2,0,2,"Icecrown Citadel"}},error));
            LocalInstanceState i;i.id=4;i.mapId=map;i.difficulty=difficulty;g().instances.push_back(i);
            player.mapId=map;player.instanceId=4;
            LocalSoloBalance b;b.enabled=master;b.instanceScaling=instances;b.player=1;game.setSoloBalance(b);
        }
        LocalRealmNpc inside(uint64_t guid,uint32_t entry,float x,uint32_t instance=4){auto n=npc(guid,entry,x);n.mapId=player.mapId;n.instanceId=instance;return n;}
    };
    static void instanceScaling() {
        // Every hostile creature of the instance - normal, elite, rare elite, rare, world boss, near or far - and none
        // friendly, of another instance or in the open world.
        // The tick unloads creatures of a map or instance no player is in, so the other-instance and open-world ones are
        // asked directly.
        {Dungeon w;auto friendly=w.inside(16,kNormal,5);friendly.hostile=false;
         w.game.setRemoteNpcs({w.inside(10,kNormal,5),w.inside(11,kElite,6),w.inside(12,kRareElite,7),w.inside(13,kRare,8),w.inside(14,kBoss,9),
                               w.inside(15,kElite,90),friendly});
         w.tick();assert(w.game.npcs().size()==7);
         for(size_t i=0;i<6;++i)assert(w.at(i).soloScaled&&w.at(i).soloInstance&&w.at(i).maxHealth==320&&w.at(i).health==320&&w.at(i).soloHealthBonus==-680);
         assert(!w.at(6).soloScaled&&w.at(6).maxHealth==1000);
         assert(!w.g().soloInstanceScaleWanted(w.inside(17,kBoss,5,5),w.player)&&!w.g().soloInstanceScaleWanted(w.npc(18,kBoss,5),w.player));
         // Damage x0.45 on melee and spell hits and on a creature's aura / script damage.
         auto unscaled=w.at(4);unscaled.soloScaled=false;
         assert(w.g().npcMeleeDamage(w.at(4),100)==45&&w.g().npcMeleeDamage(unscaled,100)==100);
         const auto* bolt=w.c->spell(90001);assert(bolt);
         const auto plain=w.g().npcSpellRawDamage(unscaled,*bolt),scaled=w.g().npcSpellRawDamage(w.at(4),*bolt);
         assert(plain>0&&scaled==localSoloPermille(plain,450));
         assert(w.g().soloInstanceDamage(w.at(4),1000)==450&&w.g().soloInstanceDamage(unscaled,1000)==1000);
         // (npcAuraDamage recomputes the character's pools: start from them.)
         stats(w.player,*w.c,true);const uint32_t full=w.player.health;assert(full>200);
         {auto boss=w.at(4);w.g().npcAuraDamage(boss,w.player,90001,4,200,w.all,true);assert(full-w.player.health==90);}
         // A share of health and an instant kill (the target's whole health) are never scaled.
         {auto boss=w.at(4);w.player.health=full;w.g().soloUnscaledHit([&]{w.g().npcAuraDamage(boss,w.player,90001,4,200,w.all,true);});assert(full-w.player.health==200);
          w.g().npcAuraDamage(boss,w.player,90001,4,w.player.health,w.all,true,false);assert(w.player.dead&&!w.player.health);}
         // Heals and absorbs a scaled creature receives keep their share of its health.
         assert(w.g().soloInstanceHeal(w.at(4),1000)==320&&w.g().soloInstanceHeal(unscaled,1000)==1000);
         // The open-world rule's x1.5 never reaches periodic or aura damage.
         {auto openScaled=w.npc(18,kNormal,5);openScaled.soloScaled=true;assert(w.g().soloInstanceDamage(openScaled,1000)==1000&&w.g().soloDamage(openScaled,1000)==1500);}}
        // The size: a 10-man raid 16 % / 26.5 %, its 25-man heroic 6.4 % / 13 %; a pet adds x1.15.
        {Dungeon w(631,0);w.game.setRemoteNpcs({w.inside(10,kBoss,5)});w.tick();assert(w.at(0).maxHealth==160&&w.g().npcMeleeDamage(w.at(0),1000)==265);}
        {Dungeon w(631,3);w.game.setRemoteNpcs({w.inside(10,kBoss,5)});w.tick();assert(w.at(0).maxHealth==64&&w.g().npcMeleeDamage(w.at(0),1000)==130);}
        {Dungeon w;w.pet(true);auto pet=w.game.pets()[0];pet.mapId=36;pet.instanceId=4;w.game.setRemotePets({pet});
         w.game.setRemoteNpcs({w.inside(10,kElite,5)});w.tick();assert(w.at(0).maxHealth==368&&w.g().npcMeleeDamage(w.at(0),1000)==518);
         w.pet(false);w.tick();assert(w.at(0).maxHealth==320&&w.at(0).health==320);} // the pet gone: the factors follow, the percentage kept
        // Never: the toggle off, the master switch off, another character, a group, a battleground, a ghost.
        const auto never=[&](auto&& make,auto&& setup){auto w=make();w.game.setRemoteNpcs({w.inside(10,kBoss,5)});setup(w);w.tick();
            assert(!w.at(0).soloScaled&&w.at(0).maxHealth==1000&&w.g().npcMeleeDamage(w.at(0),100)==100);};
        never([]{return Dungeon(36,0,false,true);},[](Dungeon&){});
        never([]{return Dungeon(36,0,true,false);},[](Dungeon&){});
        never([]{return Dungeon();},[](Dungeon& w){auto b=w.game.soloBalance();b.player=99;w.game.setSoloBalance(b);});
        never([]{return Dungeon();},[](Dungeon& w){LocalParty party;party.id=3;party.members={1,2};assert(w.game.setPartyMembership({party}));});
        never([]{return Dungeon(489);},[](Dungeon&){});
        never([]{return Dungeon();},[](Dungeon& w){w.player.ghost=true;});
        // The open world keeps the old rule alone: a solo player with a pet, normal rank only, x1.15 / x1.5.
        {World w;LocalSoloBalance b;b.enabled=b.instanceScaling=b.companionScaling=true;b.player=1;w.game.setSoloBalance(b);w.pet(true);
         w.game.setRemoteNpcs({w.npc(10,kNormal,5),w.npc(11,kBoss,6)});w.tick();
         assert(w.at(0).soloScaled&&!w.at(0).soloInstance&&w.at(0).maxHealth==1150&&w.g().npcMeleeDamage(w.at(0),100)==150);
         assert(!w.at(1).soloScaled&&w.at(1).maxHealth==1000);}
        std::cout<<"PASS solo balance instances: every hostile creature of the solo player's dungeon or raid (bosses too) scaled by its size; melee, spell and script damage x the factor, kills and health shares not; friendly, other-instance, open-world, battleground, group, ghost, toggle-off and master-off unchanged\n";
    }
    static void instanceHealthPercent() {
        // Entering mid-fight, toggling, leaving: the health percentage stays, and the reward's player-damage share with it.
        Dungeon w(36,0,false,true);
        {auto c=w.inside(10,kBoss,5);c.health=500;c.targetGuid=1;c.threat[0]={1,1000};c.npcPlayerDamage=500;c.npcDamagedByPlayer=true;w.game.setRemoteNpcs({c});}
        w.tick();assert(!w.at(0).soloScaled&&w.at(0).health==500);
        const auto toggle=[&](bool on){auto b=w.game.soloBalance();b.instanceScaling=on;w.game.setSoloBalance(b);w.tick();};
        toggle(true);assert(w.at(0).maxHealth==320&&w.at(0).health==160&&w.at(0).npcPlayerDamage==160&&w.g().npcRewardAllowed(w.at(0)));
        toggle(false);assert(!w.at(0).soloScaled&&w.at(0).maxHealth==1000&&w.at(0).health==500&&w.at(0).npcPlayerDamage==500);
        // The character released as a ghost (no longer the instance's player; the tick unloads an empty instance's
        // creatures, so leaving the map is the same rule): back to the template, still half; back alive: scaled again.
        toggle(true);w.player.ghost=true;w.tick();
        assert(w.game.npcs().size()==1&&!w.at(0).soloScaled&&w.at(0).maxHealth==1000&&w.at(0).health==500);
        w.player.ghost=false;w.tick();assert(w.at(0).maxHealth==320&&w.at(0).health==160);
        // 1 health of 320 is 0.3 %: 3 of 1000 unscaled, 1 again scaled - never raised beyond its share.
        {auto list=w.game.npcs();list[0].health=1;w.game.setRemoteNpcs(list);}toggle(false);assert(w.at(0).health==3);toggle(true);assert(w.at(0).health==1);
        std::cout<<"PASS solo balance instance health: entering, toggling and leaving keep the health percentage and the reward's player-damage share, never heal\n";
    }
    static void instanceRewardsUnchanged() {
        // A creature killed scaled and unscaled pays the same: experience, money, loot and quest kill credit.
        struct Result{uint32_t xp,money;bool lootable,dead;uint32_t credit;};
        const auto killOne=[](bool scaled){
            Dungeon w(36,0,scaled,true);w.player.xp=0;w.player.level=10;w.player.quests={{1,LocalQuestStatus::Active,{0}}};
            w.game.setRemoteNpcs({w.inside(10,kNormal,2)});w.tick();
            assert(w.at(0).soloScaled==scaled);
            // The character's own spell lands the killing blow (rewardKill: LocalAction::CastSpell), the corpse at 1 health and
            // the player-damage share met, so the kill is paid through the ordinary path.
            auto n=w.at(0);n.health=1;n.npcPlayerDamage=n.maxHealth;n.npcDamagedByPlayer=true;n.lootOwner=1;
            assert(w.g().npcRewardAllowed(n));
            rewardKill(w.game,w.player,w.all,n);
            const auto& dead=w.at(0);assert(dead.soloScaled==scaled);
            uint32_t credit=0;for(const auto& q:w.player.quests)if(q.id==1&&!q.progress.empty())credit=q.progress[0];
            return Result{w.player.xp,dead.lootMoney,dead.lootable,dead.dead,credit};
        };
        const auto a=killOne(false),b=killOne(true);
        assert(a.dead&&b.dead&&a.xp==b.xp&&a.xp>0&&a.money==b.money&&a.lootable==b.lootable&&a.credit==b.credit&&a.credit==1);
        std::cout<<"PASS solo balance instance rewards: a scaled kill pays the same experience, money, loot and kill credit as an unscaled one\n";
    }

    static void run(){offIsUnchanged();companionScaling();healthPercentKept();danger();rates();instanceFactors();instanceScaling();instanceHealthPercent();instanceRewardsUnchanged();}
};
}
int main(){wowee::game::LocalGameplayRuntimeTestAccess::run();}
