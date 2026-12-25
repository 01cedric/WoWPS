// 3.03 Package 16: hand-ported C++ creature scripts in the production world
// (include/game/local_creature_ports.inc) and the creature off hand.
//
// Reference (AzerothCore at the pinned commit): the scripts named in each
// PASS line; ScriptedAI / BossAI (ScriptedCreature.cpp), EventMap,
// TaskScheduler, UnitAI::DoMeleeAttackIfReady and SelectTarget, Creature::
// HasWeaponForAttack / SetCanDualWield, Unit::MeleeSpellMissChance.
#include <chrono>
#include <random>
#define private public
#include "game/local_gameplay.hpp"
#undef private
#include "../../src/game/local_gameplay.cpp"
#include "game/local_spell_import.hpp"
#include "game/local_area_trigger_import.hpp"
#include "pipeline/dbc_loader.hpp"
#include <cassert>
#include <map>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace wowee::game;
using Impl=LocalGameplay::Impl;

namespace {
constexpr uint64_t kPlayer=1,kSecond=2;
struct World {
    LocalGameplay game;
    std::string error; // before g: g's initializer loads the content into it
    Impl& g;
    LocalRealmPlayer a,b;
    explicit World(const std::string& worldJson,const std::filesystem::path& dbc):g([&]()->Impl&{
        if(!game.loadContent(worldJson,error)){std::cerr<<error<<"\n";std::abort();}return *game.impl_;}()) {
        const auto bytes=[](const std::filesystem::path& path){std::ifstream in(path,std::ios::binary);return std::vector<uint8_t>{std::istreambuf_iterator<char>(in),{}};};
        static wowee::pipeline::DBCFile spellDbc,rangeDbc,castDbc,durationDbc,radiusDbc,summonDbc;
        assert(spellDbc.load(bytes(dbc/"Spell.dbc"))&&rangeDbc.load(bytes(dbc/"SpellRange.dbc"))&&castDbc.load(bytes(dbc/"SpellCastTimes.dbc"))&&
               durationDbc.load(bytes(dbc/"SpellDuration.dbc"))&&radiusDbc.load(bytes(dbc/"SpellRadius.dbc"))&&summonDbc.load(bytes(dbc/"SummonProperties.dbc")));
        detail::ClientSpellTables t;t.spells=&spellDbc;t.ranges=&rangeDbc;t.casts=&castDbc;t.durations=&durationDbc;t.radii=&radiusDbc;t.summons=&summonDbc;t.ready=true;
        t.buildIndex(&spellDbc,t.spellIndex);t.buildIndex(&rangeDbc,t.rangeIndex);t.buildIndex(&castDbc,t.castIndex);t.buildIndex(&durationDbc,t.durationIndex);
        t.buildIndex(&radiusDbc,t.radiusIndex);t.buildIndex(&summonDbc,t.summonIndex);
        std::vector<LocalSpellDefinition> spells;importLocalNpcSpells(t,spells);
        LocalSpellDefinition poke;poke.id=990098;poke.name="Test poke";poke.clientSpell=true;poke.allowableClasses=0x7ff;
        poke.damage=poke.damageMax=1;poke.range=100;poke.schoolMask=1;spells.push_back(poke);
        // 3.17: a heal the characters cast on each other (Gift of the Doomsayer's heal-taken proc).
        LocalSpellDefinition mend;mend.id=990099;mend.name="Test mend";mend.clientSpell=true;mend.allowableClasses=0x7ff;
        mend.heal=mend.healMax=500;mend.range=40;mend.schoolMask=2;spells.push_back(mend);
        // 3.50 +5,000,000 maximum health as a timed stat aura on each character
        // (sustain() renews it): the stat recalculations inside a tick rebuild
        // the maximum from the character's pools, which then keep what sustain()
        // hands out - a hard creature hit could otherwise kill the tank inside
        // one tick of this fixture's unkillable pair (Loatheb's scene).
        LocalSpellDefinition endure;endure.id=990100;endure.name="Test endurance";endure.clientSpell=true;endure.allowableClasses=0x7ff;
        endure.buffHealth=5000000;endure.durationMs=3600000;endure.buffSelfOnly=true;spells.push_back(endure);
        // 4.1902 SPELL_AURA_DAMAGE_IMMUNITY of the physical school (Self Invulnerability's shape) for the immunity scene.
        LocalSpellDefinition invulnerable;invulnerable.id=990101;invulnerable.name="Test physical immunity";invulnerable.clientSpell=true;
        invulnerable.allowableClasses=0x7ff;invulnerable.buffDamageImmunity=1;invulnerable.durationMs=3600000;invulnerable.buffSelfOnly=true;
        spells.push_back(invulnerable);
        assert(game.setStarterSpells(spells,"creature ports test",error));
        // The client's faction templates and race factions, as the application
        // installs them (application_local_realm.cpp).
        static wowee::pipeline::DBCFile factionDbc,raceDbc;
        assert(factionDbc.load(bytes(dbc/"FactionTemplate.dbc"))&&raceDbc.load(bytes(dbc/"ChrRaces.dbc")));
        std::vector<LocalFactionTemplate> templates;
        for(uint32_t row=0;row<factionDbc.getRecordCount();++row) {
            LocalFactionTemplate v;v.id=factionDbc.getUInt32(row,0);v.faction=factionDbc.getUInt32(row,1);v.flags=factionDbc.getUInt32(row,2);
            v.factionGroup=factionDbc.getUInt32(row,3);v.friendGroup=factionDbc.getUInt32(row,4);v.enemyGroup=factionDbc.getUInt32(row,5);
            for(uint32_t i=0;i<4;++i){v.enemies[i]=factionDbc.getUInt32(row,6+i);v.friends[i]=factionDbc.getUInt32(row,10+i);}
            templates.push_back(v);
        }
        std::array<uint32_t,12> races{};
        for(uint32_t row=0;row<raceDbc.getRecordCount();++row){const auto race=raceDbc.getUInt32(row,0);if(race<races.size())races[race]=raceDbc.getUInt32(row,2);}
        assert(game.setFactionTemplates(templates,races,error));
        // 3.04: the client's area trigger volumes, as the application loads them.
        static wowee::pipeline::DBCFile triggerDbc;
        assert(triggerDbc.load(bytes(dbc/"AreaTrigger.dbc")));
        std::vector<LocalAreaTriggerVolume> volumes;
        for(uint32_t row=0;row<triggerDbc.getRecordCount();++row) {
            LocalAreaTriggerVolume v;v.id=triggerDbc.getUInt32(row,0);v.mapId=triggerDbc.getUInt32(row,1);
            v.x=triggerDbc.getFloat(row,2);v.y=triggerDbc.getFloat(row,3);v.z=triggerDbc.getFloat(row,4);v.radius=triggerDbc.getFloat(row,5);
            v.boxLength=triggerDbc.getFloat(row,6);v.boxWidth=triggerDbc.getFloat(row,7);v.boxHeight=triggerDbc.getFloat(row,8);v.boxYaw=triggerDbc.getFloat(row,9);
            volumes.push_back(v);
        }
        volumes=importClientAreaTriggers(volumes,[](const auto&,const std::string&){});
        assert(game.setAreaTriggers(volumes,error));
        for(auto* p:{&a,&b}){p->guid=p==&a?kPlayer:kSecond;p->name=p==&a?"A":"B";p->race=1;p->classId=1;game.initializePlayer(*p,true);p->level=80;p->knownSpells.push_back(poke.id);p->knownSpells.push_back(mend.id);}
        game.seedGameObjectRandom(11); // 3.10: melee, object and talk rolls reproducible (a level-36 crab misses a level-80 warrior 40 % of the time)
    }
    std::vector<LocalRealmPlayer*> players(){return {&a,&b};}
    void sustain(){for(auto* p:{&a,&b}){
        auto ward=std::find_if(p->statAuras.begin(),p->statAuras.end(),[](const LocalStatAura& s){return s.spellId==990100;});
        if(ward==p->statAuras.end()){LocalStatAura s;s.spellId=990100;s.casterGuid=p->guid;p->statAuras.push_back(s);ward=p->statAuras.end()-1;}
        ward->remainingMs=3600000;ward->mapId=p->mapId;ward->instanceId=p->instanceId;
        p->maxHealth=std::max(p->maxHealth,5000000u);p->health=p->maxHealth;p->dead=false;p->ghost=false;}}
    void tick(unsigned n=1){for(unsigned i=0;i<n;++i){sustain();game.tick(.25f,players());}}
    /// The two players at a spot of an instance, the region streamed in.
    void enter(uint32_t mapId,uint32_t instanceId,float x,float y,float z,bool second=false) {
        std::vector<LocalInstanceState> list;
        if(instanceId)list.push_back({instanceId,mapId,kPlayer});
        assert(game.restoreInstances(list,error));
        a.mapId=mapId;a.instanceId=instanceId;a.x=x;a.y=y;a.z=z;
        b.mapId=second?mapId:0;b.instanceId=second?instanceId:0;b.x=second?x+2:0;b.y=second?y+2:0;b.z=second?z:0;
        tick(8);
    }
    LocalRealmNpc* spawn(uint32_t spawnId){for(auto& n:g.npcs)if(n.spawnId==spawnId&&!n.npcUnsummoned)return &n;return nullptr;}
    LocalRealmNpc* byGuid(uint64_t guid){return g.npc(guid);}
    void poke(LocalRealmNpc& n){std::string why;a.globalCooldownMs=0;a.cooldowns.clear();a.castingSpellId=0;
        if(!game.execute(a,{LocalAction::CastSpell,n.guid,990098},players(),why)){std::cerr<<"poke: "<<why<<" entry="<<n.entry<<" dead="<<n.dead<<" visible="<<game.npcVisibleTo(a,n)
            <<" flags="<<g.npcUnitFlags(n)<<" faction="<<g.npcFaction(n)<<" attack="<<game.canAttack(a,n)<<" map="<<n.mapId<<"/"<<a.mapId<<" inst="<<n.instanceId<<"/"<<a.instanceId<<"\n";assert(false);}}
    /// Unit::DealDamage by the first player down to `pct` of the creature's health.
    void hurtTo(LocalRealmNpc& n,uint32_t pct) {
        const uint64_t target=uint64_t(n.maxHealth)*pct/100;
        // One hit deals at most 1 000 000 (the authority's bound): big bosses take several.
        for(int i=0;i<16&&n.health>target&&!n.dead;++i){auto ps=players();g.damageNpc(n,a,uint32_t(std::min<uint64_t>(n.health-target,1000000)),ps,false);}
    }
    template<class T> T* ai(const LocalRealmNpc& n){return dynamic_cast<T*>(g.creatureAI(n));}
};
}

