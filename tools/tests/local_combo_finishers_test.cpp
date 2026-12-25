// 3.52 the character finishers whose aura lasts by the points it spends -
// Unit::CalcSpellDuration (min + (max - min) x points / 5) under
// Aura::CalcMaxDuration - and SPELL_EFFECT_THREAT at the hostile target:
// Rupture 1-9 (its bleed, spell_rog_rupture's attack power share per point
// count), Kidney Shot 1-2 (the stun), Maim 1-2 (a weapon strike with points
// and the stun, cat form), Feint 1-7 and Cower 1-6 (Spell::EffectThreat:
// CalcValue added with ignoreModifiers, ThreatReference::AddThreat's floor at 0).
#include "local_group_rewards_fixture.hpp"
#include "game/local_combo.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_talents.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kRupture[]={1943,8639,8640,11273,11274,11275,26867,48671,48672};
constexpr uint32_t kKidney[]={408,8643};
constexpr uint32_t kMaim[]={22570,49802};
constexpr uint32_t kFeint[]={1966,6768,8637,11303,25302,27448,48658};
constexpr uint32_t kCower[]={8998,9000,9892,31709,27004,48575};

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;unsigned avoided=0;
    std::vector<LocalRealmPlayer*> all(){return {&p};}
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId,uint8_t level) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].health=1000000;c->npcs[0].level=level;
        // Rupture and Kidney Shot ask for a melee weapon (EquippedItemClass 2).
        LocalItemDefinition weapon;weapon.id=25;weapon.inventoryType=21;weapon.name="Worn Shortsword";weapon.stack=1;c->items.push_back(weapon);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);game.seedGameObjectRandom(352);
        p.classId=classId;p.race=classId==4?1:4;p.level=level;p.maxHealth=p.health=100000;
        p.resourceType=LocalResourceType::Energy;p.maxMana=p.mana=100;
        if(classId==11)p.formSpellId=768;
        else {p.inventory={{25,1}};p.equipment[15]=25;}
        for(const auto& d:spells)p.knownSpells.push_back(d.id);
        auto n=rewardNpc(10);n.health=n.maxHealth=1000000;n.level=level;n.x=2;n.orientation=float(M_PI);
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    void points(uint8_t count) {
        p.comboPoints=count;p.comboTarget=npc().guid;p.comboTargetEpoch=npc().combatEpoch;p.comboPositionRevision=p.positionRevision;
    }
    // A melee finisher can be dodged, parried or missed: cast until one lands.
    void land(uint32_t id,uint8_t count) {
        for(unsigned attempt=0;attempt<200;++attempt) {
            if(count)points(count);
            p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
            if(!game.execute(p,{LocalAction::CastSpell,npc().guid,id},all(),message)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}
            if(message.empty()||message=="Spell cast"||message.find("avoided")==std::string::npos&&message.find("missed")==std::string::npos&&message!="Immune")return;
            ++avoided; // a missed attempt engages at the ledger's least amount (1 thousandth)
        }
        std::cerr<<id<<" never landed\n";std::abort();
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
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly){
            if(!d.unsupportedReason.empty()){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";std::abort();}return d;}
        std::cerr<<id<<" absent\n";std::abort();
    };
    const auto refused=[&](uint32_t id){for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return !d.unsupportedReason.empty();return true;};
    // --- the decoder ------------------------------------------------------------------
    {
        const uint32_t ruptureBase[]={8,12,18,27,37,60,70,107,127};const float rupturePer[]={2,3,4,5,7,8,11,15,18};
        for(size_t i=0;i<std::size(kRupture);++i){const auto& d=admitted(kRupture[i]);
            assert(d.comboProfile==uint8_t(LocalComboProfile::Rupture)&&d.comboFinisher&&!d.comboGain&&d.periodicDamage==ruptureBase[i]&&
                   d.periodicPerCombo==rupturePer[i]&&d.periodicIntervalMs==2000&&d.durationMs==6000&&d.durationMaxMs==16000&&
                   d.periodicIgnoresArmor&&!d.damage&&!d.controlProfile&&d.allowableClasses==8u);}
        for(size_t i=0;i<std::size(kKidney);++i){const auto& d=admitted(kKidney[i]);
            assert(d.comboProfile==uint8_t(LocalComboProfile::KidneyShot)&&d.comboFinisher&&d.controlProfile==1&&d.controlEffectSlot==0&&
                   d.durationMs==(i?1000u:0u)&&d.durationMaxMs==(i?6000u:5000u)&&!d.damage&&!d.periodicDamage);}
        const float maimPer[]={84,158};const uint32_t maimBase[]={45,66};
        for(size_t i=0;i<std::size(kMaim);++i){const auto& d=admitted(kMaim[i]);
            assert(d.comboProfile==uint8_t(LocalComboProfile::Maim)&&d.comboFinisher&&d.weaponDamage&&!d.normalizedWeapon&&
                   d.damage==maimBase[i]&&d.directPerCombo==maimPer[i]&&d.controlProfile==1&&d.controlEffectSlot==1&&
                   d.durationMs==0&&d.durationMaxMs==5000&&d.allowableClasses==(1u<<10));}
        for(const auto id:kFeint){const auto& d=admitted(id);assert(d.threatEffect&&d.threatAmount<0&&d.threatPerLevel==-1.f&&!d.damage&&!d.comboProfile);}
        for(const auto id:kCower){const auto& d=admitted(id);assert(d.threatEffect&&d.threatAmount<0&&d.threatPerLevel==-1.f&&d.requiredForms==1u);}
        assert(admitted(1966).threatAmount==-150&&admitted(8998).threatAmount==-240&&admitted(48658).threatAmount==-1765&&admitted(48575).threatAmount==-3474);
        assert(refused(48659)); // Feint 8's MOD_AOE_DAMAGE_AVOIDANCE is not admitted
        // Rip keeps its fixed 12 s: minimum and maximum agree.
        assert(admitted(49800).durationMs==12000&&admitted(49800).durationMaxMs==12000);
        std::cout<<"PASS decoder: Rupture 1-9 (bleed 8-127 a tick, 2-18 per point, 6-16 s), Kidney Shot 1-2 (0-5 / 1-6 s), Maim 1-2 (weapon strike "
                   "+84 / +158 per point, the stun in the second effect), Feint 1-7 and Cower 1-6 (threat reductions); Feint 8 refused\n";
    }
    // --- Unit::CalcSpellDuration ----------------------------------------------------------------
    {
        Fixture f({admitted(48672),admitted(408),admitted(8643),admitted(49802),admitted(49800)},4,80);
        const auto duration=[&](uint32_t id,uint8_t points){return localSpellDuration(f.p,*f.c,*f.c->spell(id),points);};
        for(uint8_t k=1;k<=5;++k) {
            assert(duration(48672,k)==6000u+2000u*k);
            assert(duration(408,k)==1000u*k&&duration(8643,k)==1000u+1000u*k&&duration(49802,k)==1000u*k);
            assert(duration(49800,k)==12000);
        }
        assert(duration(48672,0)==6000&&duration(408,0)==0);
        std::cout<<"PASS CalcSpellDuration: Rupture 8-16 s, Kidney Shot 1-5 / 2-6 s, Maim 1-5 s by 1-5 points; Rip stays 12 s\n";
    }
    // --- Rupture at the creature -------------------------------------------------------------------
    {
        Fixture f({admitted(48672)},4,80);
        const auto ap=localMeleeStats(f.p,*f.c).attackPower;
        for(uint8_t k:{uint8_t(1),uint8_t(5)}) {
            f.game.setRemoteNpcs({f.game.npcs()[0]});
            const auto before=f.game.combatEvents().empty()?0:f.game.combatEvents().back().sequence;
            f.land(48672,k);
            assert(!f.p.comboPoints);
            // spell_rog_rupture: (m1 + b1 x points) + trunc(AP x its share); a bleed, so no armor.
            constexpr double share[6]={0,.015,.024,.03,.03428571,.0375};
            const uint32_t expected=127+18*k+uint32_t(std::trunc(double(ap)*share[k]));
            unsigned ticks=0;
            for(unsigned step=0;step<100;++step)f.game.tick(.2f,f.all());
            for(const auto& e:f.game.combatEvents())if(e.sequence>before&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==48672) {
                ++ticks;if(e.outcome!=LocalMeleeOutcome::Critical)assert(e.attempted==expected);
            }
            if(ticks!=3u+k){std::cerr<<"ticks "<<ticks<<" at "<<int(k)<<"\n";std::abort();} // 6 + 2 x points seconds, one tick in 2
            for(unsigned step=0;step<60;++step)f.game.tick(.2f,f.all());
        }
        std::cout<<"PASS Rupture: "<<int(127+18+std::trunc(double(ap)*.015))<<" a tick for 8 s at 1 point, "
                   <<int(127+90+std::trunc(double(ap)*.0375))<<" for 16 s at 5 points ("<<int(ap)<<" attack power), the points spent\n";
    }
    // --- Kidney Shot ---------------------------------------------------------------------------------
    {
        Fixture f({admitted(8643)},4,80);
        f.land(8643,3);
        const auto& n=f.npc();
        assert(n.controls.size()==1&&n.controls[0].spellId==8643&&n.controls[0].remainingMs==4000&&
               n.controls[0].kind==uint8_t(LocalNpcControlKind::Stun)&&!f.p.comboPoints);
        std::cout<<"PASS Kidney Shot: 3 points stun the creature 4 s (1 + (6 - 1) x 3 / 5) and are spent\n";
    }
    // --- Maim --------------------------------------------------------------------------------------------
    {
        Fixture f({admitted(49802)},11,80);
        f.land(49802,4);
        const auto& n=f.npc();
        assert(n.health<n.maxHealth&&!f.p.comboPoints);
        assert(n.controls.size()==1&&n.controls[0].spellId==49802&&n.controls[0].remainingMs==4000);
        Fixture human({admitted(49802)},11,80);human.p.formSpellId=0;human.points(3);human.p.globalCooldownMs=0;
        assert(!human.game.execute(human.p,{LocalAction::CastSpell,human.npc().guid,49802},human.all(),human.message));
        std::cout<<"PASS Maim: a weapon strike with its points and a 4 s stun at 4 points in cat form; refused outside it\n";
    }
    // --- Feint and Cower ------------------------------------------------------------------------------
    {
        Fixture f({admitted(1966)},4,20);
        auto n=f.npc();n.threat[0]={f.p.guid,200000};n.targetGuid=f.p.guid;f.game.setRemoteNpcs({n});
        f.land(1966,0);
        // Spell::_handle_immediate_phase: HandleThreatSpells' SpellLevel (16) first,
        // then EffectThreat's -150 - (20 - 16) x 1 = -154: 200 + 16 - 154 = 62.
        assert(f.npc().threat[0].guid==f.p.guid&&f.npc().threat[0].amount==62000+f.avoided);
        f.land(1966,0);
        assert(f.npc().threat[0].guid==f.p.guid&&f.npc().threat[0].amount==0);
        Fixture g({admitted(1966)},4,30);
        g.land(1966,0);
        // A creature that held no threat enters combat at zero (the level clamps at 26: -160).
        assert(g.npc().threat[0].guid==g.p.guid&&g.npc().threat[0].amount==0);
        Fixture cat({admitted(8998)},11,40);
        auto m=cat.npc();m.threat[0]={cat.p.guid,1000000};cat.game.setRemoteNpcs({m});
        cat.land(8998,0);
        assert(cat.npc().threat[0].amount==1000000+28000-250000+cat.avoided); // +28, then -240 - (38 - 28) x 1 at level 40
        std::cout<<"PASS Feint and Cower: 200 threat + 16 initial - 154 at level 20 (62 left), then floored at 0; a new creature enters "
                   "combat at 0; Cower 1 takes 250 at level 40 (its MaxLevel 38) after its 28 initial\n";
    }
    std::cout<<"ALL COMBO FINISHER TESTS PASSED\n";
}
