// 3.77 health as a spell's power (POWER_HEALTH, Spell.dbc -2): SpellInfo::
// CalcPowerCost's ManaCostPercentage of GetCreateHealth, Spell::CheckPower (the
// health above the cost), Spell::TakePower (ModifyHealth). Bloodrage: its
// ENERGIZE of rage, the TRIGGER_SPELL at the caster (29131: PERIODIC_ENERGIZE
// every second, SPELL_AURA_INTERRUPT_REGEN - no rage decays out of combat).
// Life Tap (spell_warl_life_tap): the DUMMY's value off the caster's health,
// 31818's mana (value + 0.5 x spell power), CheckCast against the value
// without a caster, the energize's threat for assisting.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_talents.hpp"
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kLifeTap[]={1454,1455,1456,11687,11688,11689,27222,57946};

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(){return party[0];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId,uint8_t level,bool engaged) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=level;def.damage=0;def.armor=0;
        game.useContent(c);game.seedGameObjectRandom(377);
        auto m=rewardPlayer(1);m.classId=classId;m.race=1;m.level=level;
        m.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
        const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=pools.health;
        m.maxMana=classId==1?100:pools.mana;m.mana=classId==1?0:0;
        for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
        party.push_back(m);
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=level;n.x=n.homeX=30;
        if(engaged){n.threat[0]={1,1000};n.targetGuid=1;}
        game.setRemoteNpcs({n});
    }
    uint64_t threat(){for(const auto& e:game.npcs()[0].threat)if(e.guid==1)return e.amount;return 0;}
    bool cast(uint32_t id){auto& m=p();m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();
        return game.execute(m,{LocalAction::CastSpell,m.guid,id},all(),message);}
    void mustCast(uint32_t id){if(!cast(id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    // LocalGameplay::tick advances at most 0.25 s a call.
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.25f)game.tick(.25f,all());}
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
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto* spells=t("Spell");
    const auto row=[&](uint32_t id){for(uint32_t r=0;r<spells->getRecordCount();++r)if(spells->getUInt32(r,0)==id)return r;std::abort();};
    // --- the decoder ----------------------------------------------------------------------------
    {
        const auto& blood=admitted(2687);
        assert(blood.resourceType==kLocalHealthPower&&blood.manaPercent==16&&!blood.mana&&blood.energizeOther==200&&blood.energizeOtherPower==1&&
               blood.selfTriggerSpell==29131&&blood.cooldownMs==60000);
        const auto& aura=admitted(29131);
        assert(aura.triggeredOnly&&aura.buffPeriodicEnergize==10&&aura.buffPeriodicEnergizePower==1&&aura.buffPeriodicEnergizeMs==1000&&
               aura.buffInterruptRegen&&aura.durationMs==10000&&aura.buffSelfOnly);
        for(const auto id:kLifeTap) {
            const auto& d=admitted(id);const auto r=row(id);
            // SpellMgr::LoadSpellInfoCorrections zeroes every rank's RealPointsPerLevel.
            assert(d.resourceType==kLocalHealthPower&&!d.mana&&!d.manaPercent&&d.scriptEnergizeSpell==31818&&
                   d.scriptEffectValue==uint32_t(spells->getInt32(r,80)+1)&&d.scriptEffectPerLevel==0.f);
        }
        const auto& energize=admitted(31818);assert(energize.triggeredOnly&&energize.energizeMana);
        // ... and sets 57946's MaxLevel 16, BaseLevel and SpellLevel 6.
        assert(admitted(57946).spellLevel==6&&admitted(57946).maxLevel==16);
        std::cout<<"PASS decoder: Bloodrage (health 16 % of the base, +20 rage, 29131: +1 rage a second for 10 s, INTERRUPT_REGEN), "
                   "8 Life Tap ranks (health power, value 27-2000, no level term after SpellInfoCorrections, 31818's mana)\n";
    }
    const std::vector<LocalSpellDefinition> set={admitted(2687),admitted(29131),admitted(57946),admitted(1454),admitted(31818)};
    // --- Bloodrage: the health, the rage now and over ten seconds, no decay --------------------------
    {
        Fixture f(set,1,80,false);
        const auto base=localResourcePools(f.p(),*f.c).baseHealth;const uint32_t cost=base*16/100;
        assert(base&&localSpellResourceCost(f.p(),*f.c,*f.c->spell(2687))==cost);
        f.p().health=cost;assert(!f.cast(2687)&&f.message=="You can't do that yet");
        f.p().health=f.p().maxHealth;const auto before=f.p().health;
        f.mustCast(2687);
        assert(f.p().health==before-cost&&f.p().mana==20);
        const auto held=[&]{for(const auto& a:f.p().statAuras)if(a.spellId==29131)return true;return false;};
        assert(held());
        uint32_t rage=20;
        for(unsigned second=1;second<10;++second){f.run(1.f);assert(held()&&f.p().mana==rage+second);}
        // At 10 s the aura ticks a last time as it ends (AuraEffect::Update at a
        // duration of 0), and the character's 2 s regeneration tick of the same
        // step finds no INTERRUPT_REGEN: 29 + 1 - 2.
        f.run(1.f);assert(!held()&&f.p().mana==28);
        // Out of combat, the aura gone: 2 rage every 2 s again.
        f.run(4.f);assert(f.p().mana==24);
        std::cout<<"PASS Bloodrage: "<<cost<<" health (16 % of base "<<base<<"), refused at that health; +20 rage, then +1 a second for 10 s "
                   "with no decay out of combat until the aura ends, then 2 every 2 s\n";
    }
    // --- Bloodrage's threat for assisting -------------------------------------------------------------
    {
        Fixture f(set,1,80,true);
        const auto start=f.threat();
        f.mustCast(2687);
        // ENERGIZE's CU_NO_INITIAL_THREAT parent: 200 / 2; 29131's SpellLevel 10.
        assert(f.threat()==start+100000+10000);
        f.run(3.f);
        assert(f.threat()==start+110000+3*5000);
        std::cout<<"PASS Bloodrage threat: half the 20 rage (x 10) and 29131's SpellLevel 10 to the engaged creature, 5 a tick\n";
    }
    // --- Life Tap: the value off the health, the mana, the fizzle ---------------------------------------
    {
        Fixture f(set,9,80,true);
        const auto start=f.threat();
        const auto before=f.p().health;f.p().mana=0;
        f.mustCast(57946);
        assert(f.p().health==before-2000&&f.p().mana==2000);
        // 31818's energize (2000 / 2) forwarded; Life Tap itself is SPELL_ATTR1_NO_THREAT.
        assert(f.threat()==start+1000000);
        f.p().health=2000;assert(!f.cast(57946)&&f.message=="Fizzled");
        f.p().health=2001;f.mustCast(57946);assert(f.p().health==1);
        std::cout<<"PASS Life Tap 9: 2000 health for 2000 mana, 1000 threat for assisting (Life Tap is NO_THREAT); fizzles at 2000 health, "
                   "at 2001 leaves 1\n";
    }
    {
        Fixture f(set,9,30,false);
        f.p().mana=0;const auto before=f.p().health;
        // Rank 1: 26 + 1 (no level term), the health above 27 to cast.
        f.mustCast(1454);
        assert(f.p().health==before-27&&f.p().mana==27);
        f.p().health=27;assert(!f.cast(1454)&&f.message=="Fizzled");
        f.p().health=28;f.mustCast(1454);assert(f.p().health==1);
        std::cout<<"PASS Life Tap 1 at level 30: 27 health for 27 mana; fizzles at 27 health, at 28 leaves 1\n";
    }
    return 0;
}
