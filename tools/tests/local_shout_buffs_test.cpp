// 3.48 aura amounts the caster sets at the aura's creation: Battle Shout's
// RealPointsPerLevel term (SpellEffectInfo::CalcValue with the caster's level
// clamped to BaseLevel..MaxLevel), a talent's SPELLMOD_ALL_EFFECTS percentage
// (Unit::ApplyEffectModifiers - Improved Mark of the Wild), both kept in the
// aura; Commanding Shout's SPELL_AURA_MOD_INCREASE_HEALTH_2, which keeps the
// health percentage (AuraEffect::HandleAuraModIncreaseMaxHealth).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
#include "game/local_ranged.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_stat_auras.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace wowee;

namespace {
constexpr uint32_t kBattleShout[]={6673,5242,6192,11549,11550,11551,25289,2048,47436};
constexpr int32_t kBattleShoutBase[]={15,35,55,85,130,185,232,305,548};
constexpr uint32_t kCommandingShout[]={469,47439,47440};
constexpr uint32_t kCommandingShoutHealth[]={1080,1855,2255};

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(){return party[0];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<std::pair<uint8_t,float>>& members,uint8_t casterLevel=80) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        uint64_t guid=1;
        for(const auto& [classId,x]:members) {
            auto m=rewardPlayer(guid);m.classId=classId;m.race=classId==11?4:1;m.level=guid==1?casterLevel:80;m.x=x;++guid;
            m.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=pools.health;
            if(classId==1){m.maxMana=m.mana=1000;}else m.maxMana=m.mana=pools.mana;
            party.push_back(m);
        }
        for(const auto& d:spells)if(!d.passive)party[0].knownSpells.push_back(d.id);
        std::vector<uint64_t> group;for(uint64_t g=1;g<=party.size();++g)group.push_back(g);
        assert(game.setPartyMembership({LocalParty{1,group}}));
    }
    bool cast(uint32_t id,uint64_t target) {
        p().globalCooldownMs=0;p().cooldowns.clear();p().categoryCooldowns.clear();p().mana=p().maxMana;
        return game.execute(p(),{LocalAction::CastSpell,target,id},all(),message);
    }
    void mustCast(uint32_t id,uint64_t target){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,all());ms-=step;}}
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
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    // --- the decoder ------------------------------------------------------------------
    for(size_t i=0;i<std::size(kBattleShout);++i){const auto& d=admitted(kBattleShout[i]);
        assert(d.buffAttackPower==kBattleShoutBase[i]&&d.buffRangedAttackPower==kBattleShoutBase[i]&&d.buffPerLevel==(i<3?.5f:1.f)&&
               d.areaKind==4&&d.areaRadius==30.f&&d.durationMs==120000&&d.sourceAuraScaling);}
    for(size_t i=0;i<std::size(kCommandingShout);++i){const auto& d=admitted(kCommandingShout[i]);
        assert(d.buffMaxHealth==kCommandingShoutHealth[i]&&!d.buffHealth&&d.areaKind==4&&d.buffPerLevel==0);}
    // The talents whose SPELLMOD_ALL_EFFECTS percentage now reaches a buff.
    for(const auto id:{20042u,20045u,20244u,20245u,12318u,12861u,17050u,17051u})assert(find(id)&&find(id)->unsupportedReason.empty());
    std::cout<<"PASS decoder: 9 Battle Shout ranks (RealPointsPerLevel 0.5 / 1), 3 Commanding Shout ranks (MOD_INCREASE_HEALTH_2), "
               "Improved Blessing of Might / Wisdom, Commanding Presence and Improved Mark of the Wild admitted\n";

    // --- SpellEffectInfo::CalcValue with the caster's level ---------------------------------
    {
        const auto& top=admitted(47436);const auto& first=admitted(6673);
        const auto amount=[](const LocalSpellDefinition& d,uint8_t level,uint16_t pct){LocalStatAura a;a.casterLevel=level;a.effectModPct=pct;
            return localStatAuraEffectAmount(a,d,d.buffAttackPower,true);};
        assert(amount(top,78,0)==548&&amount(top,80,0)==550&&amount(top,90,0)==555); // MaxLevel 85
        assert(amount(first,1,0)==15&&amount(first,11,0)==20&&amount(first,40,0)==20); // BaseLevel 1, MaxLevel 11, 0.5 per level
        assert(amount(first,4,0)==16); // int32(3 x 0.5)
        assert(amount(top,80,5)==int32_t(550.f*(1.0f+5.f/100.0f))); // Commanding Presence rank 1: 577
        LocalStatAura legacy;assert(localStatAuraEffectAmount(legacy,top,top.buffAttackPower,true)==548);
        std::cout<<"PASS CalcValue: rank 9 gives 548 at 78, 550 at 80, 555 from 85; rank 1 15 + 0.5 per level up to 11; x (1 + pct / 100)\n";
    }
    // --- Battle Shout on the group, the snapshot held ----------------------------------------
    {
        std::vector<LocalSpellDefinition> spells;for(const auto id:kBattleShout)spells.push_back(admitted(id));
        Fixture f(spells,{{1,0},{1,20},{1,40}},79);
        const auto ap=localMeleeStats(f.party[1],*f.c).attackPower;const auto rap=localRangedAttackPower(f.party[1],*f.c);
        f.mustCast(47436,f.p().guid);
        assert(f.party[1].statAuras.size()==1&&f.party[1].statAuras[0].casterLevel==79&&f.party[2].statAuras.empty()); // 40 yd: outside 30
        assert(localMeleeStats(f.party[1],*f.c).attackPower==ap+549&&localRangedAttackPower(f.party[1],*f.c)==rap+549);
        f.p().level=80; // the caster's level after the cast changes nothing held
        assert(localMeleeStats(f.party[1],*f.c).attackPower==ap+549);
        f.mustCast(47436,f.p().guid);
        assert(f.party[1].statAuras[0].casterLevel==80&&localMeleeStats(f.party[1],*f.c).attackPower==ap+550);
        f.advance(120000);assert(f.party[1].statAuras.empty()&&localMeleeStats(f.party[1],*f.c).attackPower==ap);
        std::cout<<"PASS Battle Shout: 549 attack power from a level-79 warrior, kept after the warrior's level changes, 550 recast at 80; "
                   "the group within 30 yd, for 2 minutes\n";
    }
    // --- Commanding Shout: maximum health that keeps the percentage ----------------------------
    {
        Fixture f({admitted(47440)},{{1,0},{8,10}});
        auto& mage=f.party[1];
        const auto max=mage.maxHealth;mage.health=max/2;const auto health=mage.health;
        f.mustCast(47440,f.p().guid);
        assert(mage.maxHealth==max+2255);
        assert(mage.health==uint32_t(std::ceil(double(mage.maxHealth)*(double(health)/double(max)))));
        const auto buffedMax=mage.maxHealth,buffedHealth=mage.health;
        // Cancelling it (no regeneration in between) keeps the percentage too.
        std::string result;
        assert(f.game.execute(mage,{LocalAction::CancelStatAura,0,47440},f.all(),result));
        assert(mage.statAuras.empty()&&mage.maxHealth==max);
        assert(mage.health==uint32_t(std::ceil(double(max)*(double(buffedHealth)/double(buffedMax)))));
        const auto cancelled=mage.health;
        // Expiry takes the same path: the maximum returns, the health stays within it.
        f.mustCast(47440,f.p().guid);assert(mage.maxHealth==buffedMax);
        f.advance(120000);assert(mage.statAuras.empty()&&mage.maxHealth==max&&mage.health<=max);
        std::cout<<"PASS Commanding Shout: +2255 maximum health, "<<health<<" / "<<max<<" becomes "<<buffedHealth<<" / "<<buffedMax
                 <<", and "<<cancelled<<" / "<<max<<" when cancelled (the percentage kept both ways); expiry restores the maximum\n";
    }
    // --- a talent's SPELLMOD_ALL_EFFECTS in the aura --------------------------------------------
    {
        // Improved Mark of the Wild rank 2 (+40 %): Mark of the Wild rank 3's 4 stats
        // become int32(4 x 1.4) = 5 and its armor 105 x 1.4 = 147 on the warrior.
        std::vector<LocalSpellDefinition> spells{admitted(6756),admitted(17050),admitted(17051)};
        Fixture f(spells,{{11,0},{1,10}});
        const auto before=localMeleeStats(f.party[1],*f.c).attributes;const auto armor=localMeleeArmor(f.party[1],*f.c);
        f.p().talents={{admitted(17051).talentId,2}};
        f.mustCast(6756,2);
        assert(f.party[1].statAuras.size()==1&&f.party[1].statAuras[0].effectModPct==40&&f.party[1].statAuras[0].buffArmorSnapshot==147);
        const auto after=localMeleeStats(f.party[1],*f.c).attributes;
        for(size_t i=0;i<5;++i)assert(after[i]==before[i]+5);
        assert(localMeleeArmor(f.party[1],*f.c)==armor+147+2*5);
        std::cout<<"PASS Improved Mark of the Wild: the aura keeps +40 %: 5 of every stat and 147 armor\n";
    }
    std::cout<<"ALL SHOUT BUFF TESTS PASSED\n";
}
