// 3.54 a character's taunts and hostile auras on creatures, and the creature
// combat data they read. Taunt, Growl and Hand of Reckoning (Spell::EffectTaunt:
// ThreatManager::MatchUnitThreatToHighestThreat, Hand of Reckoning's 67485
// when the victim is someone else) and Challenging Shout / Roar give their
// caster the taunt state (SPELL_AURA_MOD_TAUNT, ThreatManager::TauntUpdate),
// which ReselectVictim prefers over any threat. Demoralizing Shout / Roar
// (SPELL_AURA_MOD_ATTACK_POWER, SPELL_GROUP_STACK_RULE_EXCLUSIVE_HIGHEST) lower
// a creature's attack power, which Creature::CalculateMinMaxDamage turns into
// damage through its DamageModifier and Unit::GetTotalAttackPowerValue floors
// at zero; Thunder Clap's SPELL_AURA_MOD_MELEE_HASTE lengthens its swing. The
// creature_immunities Effects / Auras (IMMUNITY_EFFECT / IMMUNITY_STATE) and
// ImmuneAoE come from the catalog (patch_creature_combat_catalog.py).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_creature_combat.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_world_catalog.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kDemoShout[]={1160,6190,11554,11555,11556,25202,25203,47437};
constexpr int32_t kDemoShoutBase[]={-35,-55,-70,-105,-140,-220,-300,-410};
constexpr uint32_t kDemoRoar[]={99,1735,9490,9747,9898,26998,48559,48560};
constexpr int32_t kDemoRoarBase[]={-31,-51,-68,-103,-138,-220,-299,-408};
constexpr uint32_t kThunderClap[]={6343,8198,8204,8205,11580,11581,25264,47501,47502};

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(size_t i=0){return party[i];}
    // `classes` are the characters (the first casts); `npcX` the creatures on the x axis.
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<uint8_t>& classes,const std::vector<float>& npcX,
            uint32_t npcDamage=0,uint32_t attackPower=0,float damageModifier=1.f) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=npcDamage;def.attackPower=attackPower;def.damageModifier=damageModifier;
        LocalNpcDefinition immune=def;immune.id=51;immune.name="Immune enemy";c->npcs.push_back(immune);
        game.useContent(c);game.seedGameObjectRandom(354);
        uint64_t guid=1;
        for(const auto classId:classes) {
            auto m=rewardPlayer(guid);m.classId=classId;m.race=classId==11?4:1;m.level=80;m.y=float(guid-1)*.5f;++guid;
            m.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=std::max<uint32_t>(pools.health,1000000);
            if(classId==1){m.maxMana=m.mana=1000;}else m.maxMana=m.mana=std::max<uint32_t>(pools.mana,100000);
            for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
            party.push_back(m);
        }
        std::vector<LocalRealmNpc> npcs;uint64_t npcGuid=10;
        for(const auto x:npcX) {
            auto n=rewardNpc(npcGuid++);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=x;n.orientation=x>0?float(M_PI):0.f;npcs.push_back(n);
        }
        game.setRemoteNpcs(npcs);
    }
    LocalRealmNpc& npc(size_t i){return const_cast<LocalRealmNpc&>(game.npcs()[i]);}
    bool cast(size_t who,uint32_t id,uint64_t target) {
        auto& m=p(who);m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.mana=m.maxMana;
        return game.execute(m,{LocalAction::CastSpell,target,id},all(),message);
    }
    void mustCast(size_t who,uint32_t id,uint64_t target){if(!cast(who,id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
    const LocalNpcBuff* buff(size_t i,uint32_t spell){for(const auto& b:game.npcs()[i].npcBuffs)if(b.spellId==spell)return &b;return nullptr;}
    uint64_t threat(size_t i,uint64_t guid){for(const auto& e:game.npcs()[i].threat)if(e.guid==guid)return e.amount;return 0;}
    // The creature's victim: a character with threat on it the swing goes to.
    void engage(size_t i,uint64_t guid,uint64_t thousandths) {
        auto n=game.npcs();for(auto& e:n[i].threat)e={};n[i].threat[0]={guid,thousandths};n[i].targetGuid=guid;game.setRemoteNpcs(n);
    }
};
}

int main(int argc,char** argv) {
    assert(argc==3);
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
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    // --- the decoder ------------------------------------------------------------------
    {
        for(size_t i=0;i<std::size(kDemoShout);++i){const auto& d=admitted(kDemoShout[i]);
            assert(d.debuffAttackPower==kDemoShoutBase[i]&&d.debuffAttackPowerPerLevel==-1.f&&d.debuffAttackPowerSlot==0&&!d.damage&&
                   d.areaKind==1&&d.areaRadius==10.f&&d.durationMs==30000&&!d.tauntProfile);}
        for(size_t i=0;i<std::size(kDemoRoar);++i){const auto& d=admitted(kDemoRoar[i]);
            assert(d.debuffAttackPower==kDemoRoarBase[i]&&d.debuffAttackPowerPerLevel==-1.f&&d.areaKind==1&&d.areaRadius==10.f&&d.durationMs==30000);}
        for(const auto id:kThunderClap){const auto& d=admitted(id);
            assert(d.debuffMeleeHastePct==-10&&d.debuffHasteSlot==1&&d.damage&&d.directEffectSlot==0&&d.areaKind==1&&d.areaRadius==8.f&&d.sourceDamageClass==3);}
        for(const auto id:{1161u,5209u}){const auto& d=admitted(id);assert(d.tauntProfile==2&&d.areaKind==1&&d.areaRadius==10.f&&d.durationMs==6000&&!d.damage);}
        for(const auto id:{355u,6795u,62124u}){const auto& d=admitted(id);assert(d.tauntProfile==1&&!d.areaKind&&d.durationMs==3000&&d.range==30.f);}
        assert(admitted(62124).tauntDamageSpell==67485&&admitted(355).tauntDamageSpell==0);
        const auto& reckoning=admitted(67485);assert(reckoning.triggeredOnly&&reckoning.damage==1&&reckoning.directEffectSlot==0);
        // The talents that reach them: Improved Demoralizing Shout (ALL_EFFECTS),
        // Improved Thunder Clap (cost, damage, EFFECT2).
        for(const auto id:{12324u,12876u,12877u,12878u,12879u,12287u,12665u,12666u})(void)admitted(id);
        std::cout<<"PASS decoder: Demoralizing Shout 1-8 and Roar 1-8 (-1 per level), Thunder Clap 1-9 (-10 % swing), Challenging Shout / Roar,"
                   " Taunt, Growl, Hand of Reckoning with 67485, Improved Demoralizing Shout and Improved Thunder Clap\n";
    }
    // --- the creature combat fields -------------------------------------------------------
    {
        LocalNpcDefinition n;
        localReadCreatureCombat(nlohmann::json::parse(R"({"attackPower":268,"damageModifier":25.0,"immuneEffects":[114],"immuneAuras":[11],"immuneAoE":true})"),n);
        assert(n.attackPower==268&&n.damageModifier==25.f&&n.immuneEffects.test(114)&&n.immuneEffects.count()==1&&n.immuneAuras.test(11)&&n.immuneAoE);
        localReadCreatureCombat(nlohmann::json::parse("{}"),n);
        assert(!n.attackPower&&n.damageModifier==1.f&&n.immuneEffects.none()&&n.immuneAuras.none()&&!n.immuneAoE);
        for(const auto* bad:{R"({"attackPower":-1})",R"({"damageModifier":-2})",R"({"immuneEffects":[165]})",R"({"immuneAuras":[0]})",R"({"immuneAoE":1})",R"({"immuneEffects":[]})"}) {
            bool threw=false;try{localReadCreatureCombat(nlohmann::json::parse(bad),n);}catch(const std::runtime_error&){threw=true;}assert(threw);
        }
        LocalWorldCatalog catalog;std::string error;assert(catalog.load(argv[2],error));
        LocalNpcDefinition broodlord,spirit,vermin;
        assert(catalog.npc(12017,broodlord,error)&&catalog.npc(18703,spirit,error)&&catalog.npc(6,vermin,error));
        assert(broodlord.attackPower==268&&broodlord.damageModifier==25.f&&broodlord.immuneEffects.test(114)&&broodlord.immuneAuras.test(11)&&!broodlord.immuneAoE);
        assert(spirit.immuneAoE&&vermin.attackPower==9&&vermin.damageModifier==1.f&&vermin.immuneEffects.none());
        std::cout<<"PASS creature combat data: base attack power, DamageModifier, Effects / Auras / ImmuneAoE (Broodlord Lashlayer "
                   "taunt-immune, Sethekk Spirit AoE-immune) from the catalog\n";
    }
    const auto demoShout=admitted(47437);
    // --- Demoralizing Shout: the enemies within 10 yd, the amount, the threat -------------------
    {
        Fixture f({demoShout},{1},{4.f,-6.f,25.f});
        for(unsigned tries=0;tries<30&&!(f.buff(0,47437)&&f.buff(1,47437));++tries)f.mustCast(0,47437,0);
        const auto* a=f.buff(0,47437);const auto* b=f.buff(1,47437);
        // CalcValue: -410 with the one die, -1 x (80 - 79) for the level.
        assert(a&&b&&a->attackPower==-411&&b->attackPower==-411&&a->remainingMs==30000&&a->casterGuid==1&&!f.buff(2,47437));
        assert(f.npc(0).targetGuid==1&&f.npc(1).targetGuid==1&&!f.npc(2).targetGuid&&f.threat(0,1)&&f.threat(1,1));
        std::cout<<"PASS Demoralizing Shout: -411 attack power on the two enemies within 10 yd (not the one at 25 yd), each engaged\n";
    }
    // --- the attack power change in the creature's damage ------------------------------------
    {
        const auto swing=[&](bool shout,uint32_t attackPower,float modifier){
            Fixture f({demoShout},{1},{2.f},1000,attackPower,modifier);
            if(shout)for(unsigned tries=0;tries<30&&!f.buff(0,47437);++tries)f.mustCast(0,47437,0);
            f.engage(0,1,1000000);f.fresh();
            for(unsigned k=0;k<200;++k){f.run(.1f);for(const auto& e:f.fresh())if(e.kind==LocalCombatEventKind::NpcMelee&&e.outcome==LocalMeleeOutcome::Hit)return double(e.attempted);}
            std::abort();
        };
        // (-411 / 14) x 2.0 x 2.0 = -117 of 1000; the floor: 100 attack power
        // loses 100, (-100 / 14) x 2.0 = -14.
        const double full=swing(false,1000,2.f),reduced=swing(true,1000,2.f),floored=swing(true,100,1.f),plain=swing(false,100,1.f);
        assert(std::abs(reduced/full-.883)<.003&&std::abs(floored/plain-.986)<.003);
        std::cout<<"PASS attack power: Demoralizing Shout takes "<<full-reduced<<" of "<<full<<" (DamageModifier 2.0) and, floored at zero, "
                 <<plain-floored<<" of "<<plain<<" from a creature with 100 attack power\n";
    }
    // --- EXCLUSIVE_HIGHEST: the weaker rank from another warrior bounces --------------------------
    {
        Fixture f({demoShout,admitted(1160)},{1,1},{3.f});
        for(unsigned tries=0;tries<30&&!f.buff(0,1160);++tries)f.mustCast(1,1160,0);
        // Rank 1 at level 80: -35 and -1 x (24 - 14), the maximum level's.
        assert(f.buff(0,1160)&&f.buff(0,1160)->attackPower==-45);
        for(unsigned tries=0;tries<30&&!f.buff(0,47437);++tries)f.mustCast(0,47437,0);
        assert(f.buff(0,47437)&&!f.buff(0,1160)); // the stronger replaces the weaker
        f.mustCast(1,1160,0);f.mustCast(1,1160,0);f.mustCast(1,1160,0);
        assert(f.buff(0,47437)&&!f.buff(0,1160)); // the weaker never stays
        f.run(10.f);const auto left=f.buff(0,47437)->remainingMs;f.mustCast(0,47437,0);
        assert(left<=20000&&(f.buff(0,47437)->remainingMs==30000||f.buff(0,47437)->remainingMs==left));
        std::cout<<"PASS spell group 1062: Demoralizing Shout 8 replaces another warrior's rank 1 (-45), whose recast bounces; a recast refreshes\n";
    }
    // --- Thunder Clap: the damage, the 10 % longer swing, Improved Thunder Clap -----------------------
    {
        for(const uint8_t rank:{uint8_t(0),uint8_t(3)}) {
            std::vector<LocalSpellDefinition> spells{admitted(47502),admitted(2457)};
            if(rank)spells.push_back(admitted(12666));
            Fixture f(spells,{1},{3.f},100);
            f.mustCast(0,2457,0); // Battle Stance
            if(rank)f.p().talents={{admitted(12666).talentId,rank}};
            f.engage(0,1,1000000);f.fresh();
            bool damaged=false;
            for(unsigned tries=0;tries<30&&!f.buff(0,47502);++tries){f.mustCast(0,47502,0);
                for(const auto& e:f.fresh())if(e.spell==47502&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted)damaged=true;}
            const auto* b=f.buff(0,47502);
            const int32_t expected=rank?-20:-10; // EFFECT2 +100 % at rank 3
            assert(b&&b->hastePct==expected&&b->sameEffectGroup==1059&&damaged);
            std::vector<float> swings;float now=0;
            for(unsigned k=0;k<120;++k){f.run(.1f);now+=.1f;for(const auto& e:f.fresh())if(e.kind==LocalCombatEventKind::NpcMelee&&e.source==f.npc(0).guid)swings.push_back(now);}
            assert(swings.size()>=3);
            const float period=2.f*(100.f-float(expected))/100.f;
            for(size_t k=2;k<swings.size();++k)assert(std::abs(swings[k]-swings[k-1]-period)<.15f);
            std::cout<<"PASS Thunder Clap"<<(rank?" with Improved Thunder Clap 3":"")<<": damage and "<<expected<<" % swing speed, one swing every "<<period<<" s\n";
        }
    }
    // --- Taunt: the threat match, the taunt state, its end; template immunity ------------------------
    {
        Fixture f({admitted(355),admitted(71)},{1,1},{4.f});
        f.mustCast(0,71,0); // Defensive Stance
        f.engage(0,2,5000000);
        for(unsigned tries=0;tries<30&&f.npc(0).taunts.empty();++tries)f.mustCast(0,355,f.npc(0).guid);
        assert(f.npc(0).targetGuid==1&&f.threat(0,1)==5000000&&f.npc(0).taunts.size()==1&&f.npc(0).taunts[0].remainingMs==3000);
        // The other warrior's threat climbs past the taunter's; the taunt holds.
        auto n=f.game.npcs();for(auto& e:n[0].threat)if(e.guid==2)e.amount=9000000;f.game.setRemoteNpcs(n);
        f.run(2.f);assert(f.npc(0).targetGuid==1);
        f.run(1.5f);assert(f.npc(0).taunts.empty()&&f.npc(0).targetGuid==2);
        // A creature immune to both effects: the taunt is an immune miss.
        Fixture g({admitted(355),admitted(71)},{1,1},{4.f});
        g.mustCast(0,71,0);
        auto m=g.game.npcs();m[0].entry=51;g.game.setRemoteNpcs(m);
        for(auto& d:g.c->npcs)if(d.id==51){d.immuneEffects.set(114);d.immuneAuras.set(11);}
        g.engage(0,2,5000000);g.fresh();g.mustCast(0,355,g.npc(0).guid);
        bool immune=false;for(const auto& e:g.fresh())if(e.spell==355&&e.outcome==LocalMeleeOutcome::Immune)immune=true;
        assert(immune&&g.npc(0).targetGuid==2&&g.npc(0).taunts.empty()&&g.threat(0,1)<5000000);
        // Only the aura's state is immune: the threat match lands, the taunt state does not.
        for(auto& d:g.c->npcs)if(d.id==51)d.immuneEffects.reset();
        g.engage(0,2,5000000);
        for(unsigned tries=0;tries<30&&g.threat(0,1)<5000000;++tries)g.mustCast(0,355,g.npc(0).guid);
        assert(g.threat(0,1)==5000000&&g.npc(0).taunts.empty()&&g.npc(0).targetGuid==2);
        std::cout<<"PASS Taunt: the victim's 5000 threat matched, the taunt state holds 3 s against 9000, then the victim returns; "
                   "IMMUNITY_EFFECT + IMMUNITY_STATE is an immune miss, IMMUNITY_STATE alone keeps the threat match only\n";
    }
    // --- Hand of Reckoning: 67485 only when the victim is someone else -------------------------------
    {
        Fixture f({admitted(62124),admitted(67485)},{2,1},{4.f});
        f.engage(0,2,5000000);f.fresh();
        for(unsigned tries=0;tries<30&&f.npc(0).taunts.empty();++tries)f.mustCast(0,62124,f.npc(0).guid);
        unsigned hits=0;for(const auto& e:f.fresh())if(e.spell==67485&&e.kind==LocalCombatEventKind::SpellDamage)++hits;
        assert(hits>=1&&f.npc(0).targetGuid==1);
        f.fresh();f.mustCast(0,62124,f.npc(0).guid);
        for(const auto& e:f.fresh())assert(e.spell!=67485);
        std::cout<<"PASS Hand of Reckoning: its damage on a creature fighting another, none on its own attacker\n";
    }
    // --- Challenging Shout: every enemy within 10 yd, 6 s; ImmuneAoE -------------------------------
    {
        Fixture f({admitted(1161)},{1,1},{4.f,-5.f,20.f,3.f});
        auto n=f.game.npcs();n[3].entry=51;f.game.setRemoteNpcs(n);
        for(auto& d:f.c->npcs)if(d.id==51)d.immuneAoE=true;
        for(size_t i=0;i<4;++i)f.engage(i,2,5000000);
        for(unsigned tries=0;tries<30&&(f.npc(0).taunts.empty()||f.npc(1).taunts.empty());++tries)f.mustCast(0,1161,0);
        assert(f.npc(0).targetGuid==1&&f.npc(1).targetGuid==1&&f.npc(2).targetGuid==2&&f.npc(3).targetGuid==2&&f.npc(3).taunts.empty());
        f.run(6.2f);
        assert(f.npc(0).targetGuid==2&&f.npc(1).targetGuid==2&&f.npc(0).taunts.empty());
        std::cout<<"PASS Challenging Shout: the two enemies within 10 yd attack the warrior for 6 s, then return; the AoE-immune one never turns\n";
    }
    std::cout<<"ALL TAUNT AND DEBUFF TESTS PASSED\n";
}