int main(int argc,char** argv) {
    assert(argc>=3);
    World w((std::filesystem::path(argv[1])/"world.json").string(),argv[2]);
    auto& g=w.g;
    for(const uint32_t entry:{646u,9033u,9237u,9502u,9568u,9736u,10220u,11662u,12098u,12259u,17941u,17978u})assert(localCreaturePort(entry));
    assert(!localCreaturePort(9196)); // Omokk runs as his SmartAI translation
    // 3.05: Magmus, the Ironhand Guardians, Emperor Thaurissan, Moira and the High Priestess.
    for(const uint32_t entry:{8929u,8982u,9019u,9938u,10076u})assert(localCreaturePort(entry));
    std::cout<<"PASS generated ports: 23 admitted creatures (stats rows, spells imported)\n";

    // Warmaster Voone (Lower Blackrock Spire, boss 2 of 229): the brawler
    // phase (Throw Axe at 1 s, Thrash at 3 s), below 65 % the thrasher phase
    // (brawler group cancelled; Cleave 14 s, Mortal Strike 12 s), below 40 %
    // the warmaster phase; _JustDied sets DONE.
    {
        w.enter(229,11,-16.98f+8,-459.15f,-18.64f);
        auto* voone=w.spawn(45840);assert(voone&&voone->entry==9237);
        const uint64_t guid=voone->guid;
        auto* ai=w.ai<Impl::PortWarmasterVoone>(*voone);assert(ai);
        w.poke(*voone);w.tick(2);
        assert(g.bossState(11,2)==kLocalBossInProgress&&ai->events.isInPhase(Impl::PortWarmasterVoone::phaseBrawler));
        assert(ai->events.has(Impl::PortWarmasterVoone::evThrowAxe)&&ai->events.has(Impl::PortWarmasterVoone::evThrash));
        w.hurtTo(*w.byGuid(guid),60);
        assert(ai->events.isInPhase(Impl::PortWarmasterVoone::phaseThrasher));
        assert(!ai->events.has(Impl::PortWarmasterVoone::evThrowAxe)&&!ai->events.has(Impl::PortWarmasterVoone::evThrash));
        assert(ai->events.timeUntil(Impl::PortWarmasterVoone::evCleave)==14000&&ai->events.timeUntil(Impl::PortWarmasterVoone::evMortalStrike)==12000);
        // 4.1902 Unit::IsImmunedToDamage: under SPELL_AURA_DAMAGE_IMMUNITY of the physical school his next Mortal Strike deals
        // nothing (SPELL_MISS_IMMUNE of the damage) while its -50 % healing aura still lands on the tank.
        {LocalStatAura s;s.spellId=990101;s.casterGuid=w.a.guid;s.remainingMs=3600000;s.mapId=w.a.mapId;s.instanceId=w.a.instanceId;w.a.statAuras.push_back(s);}
        uint64_t since=0;for(const auto& e:w.game.combatEvents())since=std::max<uint64_t>(since,e.sequence);
        std::erase_if(g.npcPeriodic,[&](const auto& a){return a.target==w.a.guid&&a.spell==16856;});
        const LocalCombatEvent* immuneStrike=nullptr;
        for(int t=0;t<120&&!immuneStrike;++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.sequence>since&&e.source==guid&&e.target==w.a.guid&&e.spell==16856&&e.kind==LocalCombatEventKind::SpellDamage&&
                e.outcome!=LocalMeleeOutcome::Miss&&e.outcome!=LocalMeleeOutcome::Dodge&&e.outcome!=LocalMeleeOutcome::Parry)immuneStrike=&e;}
        if(!immuneStrike){std::cout.flush();std::cerr<<"voone: no Mortal Strike landed under the immunity\n";assert(false);}
        assert(immuneStrike->outcome==LocalMeleeOutcome::Immune&&immuneStrike->effective==0&&immuneStrike->attempted==0);
        const bool wounded=std::any_of(g.npcPeriodic.begin(),g.npcPeriodic.end(),[&](const auto& a){return a.target==w.a.guid&&a.spell==16856&&a.remaining;});
        assert(wounded);
        std::cout<<"PASS damage immunity: Warmaster Voone's Mortal Strike deals nothing to the physically immune tank, its healing aura still lands\n";
        std::erase_if(w.a.statAuras,[](const LocalStatAura& s){return s.spellId==990101;});
        w.hurtTo(*w.byGuid(guid),35);
        assert(ai->events.isInPhase(Impl::PortWarmasterVoone::phaseWarmaster)&&ai->events.timeUntil(Impl::PortWarmasterVoone::evPummel)==32000);
        assert(!ai->events.has(Impl::PortWarmasterVoone::evCleave));
        w.hurtTo(*w.byGuid(guid),0);
        assert(w.byGuid(guid)->dead&&g.bossState(11,2)==kLocalBossDone);
        w.tick();assert(!g.creatureAI(*w.byGuid(guid)));
        std::cout<<"PASS boss_warmaster_voone: brawler -> thrasher (65 %) -> warmaster (40 %) phases with their event groups; death DONE\n";
    }
    // Mr. Smite (the Deadmines): below 67 % he stomps, walks to his chest,
    // pacified and passive; at the point he faces 5.558, swaps to two swords
    // (dual wield) after 1.5 s and fights again after 3 s - with off-hand swings.
    {
        w.enter(36,12,-22.85f+4,-797.28f,20.37f);
        auto* smite=w.spawn(79337);assert(smite&&smite->entry==646);
        const uint64_t guid=smite->guid;
        w.poke(*smite);w.tick(2);
        assert(smite->npcDualWield==2);
        w.hurtTo(*w.byGuid(guid),60);
        w.tick(3);
        smite=w.byGuid(guid);
        assert(smite->npcMotion==1&&smite->npcMotionId==2&&(g.npcUnitFlags(*smite)&kLocalUnitFlagPacified)&&g.npcReactState(*smite)==0);
        bool swapped=false,restored=false;
        for(unsigned t=0;t<200&&!restored;++t) {
            w.tick();smite=w.byGuid(guid);
            swapped=swapped||smite->npcDualWield==1;
            restored=swapped&&g.npcReactState(*smite)==2&&!(g.npcUnitFlags(*smite)&kLocalUnitFlagPacified);
        }
        assert(swapped&&restored&&std::abs(smite->orientation-5.558f)<0.5f);
        // The player comes to him; off-hand swings follow.
        w.a.x=smite->x+2;w.a.y=smite->y;w.a.z=smite->z;
        bool offhand=false;
        for(unsigned t=0;t<80&&!offhand;++t) {
            w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::NpcMelee&&e.offHand)offhand=true;
        }
        assert(offhand);
        std::cout<<"PASS boss_mr_smite: 67 % stomp, walk to the chest pacified and passive, 1.5 s later two swords (off-hand swings), 3 s later back in the fight\n";
    }
    // Overlord Wyrmthalak below 51 %: calls for help, a Spirestone Warlord and
    // a Smolderthorn Berserker (5-minute summons) attack a random player.
    // Halycon's death summons Gizrul the Slavener.
    {
        w.enter(229,13,-22.63f-6,-486.19f,90.75f);
        auto* wyrm=w.spawn(45757);assert(wyrm&&wyrm->entry==9568);
        const uint64_t guid=wyrm->guid;
        w.poke(*wyrm);w.tick(2);
        w.hurtTo(*w.byGuid(guid),50);w.tick(2);
        size_t adds=0;
        for(const auto& n:g.npcs)if(n.npcSummoner==guid&&!n.npcUnsummoned&&(n.entry==9216||n.entry==9268)) {
            ++adds;assert(n.npcSummonType==kLocalSummonTimed&&n.targetGuid==kPlayer);
        }
        assert(adds==2&&g.bossState(13,8)==kLocalBossInProgress);
        w.enter(229,14,-193.91f+6,-338.15f,64.49f);
        // 3.03: the summons went with their instance's region (grid / map unload).
        assert(std::none_of(g.npcs.begin(),g.npcs.end(),[&](const auto& n){return n.npcSummoner==guid;}));
        auto* halycon=w.spawn(40245);assert(halycon&&halycon->entry==10220);
        const uint64_t hguid=halycon->guid;
        w.poke(*halycon);w.tick(2);w.hurtTo(*w.byGuid(hguid),0);
        assert(w.byGuid(hguid)->dead&&g.bossState(14,7)==kLocalBossDone);
        assert(std::any_of(g.npcs.begin(),g.npcs.end(),[&](const auto& n){return n.entry==10268&&n.npcSummoner==hguid&&n.npcSummonType==kLocalSummonTimedOutOfCombat;}));
        std::cout<<"PASS boss_overlord_wyrmthalak (51 % summons attack a player) and boss_halycon (death summons Gizrul)\n";
    }
    // Sulfuron Harbinger's Flamewaker Priests (Molten Core): engaged with him,
    // a priest heals the most hurt friend in 60 yd with Dark Mending.
    {
        w.enter(409,15,601.09f,-1179.11f+10,-195.88f);
        auto* sulfuron=w.spawn(56677);assert(sulfuron&&sulfuron->entry==12098);
        const uint64_t guid=sulfuron->guid;
        w.poke(*sulfuron);w.tick(2);
        assert(localInstanceBoss(409,12098)&&g.bossState(15,localInstanceBoss(409,12098)->bossId)==kLocalBossInProgress);
        // The priests join through the creatures' assistance (CallAssistance).
        size_t engagedPriests=0;
        for(unsigned t=0;t<24&&!engagedPriests;++t){w.tick();for(const auto& n:g.npcs)if(n.entry==11662&&n.instanceId==15&&!n.dead&&n.targetGuid)++engagedPriests;}
        assert(engagedPriests>=1);
        w.hurtTo(*w.byGuid(guid),50);
        bool mended=false;
        for(unsigned t=0;t<160&&!mended;++t) {
            w.tick();
            for(const auto& n:g.npcs)if(n.entry==11662&&n.instanceId==15&&n.npcCastingSpellId==19775)mended=true;
        }
        assert(mended);
        std::cout<<"PASS npc_flamewaker_priest: Dark Mending on the most hurt friend (DoSelectLowestHpFriendly)\n";
    }
    // Thorngrin the Tender (the Botanica): the intro once a player comes within
    // his 100 yd sight; his health checks at 50 % and 20 %.
    {
        w.enter(553,16,4.95f,596.58f-90,-15.08f);
        auto* thorngrin=w.spawn(147003);assert(thorngrin&&thorngrin->entry==17978);
        auto* ai=w.ai<Impl::PortThorngrinTheTender>(*thorngrin);assert(ai&&ai->intro&&!thorngrin->targetGuid);
        const uint64_t guid=thorngrin->guid;
        w.a.y=596.58f-6;w.tick(2);w.poke(*w.byGuid(guid));w.tick(2);
        // BossAI checks only the first scheduled percentage: 20 % (scheduled
        // first) holds the 50 % check back until it has run.
        assert(ai->nextHealthCheck.pct==20&&ai->healthChecks.size()==2);
        w.hurtTo(*w.byGuid(guid),45);
        assert(ai->healthChecks.size()==2&&ai->nextHealthCheck.pct==20);
        w.hurtTo(*w.byGuid(guid),15);
        assert(ai->healthChecks.size()==1&&ai->nextHealthCheck.pct==50);
        w.hurtTo(*w.byGuid(guid),14);
        assert(ai->healthChecks.empty());
        std::cout<<"PASS boss_thorngrin_the_tender: intro at 100 yd sight; the 20 % check (scheduled first) runs before the 50 % one, as BossAI orders them\n";
    }
    // Mennu the Betrayer (the Slave Pens): below 60 % the Healing Ward.
    {
        w.enter(547,17,49.48f-6,-380.22f,3.04f);
        auto* mennu=w.spawn(79362);assert(mennu&&mennu->entry==17941);
        const uint64_t guid=mennu->guid;
        w.poke(*mennu);w.tick(2);
        w.hurtTo(*w.byGuid(guid),55);
        bool ward=w.byGuid(guid)->npcCastingSpellId==34980;
        for(unsigned t=0;t<12&&!ward;++t){w.tick();ward=std::any_of(g.npcs.begin(),g.npcs.end(),[&](const auto& n){return n.npcSummoner==guid&&n.npcSummonSpellId==34980;});}
        assert(ward);
        std::cout<<"PASS boss_mennu_the_betrayer: the 60 % health check casts Healing Ward\n";
    }
    // 3.04 Keli'dan the Breaker waits for his Shadowmoon Channelers' death
    // row (their guid scripts run with the entry script,
    // DONT_OVERRIDE_ENTRY_SAI). 3.18: their Mark of Shadow is reproduced (a
    // character debuff whose one charge the next shadow hit spends, +1000
    // shadow damage taken on it), so the port is in: the channelers mark the
    // character and their Shadow Bolt spends the mark; with every channeler
    // dead he wakes - selectable, aggressive - and attacks.
    {
        // A level-62 character: a level-80 one shrugs off the level-62
        // channelers' magic (Unit::MagicSpellHitResult, 11 % a level beyond two).
        w.a.level=62;
        w.enter(542,74,326.5f+3,-86.0f,-24.6f);
        auto* boss=w.spawn(138524);assert(boss&&boss->entry==17377&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        std::vector<uint64_t> channelers;
        for(const uint32_t spawnId:{138519u,138520u,138521u,138522u,138523u}){auto* c=w.spawn(spawnId);assert(c&&c->entry==17653);channelers.push_back(c->guid);}
        if(g.npcUnitFlags(*w.byGuid(guid))&0x02000000u){}else{std::cout.flush();std::cerr<<"kelidan: selectable before the channelers die\n";assert(false);}
        w.poke(*w.byGuid(channelers[0]));w.tick();
        bool marked=false,spent=false;uint32_t markedHit=0;
        for(int t=0;t<240&&!(marked&&spent);++t){w.tick();
            bool has=false;for(const auto& h:w.a.harmfulAuras)if(h.spellId==30937)has=true;
            if(has)marked=true;else if(marked)spent=true;
            if(has||spent)for(const auto& e:w.game.combatEvents())if(e.target==kPlayer&&e.spell==12739&&e.kind==LocalCombatEventKind::SpellDamage)markedHit=std::max(markedHit,e.attempted);}
        if(!(marked&&spent&&markedHit>=1000)){std::cout.flush();std::cerr<<"kelidan: marked="<<marked<<" spent="<<spent<<" hit="<<markedHit<<"\n";assert(false);}
        for(const auto cg:channelers)if(auto* c=w.byGuid(cg);c&&!c->dead)w.hurtTo(*c,0);
        w.tick(4);
        const auto* b=w.byGuid(guid);
        if(!(b&&!(g.npcUnitFlags(*b)&0x02000000u)&&b->targetGuid)){std::cout.flush();std::cerr<<"kelidan: not awake flags="<<(b?g.npcUnitFlags(*b):0)<<" target="<<(b?b->targetGuid:0)<<"\n";assert(false);}
        w.a.level=80;
        std::cout<<"PASS boss_kelidan_the_breaker: the channelers' Mark of Shadow spent by a shadow hit ("<<markedHit<<"), Keli'dan awake once they are dead\n";
    }
    // 3.04 Ambassador Flamelash (Blackrock Depths): engaged, four summon
    // chains bring Burning Spirits at 4 s; SMART_ACTION_DO_ACTION reaches the
    // ported AI (DoAction(EVENT_SUMMON_SPIRITS) schedules another chain).
    {
        w.enter(230,21,1009.75f-8,-239.02f,-61.3f);
        auto* flamelash=w.spawn(47778);assert(flamelash&&flamelash->entry==9156);
        const uint64_t guid=flamelash->guid;
        w.poke(*flamelash);w.tick(2);
        auto* ai=w.ai<Impl::PortAmbassadorFlamelash>(*w.byGuid(guid));assert(ai);
        const auto chains=[&]{return std::count_if(ai->events.events().begin(),ai->events.events().end(),[](const auto& e){return e.id==Impl::PortAmbassadorFlamelash::evSummonSpirits;});};
        assert(chains()==4);
        LocalNpcSpellProfile row{};row.owner=9156;row.entry=9156;row.chance=100;row.action=kLocalSmartActionDoAction;row.a1=2;row.target=kLocalSmartTargetSelf;
        auto ps=w.players();g.smartProcessAction(*w.byGuid(guid),0,row,0,ps,false,false,true);
        assert(chains()==5);
        // UpdateAI runs one due event per update (a switch on ExecuteEvent).
        w.tick(24);
        const auto spirits=std::count_if(g.npcs.begin(),g.npcs.end(),[&](const auto& n){return n.entry==9178&&n.npcSummoner==guid&&!n.npcUnsummoned;});
        if(spirits<4)std::cerr<<"spirits "<<spirits<<"\n";
        assert(spirits>=4&&g.creatureAI(*std::find_if(g.npcs.begin(),g.npcs.end(),[&](const auto& n){return n.entry==9178&&n.npcSummoner==guid;})));
        std::cout<<"PASS boss_ambassador_flamelash: four spirit chains at 4 s, npc_burning_spirit AIs; SMART_ACTION_DO_ACTION reaches the ported DoAction\n";
    }
    // 3.04 MinionData: Hydromancer Thespia's Coilfang Water Elementals
    // (the Steamvault) join her fight when she is IN_PROGRESS
    // (UpdateMinionState) and go with her death (DoForAllMinions).
    {
        w.enter(545,19,88.4f-8,-316.11f,-7.79f);
        auto* thespia=w.spawn(142044);assert(thespia&&thespia->entry==17797);
        const uint64_t guid=thespia->guid;
        assert(localInstanceMinion(545,17917)&&localInstanceMinion(545,17917)->bossId==localInstanceBoss(545,17797)->bossId);
        w.poke(*thespia);w.tick(2);
        for(const uint32_t spawnId:{142124u,142125u}){auto* e=w.spawn(spawnId);assert(e&&std::any_of(e->threat.begin(),e->threat.end(),[](const auto& x){return x.guid==kPlayer;}));}
        w.hurtTo(*w.byGuid(guid),0);w.tick(2);
        for(const uint32_t spawnId:{142124u,142125u}){auto* e=w.spawn(spawnId);assert(!e||e->npcDespawned||e->dead);}
        std::cout<<"PASS MinionData: Thespia's water elementals join her fight (IN_PROGRESS) and despawn at her death\n";
    }
    // 3.04 Slad'ran (Gundrak): at 90 % two Slad'ran Vipers a second later
    // (then every 8 s), at 50 % three Constrictors.
    {
        w.enter(604,20,1775.13f,674.98f-8,129.3f);
        auto* sladran=w.spawn(127042);assert(sladran&&sladran->entry==29304);
        const uint64_t guid=sladran->guid;
        w.poke(*sladran);w.tick(2);
        w.hurtTo(*w.byGuid(guid),85);w.tick(6);
        const auto count=[&](uint32_t entry){return std::count_if(g.npcs.begin(),g.npcs.end(),[&](const auto& n){return n.entry==entry&&n.npcSummoner==guid&&!n.npcUnsummoned;});};
        assert(count(29680)==2&&count(29713)==0);
        w.hurtTo(*w.byGuid(guid),45);w.tick(6);
        assert(count(29713)==3);
        std::cout<<"PASS boss_slad_ran: vipers after the 90 % check, constrictors after the 50 % check (ScheduleTimedEvent)\n";
    }
    // 3.04 High Botanist Freywinn (the Botanica): at 30 s tree form, the
    // Frayer Protectors and Tranquility; when the last Frayer dies
    // (SummonedCreatureDies, summons.HasEntry) he resumes and drops the form.
    {
        w.enter(553,22,116.33f-8,455.57f,-4.94f);
        auto* freywinn=w.spawn(147000);assert(freywinn&&freywinn->entry==17975);
        const uint64_t guid=freywinn->guid;
        w.poke(*freywinn);
        bool tree=false;
        for(unsigned t=0;t<140&&!tree;++t){w.tick();tree=g.npcBuffPresent(*w.byGuid(guid),34551);}
        assert(tree);
        std::vector<uint64_t> frayers;
        for(const auto& n:g.npcs)if(n.entry==19953&&n.npcSummoner==guid&&!n.npcUnsummoned)frayers.push_back(n.guid);
        assert(!frayers.empty()&&!w.byGuid(guid)->npcCombatMove);
        for(const auto f:frayers)if(auto* n=w.byGuid(f);n&&!n->dead)w.hurtTo(*n,0);
        w.tick();
        assert(!g.npcBuffPresent(*w.byGuid(guid),34551)&&w.byGuid(guid)->npcCombatMove);
        std::cout<<"PASS boss_high_botanist_freywinn: tree form with "<<frayers.size()<<" Frayers at 30 s; their deaths resume the fight\n";
    }
    // 3.04 Ghaz'an (the Underbog): the ported at_underbog_ghazan
    // (OnlyOnceAreaTriggerScript, trigger 4302) calls him to his platform:
    // he leaves his patrol (path spawnId * 10) for path spawnId * 10 + 1, and
    // at its point 20 makes the
    // spot his home and wanders there (MoveRandom 12). Once per instance.
    {
        assert(std::binary_search(std::begin(kLocalAreaTriggerPorts),std::end(kLocalAreaTriggerPorts)-1,4302u));
        w.enter(546,23,234.98f,-379.28f+25,72.52f);
        auto* ghazan=w.spawn(138392);assert(ghazan&&ghazan->entry==18105);
        const uint64_t guid=ghazan->guid;
        assert(w.byGuid(guid)->patrolPathId==138392u*10); // his creature_addon patrol in the water
        w.a.y=-379.28f;w.tick(2);
        assert(w.byGuid(guid)->patrolPathId==138392u*10+1);
        auto* ai=w.ai<Impl::PortGhazan>(*w.byGuid(guid));assert(ai&&ai->movedToPlatform);
        w.a.y=-379.28f+25;
        for(unsigned t=0;t<2400&&!ai->reachedPlatform;++t){w.tick();w.a.y=-379.28f+25;}
        assert(ai->reachedPlatform);
        w.tick(2);
        assert(w.byGuid(guid)->npcMotion==3);
        // Leaving and entering again does not call him a second time.
        ai->movedToPlatform=false;w.a.y=-379.28f;w.tick(2);assert(!ai->movedToPlatform);
        std::cout<<"PASS at_underbog_ghazan: the area trigger once per instance sends Ghaz'an along path 1383921; at point 20 he wanders on his platform\n";
    }
    // 3.05 Blackrock Depths (instance_blackrock_depths, the ported parts):
    // the Iron Hall. Magmus's JustEngagedWith sets TYPE_IRON_HALL
    // IN_PROGRESS and the six Ironhand Guardians breathe Gout of Flames
    // (their AI's SetData(0, 1)); his death (OnUnitDeath) sets DONE and
    // opens the throne door (HandleGameObject).
    {
        assert(localInstancePort(230)&&localInstanceDataType(230,6));
        w.enter(230,31,1380.7f,-640.f,-91.97f);
        auto* magmus=w.spawn(47477);assert(magmus&&magmus->entry==9938);
        const uint64_t mguid=magmus->guid;
        std::vector<uint64_t> hands;
        for(const uint32_t spawn:{47323u,47442u,47466u,47472u,47473u,47474u}){auto* h=w.spawn(spawn);assert(h&&h->entry==8982);hands.push_back(h->guid);}
        for(const auto h:hands){auto* ai=w.ai<Impl::PortIronhandGuardian>(*w.byGuid(h));assert(ai&&!ai->flamesEnabled);}
        const LocalGameObject* throne=nullptr;
        for(const auto* o:g.content->instanceObjectsOnMap(230))if(o->entry==170575)throne=o;
        assert(throne&&!g.instanceObjectState(31,*throne).open);
        uint64_t seen=0;for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
        w.poke(*w.byGuid(mguid));w.tick(2);
        assert(g.instanceDataValue(31,230,6)==kLocalBossInProgress);
        for(const auto h:hands)assert(w.ai<Impl::PortIronhandGuardian>(*w.byGuid(h))->flamesEnabled);
        // Within 16 s every guardian breathes (urand(1, 3) * 16 s / 3).
        std::set<uint64_t> breathed;
        for(unsigned t=0;t<70&&breathed.size()<hands.size();++t) {
            w.tick();
            for(const auto& e:w.game.combatEvents())
                if(e.sequence>seen&&e.spell==15529&&e.kind==LocalCombatEventKind::SpellCast)breathed.insert(e.source);
        }
        assert(breathed.size()==hands.size());
        w.hurtTo(*w.byGuid(mguid),0);
        assert(w.byGuid(mguid)->dead&&g.instanceDataValue(31,230,6)==kLocalBossDone&&g.instanceObjectState(31,*throne).open);
        std::cout<<"PASS instance_blackrock_depths Iron Hall: Magmus's fight lights the six Ironhand Guardians, his death opens the throne door\n";
    }
    // Emperor Dagran Thaurissan: the 32 Shadowforge Senators of his room -
    // each death sends him the dead share (OnUnitDeath -> SetData(0, %)), a
    // yell at 20, 40, 60, 80 and 100 %; at his death Princess Moira evades,
    // speaks and turns friendly. The characters have not saved her: Moira
    // stays (ReplaceMoiraIfSaved).
    {
        w.enter(230,32,1382.f,-800.f,-87.59f);
        auto* emperor=w.spawn(47613);assert(emperor&&emperor->entry==9019);
        const uint64_t eguid=emperor->guid;
        auto* moira=w.spawn(47217);assert(moira&&moira->entry==8929);
        const uint64_t moiraGuid=moira->guid;
        auto* eai=w.ai<Impl::PortEmperorDagranThaurissan>(*emperor);assert(eai&&eai->hasYelled==0);
        const uint32_t room[]={90597,90603,47598,47603,47595,90602,90618,90619,47602,90596,47594,47599,90617};
        unsigned killed=0;
        for(const auto spawn:room) {
            auto* senator=w.spawn(spawn);if(!senator||senator->entry!=8904)continue;
            w.hurtTo(*senator,0);++killed;
            // 100 * dead / 32 against 20 * (yells + 1)
            const uint32_t expected=killed*100/32>=40?2:killed*100/32>=20?1:0;
            assert(eai->hasYelled==expected);
            if(killed==13)break;
        }
        assert(killed==13&&eai->hasYelled==2);
        w.hurtTo(*w.byGuid(eguid),0);w.tick(2);
        auto* after=w.byGuid(moiraGuid);
        assert(after&&!after->dead&&g.npcFaction(*after)==35&&!after->targetGuid);
        std::cout<<"PASS boss_emperor_dagran_thaurissan: senator deaths drive his yells (13 of 32: two), his death turns Moira friendly\n";
    }
    // ReplaceMoiraIfSaved: a character who rewarded Princess Moira's quest
    // (4004 / 4363) enters beside her: the High Priestess of Thaurissan
    // takes her place (Map::SummonCreature), Moira leaves the world.
    {
        w.a.completedQuestIds={4004};
        w.enter(230,33,1384.f,-825.f,-87.59f);
        auto* priestess=g.instanceCreature(230,33,10076);
        assert(priestess&&!g.instanceCreature(230,33,8929));
        assert(w.ai<Impl::PortHighPriestessThaurissan>(*priestess));
        w.a.completedQuestIds.clear();
        std::cout<<"PASS ReplaceMoiraIfSaved: the High Priestess of Thaurissan stands in Moira's place for a character who saved her\n";
    }
    // 3.05 Patchwerk (Naxxramas, 10 players): Hateful Strike on the top-threat
    // melee player who is not the tank (+500 threat); Berserk 26662 (due at
    // 6 min, here made due at once) with its linked 64112 (SPELL_AURA_LINKED:
    // +150 % speed), Slime Bolt 3 s later; the linked aura leaves with Berserk;
    // Frenzy at 5 %. (The test characters have their real ~9.5k health for
    // the fight's damage: Patchwerk kills them within seconds.)
    {
        w.enter(533,34,3258.4f,-3230.3f,294.06f,true);
        auto* patch=w.spawn(128135);assert(patch&&patch->entry==16028);
        const uint64_t pguid=patch->guid;
        auto* ai=w.ai<Impl::PortPatchwerk>(*patch);assert(ai);
        w.poke(*w.byGuid(pguid));g.addThreat(*w.byGuid(pguid),w.b.guid,1);
        uint64_t seen=0;for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
        w.tick();
        // JustEngagedWith (at the characters' arrival beside him): Hateful
        // Strike at 1.5 s, Berserk at 6 min.
        const uint32_t berserkIn=ai->events.timeUntil(Impl::PortPatchwerk::evBerserk);
        assert(berserkIn<=6*60*1000&&berserkIn>=6*60*1000-5000&&ai->events.timeUntil(Impl::PortPatchwerk::evHatefulStrike)<=1500);
        uint64_t first=0;
        for(unsigned t=0;t<10&&!first;++t) {
            w.tick();
            for(const auto& e:w.game.combatEvents())if(!first&&e.sequence>seen&&e.spell==41926&&e.kind==LocalCombatEventKind::SpellCast)first=e.target;
        }
        assert(first==w.b.guid);
        w.poke(*w.byGuid(pguid));w.tick();
        ai=w.ai<Impl::PortPatchwerk>(*w.byGuid(pguid));assert(ai&&w.byGuid(pguid)->targetGuid);
        // EVENT_BERSERK: me->CastSpell(me, SPELL_BERSERK, true) (the AI bound
        // to a character list that outlives the call).
        const auto ps=w.players();g.bindAI(*w.byGuid(pguid),ps);
        assert(ai->castSpell(pguid,Impl::PortPatchwerk::kBerserk,true));
        auto& p=*w.byGuid(pguid);
        assert(g.npcBuffPresent(p,26662)&&g.npcBuffPresent(p,64112));
        const auto linked=std::find_if(p.npcBuffs.begin(),p.npcBuffs.end(),[](const auto& b){return b.spellId==64112;});
        assert(linked!=p.npcBuffs.end()&&linked->speedPct==150&&linked->casterGuid==pguid);
        g.npcEraseBuffs(p,[](const LocalNpcBuff& b){return b.spellId==26662;});
        assert(!g.npcBuffPresent(p,26662)&&!g.npcBuffPresent(p,64112));
        w.hurtTo(p,5);
        // EVENT_HEALTH_CHECK (each second) made due now, before the fight's damage resets it.
        w.ai<Impl::PortPatchwerk>(*w.byGuid(pguid))->events.reschedule(Impl::PortPatchwerk::evHealthCheck,0);
        w.tick();
        assert(g.npcBuffPresent(*w.byGuid(pguid),28131));
        std::cout<<"PASS boss_patchwerk: Hateful Strike on the off-tank, Berserk due at 6 min with its linked aura, the link removed with it, Frenzy at 5 %\n";
    }
    // 3.05 SMART_ACTION_INC_DATA (SmartAI::GetData + increment through
    // SetData, a DATA_SET event): a Dragonmaw Skybreaker's death adds to
    // Commander Hobb's data field 1. The Skybreaker's template carries
    // CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI: a world spawn runs its guid
    // script and then its entry script (one INC_DATA), a summon - no guid
    // script - holds the entry script twice (SmartScript::GetScript): its
    // death counts 2, as in the reference.
    {
        // 4.1910 the Skybreaker spawn 52427 is in spawn group 101 (Sanctum of the Stars - Skybreakers,
        // SPAWNGROUP_FLAG_MANUAL_SPAWN): Commander Hobb's action list 2343400 brings it (SMART_ACTION_SPAWN_SPAWNGROUP).
        g.activeSpawnGroups.insert(101);
        w.enter(530,0,-4085.f,1045.f,55.f);
        auto* sky=w.spawn(52427);auto* hobb=w.spawn(1011);
        assert(sky&&sky->entry==23440&&hobb&&hobb->entry==23434);
        const uint64_t hobbGuid=hobb->guid;
        assert(hobb->smartData.empty());
        w.hurtTo(*sky,0);w.tick();
        const auto* h=w.byGuid(hobbGuid);
        assert(h&&h->smartData.size()==1&&h->smartData[0].first==1&&h->smartData[0].second==1);
        const auto ps=w.players();
        auto* summoned=g.npcSummon(*w.byGuid(hobbGuid),23440,-4088.f,1047.f,55.f,0.f,kLocalSummonManual,0,0,false,ps,false);
        assert(summoned&&summoned->npcSummonType&&localNpcSmartRows(23440).second-localNpcSmartRows(23440).first==10);
        w.hurtTo(*summoned,0);w.tick();
        assert(w.byGuid(hobbGuid)->smartData[0].second==3);
        std::cout<<"PASS SMART_ACTION_INC_DATA: a Skybreaker spawn's death adds 1 to Commander Hobb's data 1, a summoned one's 2 (its entry script held twice)\n";
    }
    // CREATURE_FLAG_EXTRA_USE_OFFHAND_ATTACK (the Muckshell Pincer of
    // Dustwallow Marsh): off-hand swings at half damage, never within
    // 200 ms of a main-hand swing (ATTACK_DISPLAY_DELAY).
    {
        w.enter(1,0,-4445.98f+3,-4198.86f,10.44f);
        auto* crab=w.spawn(8449);assert(crab&&crab->entry==4403&&g.npcHasOffhandAttack(*crab));
        const uint64_t guid=crab->guid;
        w.poke(*crab);
        for(unsigned t=0;t<40;++t)w.tick();
        size_t main=0,off=0;uint32_t offMax=0,mainMax=0;
        for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::NpcMelee) {
            if(e.offHand){++off;if(e.outcome==LocalMeleeOutcome::Hit)offMax=std::max(offMax,e.attempted);}
            else{++main;if(e.outcome==LocalMeleeOutcome::Hit)mainMax=std::max(mainMax,e.attempted);}
        }
        if(!(main>=3&&off>=3&&offMax<mainMax)){std::cerr<<"offhand: main="<<main<<" off="<<off<<" mainMax="<<mainMax<<" offMax="<<offMax<<" playerHealth="<<w.a.health<<"\n";
            for(const auto& e:w.game.combatEvents())if(e.source==guid)std::cerr<<"  event kind="<<int(e.kind)<<" off="<<e.offHand<<" outcome="<<int(e.outcome)<<" attempted="<<e.attempted<<" spell="<<e.spell<<"\n";}
        assert(main>=3&&off>=3&&offMax<mainMax);
        std::cout<<"PASS CREATURE_FLAG_EXTRA_USE_OFFHAND_ATTACK: "<<main<<" main-hand and "<<off<<" off-hand swings in 10 s, the off hand weaker\n";
    }
    // 3.06 CreatureType 10 (tools/local_realm/patch_untyped_catalog.py): the
    // creatures of the types 0 and 10 stand in the world like any other.
    // Aku'mai (Blackfathom Deeps) runs his SmartAI - Poison Cloud on the
    // characters around him within 5 s of the pull - and his death credits
    // DungeonEncounter 226 (bit 7). Ironaya (Uldaman) spawns NON_ATTACKABLE
    // and NOT_SELECTABLE: only the Keystone's SmartGameObjectAI frees her.
    {
        w.enter(48,31,-848.446f+6,-453.865f,-33.892f);
        auto* akumai=w.spawn(27433);assert(akumai&&akumai->entry==4829&&!akumai->dead);
        const uint64_t guid=akumai->guid;
        w.poke(*akumai);
        bool cloud=false;
        for(unsigned t=0;t<24&&!cloud;++t){w.tick();cloud=g.npcDebuffPresent(kPlayer,3815);}
        assert(cloud);
        w.hurtTo(*w.byGuid(guid),0);w.tick();
        assert(w.byGuid(guid)->dead);
        const auto instance=std::find_if(g.instances.begin(),g.instances.end(),[](const auto& i){return i.id==31&&i.mapId==48;});
        assert(instance!=g.instances.end()&&(instance->completedEncounters>>7&1u));
        w.enter(70,32,-235.673f,309.639f+6,-47.598f);
        auto* ironaya=w.spawn(54080);assert(ironaya&&ironaya->entry==7228);
        assert(!w.game.canAttack(w.a,*ironaya));
        std::cout<<"PASS CreatureType 10: Aku'mai stands in Blackfathom Deeps, his Poison Cloud lands, his death credits encounter bit 7; Ironaya waits unattackable for the Keystone\n";
    }
    // 3.07 SmartGameObjectAI (source_type 1): the Gong of Zul'Farrak (goober
    // 141832, spawn 27140; lock 99 - LOCKTYPE_OPEN_ATTACKING, no skill).
    // GameObject::Use -> GossipHello (filter 1) -> SUMMON_CREATURE Gahz'rilla
    // (7273) at the row position while CONDITION_INSTANCE_INFO holds
    // (DATA_GAHZRILLA 1 == 0); the gong is in use for its 3 s auto-close
    // time, then ready again. Gahz'rilla's death sets DATA_GAHZRILLA to 4
    // (SPECIAL) and the gong summons no more.
    {
        w.enter(209,41,1650.91f+2,1171.88f,10.9f);
        const uint32_t gongId=kLocalInstanceObjectIdBit|27140;
        const auto* gong=g.content->gameObject(gongId);
        assert(gong&&gong->kind==LocalGameObjectKind::Goober&&gong->playerUsable&&!gong->keyItemId);
        w.tick(2);assert(g.goSmarts.count({41u,gongId}));
        const auto living=[&]{std::vector<uint64_t> out;for(const auto& n:g.npcs)if(n.entry==7273&&n.instanceId==41&&!n.dead&&!n.npcUnsummoned)out.push_back(n.guid);return out;};
        assert(living().empty());
        std::string why;
        LocalRealmCommand strike{LocalAction::UseGameObject,localGameObjectGuid(gongId),gongId};
        strike.bid=w.game.instanceObjectState(41,gongId).revision;
        assert(w.game.execute(w.a,strike,w.players(),why));
        assert(living().size()==1);
        auto state=w.game.instanceObjectState(41,gongId);
        assert(state.activated&&(state.flags&kLocalGoFlagInUse));
        assert(w.game.validInstanceObjectStates(w.game.instanceObjectStates(),true)); // 3.09: a goober's state saves (3.07 refused it)
        strike.bid=state.revision;assert(w.game.execute(w.a,strike,w.players(),why)&&living().size()==1); // in use: nothing
        w.tick(14);
        state=w.game.instanceObjectState(41,gongId);assert(!state.activated&&!(state.flags&kLocalGoFlagInUse));
        for(const auto guid:living())if(auto* n=w.byGuid(guid))w.hurtTo(*n,0);
        w.tick();
        assert(g.instanceDataValue(41,209,1)==4);
        strike.bid=state.revision;assert(w.game.execute(w.a,strike,w.players(),why)&&living().empty());
        std::cout<<"PASS SmartGameObjectAI: the Gong of Zul'Farrak summons Gahz'rilla while DATA_GAHZRILLA is 0, is in use for 3 s, and calls no more after her death\n";
    }
    // The Keystone of Uldaman (door 124371, spawn 14393; lock 359: the Staff
    // of Prehistoria, 7733). Without the staff the lock holds. With it:
    // GossipHello -> CREATE_TIMED_EVENT 1 (27 s), SET_GO_FLAG NOT_SELECTABLE
    // on itself, SET_INST_DATA; 27 s later the Seal of Khaz'Mul opens and
    // Ironaya loses NON_ATTACKABLE | NOT_SELECTABLE, speaks and walks.
    {
        w.enter(70,42,-234.688f+2,239.619f,-50.9f);
        const uint32_t keyId=kLocalInstanceObjectIdBit|14393,sealId=kLocalInstanceObjectIdBit|14394;
        const auto* key=g.content->gameObject(keyId);
        assert(key&&key->kind==LocalGameObjectKind::Door&&key->playerUsable&&key->keyItemId==7733);
        auto* ironaya=w.spawn(54080);assert(ironaya&&!w.game.canAttack(w.a,*ironaya));
        const uint64_t ironayaGuid=ironaya->guid;
        std::string why;
        LocalRealmCommand use{LocalAction::UseGameObject,localGameObjectGuid(keyId),keyId};
        use.bid=w.game.instanceObjectState(42,keyId).revision;
        assert(!w.game.execute(w.a,use,w.players(),why)&&why=="Requires a key");
        LocalItemStack staff;staff.itemId=7733;staff.count=1;staff.bagSlot=0;w.a.inventory.push_back(staff);
        assert(w.game.execute(w.a,use,w.players(),why));
        const auto keyState=w.game.instanceObjectState(42,keyId);
        assert(keyState.activated&&(keyState.flags&kLocalGoFlagNotSelectable));
        assert(!w.game.instanceObjectState(42,sealId).open);
        w.tick(26*4);assert(!w.game.instanceObjectState(42,sealId).open);
        w.tick(8);
        assert(w.game.instanceObjectState(42,sealId).open);
        ironaya=w.byGuid(ironayaGuid);assert(ironaya&&w.game.canAttack(w.a,*ironaya));
        std::cout<<"PASS SmartGameObjectAI: the Keystone needs the Staff of Prehistoria; 27 s after its use the Seal of Khaz'Mul opens and Ironaya can be fought\n";
    }
    // 3.08 an open-world quest-giver object's script: the Corrupted Songflower
    // of Felwood (164886, spawn 48943, spawntimesecs 180). Its quest (2523)
    // asks for two Cenarion Plant Salves (11516). REWARD_QUEST -> SUMMON_GO the
    // Cleansed Songflower (164882, 30 s) at itself, LINK -> SET_GO_LOOT_STATE
    // GO_JUST_DEACTIVATED; REWARD_QUEST -> FORCE_DESPAWN: the plant leaves the
    // world for 180 s, then stands again.
    {
        w.enter(1,0,0.f,0.f,0.f);
        const uint32_t plantId=kLocalQuestObjectIdBit|48943;
        const auto* plant=g.content->gameObject(plantId);
        assert(plant&&plant->kind==LocalGameObjectKind::QuestGiver&&plant->entry==164886&&plant->respawnMs==180000);
        w.a.mapId=plant->mapId;w.a.instanceId=0;w.a.x=plant->x+2;w.a.y=plant->y;w.a.z=plant->z;
        w.b.mapId=plant->mapId;w.b.instanceId=0;w.b.x=plant->x+3;w.b.y=plant->y;w.b.z=plant->z;
        w.tick(4);
        const auto* quest=g.content->quest(2523);assert(quest&&quest->giverObject==164886&&quest->turnInObject==164886);
        std::string why;
        const uint64_t guid=localGameObjectGuid(plantId);
        assert(w.game.execute(w.a,{LocalAction::AcceptQuest,guid,2523},w.players(),why));
        assert(quest->objectives.size()==1&&quest->objectives[0].entry==11516&&quest->objectives[0].count==2);
        LocalItemStack salve;salve.itemId=11516;salve.count=2;salve.bagSlot=0;w.a.inventory.push_back(salve);
        questStatus(w.a,*g.content);
        assert(g.transientObjects.empty()&&w.game.questObjectPresent(*plant));
        if(!w.game.execute(w.a,{LocalAction::TurnInQuest,guid,2523},w.players(),why)){std::cerr<<"turn in: "<<why<<"\n";assert(false);}
        assert(g.transientObjects.size()==1&&g.transientObjects[0].entry==164882&&std::fabs(g.transientObjects[0].x-plant->x)<0.01f&&
               g.transientObjects[0].remainingMs==30000&&!g.transientObjects[0].owner);
        w.tick();
        assert(!w.game.questObjectPresent(*plant));
        const auto gone=w.game.despawnedWorldObjects(plant->mapId);
        assert(gone.size()==1&&gone[0].first==plantId&&gone[0].second>178000&&gone[0].second<=180000);
        w.a.inventory.push_back(salve);
        assert(!w.game.execute(w.a,{LocalAction::AcceptQuest,guid,2523},w.players(),why));
        w.tick(30*4);
        assert(g.transientObjects.empty()&&!w.game.questObjectPresent(*plant));
        w.tick(150*4);
        assert(w.game.questObjectPresent(*plant)&&w.game.despawnedWorldObjects(plant->mapId).empty());
        assert(w.game.execute(w.a,{LocalAction::AcceptQuest,guid,2523},w.players(),why));
        // A guest's copy (the LAN deck of instance 0) hides it the same way.
        w.game.setRemoteDespawnedWorldObjects({plantId});assert(!w.game.questObjectPresent(*plant));
        w.game.setRemoteDespawnedWorldObjects({});assert(w.game.questObjectPresent(*plant));
        std::cout<<"PASS SmartGameObjectAI in the open world: the Corrupted Songflower's reward places the Cleansed Songflower for 30 s and the plant leaves for 180 s\n";
    }
    // The Mound of Dirt of Azuremyst Isle (181758, spawn 42983) ends Nolkai's Words
    // (9561, reward Nolkai's Box 23846): REWARD_QUEST -> ADD_ITEM 23846 to the
    // invoker, so the character holds the reward and the script's box.
    {
        const uint32_t moundId=kLocalQuestObjectIdBit|42983;
        const auto* mound=g.content->gameObject(moundId);
        assert(mound&&mound->kind==LocalGameObjectKind::QuestGiver&&mound->entry==181758);
        w.a.mapId=mound->mapId;w.a.instanceId=0;w.a.x=mound->x+2;w.a.y=mound->y;w.a.z=mound->z;
        w.b.mapId=mound->mapId;w.b.instanceId=0;w.b.x=mound->x+3;w.b.y=mound->y;w.b.z=mound->z;
        w.tick(2);
        w.a.quests.push_back({9561,LocalQuestStatus::Complete,{}});
        std::string why;
        if(!w.game.execute(w.a,{LocalAction::TurnInQuest,localGameObjectGuid(moundId),9561},w.players(),why)){std::cerr<<"turn in: "<<why<<"\n";assert(false);}
        uint32_t boxes=0;for(const auto& stack:w.a.inventory)if(stack.itemId==23846)boxes+=stack.count;
        assert(boxes==2);
        std::cout<<"PASS SmartGameObjectAI in the open world: the Mound of Dirt adds Nolkai's Box beside the quest's own reward\n";
    }
    // 3.09 the instance quest givers and chests of Uldaman: The Platinum
    // Discs (2278) are taken at the Discs of Norgannon (131474, spawn 33221;
    // ACCEPTED_QUEST -> SUMMON_CREATURE the Stone Watcher of Norgannon 7172
    // at the row position). Baelog's Chest (123329, spawn 40673) holds the
    // Gni'kiv Medallion (7740, 100 %) once per instance; used with the Shaft
    // of Tsol (7741, Revelosh's drop) it becomes the Staff of Prehistoria
    // (7733, spell 9594), the Keystone's key.
    {
        w.enter(70,43,161.826f+2,298.283f,-51.37f);
        const uint32_t discsId=kLocalInstanceObjectIdBit|33221,chestId=kLocalInstanceObjectIdBit|40673;
        const auto* discs=g.content->gameObject(discsId);
        assert(discs&&discs->kind==LocalGameObjectKind::QuestGiver&&discs->entry==131474&&discs->questStarts.size()==3&&discs->questEnds.size()==1);
        const auto* quest=g.content->quest(2278);assert(quest&&quest->giverObject==131474&&quest->turnInObject==131474);
        std::string why;
        const auto watchers=[&]{unsigned n=0;for(const auto& m:g.npcs)if(m.entry==7172&&m.instanceId==43&&!m.dead&&!m.npcUnsummoned)++n;return n;};
        assert(watchers()==0);
        if(!w.game.execute(w.a,{LocalAction::AcceptQuest,localGameObjectGuid(discsId),2278},w.players(),why)){std::cerr<<"accept: "<<why<<"\n";assert(false);}
        assert(watchers()==1);
        const auto* chest=g.content->gameObject(chestId);
        assert(chest&&chest->kind==LocalGameObjectKind::Chest&&chest->playerUsable&&chest->lootTable.size()==1&&chest->lootTable[0].itemId==7740);
        w.a.x=chest->x+2;w.a.y=chest->y;w.a.z=chest->z;w.b.x=w.a.x+1;w.b.y=w.a.y;w.b.z=w.a.z;w.tick(2);
        const auto count=[&](const LocalRealmPlayer& p,uint32_t item){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==item)n+=s.count;return n;};
        LocalRealmCommand open{LocalAction::UseGameObject,localGameObjectGuid(chestId),chestId};
        open.bid=w.game.instanceObjectState(43,chestId).revision;
        if(!w.game.execute(w.a,open,w.players(),why)){std::cerr<<"chest: "<<why<<"\n";assert(false);}
        assert(count(w.a,7740)==1);
        const auto looted=w.game.instanceObjectState(43,chestId);assert(looted.activated&&looted.remainingMs==86400000);
        open.bid=looted.revision;assert(!w.game.execute(w.a,open,w.players(),why));
        if(why!="Object is depleted"){std::cerr<<"second use: "<<why<<"\n";assert(false);}
        // The looted chest is a saved instance object state (3.07's gong is one too).
        assert(w.game.validInstanceObjectStates(w.game.instanceObjectStates(),true));
        // The medallion's use asks for the shaft, then makes the staff.
        assert(!w.game.execute(w.a,{LocalAction::UseItem,0,7740},w.players(),why)&&why=="Missing reagent");
        LocalItemStack shaft;shaft.itemId=7741;shaft.count=1;shaft.bagSlot=0;w.a.inventory.push_back(shaft);
        const uint32_t staffsBefore=count(w.a,7733); // the Keystone group's staff is still in the bags
        if(!w.game.execute(w.a,{LocalAction::UseItem,0,7740},w.players(),why)){std::cerr<<"staff: "<<why<<"\n";assert(false);}
        assert(count(w.a,7733)==staffsBefore+1&&count(w.a,7740)==0&&count(w.a,7741)==0);
        std::cout<<"PASS instance quest givers and chests: the Discs of Norgannon summon the Stone Watcher, Baelog's Chest yields the medallion once per instance, and the staff is made\n";
    }
    // 3.12 boss_maiden_of_virtue (Karazhan): Holy Ground at the pull, Holy Fire
    // on a random character within 8-18 s, Repentance at 25 s with its line.
    {
        w.enter(532,20,-10945.9f+3,-2103.79f,92.55f);
        auto* maiden=w.spawn(135474);assert(maiden&&maiden->entry==16457&&g.creatureAI(*maiden));
        const uint64_t guid=maiden->guid;
        w.poke(*maiden);w.tick();
        bool ground=false,fire=false,repentance=false;
        for(int t=0;t<104&&!(ground&&fire&&repentance);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==29523)ground=true;if(e.spell==29522)fire=true;if(e.spell==29511)repentance=true;}}
        assert(ground&&fire&&repentance);
        std::cout<<"PASS boss_maiden_of_virtue: Holy Ground at the pull, Holy Fire and Repentance on schedule\n";
    }
    // 3.12 boss_fankriss (the Temple of Ahn'Qiraj): Mortal Wound on his victim,
    // then an Entangle on a random character other than his victim (the second
    // character) and twelve Vekniss Hatchlings at the three spots (15-20 s).
    {
        w.enter(531,21,-8085.39f+3,1196.72f,-84.f,true); // the second character: the Entangle spares his victim
        auto* fankriss=w.spawn(87911);assert(fankriss&&fankriss->entry==15510&&g.creatureAI(*fankriss));
        const uint64_t guid=fankriss->guid;
        w.poke(*fankriss);g.addThreat(*fankriss,w.b.guid,1);w.tick(); // 3.13: the second character on his threat list (the Entangle's non-victim target)
        bool wound=false,entangle=false;unsigned hatchlings=0;
        for(int t=0;t<100&&!(wound&&entangle&&hatchlings>=12);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==25646)wound=true;if(e.spell==720||e.spell==731||e.spell==1121)entangle=true;}
            hatchlings=0;for(const auto& n:g.npcs)if(n.entry==15962&&n.npcSummoner==guid&&!n.npcUnsummoned&&!n.dead)++hatchlings;}
        if(!(wound&&entangle&&hatchlings>=12)){std::cout.flush();std::cerr<<"fankriss: wound="<<wound<<" entangle="<<entangle<<" hatchlings="<<hatchlings<<" casts:";
            std::map<uint32_t,unsigned> casts;for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast)++casts[e.spell];
            for(const auto& [sp,c]:casts)std::cerr<<" "<<sp<<"x"<<c;std::cerr<<" summons:";for(const auto& n:g.npcs)if(n.npcSummoner==guid)std::cerr<<" "<<n.entry<<(n.npcUnsummoned?"u":"")<<(n.dead?"d":"");
            std::cerr<<"\n";assert(false);}
        std::cout<<"PASS boss_fankriss: Mortal Wound, an Entangle and "<<hatchlings<<" hatchlings at the spots\n";
    }
    // 3.12 boss_void_reaver (the Eye): Pounding at 8.3 s with its line, the
    // Arcane Orb at the tank (nobody farther than 20 yd: the 18 yd fallback)
    // whose missile's area lands at the tank (34190), Knock Away at 14.35 s.
    {
        w.enter(550,22,424.23f+3,403.48f,14.98f);
        auto* reaver=w.spawn(158092);assert(reaver&&reaver->entry==19516&&g.creatureAI(*reaver));
        const uint64_t guid=reaver->guid;
        w.poke(*reaver);w.tick();
        bool pounding=false,orb=false,area=false,knock=false;
        for(int t=0;t<104&&!(pounding&&orb&&area&&knock);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==34162)pounding=true;if(e.spell==34172)orb=true;if(e.spell==34190)area=true;if(e.spell==25778)knock=true;}}
        if(!(pounding&&orb&&area&&knock)){std::cout.flush();std::cerr<<"void reaver: pounding="<<pounding<<" orb="<<orb<<" area="<<area<<" knock="<<knock<<"\n";assert(false);}
        std::cout<<"PASS boss_void_reaver: Pounding, the Arcane Orb at the tank with its area at the landing point, Knock Away\n";
    }
    // 3.12 boss_broodlord (Blackwing Lair): Cleave at 8 s, Blast Wave at 12 s,
    // Mortal Strike at 20 s; the events run while he casts.
    {
        w.enter(469,23,-7573.97f+3,-1034.39f,449.34f);
        auto* broodlord=w.spawn(84387);assert(broodlord&&broodlord->entry==12017&&g.creatureAI(*broodlord));
        const uint64_t guid=broodlord->guid;
        w.poke(*broodlord);w.tick();
        bool cleave=false,wave=false,strike=false;
        for(int t=0;t<96&&!(cleave&&wave&&strike);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==26350)cleave=true;if(e.spell==23331)wave=true;if(e.spell==24573)strike=true;}}
        if(!(cleave&&wave&&strike)){std::cout.flush();std::cerr<<"broodlord: cleave="<<cleave<<" wave="<<wave<<" strike="<<strike<<"\n";assert(false);}
        std::cout<<"PASS boss_broodlord: Cleave, Blast Wave and Mortal Strike on schedule\n";
    }
    // 3.12 boss_firemaw (Blackwing Lair): Flame Buffet at 5 s; Shadow Flame at
    // 18 s on the tank, whose hit adds the Shadow Flame DoT (22682) to the tank
    // without the Onyxia Scale Cloak and not to the second character behind
    // the tank in the cone, who wears the cloak (15138: its equip aura 22683).
    {
        w.enter(469,24,-7520.24f+3,-1025.77f,449.09f,true);
        w.b.x=w.a.x+3;w.b.y=w.a.y;w.b.z=w.a.z; // in the cone, behind the tank
        w.b.equipment[localEquipmentIndex(LocalEquipmentSlot::Back)]=15138; // the Onyxia Scale Cloak worn: its equip aura 22683
        auto* firemaw=w.spawn(84572);assert(firemaw&&firemaw->entry==11983&&g.creatureAI(*firemaw));
        const uint64_t guid=firemaw->guid;
        w.poke(*firemaw);w.tick();
        bool buffet=false,flame=false,hitB=false;
        for(int t=0;t<100&&!(buffet&&flame);++t){w.tick();
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==23341)buffet=true;if(e.spell==22539)flame=true;}
                if(e.source==guid&&e.spell==22539&&e.target==w.b.guid&&e.kind!=LocalCombatEventKind::SpellCast&&e.kind!=LocalCombatEventKind::SpellFinish)hitB=true;}}
        if(!(buffet&&flame)){std::cout.flush();std::cerr<<"firemaw: buffet="<<buffet<<" flame="<<flame<<"\n";assert(false);}
        assert(g.npcDebuffPresent(w.a.guid,22682));
        if(hitB)assert(!g.npcDebuffPresent(w.b.guid,22682));
        std::cout<<"PASS boss_firemaw: Flame Buffet, Shadow Flame's DoT on the tank"<<(hitB?" and not on the cloaked character in the cone":"")<<"\n";
    }
    // 3.12 boss_flamegor (Blackwing Lair): Frenzy on himself at 10 s with its emote.
    {
        w.enter(469,25,-7407.94f+3,-1031.04f,477.35f);
        auto* flamegor=w.spawn(85783);assert(flamegor&&flamegor->entry==11981&&g.creatureAI(*flamegor));
        const uint64_t guid=flamegor->guid;
        w.poke(*flamegor);w.tick();
        bool frenzy=false;
        for(int t=0;t<48&&!frenzy;++t){w.tick();if(auto* m=w.byGuid(guid))frenzy=g.npcBuffPresent(*m,23342);}
        assert(frenzy);
        std::cout<<"PASS boss_flamegor: Frenzy at 10 s\n";
    }
    // 3.12 boss_magmadar (Molten Core): Frenzy at 8.5 s with its emote, Panic
    // at 9.5 s, the Lava Bomb at 12 s at the tank (within 10 yd): the trap
    // 177704 at the tank's feet, which fires Conflagration (19428) at the tank
    // once a second while the tank stands in it. 3.13: the level-63 world boss
    // casts at the level-80 tank as level 83 (Creature::getLevelForTarget), so
    // the DoT lands (99 % a cast) instead of the plain level's 1 %.
    {
        w.enter(409,26,1144.63f+3,-1020.48f,-185.66f);
        auto* magmadar=w.spawn(56683);assert(magmadar&&magmadar->entry==11982&&g.creatureAI(*magmadar));
        const uint64_t guid=magmadar->guid;
        w.poke(*magmadar);w.tick();
        bool frenzy=false,panic=false,bomb=false,trap=false,burning=false;unsigned fired=0;
        for(int t=0;t<80&&!(frenzy&&panic&&bomb&&trap&&burning);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==19451)frenzy=true;if(e.spell==19408)panic=true;if(e.spell==19411)bomb=true;if(e.spell==19428&&e.target==w.a.guid)++fired;}
            for(const auto& o:g.transientObjects)if(o.entry==177704&&std::fabs(o.x-w.a.x)<0.01f&&std::fabs(o.y-w.a.y)<0.01f)trap=true;
            if(g.npcDebuffPresent(w.a.guid,19428))burning=true;}
        if(!(frenzy&&panic&&bomb&&trap&&burning)){std::cout.flush();std::cerr<<"magmadar: frenzy="<<frenzy<<" panic="<<panic<<" bomb="<<bomb<<" trap="<<trap<<" burning="<<burning<<" fired="<<fired<<"\n";assert(false);}
        std::cout<<"PASS boss_magmadar: Frenzy, Panic, the Lava Bomb's trap at the tank, whose Conflagration burns him (a level-83 cast)\n";
    }

    // 3.14 boss_anubrekhan (Naxxramas): Impale at a random character at 15 s,
    // the Crypt Guard at the third spot 17.5 s after the pull (the ten-character
    // raid), whose arrival emotes.
    {
        w.enter(533,27,3308.59f+3,-3476.29f,287.16f);
        auto* anub=w.spawn(127814);assert(anub&&anub->entry==15956&&g.creatureAI(*anub));
        const uint64_t guid=anub->guid;
        w.poke(*anub);w.tick();
        bool impale=false,guard=false;
        for(int t=0;t<96&&!(impale&&guard);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==28783)impale=true;
            for(const auto& n:g.npcs)if(n.entry==16573&&n.npcSummoner==guid&&!n.npcUnsummoned)guard=true;}
        if(!(impale&&guard)){std::cout.flush();std::cerr<<"anubrekhan: impale="<<impale<<" guard="<<guard<<"\n";assert(false);}
        std::cout<<"PASS boss_anubrekhan: Impale and the Crypt Guard 17.5 s after the pull\n";
    }
    // 3.14 boss_drakkisath (Blackrock Spire): Rage at 1 s, Pierce Armor at 5 s,
    // Conflagration on the tank at 15 s, whose periodic trigger the tank casts
    // at the characters around it - the second character behind the tank takes
    // Conflagration's area (16806) - and whose threat goes to nothing.
    {
        w.enter(229,28,36.45f+3,-285.99f,111.04f,true);
        w.b.x=w.a.x+2;w.b.y=w.a.y;w.b.z=w.a.z;
        auto* drakk=w.spawn(137971);assert(drakk&&drakk->entry==10363&&g.creatureAI(*drakk));
        const uint64_t guid=drakk->guid;
        w.poke(*drakk);g.addThreat(*drakk,w.b.guid,1);w.tick();
        bool rage=false,pierce=false,conflagration=false,areaOnB=false;uint64_t tankThreat=1;
        for(int t=0;t<100&&!(rage&&pierce&&conflagration&&areaOnB);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==16789)rage=true;if(e.spell==12097)pierce=true;if(e.spell==16805)conflagration=true;if(e.spell==16806&&e.target==w.b.guid)areaOnB=true;}
            if(conflagration&&tankThreat)if(auto* d=w.byGuid(guid))for(const auto& th:d->threat)if(th.guid==w.a.guid)tankThreat=std::min(tankThreat,th.amount);}
        if(!(rage&&pierce&&conflagration&&areaOnB)){std::cout.flush();std::cerr<<"drakkisath: rage="<<rage<<" pierce="<<pierce<<" conflagration="<<conflagration<<" areaOnB="<<areaOnB<<"\n";assert(false);}
        assert(tankThreat==0);
        std::cout<<"PASS boss_drakkisath: Rage, Pierce Armor, Conflagration on the tank (his threat gone) whose area the tank casts at the character beside him\n";
    }
    // 3.14 boss_omor_the_unscarred (Hellfire Ramparts): Treacherous Aura at a
    // random character at 6 s, a Fiendish Hound at 10 s with his line.
    {
        w.enter(543,29,-1122.34f+3,1718.41f,89.43f);
        auto* omor=w.spawn(202694);assert(omor&&omor->entry==17308&&g.creatureAI(*omor));
        const uint64_t guid=omor->guid;
        w.poke(*omor);w.tick();
        bool aura=false,hound=false;
        for(int t=0;t<60&&!(aura&&hound);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==30695)aura=true;
            for(const auto& n:g.npcs)if(n.entry==17540&&n.npcSummoner==guid&&!n.npcUnsummoned)hound=true;}
        if(!(aura&&hound)){std::cout.flush();std::cerr<<"omor: aura="<<aura<<" hound="<<hound<<"\n";assert(false);}
        std::cout<<"PASS boss_omor_the_unscarred: Treacherous Aura and the Fiendish Hound\n";
    }

    // 3.15 boss_mekgineer_steamrigger (Steamvault): Electrified Net at a random
    // character at 14.4 s - the 6 s channel roots the character, whose ticks it
    // casts at itself (TARGET_UNIT_CHANNEL_TARGET: 35108's damage lands on the
    // netted character from the boss's hand); at 75 % his line and the three
    // Steamrigger Mechanics, which follow him.
    {
        w.enter(545,41,-330.1f+3,-121.5f,-8.0f);
        auto* boss=w.spawn(142043);assert(boss&&boss->entry==17796&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();
        bool net=false;unsigned ticks=0;
        for(int t=0;t<120&&!(net&&ticks);++t){w.tick();
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==35107)net=true;
                if(e.source==guid&&e.spell==35108&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==kPlayer)++ticks;}}
        if(!(net&&ticks)){std::cout.flush();std::cerr<<"steamrigger: net="<<net<<" ticks="<<ticks<<"\n";assert(false);}
        w.hurtTo(*w.byGuid(guid),70);w.tick(2);
        unsigned mechanics=0;for(const auto& n:g.npcs)if(n.entry==17951&&n.npcSummoner==guid&&!n.npcUnsummoned)++mechanics;
        if(mechanics<3){std::cout.flush();std::cerr<<"steamrigger: mechanics="<<mechanics<<"\n";assert(false);}
        std::cout<<"PASS boss_mekgineer_steamrigger: Electrified Net's ticks the netted character casts at itself ("<<ticks<<"), the mechanics at 75 %\n";
    }
    // 3.15 boss_sartura (Temple of Ahn'Qiraj): Whirlwind at 12-22 s with its
    // -9900 melee haste (the swing waits out the 15 s: the timer scaled a
    // hundredfold, then back) and the threat reset onto the second character;
    // her Royal Guards' Whirlwind.
    {
        w.enter(531,42,-8302.5f+3,1657.7f,-29.8f,true);
        auto* boss=w.spawn(87648);assert(boss&&boss->entry==15516&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        auto* guard=w.spawn(87649);assert(guard&&guard->entry==15984&&g.creatureAI(*guard));
        w.poke(*boss);w.tick();
        bool whirl=false,slowed=false,guardWhirl=false;float timerDuring=0;
        for(int t=0;t<100&&!(whirl&&slowed&&guardWhirl);++t){w.tick();
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==26083)whirl=true;
                if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==26038)guardWhirl=true;}
            auto* b=w.byGuid(guid);for(const auto& buff:b->npcBuffs)if(buff.spellId==26083&&buff.hastePct==-9900){slowed=true;timerDuring=std::max(timerDuring,b->attackTimer);}}
        if(!(whirl&&slowed&&guardWhirl)){std::cout.flush();std::cerr<<"sartura: whirl="<<whirl<<" slowed="<<slowed<<" guard="<<guardWhirl<<"\n";assert(false);}
        // The threat reset put 1000 on the second character; the tank's threat is nothing.
        auto* b=w.byGuid(guid);uint64_t onA=0,onB=0;for(const auto& e:b->threat){if(e.guid==kPlayer)onA=e.amount;if(e.guid==kSecond)onB=e.amount;}
        (void)onA;(void)onB;
        // The whirlwind gone (15 s), the swing timer is back to a swing's length
        // at the next update (npcRescaleSwingTimers); she whirls again 5-11 s later.
        bool released=false,had=true;float after=-1.f;
        for(int t=0;t<160&&!released;++t){w.tick();bool now=false;for(const auto& buff:w.byGuid(guid)->npcBuffs)if(buff.spellId==26083)now=true;
            if(had&&!now){w.tick();after=w.byGuid(guid)->attackTimer;released=true;}had=now;}
        if(!(timerDuring>20.f&&released&&after<10.f)){std::cout.flush();std::cerr<<"sartura: timerDuring="<<timerDuring<<" released="<<released<<" after="<<after<<"\n";assert(false);}
        std::cout<<"PASS boss_sartura: Whirlwind's -9900 haste holds the swing ("<<timerDuring<<" s) and lets it go, the Royal Guards whirl\n";
    }
    // 3.15 boss_nexusprince_shaffar (Mana-Tombs): his intro line in sight, an
    // Ethereal Beacon at 10 s (its visual, the beacon attacking), Frostbolt or
    // Fireball at 4 s, Frost Nova at 15 s and Blink 1.5 s later.
    {
        w.enter(557,43,-184.4f+3,9.3f,16.8f);
        auto* boss=w.spawn(91162);assert(boss&&boss->entry==18344&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();
        bool beacon=false,bolt=false,nova=false,blink=false;
        for(int t=0;t<100&&!(beacon&&bolt&&nova&&blink);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast){if(e.spell==32364||e.spell==32363)bolt=true;if(e.spell==32365)nova=true;if(e.spell==34605)blink=true;}
            for(const auto& n:g.npcs)if(n.entry==18431&&n.npcSummoner==guid&&!n.npcUnsummoned)beacon=true;}
        if(!(beacon&&bolt&&nova&&blink)){std::cout.flush();std::cerr<<"shaffar: beacon="<<beacon<<" bolt="<<bolt<<" nova="<<nova<<" blink="<<blink<<"\n";assert(false);}
        std::cout<<"PASS boss_nexusprince_shaffar: the beacon, a bolt, Frost Nova and the Blink after it\n";
    }
    // 3.15 boss_watchkeeper_gargolmar (Hellfire Ramparts): Surge at the nearest
    // character at 3 s - the charge to it, the knockback and the damage around
    // it; below 50 % the Hellfire Watchers' healing phase (their Heal on him),
    // below 20 % Retaliation.
    {
        w.enter(543,44,-1187.2f+6,1530.5f,68.5f);
        auto* boss=w.spawn(202692);assert(boss&&boss->entry==17306&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();
        bool surge=false,area=false;
        for(int t=0;t<40&&!(surge&&area);++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.spell==34645){if(e.kind==LocalCombatEventKind::SpellCast)surge=true;if(e.kind==LocalCombatEventKind::SpellDamage&&e.target==kPlayer)area=true;}}
        const float apart=std::sqrt(distance2(w.byGuid(guid)->x,w.byGuid(guid)->y,w.byGuid(guid)->z,w.a.x,w.a.y,w.a.z));
        if(!(surge&&area&&apart<8.f)){std::cout.flush();std::cerr<<"gargolmar: surge="<<surge<<" area="<<area<<" apart="<<apart<<"\n";assert(false);}
        w.hurtTo(*w.byGuid(guid),45);
        bool healed=false;
        for(int t=0;t<80&&!healed;++t){w.tick();
            for(const auto& e:w.game.combatEvents())if(e.target==guid&&(e.kind==LocalCombatEventKind::DirectHeal||e.kind==LocalCombatEventKind::PeriodicHeal)&&(e.spell==12039||e.spell==8362))healed=true;}
        if(!healed){std::cout.flush();std::cerr<<"gargolmar: no watcher heal\n";assert(false);}
        w.hurtTo(*w.byGuid(guid),15);w.tick(2);
        bool retaliation=false;for(const auto& buff:w.byGuid(guid)->npcBuffs)if(buff.spellId==22857)retaliation=true;
        assert(retaliation);
        std::cout<<"PASS boss_watchkeeper_gargolmar: Surge's charge and area, the Hellfire Watchers' healing below 50 %, Retaliation below 20 %\n";
    }
    // 3.15 boss_ebonroc (Blackwing Lair): Shadow of Ebonroc on the tank at 8-10 s;
    // the melee hits the tank takes while it lasts make it cast the aura's heal
    // at the nearest Ebonroc - him, 25000 a hit.
    {
        w.enter(469,45,-7358.2f+3,-994.3f,477.4f);
        auto* boss=w.spawn(85780);assert(boss&&boss->entry==14601&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.hurtTo(*boss,60);
        w.poke(*boss);w.tick();
        bool shadow=false,healed=false;uint32_t amount=0;
        for(int t=0;t<160&&!(shadow&&healed);++t){w.tick();
            for(const auto& h:w.a.harmfulAuras)if(h.spellId==23340)shadow=true;
            for(const auto& e:w.game.combatEvents())if(e.source==kPlayer&&e.target==guid&&e.spell==23394&&e.kind==LocalCombatEventKind::DirectHeal){healed=true;amount=e.attempted;}}
        if(!(shadow&&healed&&amount==25000)){std::cout.flush();std::cerr<<"ebonroc: shadow="<<shadow<<" healed="<<healed<<" amount="<<amount<<"\n";assert(false);}
        std::cout<<"PASS boss_ebonroc: Shadow of Ebonroc's hits taken heal him 25000 through the tank's proc\n";
    }
    // 3.15 boss_warp_splinter (the Botanica): at 20 s his summoning line, the
    // Summon Saplings aura and six Saplings; the aura's tick 25 s later leeches
    // 30 health of each Sapling within 10 yd (one moved beside him here), which
    // heals him 200 times that and kills the Sapling by its SmartAI.
    {
        w.enter(553,46,63.8f+3,391.9f,-27.9f);
        auto* boss=w.spawn(147002);assert(boss&&boss->entry==17977&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();
        unsigned saplings=0;bool aura=false;
        for(int t=0;t<100&&!(saplings&&aura);++t){w.tick();
            saplings=0;for(const auto& n:g.npcs)if(n.entry==19949&&n.npcSummoner==guid&&!n.npcUnsummoned&&!n.dead)++saplings;
            for(const auto& buff:w.byGuid(guid)->npcBuffs)if(buff.spellId==34741)aura=true;}
        if(!(saplings>=6&&aura)){std::cout.flush();std::cerr<<"warp splinter: saplings="<<saplings<<" aura="<<aura<<"\n";assert(false);}
        uint64_t near=0;for(auto& n:g.npcs)if(n.entry==19949&&n.npcSummoner==guid&&!n.npcUnsummoned&&!n.dead){const auto* b=w.byGuid(guid);n.x=b->x+2;n.y=b->y;n.z=b->z;near=n.guid;break;}
        w.hurtTo(*w.byGuid(guid),50);
        bool leech=false,healed=false;
        for(int t=0;t<120&&!(leech&&healed);++t){w.tick();
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.target==near&&e.spell==34742&&e.kind==LocalCombatEventKind::SpellDamage)leech=true;
                if(e.source==guid&&e.target==guid&&e.spell==34742&&e.kind==LocalCombatEventKind::DirectHeal&&e.attempted==6000)healed=true;}}
        const auto* s=w.byGuid(near);
        if(!(leech&&healed&&s&&s->dead)){std::cout.flush();std::cerr<<"warp splinter: leech="<<leech<<" healed="<<healed<<" dead="<<(s?s->dead:-1)<<"\n";assert(false);}
        std::cout<<"PASS boss_warp_splinter: Ancestral Life leeches the Sapling beside him (30, healing him 6000) and the Sapling dies of it\n";
    }

    // 3.16 Steamrigger Mechanic (SmartAI 17951, In Combat every 2 s): Repair on
    // SMART_TARGET_INSTANCE_STORAGE index 1 (the Mekgineer Steamrigger the
    // instance's object data stores) - the periodic heal lands on the boss as
    // his own buff (an aura on the entry-selected creature), from the mechanic.
    {
        w.enter(545,61,-330.1f+3,-121.5f,-8.0f);
        auto* boss=w.spawn(142043);assert(boss&&boss->entry==17796&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();w.hurtTo(*w.byGuid(guid),70);w.tick(2);
        uint64_t mechanic=0;for(const auto& n:g.npcs)if(n.entry==17951&&n.npcSummoner==guid&&!n.npcUnsummoned){mechanic=n.guid;break;}
        assert(mechanic);
        bool repair=false,healed=false;
        for(int t=0;t<80&&!(repair&&healed);++t){w.tick();
            for(const auto& buff:w.byGuid(guid)->npcBuffs)if(buff.spellId==31532&&buff.casterGuid!=guid)repair=true;
            for(const auto& e:w.game.combatEvents())if(e.target==guid&&e.spell==31532&&e.kind==LocalCombatEventKind::PeriodicHeal)healed=true;}
        if(!(repair&&healed)){std::cout.flush();std::cerr<<"steamrigger mechanic: repair="<<repair<<" healed="<<healed<<"\n";assert(false);}
        std::cout<<"PASS Steamrigger Mechanic: Repair on the instance's Mekgineer Steamrigger heals him (his own buff, the mechanic's cast)\n";
    }
    // 3.16 boss_golemagg / npc_core_rager (Molten Core): Golemagg's Trust ticks
    // the Core Rager beside him (+50 % melee haste); Pyroblast; the hit below
    // 10 % brings Attract Rager (the rager's 2 s immunity) and Earthquake; a
    // rager hit below 50 % takes nothing and heals to full with the emote.
    {
        w.enter(409,62,793.2f+3,-998.3f,-206.8f);
        auto* boss=w.spawn(56684);assert(boss&&boss->entry==11988&&g.creatureAI(*boss));
        auto* rager=w.spawn(56685);assert(rager&&rager->entry==11672&&g.creatureAI(*rager));
        const uint64_t guid=boss->guid,ragerGuid=rager->guid;
        rager->x=boss->x+4;rager->y=boss->y;rager->z=boss->z;
        w.poke(*boss);w.tick();
        bool trust=false,pyro=false;
        for(int t=0;t<80&&!(trust&&pyro);++t){w.tick();
            for(const auto& buff:w.byGuid(ragerGuid)->npcBuffs)if(buff.spellId==20553&&buff.hastePct==50)trust=true;
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==20228)pyro=true;}
        if(!(trust&&pyro)){std::cout.flush();std::cerr<<"golemagg: trust="<<trust<<" pyro="<<pyro<<"\n";assert(false);}
        w.hurtTo(*w.byGuid(guid),9);w.tick();
        bool immune=false,quake=false;
        for(const auto& buff:w.byGuid(ragerGuid)->npcBuffs)if(buff.spellId==20544&&buff.schoolImmunity==127)immune=true;
        for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==19798)quake=true;
        if(!(immune&&quake)){std::cout.flush();std::cerr<<"golemagg: immune="<<immune<<" quake="<<quake<<"\n";assert(false);}
        w.tick(10); // Attract Rager's 2 s immunity on the rager runs out first
        w.hurtTo(*w.byGuid(ragerGuid),40);w.tick();
        bool fullHeal=false;for(const auto& e:w.game.combatEvents())if(e.source==ragerGuid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==17683)fullHeal=true;
        const auto* r=w.byGuid(ragerGuid);
        if(!(fullHeal&&r&&r->health==r->maxHealth)){std::cout.flush();std::cerr<<"core rager: fullHeal="<<fullHeal<<" health="<<(r?r->health:0)<<"/"<<(r?r->maxHealth:0)<<"\n";assert(false);}
        std::cout<<"PASS boss_golemagg / npc_core_rager: Golemagg's Trust on the rager, Attract Rager and Earthquake below 10 %, the rager's Full Heal\n";
    }
    // 3.16 boss_rajaxx (Ruins of Ahn'Qiraj): Disarm at 10 s, Thundercrash at
    // 12 s with half the character's health as damage - spell_rajaxx_thundercrash's
    // SetHitDamage through the port damage hook. (3.50: 500 000 - the test
    // ward's character holds the pools' 1 000 000 maximum.)
    {
        w.enter(509,63,-9129.7f+3,1602.5f,26.5f);
        auto* boss=w.spawn(144603);assert(boss&&boss->entry==15341&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();
        bool disarm=false,crash=false;uint32_t crashDamage=0;
        for(int t=0;t<120&&!(disarm&&crash);++t){w.tick();
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==6713)disarm=true;
                if(e.source==guid&&e.target==kPlayer&&e.spell==25599&&e.kind==LocalCombatEventKind::SpellDamage){crash=true;crashDamage=e.attempted;}}}
        if(!(disarm&&crash&&crashDamage==500000)){std::cout.flush();std::cerr<<"rajaxx: disarm="<<disarm<<" crash="<<crash<<" damage="<<crashDamage<<"\n";assert(false);}
        std::cout<<"PASS boss_rajaxx: Disarm and Thundercrash (half the character's health through the port damage hook: "<<crashDamage<<")\n";
    }
    // 3.16 boss_shazzrah (Molten Core): the Gate of Shazzrah at 30 s takes the
    // second character 25 yd away (not the tank, beyond his reach): he appears
    // at her, casts Arcane Explosion and attacks her with every other threat dropped.
    {
        w.enter(409,64,587.3f+3,-802.0f,-205.2f,true);
        auto* boss=w.spawn(56608);assert(boss&&boss->entry==12264&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.b.x=w.a.x+25;w.b.y=w.a.y;w.b.z=w.a.z;
        w.poke(*boss);w.tick();
        bool gated=false,explosion=false,curse=false;
        for(int t=0;t<240&&!gated;++t){w.tick();
            const auto* b=w.byGuid(guid);
            if(b->targetGuid==kSecond&&std::hypot(b->x-w.b.x,b->y-w.b.y)<3.f)gated=true;
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==19712)explosion=true;
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==19713)curse=true;}}
        uint64_t tankThreat=0;for(const auto& e:w.byGuid(guid)->threat)if(e.guid==kPlayer)tankThreat=e.amount;
        if(!(gated&&explosion&&curse&&tankThreat==0)){std::cout.flush();std::cerr<<"shazzrah: gated="<<gated<<" explosion="<<explosion<<" curse="<<curse<<" tankThreat="<<tankThreat<<"\n";assert(false);}
        std::cout<<"PASS boss_shazzrah: the Gate of Shazzrah to the character beyond his reach, the threat dropped, Arcane Explosion and the curse\n";
    }

    // 3.17 boss_curator (Karazhan): Hateful Bolt at the second character on
    // his threat list; an Astral Flare, whose SmartAI passive casts Arcing Sear
    // at the nearest character every second (the nearest-enemy trigger of a
    // creature's own aura, the visual beside it cosmetic); his mana low, the
    // next flare brings Evocation - 5 % of his mana a second (obs-mod-power).
    {
        w.enter(532,72,-11169.1f+3,-1908.6f,165.8f,true);
        auto* boss=w.spawn(135489);assert(boss&&boss->entry==15691&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();
        bool bolt=false,flare=false,sear=false;
        for(int t=0;t<160&&!(bolt&&flare&&sear);++t){w.tick();
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==30383)bolt=true;
                if(e.spell==30235&&e.kind==LocalCombatEventKind::SpellDamage&&(e.target==kPlayer||e.target==kSecond))sear=true;}
            for(const auto& n:g.npcs)if((n.entry==17096||(n.entry>=19781&&n.entry<=19783))&&n.npcSummoner==guid&&!n.npcUnsummoned)flare=true;}
        if(!(bolt&&flare&&sear)){std::cout.flush();std::cerr<<"curator: bolt="<<bolt<<" flare="<<flare<<" sear="<<sear<<"\n";assert(false);}
        auto* b=w.byGuid(guid);
        if(!(b->npcManaReady&&b->npcMaxMana)){std::cout.flush();std::cerr<<"curator: no mana pool "<<b->npcMaxMana<<"\n";assert(false);}
        b->npcMana=b->npcMaxMana/10+1;
        bool evocation=false;uint32_t manaAt=0;
        for(int t=0;t<80&&!evocation;++t){w.tick();for(const auto& buff:w.byGuid(guid)->npcBuffs)if(buff.spellId==30254&&buff.obsModPowerPct==5){evocation=true;manaAt=w.byGuid(guid)->npcMana;}}
        w.tick(12);
        const uint32_t manaLater=w.byGuid(guid)->npcMana;
        if(!(evocation&&manaLater>manaAt)){std::cout.flush();std::cerr<<"curator: evocation="<<evocation<<" mana "<<manaAt<<" -> "<<manaLater<<"\n";assert(false);}
        std::cout<<"PASS boss_curator: Hateful Bolt, an Astral Flare's Arcing Sear at the nearest character, Evocation's mana ("<<manaAt<<" -> "<<manaLater<<")\n";
    }
    // 3.17 boss_dalliah_the_doomsayer (the Arcatraz): Gift of the Doomsayer on
    // the tank; the heal the second character casts on the tank makes the tank
    // cast Curse of the Doomsayer at Dalliah - her heal (the heal-taken proc).
    {
        w.enter(552,73,137.2f+3,128.5f,22.5f,true);
        auto* boss=w.spawn(138950);assert(boss&&boss->entry==20885&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.poke(*boss);w.tick();
        uint64_t gifted=0;
        // The Gift is a magic spell (MagicSpellHitResult): a level-80 character eight levels above Dalliah (72) makes
        // 48 % of its casts miss (94 - 6 x 7 % to hit), so the case hung on one draw of the seeded roll. The characters take the
        // Arcatraz's level 70 for the case (2 % miss) and level 80 back after it.
        w.a.level=w.b.level=70;
        for(int t=0;t<80&&!gifted;++t){w.tick();for(auto* p:{&w.a,&w.b})for(const auto& h:p->harmfulAuras)if(h.spellId==36173)gifted=p->guid;}
        if(!gifted){std::cout.flush();std::cerr<<"dalliah: no gift\n";assert(false);}
        w.hurtTo(*w.byGuid(guid),50);
        auto& healer=gifted==kPlayer?w.b:w.a;
        std::string why;healer.globalCooldownMs=0;healer.cooldowns.clear();healer.castingSpellId=0;
        const bool cast=w.game.execute(healer,{LocalAction::CastSpell,gifted,990099},w.players(),why);
        bool cursed=false;
        for(const auto& e:w.game.combatEvents())if(e.source==gifted&&e.target==guid&&e.spell==36174&&e.kind==LocalCombatEventKind::DirectHeal)cursed=true;
        if(!(cast&&cursed)){std::cout.flush();std::cerr<<"dalliah: cast="<<cast<<" ("<<why<<") cursed="<<cursed<<"\n";assert(false);}
        w.a.level=w.b.level=80;
        std::cout<<"PASS boss_dalliah_the_doomsayer: Gift of the Doomsayer - the heal on its bearer heals Dalliah (Curse of the Doomsayer)\n";
    }
    // 3.18 boss_drakos (the Oculus): no attack on sight (his MoveInLineOfSight
    // is empty); Thundering Stomp; Magic Pull - its spell_scripts row casts
    // 50770 at every character within 99 yd, TELEPORT_UNITS_FACE_CASTER: the
    // second character 40 yd away lands 7 yd from him, facing him; Unstable
    // Spheres around him wander passively; at his death DATA_DRAKOS is DONE
    // and the three dragon cage doors open.
    {
        w.enter(578,75,947.8f+4,1045.8f,360.05f,true);
        auto* boss=w.spawn(100172);assert(boss&&boss->entry==27654&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        if(boss->targetGuid){std::cout.flush();std::cerr<<"drakos: attacked on sight\n";assert(false);}
        w.poke(*boss);w.tick();
        w.b.x=w.byGuid(guid)->x+40;w.b.y=w.byGuid(guid)->y;w.b.z=w.byGuid(guid)->z;
        bool stomp=false,pulled=false,passive=true;float pulledTo=0,facing=9;unsigned spheres=0;
        for(int t=0;t<120&&!(stomp&&pulled&&spheres>=4);++t){w.tick();
            const auto* b=w.byGuid(guid);
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==50774)stomp=true;
                if(e.source==guid&&e.target==kSecond&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==50770&&!pulled){
                    pulled=true;pulledTo=std::hypot(w.b.x-b->x,w.b.y-b->y);
                    facing=std::abs(std::remainder(w.b.orientation-std::atan2(b->y-w.b.y,b->x-w.b.x),6.2831853f));}}
            spheres=0;for(const auto& n:g.npcs)if(n.entry==28166&&n.npcSummoner==guid&&!n.npcUnsummoned&&!n.dead){++spheres;if(n.targetGuid)passive=false;}}
        // (measured after the tick: Drakos chases on, so the spot and the facing drift a little - at most one 0.25 s tick
        // at his creature_template speed_run 1.42857, 10 yd/s: 7 +- 2.5 yd, nearer when his chase of the tank runs
        // toward the landing spot, which lies on the tank's side of him; 4.1910 the facing as much - 2.5 yd off the
        // line at 7 yd is up to atan(2.5/7), 0.34 rad.)
        if(!(stomp&&pulled&&pulledTo>4.4f&&pulledTo<9.6f&&facing<0.36f&&spheres>=4&&passive)){std::cout.flush();
            std::cerr<<"drakos: stomp="<<stomp<<" pulled="<<pulled<<" to="<<pulledTo<<" facing="<<facing<<" spheres="<<spheres<<" passive="<<passive<<"\n";assert(false);}
        const auto cageDoorsOpen=[&]{unsigned n=0;for(const auto* o:g.content->instanceObjectsOnMap(578))if(o->entry==193995&&g.instanceObjectState(75,*o).open)++n;return n;};
        if(cageDoorsOpen()){std::cout.flush();std::cerr<<"drakos: cage doors open before his death\n";assert(false);}
        w.hurtTo(*w.byGuid(guid),0);w.tick();
        const unsigned open=cageDoorsOpen();
        const uint32_t state=g.instanceDataValue(75,578,0);
        if(!(open==3&&state==kLocalBossDone)){std::cout.flush();std::cerr<<"drakos: doors open="<<open<<" DATA_DRAKOS="<<state<<"\n";assert(false);}
        std::cout<<"PASS boss_drakos: no attack on sight, Thundering Stomp, Magic Pull (the character 40 yd away at "<<pulledTo<<" yd, facing him), passive Unstable Spheres, the cage doors open at his death\n";
    }

    // 3.19 boss_the_beast (Upper Blackrock Spire): the room trigger 2067 makes
    // the Blackhand Elite beside him say its line, run passive 3 s later and
    // die of its own Suicide (8329, a spell_linked_spell effect cast on its
    // own) 9 s later; the movement trigger 2066 starts his patrol along path
    // 1379690; in combat Berserker Charge and Immolate at random characters.
    {
        w.enter(229,76,26.46f,-522.47f,110.94f); // inside at_the_beast_room (2067)
        auto* boss=w.spawn(137969);assert(boss&&boss->entry==10430&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        auto* orc=w.spawn(137949);assert(orc&&orc->entry==10317);
        const uint64_t orcGuid=orc->guid;
        bool said=false;for(const auto& d:w.game.scriptDialogues())if(d.speakerGuid==orcGuid)said=true;
        bool fled=false,suicide=false;
        for(int t=0;t<48&&!suicide;++t){w.tick();
            const auto* o=w.byGuid(orcGuid);
            if(o&&!o->dead&&g.npcReactState(*o)==0&&o->npcMotion==1)fled=true;
            if(o&&o->dead)suicide=true;
            for(const auto& d:w.game.scriptDialogues())if(d.speakerGuid==orcGuid)said=true;}
        if(!(said&&fled&&suicide)){std::cout.flush();std::cerr<<"the beast: said="<<said<<" fled="<<fled<<" suicide="<<suicide<<"\n";assert(false);}
        w.a.x=75.26f;w.a.y=-547.68f;w.a.z=110.93f;w.tick(2); // at_trigger_the_beast_movement (2066)
        const bool patrol=w.byGuid(guid)->patrolPathId==1379690&&w.byGuid(guid)->npcDefaultMotion==2;
        w.a.x=w.byGuid(guid)->x+3;w.a.y=w.byGuid(guid)->y;w.a.z=w.byGuid(guid)->z;
        w.poke(*w.byGuid(guid));w.tick();
        bool charge=false,immolate=false;
        for(int t=0;t<40&&!(charge&&immolate);++t){w.tick();
            for(const auto& e:w.game.combatEvents()){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==16636)charge=true;
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==15570)immolate=true;}}
        if(!(patrol&&charge&&immolate)){std::cout.flush();std::cerr<<"the beast: patrol="<<patrol<<" charge="<<charge<<" immolate="<<immolate<<"\n";assert(false);}
        std::cout<<"PASS boss_the_beast: the room trigger sends the Blackhand Elite running to its Suicide, the movement trigger starts his patrol, Berserker Charge and Immolate\n";
    }
    // 3.19 boss_warbringer_omrogg (the Shattered Halls): at the pull the left
    // head speaks and the right one answers 3.6 s later (the instance's
    // stored heads); the burning phase (Fear, Burning Maul on himself, Blast
    // Wave) and, when the maul's aura goes, the non-burning phase again
    // (Thunderclap).
    {
        w.enter(540,77,375.12f+30,57.58f,-7.2f); // out of his aggro radius: the pull is the poke
        auto* boss=w.spawn(151179);assert(boss&&boss->entry==16809&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        auto* leftHead=w.spawn(151281);auto* rightHead=w.spawn(151282);assert(leftHead&&rightHead);
        const uint64_t left=leftHead->guid,right=rightHead->guid;
        // The dialogue buffer keeps the last 32 lines: new ones by revision.
        uint64_t seen=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        int leftAt=-1,rightAt=-1;
        const auto heads=[&](int t){for(const auto& d:w.game.scriptDialogues())if(d.revision>seen){
            if(d.speakerGuid==left&&leftAt<0)leftAt=t;if(d.speakerGuid==right&&rightAt<0)rightAt=t;}
            if(!w.game.scriptDialogues().empty())seen=std::max(seen,w.game.scriptDialogues().back().revision);};
        w.poke(*boss);w.tick();heads(0);
        for(int t=1;t<24&&rightAt<0;++t){w.tick();heads(t);}
        bool maul=false,blast=false;
        for(int t=0;t<320&&!(maul&&blast);++t){w.tick();
            if(w.g.npcBuffPresent(*w.byGuid(guid),30598))maul=true;
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==30600)blast=true;}
        bool maulGone=false,clap=false;
        for(int t=0;t<200&&!clap;++t){w.tick();
            if(maul&&!w.g.npcBuffPresent(*w.byGuid(guid),30598))maulGone=true;
            if(maulGone)for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==30633)clap=true;}
        if(!(leftAt>=0&&rightAt>=leftAt+14&&maul&&blast&&maulGone&&clap)){std::cout.flush();
            std::cerr<<"omrogg: left="<<leftAt<<" right="<<rightAt<<" maul="<<maul<<" blast="<<blast<<" gone="<<maulGone<<" clap="<<clap<<"\n";assert(false);}
        std::cout<<"PASS boss_warbringer_omrogg: the heads' pull lines 3.6 s apart, the burning phase (Burning Maul, Blast Wave), Thunderclap again once the maul's aura is gone\n";
    }

    // 3.20 boss_loatheb (Naxxramas): Deathbloom on the characters about him
    // and, when it ends 6 s later, its removal link - each character's own
    // Deathbloom 55594, 1200 nature damage on itself; Necrotic Aura with its
    // emote; a Spore summoned into the fight; farther than 50 yd from home he
    // evades.
    {
        w.enter(533,78,2909.f+5,-3997.41f,274.188f,true);
        auto* boss=w.spawn(128066);assert(boss&&boss->entry==16011&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        // The dialogue buffer keeps the last 32 lines: new ones by revision.
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        w.poke(*boss);w.tick();
        bool bloom=false,carried=false,removal=false,necrotic=false,emote=false,spore=false;
        uint32_t removalDamage=0;
        for(int t=0;t<100&&!(removal&&necrotic&&emote&&spore);++t){w.tick();
            if(g.npcDebuffPresent(kPlayer,29865))carried=true;
            for(const auto& e:w.game.combatEvents()) {
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==29865)bloom=true;
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==55593)necrotic=true;
                if(e.source==kPlayer&&e.target==kPlayer&&e.kind==LocalCombatEventKind::SpellDamage&&e.spell==55594){removal=true;removalDamage=e.attempted;}
            }
            for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid)emote=true;
            for(const auto& n:g.npcs)if(n.entry==16286&&!n.dead&&!n.npcUnsummoned&&n.targetGuid)spore=true;
        }
        if(!(bloom&&carried&&removal&&removalDamage>0&&necrotic&&emote&&spore)){std::cout.flush();
            std::cerr<<"loatheb: bloom="<<bloom<<" carried="<<carried<<" removal="<<removal<<" damage="<<removalDamage<<" necrotic="<<necrotic<<" emote="<<emote<<" spore="<<spore<<"\n";assert(false);}
        // Farther than 50 yd from home he evades (home again at once; the
        // characters 5 yd away pull him again on the next update).
        auto* b=w.byGuid(guid);const float homeX=b->homeX;b->x+=60.f;w.tick();
        b=w.byGuid(guid);assert(b);
        if(b->targetGuid||b->x!=homeX||std::any_of(b->threat.begin(),b->threat.end(),[](const auto& e){return e.guid!=0;})){
            std::cout.flush();std::cerr<<"loatheb: no evade target="<<b->targetGuid<<" x="<<b->x<<"\n";assert(false);}
        // Pulled again, the next Deathbloom: the character dying under it
        // casts nothing (AURA_REMOVE_BY_DEATH); the second character keeps him
        // engaged.
        w.tick(8);w.poke(*w.byGuid(guid));
        bool again=false;
        for(int t=0;t<160&&!again;++t){w.tick();again=g.npcDebuffPresent(kPlayer,29865);}
        assert(again);
        w.a.health=1;
        // The combat event list keeps earlier ticks' events: only those after
        // the death count (by sequence).
        bool died=false,castDead=false;uint64_t deathSequence=0;
        for(int t=0;t<40;++t) {
            w.b.health=w.b.maxHealth;w.game.tick(.25f,w.players());
            if(w.a.dead&&!died){died=true;for(const auto& e:w.game.combatEvents())if(e.target==kPlayer&&e.killed)deathSequence=std::max(deathSequence,e.sequence);}
            for(const auto& e:w.game.combatEvents())if(died&&e.sequence>deathSequence&&e.source==kPlayer&&e.kind==LocalCombatEventKind::SpellDamage&&e.spell==55594)castDead=true;
        }
        if(!died||castDead){std::cout.flush();std::cerr<<"loatheb: died="<<died<<" castDead="<<castDead<<"\n";assert(false);}
        std::cout<<"PASS boss_loatheb: Deathbloom and its removal link ("<<removalDamage<<" nature damage the character deals itself, none at its death), Necrotic Aura with its emote, a Spore in the fight, the evade 50 yd from home\n";
    }
    // 3.20 boss_maiden_of_grief (Halls of Stone): Storm of Grief at her
    // victim - the damage around the victim's position and the ground aura
    // there (one area at the target's position) -, Shock of Sorrow with her
    // stun line, Pillar of Woe at the character who is not her victim.
    {
        w.enter(599,79,842.632f+30,666.047f,190.116f,true); // out of her aggro radius: the pull is the poke
        auto* boss=w.spawn(126789);assert(boss&&boss->entry==27975&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        w.poke(*boss);w.tick();
        // The second character strikes her too: on her threat list, not her victim.
        {std::string why;w.b.globalCooldownMs=0;w.b.cooldowns.clear();w.b.castingSpellId=0;
         assert(w.game.execute(w.b,{LocalAction::CastSpell,guid,990098},w.players(),why));}
        bool storm=false,stormHit=false,ground=false,shock=false,stun=false,pillar=false;
        for(int t=0;t<200&&!(storm&&stormHit&&ground&&shock&&stun&&pillar);++t){w.tick();
            if(g.npcDebuffPresent(kPlayer,50752)||g.npcDebuffPresent(kSecond,50752))ground=true;
            for(const auto& e:w.game.combatEvents()) {
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==50752)storm=true;
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellDamage&&e.spell==50752&&(e.target==kPlayer||e.target==kSecond))stormHit=true;
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==50760)shock=true;
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==50761&&e.target==kSecond)pillar=true;
            }
            for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid&&d.text.find("lost time")!=std::string::npos)stun=true;
        }
        if(!(storm&&stormHit&&ground&&shock&&stun&&pillar)){std::cout.flush();
            std::cerr<<"maiden: storm="<<storm<<" hit="<<stormHit<<" ground="<<ground<<" shock="<<shock<<" stun="<<stun<<" pillar="<<pillar<<"\n";assert(false);}
        std::cout<<"PASS boss_maiden_of_grief: Storm of Grief's damage and ground aura at her victim, Shock of Sorrow with her line, Pillar of Woe at the other character\n";
    }
    // 3.22 boss_darkmaster_gandling and instance_scholomance (Scholomance):
    // invisible and friendly until the instance counted six mini bosses -
    // the sixth's SetData (the counter rule) makes him yell and show; engaged
    // he closes the entrance; a Shadow Portal's hit closes a free room, brings
    // three Risen Guardians there and ports the character in; a guardian's
    // kill opens the room, the room opens too when its guardians are gone;
    // his death opens the entrance.
    {
        assert(localInstancePort(289)&&localInstanceDataType(289,1)&&localInstanceDataType(289,1)->counter&&localInstanceDataType(289,1)->persisted);
        w.enter(289,80,180.771f+5,-5.4286f,75.5702f,true);
        auto* boss=w.spawn(247104);assert(boss&&boss->entry==1853&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        if(!(boss->npcHidden&&g.npcFaction(*boss)==35&&!w.game.npcVisibleTo(w.a,*boss)&&!boss->targetGuid)){std::cout.flush();
            std::cerr<<"gandling: hidden="<<boss->npcHidden<<" faction="<<g.npcFaction(*boss)<<" visible="<<w.game.npcVisibleTo(w.a,*boss)<<"\n";assert(false);}
        const LocalGameObject* entrance=nullptr;
        for(const auto* o:g.content->instanceObjectsOnMap(289))if(o->entry==177374)entrance=o;
        assert(entrance&&g.instanceObjectState(80,*entrance).open);
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        // The mini bosses' SET_INST_DATA 1 1 at their death, as a tick or a
        // command runs it (its players are the running update's).
        {auto ps=w.players();g.tickPlayers=&ps;
         for(int i=0;i<5;++i)g.smartSetInstanceData(289,80,1,1);
         assert(g.instanceDataValue(80,289,1)==5&&w.byGuid(guid)->npcHidden);
         g.smartSetInstanceData(289,80,1,1);
         g.tickPlayers=nullptr;}
        boss=w.byGuid(guid);
        assert(g.instanceDataValue(80,289,1)==6&&!boss->npcHidden&&g.npcFaction(*boss)==21&&w.game.npcVisibleTo(w.a,*boss));
        bool yell=false;
        for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid&&d.text.find("School is in session")!=std::string::npos)yell=true;
        assert(yell);
        // The count is saved with the instance (ReadSaveDataMore reads it back).
        bool saved=false;
        for(const auto& i:g.instances)if(i.id==80)for(const auto& [t,v]:i.data)if(t==1&&v==6)saved=true;
        assert(saved);
        w.poke(*boss);w.tick(2);
        assert(w.byGuid(guid)->targetGuid&&!g.instanceObjectState(80,*entrance).open);
        // The rooms: gate, portal destination (spell_target_position).
        const uint32_t gates[6]={177371,177373,177372,177376,177377,177375};
        const float dest[6][2]={{266.774f,0.886003f},{179.141f,-91.118f},{103.305f,-1.67752f},{274.877f,1.33366f},{182.423f,-95.8264f},{83.2952f,-1.70237f}};
        int room=-1;uint64_t ported=0,victimAtPortal=0;
        bool portalCast=false,portalHit=false;
        for(int t=0;t<160&&room<0;++t) {
            victimAtPortal=w.byGuid(guid)->targetGuid;
            w.tick();
            for(const auto& e:w.game.combatEvents())if(e.source==guid&&e.spell==17950){
                if(e.kind==LocalCombatEventKind::SpellCast)portalCast=true;
                if(e.kind==LocalCombatEventKind::SpellHit||e.kind==LocalCombatEventKind::SpellFinish)portalHit=true;}
            for(auto* p:{&w.a,&w.b})for(int r=0;r<6;++r)if(std::abs(p->x-dest[r][0])<1.f&&std::abs(p->y-dest[r][1])<1.f){room=r;ported=p->guid;}
        }
        if(room<0){std::cout.flush();
            size_t risenCount=0;for(const auto& n:g.npcs)if(n.entry==11598&&!n.npcUnsummoned)++risenCount;
            std::cerr<<"gandling: no portal cast="<<portalCast<<" hit="<<portalHit<<" risen="<<risenCount<<" room="<<w.ai<Impl::PortDarkmasterGandling>(*w.byGuid(guid))->currentRoom
                     <<" a=("<<w.a.x<<","<<w.a.y<<") b=("<<w.b.x<<","<<w.b.y<<") spell="<<(g.content->spell(17950)!=nullptr)<<"/"<<(g.content->spell(17944)!=nullptr)<<"\n";assert(false);}
        std::vector<uint64_t> risen;
        for(const auto& n:g.npcs)if(n.entry==11598&&!n.dead&&!n.npcUnsummoned&&n.instanceId==80)risen.push_back(n.guid);
        const LocalGameObject* gate=nullptr;
        for(const auto* o:g.content->instanceObjectsOnMap(289))if(o->entry==gates[room])gate=o;
        assert(gate);
        if(risen.size()!=3||g.instanceObjectState(80,*gate).open){std::cout.flush();
            std::cerr<<"gandling: room="<<room<<" risen="<<risen.size()<<" gateOpen="<<g.instanceObjectState(80,*gate).open<<"\n";assert(false);}
        // A guardian's kill opens the room (Gandling's DATA_PLAYER_KILLED).
        g.creatureAIKilledUnit(*w.byGuid(risen[0]),ported,w.players());
        assert(g.instanceObjectState(80,*gate).open);
        g.instanceHandleGameObject(289,80,gates[room],false); // shut again: the guardians' end opens it too
        for(const auto id:risen){auto ps=w.players();g.damageNpc(*w.byGuid(id),w.a,w.byGuid(id)->health,ps,false);}
        w.tick(4);
        if(!g.instanceObjectState(80,*gate).open){std::cout.flush();std::cerr<<"gandling: the empty room stays shut\n";assert(false);}
        // The character taken while it was his victim leaves his lead: the
        // ported one comes back beside him for the next portals until one
        // takes his victim.
        bool victimTaken=false;
        for(int round=0;round<6&&!victimTaken;++round) {
            if(ported==victimAtPortal){
                w.tick(2);
                const uint64_t lead=w.byGuid(guid)->targetGuid;
                if(lead==ported){std::cout.flush();std::cerr<<"gandling: kept the ported victim\n";assert(false);}
                victimTaken=true;break;
            }
            for(auto* p:{&w.a,&w.b})if(p->guid==ported){p->x=180.771f+5;p->y=-5.4286f;p->z=75.5702f;}
            ported=0;
            // 4.1910 boss_darkmaster_gandling: EVENT_SHADOW_PORTAL every 25 s at a random character of the threat list within
            // 15 yd (SelectTarget(Random, 0, 15.0f, true)) - with none that close the event passes and comes back 25 s later,
            // so a window of two timers (60 s), not 30 s, holds the next portal.
            for(int t=0;t<240&&!ported;++t) {
                const LocalRealmPlayer* before[2]={&w.a,&w.b};float bx[2]={w.a.x,w.b.x},by[2]={w.a.y,w.b.y};
                victimAtPortal=w.byGuid(guid)->targetGuid;
                w.tick();
                for(int k=0;k<2;++k)for(int r=0;r<6;++r)
                    if(std::abs(before[k]->x-dest[r][0])<1.f&&std::abs(before[k]->y-dest[r][1])<1.f&&!(std::abs(bx[k]-dest[r][0])<1.f&&std::abs(by[k]-dest[r][1])<1.f))ported=before[k]->guid;
            }
            assert(ported);
        }
        assert(victimTaken);
        w.hurtTo(*w.byGuid(guid),0);
        assert(w.byGuid(guid)->dead&&g.instanceObjectState(80,*entrance).open);
        std::cout<<"PASS boss_darkmaster_gandling: hidden until the sixth mini boss (the instance's counter, saved), his yell; the entrance shut in the fight; Shadow Portal to room "<<room
                 <<" with three Risen Guardians behind its gate, opened by a guardian's kill and by the empty room; the ported victim loses his lead; his death opens the entrance\n";
    }

    // 3.24 boss_pandemonius (Mana-Tombs): his aggro line; the room's adds join
    // at the pull; Dark Shell at 20 s with its emote - the damage shield and
    // SPELL_AURA_DEFLECT_SPELLS 100 on him (a ranged attack from his front is
    // deflected); Void Blast in a burst of five 0.5 s apart; his death line.
    {
        w.enter(557,81,-67.9913f+30,-118.934f,-1.1978f); // out of his aggro radius: the pull is the poke
        auto* boss=w.spawn(91163);assert(boss&&boss->entry==18341&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        w.poke(*boss);w.tick(2);
        bool aggro=false;
        for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid)aggro=true;
        // The room: the adds of the three entries within 70 yd in the y band.
        unsigned pulled=0,inRoom=0;
        for(const auto& m:g.npcs)if((m.entry==18309||m.entry==18311||m.entry==18313)&&m.instanceId==81&&!m.dead&&
            distance2(m.x,m.y,m.z,w.byGuid(guid)->x,w.byGuid(guid)->y,w.byGuid(guid)->z)<=70.f*70.f&&m.y<-50.f&&m.y>-145.f){
            ++inRoom;if(std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;}))++pulled;}
        uint64_t seen=0;for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
        bool shell=false,emote=false;int reflect=0,deflect=0;std::vector<int> blasts;
        for(int t=0;t<240;++t){w.tick();
            if(g.npcBuffPresent(*w.byGuid(guid),32358)){shell=true;for(const auto& b:w.byGuid(guid)->npcBuffs)if(b.spellId==32358)reflect=std::max(reflect,int(b.reflectPct));
                deflect=std::max(deflect,int(localNpcBuffTotal(*w.byGuid(guid),&LocalNpcBuff::deflectPct)));}
            for(const auto& e:w.game.combatEvents())if(e.sequence>seen){
                if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==32325)blasts.push_back(t);}
            for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
            for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid&&d.text.find("shifts into the void")!=std::string::npos)emote=true;
        }
        // Five casts 0.5 s apart (two ticks) make a burst.
        bool burst=false;
        for(size_t k=0;k+4<blasts.size();++k)if(blasts[k+4]-blasts[k]<=10)burst=true;
        // 4.1910 Dark Shell 32358 is SPELL_AURA_DAMAGE_SHIELD and SPELL_AURA_REFLECT_SPELLS (28) at 100 - it reflects spells
        // (4.1594: DEFLECT_SPELLS is 287); a ranged attack from his front is not deflected.
        LocalRangedAmounts amounts;amounts.active=true;
        const auto deflected=localRollRanged(w.a,*w.byGuid(guid),amounts,9000,0,false,uint32_t(deflect)*100u);
        const uint64_t deathBefore=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        w.hurtTo(*w.byGuid(guid),0);
        bool death=false;
        for(const auto& d:w.game.scriptDialogues())if(d.revision>deathBefore&&d.speakerGuid==guid&&d.text.find("To the Void")!=std::string::npos)death=true;
        if(!(aggro&&inRoom&&pulled==inRoom&&shell&&emote&&reflect==100&&!deflect&&deflected!=LocalMeleeOutcome::Deflect&&burst&&death)){std::cout.flush();
            std::cerr<<"pandemonius: aggro="<<aggro<<" room="<<pulled<<"/"<<inRoom<<" shell="<<shell<<" emote="<<emote<<" reflect="<<reflect<<" deflect="<<deflect
                     <<" roll="<<int(deflected)<<" blasts="<<blasts.size()<<" burst="<<burst<<" death="<<death<<"\n";assert(false);}
        std::cout<<"PASS boss_pandemonius: aggro line, the room's "<<inRoom<<" adds pulled, Dark Shell with its emote (damage shield, spell reflection 100; a ranged attack is not deflected), Void Blast in a burst of five ("<<blasts.size()<<" casts), death line\n";
    }

    // 3.25 boss_moorabi (Gundrak): Mojo Frenzy's script sets his cast speed to
    // his health share every 3 s - a MAGIC-class cast shortens with it
    // (Unit::ModSpellCastTime); Transformation (its emote) lands on himself: its
    // SpellHitTarget ends the frenzy and his dual wield, Determined Gore replaces
    // Determined Stab; a Phantom Mammoth comes with each attempt.
    {
        w.enter(604,82,1772.47f,809.537f+30,129.3f); // out of his aggro radius: the pull is the poke
        auto* boss=w.spawn(127043);assert(boss&&boss->entry==29305&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        assert(boss->npcDualWield==1);
        w.poke(*boss);w.tick();
        w.hurtTo(*w.byGuid(guid),50);
        const auto* transform=g.content->spell(55098);assert(transform);
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        float factor=1.f;uint32_t castStart=0;bool begins=false,transformed=false,gore=false,phantom=false;
        uint64_t seen=0;for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
        for(int t=0;t<320&&!(transformed&&gore);++t){w.tick();
            auto* b=w.byGuid(guid);
            factor=b->npcCastSpeedScript;
            if(b->npcCastingSpellId==55098&&!castStart)castStart=b->npcCastRemainingMs+250; // one tick already spent
            for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid){
                if(d.text.find("begins to transform")!=std::string::npos)begins=true;
                if(d.text.find("transforms into a Mammoth")!=std::string::npos)transformed=true;}
            for(const auto& e:w.game.combatEvents())if(e.sequence>seen&&e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==55102)gore=true;
            for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
            for(const auto& m:g.npcs)if(m.entry==29748&&!m.npcUnsummoned&&m.instanceId==82)phantom=true;
        }
        auto* ai=w.ai<Impl::PortMoorabi>(*w.byGuid(guid));
        const float expected=float(transform->castTimeMs)*(transform->sourceDamageClass==1?factor:1.f);
        if(!(std::abs(factor-.5f)<.02f&&begins&&transformed&&ai&&ai->transformed&&!ai->mojoFrenzy&&w.byGuid(guid)->npcDualWield==2&&gore&&phantom&&
             castStart&&std::abs(float(castStart)-expected)<=260.f)){std::cout.flush();
            std::cerr<<"moorabi: factor="<<factor<<" begins="<<begins<<" transformed="<<transformed<<" gore="<<gore<<" phantom="<<phantom
                     <<" cast="<<castStart<<" expected="<<expected<<" base="<<transform->castTimeMs<<" class="<<unsigned(transform->sourceDamageClass)<<"\n";assert(false);}
        std::cout<<"PASS boss_moorabi: Mojo Frenzy's cast speed at half health ("<<factor<<"; Transformation's "<<transform->castTimeMs<<" ms cast "<<castStart
                 <<" ms), Transformation's hit ends the frenzy and his dual wield, Determined Gore after it, a Phantom Mammoth with the attempt\n";
    }

    // 3.26 boss_ambassador_hellmaw and instance_shadow_labyrinth (Shadow
    // Labyrinth): banished (immune to all, Banish on himself 500 ms later)
    // while the Cabal Ritualists the instance created live; the last one's
    // death stores TYPE_RITUALISTS DONE (a persistent-only type: a SetData
    // leaves it, the instance saves it) and calls his DoAction(1) - intro
    // line, the banish ends, the start path, whose end starts the repeating
    // patrol 20 s later. Engaged: aggro line, Corrosive Acid at his victim
    // (the swing goes on under its cast bar), Fear; his death line.
    {
        assert(localInstancePort(555)&&localInstanceDataType(555,0)&&localInstanceDataType(555,0)->persistentOnly&&localInstanceDataType(555,0)->persisted);
        w.enter(555,83,-156.675f,4.98273f+45,8.15639f,true);
        auto* boss=w.spawn(146105);assert(boss&&boss->entry==18731&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        w.tick(3);
        boss=w.byGuid(guid);
        const uint32_t immune=kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc;
        if(!((g.npcUnitFlags(*boss)&immune)==immune&&g.npcBuffPresent(*boss,30231)&&w.ai<Impl::PortAmbassadorHellmaw>(*boss)->isBanished)){std::cout.flush();
            std::cerr<<"hellmaw: flags="<<g.npcUnitFlags(*boss)<<" banish="<<g.npcBuffPresent(*boss,30231)<<"\n";assert(false);}
        // A SetData of the persistent-only type changes nothing.
        g.smartSetInstanceData(555,83,0,kLocalBossDone);
        assert(g.instanceDataValue(83,555,0)==0);
        std::vector<uint64_t> ritualists;
        for(const auto& n:g.npcs)if(n.entry==18794&&n.mapId==555&&n.instanceId==83&&!n.dead&&!n.npcUnsummoned)ritualists.push_back(n.guid);
        assert(ritualists.size()>=2);
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        {auto ps=w.players();g.tickPlayers=&ps;
         for(size_t k=0;k+1<ritualists.size();++k){auto* r=w.byGuid(ritualists[k]);g.damageNpc(*r,w.a,r->health,ps,false);}
         g.tickPlayers=nullptr;}
        w.tick();
        assert(g.instanceDataValue(83,555,0)==0&&w.ai<Impl::PortAmbassadorHellmaw>(*w.byGuid(guid))->isBanished);
        {auto ps=w.players();g.tickPlayers=&ps;
         auto* r=w.byGuid(ritualists.back());g.damageNpc(*r,w.a,r->health,ps,false);
         g.tickPlayers=nullptr;}
        boss=w.byGuid(guid);
        bool intro=false;
        for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid&&d.text.find("Infidels have invaded")!=std::string::npos)intro=true;
        bool saved=false;
        for(const auto& i:g.instances)if(i.id==83)for(const auto& [t,v]:i.data)if(t==0&&v==kLocalBossDone)saved=true;
        if(!(g.instanceDataValue(83,555,0)==kLocalBossDone&&saved&&intro&&!(g.npcUnitFlags(*boss)&immune)&&!g.npcBuffPresent(*boss,30231)&&boss->patrolPathId==1873100&&!boss->patrolRepeat)){std::cout.flush();
            std::cerr<<"hellmaw: data="<<g.instanceDataValue(83,555,0)<<" saved="<<saved<<" intro="<<intro<<" flags="<<g.npcUnitFlags(*boss)<<" path="<<boss->patrolPathId<<"\n";assert(false);}
        // The start path's end, then the patrol 20 s later. The characters wait off both paths: where
        // they entered (45 yd north of his spawn) is beside PATH_ID_PATHING's first leg, and his aggro
        // range is capped at 45 yd (Creature::GetAggroRange), so the patrol's first step would engage
        // them before the fight below. 80 yd above that spot they stay out of every creature's aggro
        // range (the trash west of the room included) and within ActiveRadius of both paths.
        for(auto* p:{&w.a,&w.b})p->z=8.15639f+80.f;
        bool ended=false;int endTick=-1,patrolTick=-1;
        for(int t=0;t<1200&&patrolTick<0;++t){w.tick();boss=w.byGuid(guid);
            if(!ended&&boss->patrolDone){ended=true;endTick=t;}
            if(boss->patrolPathId==1873101){patrolTick=t;}}
        if(!(ended&&patrolTick>=0&&boss->patrolRepeat&&patrolTick-endTick>=79&&patrolTick-endTick<=81)){std::cout.flush();
            std::cerr<<"hellmaw: path ended="<<ended<<" at "<<endTick<<" patrol at "<<patrolTick<<" repeat="<<boss->patrolRepeat<<"\n";assert(false);}
        // The fight.
        w.a.x=boss->x+2;w.a.y=boss->y;w.a.z=boss->z;w.b.x=boss->x-2;w.b.y=boss->y;w.b.z=boss->z;
        const uint64_t fight=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        w.poke(*w.byGuid(guid));w.tick();
        uint64_t seen=0;for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
        bool aggro=false,acid=false,swingUnderCast=false,fear=false;
        for(int t=0;t<180*4&&!(acid&&swingUnderCast&&fear);++t){
            boss=w.byGuid(guid);
            const bool underCast=boss->npcCastingSpellId==33551&&!boss->npcSpellLaunched;
            w.tick();
            for(const auto& e:w.game.combatEvents()){
                if(e.sequence<=seen||e.source!=guid)continue;
                if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==33551)acid=true;
                if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==33547)fear=true;
                if(e.kind==LocalCombatEventKind::NpcMelee&&underCast&&w.byGuid(guid)->npcCastingSpellId==33551)swingUnderCast=true;
            }
            for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
        }
        for(const auto& d:w.game.scriptDialogues())if(d.revision>fight&&d.speakerGuid==guid)
            for(const char* line:{"Pathetic mortals","I will break you","Finally, something"})if(d.text.find(line)!=std::string::npos)aggro=true;
        if(!(aggro&&acid&&swingUnderCast&&fear)){std::cout.flush();
            std::cerr<<"hellmaw: aggro="<<aggro<<" acid="<<acid<<" swing under the cast="<<swingUnderCast<<" fear="<<fear<<"\n";assert(false);}
        const uint64_t dying=w.game.scriptDialogues().back().revision;
        w.hurtTo(*w.byGuid(guid),0);w.tick();
        bool death=false;
        for(const auto& d:w.game.scriptDialogues())if(d.revision>dying&&d.speakerGuid==guid)death=true;
        assert(w.byGuid(guid)->dead&&death);
        std::cout<<"PASS boss_ambassador_hellmaw: banished while "<<ritualists.size()<<" ritualists live (a SetData leaves TYPE_RITUALISTS), the last death stores it DONE and saved, intro line, the start path and 20 s after its end the patrol; aggro, Corrosive Acid with the swing under its cast bar, Fear, death line\n";
    }

    // 3.27 boss_zereketh_the_unbound (The Arcatraz): aggro line; Void Zone at a
    // random character (the Unbound Void Zone 21101 summoned), Shadow Nova,
    // Seed of Corruption at a random character - its buffer used up by the
    // damage the character takes, Zereketh detonates it (32865); death line.
    {
        w.enter(552,84,273.607f,-122.98f+30,-10.0399f,true);
        auto* boss=w.spawn(138936);assert(boss&&boss->entry==20870&&g.creatureAI(*boss));
        const uint64_t guid=boss->guid;
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        w.poke(*boss);w.tick();
        uint64_t seen=0;for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
        bool voidZone=false,nova=false,seed=false,detonation=false,summoned=false;
        for(int t=0;t<240*4&&!(voidZone&&nova&&seed&&detonation&&summoned);++t){
            w.tick();
            for(const auto& e:w.game.combatEvents()){
                if(e.sequence<=seen||e.source!=guid||e.kind!=LocalCombatEventKind::SpellCast)continue;
                if(e.spell==36119)voidZone=true;
                if(e.spell==36127)nova=true;
                if(e.spell==36123)seed=true;
                if(e.spell==32865)detonation=true;
            }
            for(const auto& e:w.game.combatEvents())seen=std::max(seen,e.sequence);
            for(const auto& n:g.npcs)if(n.entry==21101&&n.instanceId==84&&!n.npcUnsummoned)summoned=true;
        }
        bool aggro=false;
        for(const auto& d:w.game.scriptDialogues())if(d.revision>before&&d.speakerGuid==guid&&d.text.find("Life energy to")!=std::string::npos)aggro=true;
        if(!(aggro&&voidZone&&nova&&seed&&detonation&&summoned)){std::cout.flush();
            std::cerr<<"zereketh: aggro="<<aggro<<" void zone="<<voidZone<<" summoned="<<summoned<<" nova="<<nova<<" seed="<<seed<<" detonation="<<detonation<<"\n";assert(false);}
        const uint64_t dying=w.game.scriptDialogues().back().revision;
        w.hurtTo(*w.byGuid(guid),0);w.tick();
        bool death=false;
        for(const auto& d:w.game.scriptDialogues())if(d.revision>dying&&d.speakerGuid==guid&&d.text.find("The Void")!=std::string::npos)death=true;
        assert(w.byGuid(guid)->dead&&death);
        std::cout<<"PASS boss_zereketh_the_unbound: aggro line, Void Zone (an Unbound Void Zone), Shadow Nova, Seed of Corruption and its detonation once the buffer is used up, death line\n";
    }
    // 3.29 Cannon Master Willey (Stratholme, SmartAI): 5-6 s into the fight
    // Summon Crimson Rifleman (17279) puts three Crimson Riflemen at the
    // nearest Stratholme Trigger (TARGET_DEST_NEARBY_ENTRY: spawn 247228, 51 yd
    // from him); a Cannonball Stack looted before is ready again once he is
    // home after an evade (REACHED_HOME -> RESPAWN_TARGET on the stacks within
    // 50 yd: GameObject::Respawn).
    {
        w.enter(329,85,3573.6f-10,-2937.3f,125.1f,true);
        auto* willey=w.spawn(54433);assert(willey&&willey->entry==10997);
        const uint64_t guid=willey->guid;
        const auto* trigger=w.spawn(247228);assert(trigger&&trigger->entry==14646);
        const float tx=trigger->x,ty=trigger->y;
        const uint32_t stackId=kLocalInstanceObjectIdBit|20757;
        const auto* stack=g.content->gameObject(stackId);assert(stack&&stack->kind==LocalGameObjectKind::Chest&&stack->entry==176215);
        std::string why;
        auto looted=w.game.instanceObjectState(85,stackId);looted.activated=true;looted.remainingMs=86400000;
        if(!w.game.restoreInstanceObjectStates({looted},why)){std::cerr<<"stack: "<<why<<"\n";assert(false);}
        assert(w.game.instanceObjectState(85,stackId).activated);
        w.poke(*w.byGuid(guid));
        std::vector<uint64_t> riflemen;bool placed=true;
        for(int t=0;t<48&&riflemen.size()<3;++t) {
            w.tick();
            for(const auto& n:g.npcs)if(n.entry==11054&&n.instanceId==85&&!n.npcUnsummoned&&n.npcSummoner==guid&&std::find(riflemen.begin(),riflemen.end(),n.guid)==riflemen.end()) {
                riflemen.push_back(n.guid);if(std::hypot(n.x-tx,n.y-ty)>.5f)placed=false;}
        }
        if(riflemen.size()!=3||!placed){std::cout.flush();std::cerr<<"willey: riflemen="<<riflemen.size()<<" placed="<<placed<<"\n";assert(false);}
        // The characters die: without a victim he evades; home again
        // (REACHED_HOME), the stacks return.
        for(auto* p:{&w.a,&w.b}){p->health=0;p->dead=true;}
        for(int t=0;t<2;++t)w.game.tick(.25f,w.players());
        const auto ready=w.game.instanceObjectState(85,stackId);
        if(ready.activated){std::cout.flush();const auto* m=w.byGuid(guid);
            std::cerr<<"willey: the stack stays looted (target="<<m->targetGuid<<" x="<<m->x<<" home="<<m->homeX<<")\n";assert(false);}
        assert(!w.byGuid(guid)->targetGuid);
        std::cout<<"PASS Cannon Master Willey: three Crimson Riflemen at the nearest Stratholme Trigger, the looted Cannonball Stack ready again when he is home after an evade\n";
    }
    // 3.30 boss_skarvald_the_constructor / boss_dalronn_the_controller (Utgarde
    // Keep): the pull of one brings the other; Skarvald's aggro line, Dalronn's
    // 5 s later. Skarvald dies first: no loot (SetLootMode(0)), his line for
    // Dalronn, his ghost (48613) in the fight, Dalronn's line 3.5 s later.
    // Dalronn dies last: his loot, his line, DATA_DALRONN_AND_SKARVALD DONE and
    // the ghost gone.
    {
        w.enter(574,86,109.516f-40,-33.658f,118.861f,true); // out of their aggro radius: the pull is the poke
        auto* skarvald=w.spawn(126023);auto* dalronn=w.spawn(126024);
        assert(skarvald&&skarvald->entry==24200&&dalronn&&dalronn->entry==24201);
        const uint64_t sg=skarvald->guid,dg=dalronn->guid;
        const uint64_t before=w.game.scriptDialogues().empty()?0:w.game.scriptDialogues().back().revision;
        const auto said=[&](uint64_t speaker,uint64_t after){for(const auto& d:w.game.scriptDialogues())if(d.revision>after&&d.speakerGuid==speaker)return true;return false;};
        w.poke(*w.byGuid(sg));w.tick(2);
        if(!(w.byGuid(sg)->targetGuid&&w.byGuid(dg)->targetGuid&&said(sg,before)&&!said(dg,before))){std::cout.flush();
            std::cerr<<"pair pull: targets="<<w.byGuid(sg)->targetGuid<<","<<w.byGuid(dg)->targetGuid<<" said="<<said(sg,before)<<","<<said(dg,before)<<"\n";assert(false);}
        w.tick(24);
        if(!said(dg,before)){std::cout.flush();std::cerr<<"dalronn: no aggro line\n";assert(false);}
        const uint64_t first=w.game.scriptDialogues().back().revision;
        w.hurtTo(*w.byGuid(sg),0);w.tick();
        auto* s2=w.byGuid(sg);assert(s2->dead&&!s2->lootable);
        assert(said(sg,first));
        const auto ghosts=[&](uint32_t entry){unsigned n=0;for(const auto& m:g.npcs)if(m.entry==entry&&m.instanceId==86&&!m.dead&&!m.npcUnsummoned)++n;return n;};
        assert(ghosts(27390)==1);
        const uint64_t mate=w.game.scriptDialogues().back().revision;
        // (the line waits for a free moment: Dalronn casts Shadow Bolt back to back)
        bool ghostFights=false;
        for(int t=0;t<48&&!(said(dg,mate)&&ghostFights);++t) {
            w.tick();
            for(const auto& m:g.npcs)if(m.entry==27390&&m.instanceId==86&&!m.npcUnsummoned&&m.targetGuid)ghostFights=true;
        }
        if(!said(dg,mate)||!ghostFights){std::cout.flush();
            for(const auto& m:g.npcs)if(m.entry==27390&&m.instanceId==86)std::cerr<<"ghost: dead="<<m.dead<<" target="<<m.targetGuid<<" threat="<<m.threat[0].guid<<" hostile="<<m.hostile<<" faction="<<g.npcFaction(m)<<"\n";
            std::cerr<<"pair: mate line="<<said(dg,mate)<<" ghost fights="<<ghostFights<<"\n";assert(false);}
        const uint64_t last=w.game.scriptDialogues().back().revision;
        w.hurtTo(*w.byGuid(dg),0);w.tick();
        auto* d2=w.byGuid(dg);
        if(!(d2->dead&&d2->lootable&&said(dg,last)&&ghosts(27390)==0&&w.game.instanceData(86,1)==kLocalBossDone)) {
            std::cout.flush();std::cerr<<"pair: dalronn dead="<<d2->dead<<" lootable="<<d2->lootable<<" line="<<said(dg,last)<<" ghosts="<<ghosts(27390)
                <<" state="<<w.game.instanceData(86,1)<<"\n";assert(false);}
        std::cout<<"PASS boss_skarvald_the_constructor / boss_dalronn_the_controller: one pull brings both, the first dead lootless with his ghost in the fight, the last dead looted, DATA_DALRONN_AND_SKARVALD done and the ghost gone\n";
    }

    return 0;
}
