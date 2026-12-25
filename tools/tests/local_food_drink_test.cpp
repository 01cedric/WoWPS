// 3.72 the consumables' on-use spells, part 3: food and drink, and the stand
// state they need. Unit::_ApplyAura sits the user down for an aura with
// AURA_INTERRUPT_FLAG_NOT_SEATED; Unit::SetStandState to a standing state
// removes it (a move or a turn, a cast without SPELL_ATTR0_ALLOW_WHILE_SITTING,
// a hostile spell, a stun, CMSG_STANDSTATECHANGE). Player::RegenerateHealth:
// out of combat the spirit part x 1.33 when not standing, plus
// SPELL_AURA_MOD_REGEN * 2000 / 5000 per 2 s tick. A drink's MOD_POWER_REGEN
// takes its PERIODIC_DUMMY's amount at the dummy's first tick
// (AuraEffect::UpdatePeriodic). A food's PERIODIC_TRIGGER_SPELL gives Well
// Fed every 10 s. A sitting character takes every creature swing that does
// not miss as a critical (Unit::CalculateMeleeDamage). LAN119 carries the
// stand state.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_melee.hpp"
#include "game/local_regeneration_rates.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_stand_state.hpp"
#include "../../src/game/local_realm.cpp"
#include "local_network_vitals_offsets_fixture.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kToughJerky=117,kSpringWater=159,kClefthoofRibs=27651,kScrollStrength=954,kMinorHealing=118;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;uint64_t seen=0;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t level=60) {
        c->items.clear();
        for(const auto id:{kToughJerky,kSpringWater,kClefthoofRibs,kScrollStrength,kMinorHealing}) {
            LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;c->items.push_back(item);
        }
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=level;def.damage=1;
        game.useContent(c);
        p.classId=8;p.race=1;p.level=level;p.resourceType=LocalResourceType::Mana;
        const auto pools=localResourcePools(p,*c);p.maxHealth=pools.health;p.health=1;p.maxMana=pools.mana;p.mana=0;
        p.knownSpells.clear();p.inventory.clear();p.equipment.fill(0);p.regenerationTickMs=0;
        game.setRemoteNpcs({});
    }
    bool use(uint32_t item){return game.execute(p,{LocalAction::UseItem,0,item},{&p},message);}
    void mustUse(uint32_t item){if(!use(item)){std::cerr<<"use "<<item<<": "<<message<<"\n";std::abort();}}
    bool stand(uint32_t state){return game.execute(p,{LocalAction::StandStateChange,0,state},{&p},message);}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    const LocalStatAura* aura(uint32_t spell)const{
        const auto it=std::find_if(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==spell;});
        return it==p.statAuras.end()?nullptr:&*it;
    }
    // One regeneration tick's health out of combat, as the realm computes its rates.
    uint32_t tick(uint32_t food)const{
        const auto r=localRegenerationRates(p,*c);
        return uint32_t(r.healthItemPerSecond*2+r.healthSpiritPerSecond*2*(localStandingState(p.standState)?1.0:1.33)+double(food));
    }
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
};
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::retireUnreachablePassives(imported);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){
            std::string why=d?d->unsupportedReason:"absent";
            for(const auto& r:imported.itemAudit)if(r.id==id)why=r.status;
            std::cerr<<id<<": "<<why<<"\n";std::abort();}
        return *d;
    };
    std::cout<<std::unitbuf;
    // --- the decoder -----------------------------------------------------------------------------
    size_t rests=0,wellFed=0,items=0;
    {
        for(const auto& d:imported.spells)if(d.itemSpell&&!d.triggeredOnly&&localItemRestShape(d)){++rests;wellFed+=d.itemPeriodicTriggerSpell!=0;}
        for(const auto& row:kLocalItemUseSpells)if(const auto* d=find(row.spell);d&&d->itemSpell&&!d->triggeredOnly&&localItemRestShape(*d))++items;
        const auto& food=admitted(433);
        assert(food.itemSpell&&food.buffHealthRegenPer5==17&&food.durationMs==18000&&localSeatedAura(food)&&food.sourceNotInCombat&&
               food.sourceAllowWhileSitting&&food.buffSelfOnly&&!food.manaPer5&&localItemRestShape(food));
        const auto& drink=admitted(430);
        assert(drink.manaPer5==42&&drink.manaPer5DelayMs==2200&&drink.durationMs==18000&&localSeatedAura(drink)&&!drink.buffHealthRegenPer5);
        const auto& ribs=admitted(33253);
        assert(ribs.buffHealthRegenPer5==720&&ribs.itemPeriodicTriggerSpell==33254&&ribs.itemPeriodicTriggerMs==10000&&ribs.durationMs==30000);
        const auto& fed=admitted(33254);
        assert(fed.triggeredOnly&&fed.itemSpell&&fed.buffStats[2]==20&&fed.buffStats[4]==20&&fed.durationMs==1800000);
        // A food with a TRIGGER_SPELL effect (18229): 3.73 admits it (local_item_triggers_test).
        assert(find(18229)&&find(18229)->itemTriggerSpells[1]==18191);
        std::cout<<"PASS decoder: "<<rests<<" food and drink spells ("<<wellFed<<" with Well Fed) for "<<items
                 <<" consumables; Food 433 MOD_REGEN 17 for 18 s, Drink 430 42 mana per 5 s from 2.2 s, Food 33253 720 and Well Fed "
                   "33254 (+20 stamina, +20 spirit, 30 min) every 10 s\n";
    }
    const std::vector<LocalSpellDefinition> spells{admitted(433),admitted(430),admitted(33253),admitted(33254),admitted(8118),admitted(439),admitted(17626)};
    // --- eating --------------------------------------------------------------------------------
    {
        Fixture f(spells,20);
        f.p.inventory={{kToughJerky,2}};
        auto expected=f.tick(0);const auto before=f.p.health;f.advance(2000);assert(f.p.health==before+expected);
        assert(f.stand(1)&&f.p.standState==1);
        expected=f.tick(0);auto at=f.p.health;f.advance(2000);assert(f.p.health==at+expected); // sitting: spirit x 1.33
        assert(f.stand(0)&&!f.p.standState);
        f.mustUse(kToughJerky);
        assert(f.p.standState==1&&f.aura(433)&&f.aura(433)->remainingMs==18000);
        expected=f.tick(6); // 17 * 2000 / 5000 = 6
        for(int k=0;k<3;++k){at=f.p.health;f.advance(2000);assert(f.p.health==at+expected);}
        // The food's 1 s category 11 recovery, then a second one replaces the first (SPELL_SPECIFIC_FOOD).
        f.advance(1000);at=f.p.health;
        f.mustUse(kToughJerky);assert(f.aura(433)->remainingMs==18000&&f.p.statAuras.size()==1);
        f.advance(18000);assert(!f.aura(433)&&f.p.standState==1); // the aura ends; the character stays seated
        std::cout<<"PASS eating: the character sits down, 17 health per 5 s adds 6 to each 2 s tick besides spirit x 1.33 "
                   "(seated), for 18 s; it stays seated after the food ends\n";
    }
    // --- what stands a character up ----------------------------------------------------------------
    {
        Fixture f(spells,20);
        f.p.inventory={{kToughJerky,5},{kScrollStrength,1},{kMinorHealing,1}};
        f.mustUse(kToughJerky);assert(f.p.standState==1);
        // CMSG_STANDSTATECHANGE: sleeping or kneeling is not standing, the food stays.
        assert(f.stand(3)&&f.aura(433)&&f.stand(8)&&f.aura(433));
        assert(!f.stand(2)&&f.message=="Invalid stand state");
        assert(f.stand(0)&&!f.aura(433));
        // A move away from the seat.
        f.advance(1000);f.mustUse(kToughJerky);f.advance(500);assert(f.aura(433));
        f.p.x+=1.f;f.advance(250);assert(!f.p.standState&&!f.aura(433));
        // A turn.
        f.advance(1000);f.mustUse(kToughJerky);f.p.orientation+=.5f;f.advance(250);assert(!f.p.standState&&!f.aura(433));
        // A potion (SPELL_ATTR0_ALLOW_WHILE_SITTING) keeps the seat; a scroll stands the user up.
        f.advance(1000);f.mustUse(kToughJerky);f.mustUse(kMinorHealing);assert(f.p.standState==1&&f.aura(433));
        f.mustUse(kScrollStrength);assert(!f.p.standState&&!f.aura(433)&&f.aura(8118));
        // In combat the food is refused (SPELL_ATTR0_CANT_USED_IN_COMBAT).
        auto npc=rewardNpc(10);npc.x=f.p.x+3.f;npc.health=npc.maxHealth=100000;f.game.setRemoteNpcs({npc});f.p.attackTarget=npc.guid;
        f.advance(1000);assert(!f.use(kToughJerky)&&f.message=="You can't do that while in combat");
        std::cout<<"PASS standing up: sleep and kneel keep the food, standing removes it; a move or a turn; a scroll's cast "
                   "(a potion keeps the seat); food is refused in combat\n";
    }
    // --- drinking --------------------------------------------------------------------------------
    {
        Fixture a(spells,20),b(spells,20);
        a.p.inventory={{kSpringWater,1}};
        a.mustUse(kSpringWater);assert(b.stand(1)&&a.p.standState==1);
        a.advance(2000);b.advance(2000);assert(a.p.mana==b.p.mana);
        a.advance(16000);b.advance(16000);
        // 42 per 5 s from the dummy's first tick at 2.2 s: 42 * 15.8 / 5 = 132.
        assert(!a.aura(430)&&a.p.mana==b.p.mana+132);
        std::cout<<"PASS drinking: nothing before the dummy's first tick at 2.2 s, then 42 mana per 5 s: 132 more than a seated "
                   "character without it over 18 s\n";
    }
    // --- Well Fed ----------------------------------------------------------------------------------
    {
        Fixture f(spells,60);
        f.p.inventory={{kClefthoofRibs,2}};
        const auto before=localMeleeStats(f.p,*f.c).attributes;
        f.mustUse(kClefthoofRibs);f.advance(9750);assert(!f.aura(33254));
        f.advance(250);assert(f.aura(33254)&&f.aura(33254)->remainingMs==1800000);
        const auto after=localMeleeStats(f.p,*f.c).attributes;assert(after[2]==before[2]+20&&after[4]==before[4]+20);
        f.advance(5000);assert(f.aura(33254)->remainingMs==1795000);
        f.advance(5000);assert(f.aura(33254)->remainingMs==1800000); // the 20 s tick refreshes it
        // Standing at 25 s: the food goes, Well Fed stays and no further tick comes.
        f.advance(5000);assert(f.stand(0)&&!f.aura(33253)&&f.aura(33254));
        f.advance(10000);assert(f.aura(33254)->remainingMs==1785000);
        // Stood up before 10 s: no Well Fed.
        Fixture g(spells,60);g.p.inventory={{kClefthoofRibs,1}};
        g.mustUse(kClefthoofRibs);g.advance(9000);assert(g.stand(0));g.advance(2000);assert(!g.aura(33254));
        // Two foods: SPELL_SPECIFIC_FOOD, the second replaces the first.
        Fixture h(spells,60);h.p.inventory={{kToughJerky,1},{kClefthoofRibs,1}};
        h.mustUse(kToughJerky);h.advance(1000);h.mustUse(kClefthoofRibs);assert(!h.aura(433)&&h.aura(33253)&&h.p.standState==1);
        std::cout<<"PASS Well Fed: after 10 s of eating (+20 stamina, +20 spirit, 30 min), refreshed at 20 s, kept after standing; "
                   "none when standing before 10 s; a second food replaces the first\n";
    }
    // --- a sitting character in combat -----------------------------------------------------------------
    {
        Fixture f(spells,20);
        f.p.maxHealth=f.p.health=1000000;
        auto npc=rewardNpc(10);npc.x=f.p.x+1.f;npc.health=npc.maxHealth=100000;npc.level=20;npc.targetGuid=f.p.guid;
        for(auto& e:npc.threat)e={};npc.threat[0]={f.p.guid,1000};f.game.setRemoteNpcs({npc});
        assert(f.stand(1));
        unsigned crits=0,misses=0,others=0;f.fresh();
        for(int k=0;k<200;++k){f.advance(100);for(const auto& e:f.fresh())if(e.kind==LocalCombatEventKind::NpcMelee&&e.target==f.p.guid) {
            if(e.outcome==LocalMeleeOutcome::Critical)++crits;else if(e.outcome==LocalMeleeOutcome::Miss)++misses;else ++others;}}
        assert(crits>=5&&!others&&f.p.standState==1);
        std::cout<<"PASS seated in combat: "<<crits<<" creature swings, every one that did not miss ("<<misses
                 <<" missed) a critical; the swings leave the character seated\n";
    }
    // --- a hostile spell and a stun stand the character up ---------------------------------------------
    {
        LocalSpellDefinition bolt;bolt.id=900001;bolt.name="Creature bolt";bolt.npcOnly=true;bolt.clientSpell=true;bolt.schoolMask=4;
        bolt.castTimeMs=1000;bolt.damage=1;bolt.range=30;
        auto withBolt=spells;withBolt.push_back(bolt);
        Fixture f(withBolt,20);
        f.p.inventory={{kToughJerky,2}};f.mustUse(kToughJerky);
        auto npc=rewardNpc(10);npc.x=f.p.x+10.f;npc.health=npc.maxHealth=100000;npc.level=20;
        npc.npcCastingSpellId=bolt.id;npc.npcCastRemainingMs=100;npc.npcCastTargetGuid=f.p.guid;npc.npcSpellLaunched=false;
        f.game.setRemoteNpcs({npc});
        for(int k=0;k<8&&f.p.standState;++k)f.advance(100);
        assert(!f.p.standState&&!f.aura(433));
        Fixture g(spells,20);
        g.p.inventory={{kToughJerky,1}};g.mustUse(kToughJerky);
        LocalHealingAuraView stun;stun.spellId=900002;stun.remainingMs=5000;stun.durationMs=5000;stun.controlKind=1;
        g.p.harmfulAuras.push_back(stun);g.advance(250);
        assert(!g.p.standState&&!g.aura(433));
        std::cout<<"PASS hostile spell and stun: a creature's bolt (hit or missed) and a stun (Unit::SetStunned) stand the "
                   "eating character up and end the food\n";
    }
    // --- the login and the wire ------------------------------------------------------------------------
    {
        Fixture f(spells,20);
        f.p.inventory={{kToughJerky,1}};f.mustUse(kToughJerky);
        auto saved=f.p;
        f.game.initializePlayer(saved,false);
        assert(!saved.standState&&std::none_of(saved.statAuras.begin(),saved.statAuras.end(),[](const auto& a){return a.spellId==433;}));
        // (3.71's flask on a dead character: the reference loads it, Unit::_CreateAura while PlayerLoading.)
        auto dead=f.p;dead.statAuras={LocalStatAura{17626,600000,dead.mapId,dead.instanceId,dead.guid}};dead.dead=true;dead.health=0;
        f.game.initializePlayer(dead,false);
        assert(dead.statAuras.size()==1&&dead.statAuras[0].spellId==17626&&dead.statAuras[0].remainingMs==600000);
        // LAN119: the stand state in the network vitals.
        f.p.standState=3;Writer w;writeNetworkVitals(w,f.p);
        LocalRealmPlayer copy;Reader r(w.bytes.data(),w.bytes.size());readNetworkVitals(r,copy);
        assert(r.valid&&r.done()&&copy.standState==3);
        const auto offsets=localNetworkVitalsTestOffsets(f.p,w.bytes);
        auto bad=w.bytes;bad[offsets.stand]=2;Reader rb(bad.data(),bad.size());LocalRealmPlayer other;readNetworkVitals(rb,other);assert(!rb.valid);
        static_assert(lan::GameplayVersion>=230); /* 4.1669 */ // 4.970 liquid aura movement bits; vitals layout unchanged.
        std::cout<<"PASS login and LAN119: a loaded character stands and loses its food, a dead one keeps its flask; the network "
                   "vitals carry the stand state (sleep 3 round-trips, a chair state is refused)\n";
    }
    std::cout<<"ALL FOOD AND DRINK TESTS PASSED\n";
}
