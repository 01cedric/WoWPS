// 3.43 AURA_STATE_DEFENSE and Revenge (Unit::ProcSkillsAndReactives,
// Spell::CheckCast's CasterAuraState, the state spent after the cast,
// Unit::UpdateReactives), and Cleave's chain from the caster
// (Spell::SearchChainTargets for a MELEE class spell, one hit result and one
// weapon roll per target).
#include "local_group_rewards_fixture.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;

namespace {
constexpr uint32_t kRevenge[]={6572,6574,7379,11600,11601,25288,25269,30357,57823};
constexpr uint32_t kCleave[]={845,7369,11608,11609,20569,25231,47519,47520};
constexpr uint32_t kDefensiveStance=71;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::vector<LocalRealmNpc> npcs;std::string message;uint64_t seen=0;
    Fixture(const std::vector<LocalSpellDefinition>& decoded,const std::vector<std::pair<float,float>>& places) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        LocalItemDefinition weapon;weapon.id=25;weapon.inventoryType=21;weapon.name="Worn Shortsword";weapon.stack=1;c->items.push_back(weapon);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& d:decoded){c->spells.push_back(d);p.knownSpells.push_back(d.id);}
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=1;p.level=80;p.resourceType=LocalResourceType::Rage;p.mana=p.maxMana=100;p.health=p.maxHealth=100000;
        p.inventory={{25,1}};p.equipment[15]=25;p.orientation=0; // facing +x
        uint64_t guid=10;
        for(const auto& [x,y]:places){auto n=rewardNpc(guid++);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=x;n.y=n.homeY=y;n.attackTimer=1000;npcs.push_back(n);}
        game.setRemoteNpcs(npcs);
        advance(10);
    }
    bool run(LocalAction action,uint64_t target,uint32_t id=0){return game.execute(p,{action,target,id},{&p},message);}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    std::vector<LocalCombatEvent> events(){std::vector<LocalCombatEvent> r;for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);if(!r.empty())seen=r.back().sequence;return r;}
};
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","SpellRuneCost","SpellRadius"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    for(const auto id:kRevenge) {
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<"Revenge "<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        assert(d->casterAuraState==1&&d->sourceDamageClass==2&&d->requiredForms==(1ull<<17));
    }
    for(const auto id:kCleave) {
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<"Cleave "<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        assert(d->nextSwing&&d->chainTargets==2&&d->chainFromCaster&&d->chainRadius==10.f&&d->chainMultiplierPermille==1000);
    }
    std::cout<<"PASS decoder: 9 Revenge ranks (CasterAuraState DEFENSE, Defensive Stance), 8 Cleave ranks (two targets from the caster)\n";

    // --- the reactive state ------------------------------------------------------
    {
        LocalRealmPlayer p;p.classId=1;
        localPlayerReactiveDefense(p,LocalMeleeOutcome::Hit,false);assert(!p.defenseStateMs);
        localPlayerReactiveDefense(p,LocalMeleeOutcome::Dodge,false);assert(p.defenseStateMs==5000);
        p.defenseStateMs=0;localPlayerReactiveDefense(p,LocalMeleeOutcome::Parry,false);assert(p.defenseStateMs==5000);
        p.defenseStateMs=0;localPlayerReactiveDefense(p,LocalMeleeOutcome::Hit,true);assert(p.defenseStateMs==5000);  // a partial block
        p.defenseStateMs=0;p.classId=4;localPlayerReactiveDefense(p,LocalMeleeOutcome::Dodge,false);assert(!p.defenseStateMs); // Riposte's rogue
        p.classId=3;localPlayerReactiveDefense(p,LocalMeleeOutcome::Parry,false);assert(!p.defenseStateMs);                 // the hunter's parry state
        localPlayerReactiveDefense(p,LocalMeleeOutcome::Block,false);assert(p.defenseStateMs==5000);
        std::cout<<"PASS reactive state: dodge, parry and block (partial too) start 5 s; a rogue's dodge and a hunter's parry do not\n";
    }
    const auto revenge=*find(57823),cleave=*find(47520);
    // --- Revenge: refused without the state, spends it ------------------------------
    {
        Fixture f({revenge},{{1.f,0.f}});f.p.formSpellId=kDefensiveStance;
        const auto target=f.npcs[0].guid;
        assert(!f.run(LocalAction::CastSpell,target,57823)&&f.message=="You can't do that yet");
        f.p.defenseStateMs=5000;f.p.mana=100;
        if(!f.run(LocalAction::CastSpell,target,57823)){std::cerr<<f.message<<"\n";std::abort();}
        assert(!f.p.defenseStateMs);
        f.p.globalCooldownMs=0;f.p.cooldowns.clear();f.p.mana=100;
        assert(!f.run(LocalAction::CastSpell,target,57823)&&f.message=="You can't do that yet");
        f.p.defenseStateMs=5000;f.advance(4990);assert(f.p.defenseStateMs==10);f.advance(10);assert(!f.p.defenseStateMs);
        std::cout<<"PASS Revenge: SPELL_FAILED_CASTER_AURASTATE without the state, spent by the cast, 5 s of Unit::UpdateReactives\n";
    }
    // --- the state from the creature's swings ------------------------------------------
    {
        Fixture f({},{{1.f,0.f}});
        auto npc=f.npcs[0];npc.targetGuid=f.p.guid;npc.threat[0]={f.p.guid,1000};
        unsigned avoided=0;
        for(unsigned swing=0;swing<400&&!avoided;++swing) {
            npc.attackTimer=0;f.game.setRemoteNpcs({npc});f.p.defenseStateMs=0;f.p.health=f.p.maxHealth;f.advance(10);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::NpcMelee&&e.target==f.p.guid&&
                (e.outcome==LocalMeleeOutcome::Dodge||e.outcome==LocalMeleeOutcome::Parry||e.outcome==LocalMeleeOutcome::Block)) {
                ++avoided;assert(f.p.defenseStateMs>4900&&f.p.defenseStateMs<=5000);
            }
        }
        assert(avoided);
        std::cout<<"PASS the creature's swing: an avoided or blocked swing sets the state\n";
    }
    // --- Cleave: the nearest enemy in front within 10 yd, its own roll ------------------
    {
        // Explicit target in front; the second nearest in front at 4 yd; one closer but
        // behind; one in front but 20 yd away.
        Fixture f({cleave},{{1.f,0.f},{4.f,1.f},{-2.f,0.f},{20.f,0.f}});
        f.p.knownSpells.push_back(47520);
        unsigned bothHit=0,secondAlone=0,wrong=0;
        for(unsigned iteration=0;iteration<300;++iteration) {
            f.p.mana=100;f.p.globalCooldownMs=0;
            assert(f.run(LocalAction::CastSpell,f.npcs[0].guid,47520));
            f.events();f.p.attackTimer=0;f.advance(10);
            bool first=false,second=false;
            for(const auto& e:f.events()) {
                if(e.kind!=LocalCombatEventKind::SpellDamage||e.spell!=47520)continue;
                if(e.target==f.npcs[2].guid||e.target==f.npcs[3].guid)++wrong;
                if(e.target==f.npcs[0].guid)first=!localMeleeAvoided(e.outcome)&&e.effective;
                if(e.target==f.npcs[1].guid)second=!localMeleeAvoided(e.outcome)&&e.effective;
            }
            bothHit+=first&&second;secondAlone+=!first&&second;
        }
        assert(!wrong&&bothHit&&secondAlone);
        std::cout<<"PASS Cleave: "<<bothHit<<" swings hit both, "<<secondAlone
                 <<" hit only the second target (its own hit result); the enemy behind and the one 20 yd away never\n";
    }
    std::cout<<"ALL REVENGE AND CLEAVE TESTS PASSED\n";
}
