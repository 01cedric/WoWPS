// 3.46 the stat system's timed buffs on a character (Unit::HandleStatModifier
// through AuraEffect::HandleModStat, HandleAuraModAttackPower,
// HandleAuraModRangedAttackPower, HandleModTotalPercentStat and
// Player::UpdateManaRegen's MOD_POWER_REGEN), their spell_group rules, and
// Spell::prepare's aura scaling (SpellInfo::GetAuraRankForLevel) for a
// character's buff on another character.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
#include "game/local_ranged.hpp"
#include "game/local_regeneration_rates.hpp"
#include "game/local_spell_import.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace wowee;

namespace {
constexpr uint32_t kFortitude[]={1243,1244,1245,2791,10937,10938,25389,48161};
constexpr int32_t kFortitudeAmount[]={3,8,20,32,43,54,79,165};
constexpr uint32_t kIntellect[]={1459,1460,1461,10156,10157,27126,42995};
constexpr int32_t kIntellectAmount[]={2,7,15,22,31,40,60};
constexpr uint32_t kSpirit[]={14752,14818,14819,27841,25312,48073};
constexpr int32_t kSpiritAmount[]={17,23,33,40,50,80};
constexpr uint32_t kMight[]={19740,19834,19835,19836,19837,19838,25291,27140,48931,48932};
constexpr int32_t kMightAmount[]={20,35,55,85,130,185,232,306,410,550};
constexpr uint32_t kWisdom[]={19742,19850,19852,19853,19854,25290,27142,48935,48936};
constexpr uint32_t kWisdomAmount[]={10,15,20,25,30,33,41,73,92};
constexpr uint32_t kKings=20217;
constexpr uint32_t kRenew[]={139,6074,6075,6076,6077,6078,10927,10928,10929,25315,25221,25222,48067,48068};
constexpr uint32_t kMark[]={1126,5232,6756};
constexpr uint32_t kMarkRefused[]={5234,8907,9884,9885,26990,48469};

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1),q=rewardPlayer(2);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t casterClass,uint8_t targetClass,uint8_t targetLevel=80) {
        for(const auto& d:spells){c->spells.push_back(d);p.knownSpells.push_back(d.id);}
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        setup(p,casterClass,80);setup(q,targetClass,targetLevel);q.x=5;
    }
    void setup(LocalRealmPlayer& x,uint8_t classId,uint8_t level) {
        x.classId=classId;x.race=classId==11?4:1;x.level=level;
        x.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
        const auto pools=localResourcePools(x,*c);
        x.maxHealth=x.health=pools.health;
        if(classId==1){x.maxMana=100;x.mana=0;}else x.maxMana=x.mana=pools.mana;
    }
    bool cast(uint32_t id,LocalRealmPlayer& target) {
        p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,target.guid,id},{&p,&q},message);
    }
    void mustCast(uint32_t id,LocalRealmPlayer& target){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p,&q});ms-=step;}}
    std::array<int32_t,5> stats(const LocalRealmPlayer& x){return localMeleeStats(x,*c).attributes;}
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
        assert(d->sourceAuraScaling&&!d->passive&&d->durationMs);
        return *d;
    };
    const auto chain=[&](const uint32_t* ids,size_t n){std::vector<LocalSpellDefinition> v;for(size_t i=0;i<n;++i)v.push_back(admitted(ids[i]));return v;};
    // --- the decoder ------------------------------------------------------------------
    for(size_t i=0;i<std::size(kFortitude);++i){const auto& d=admitted(kFortitude[i]);
        assert((d.buffStats==std::array<int32_t,5>{0,0,kFortitudeAmount[i],0,0})&&!d.buffAttackPower&&!d.buffStatPct&&d.durationMs==1800000);}
    for(size_t i=0;i<std::size(kIntellect);++i){const auto& d=admitted(kIntellect[i]);
        assert((d.buffStats==std::array<int32_t,5>{0,0,0,kIntellectAmount[i],0})&&d.durationMs==1800000);}
    for(size_t i=0;i<std::size(kSpirit);++i){const auto& d=admitted(kSpirit[i]);
        assert((d.buffStats==std::array<int32_t,5>{0,0,0,0,kSpiritAmount[i]}));}
    for(size_t i=0;i<std::size(kMight);++i){const auto& d=admitted(kMight[i]);
        assert(d.buffAttackPower==kMightAmount[i]&&d.buffRangedAttackPower==kMightAmount[i]&&d.durationMs==600000);}
    for(size_t i=0;i<std::size(kWisdom);++i){const auto& d=admitted(kWisdom[i]);assert(d.manaPer5==kWisdomAmount[i]);}
    {const auto& d=admitted(kKings);assert(d.buffStatPct==10&&(d.buffStats==std::array<int32_t,5>{}));}
    assert(admitted(1126).buffArmor==25&&(admitted(1126).buffStats==std::array<int32_t,5>{}));
    assert(admitted(5232).buffArmor==65&&(admitted(5232).buffStats==std::array<int32_t,5>{2,2,2,2,2}));
    assert(admitted(6756).buffArmor==105&&(admitted(6756).buffStats==std::array<int32_t,5>{4,4,4,4,4}));
    for(const auto id:kMarkRefused) {
        // 3.49: their SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE part is read (local_player_resistance).
        const auto* d=find(id);assert(d&&d->unsupportedReason.empty()&&d->buffResistMask==126);
    }
    // spell_ranks chains the ranks in order (ChainEntry->prev), each of them
    // admitted above, so GetAuraRankForLevel's walk never ends early.
    for(size_t i=1;i<std::size(kFortitude);++i)assert(localSpellRankPrev(kFortitude[i])==kFortitude[i-1]);
    for(size_t i=1;i<std::size(kMight);++i)assert(localSpellRankPrev(kMight[i])==kMight[i-1]);
    assert(!localSpellRankPrev(kFortitude[0])&&!localSpellRankPrev(kKings));
    std::cout<<"PASS decoder: 8 Fortitude, 7 Arcane Intellect, 6 Divine Spirit, 10 Might, 9 Wisdom ranks, Kings, Mark of the Wild ranks 1-9\n";

    const auto fortitude=chain(kFortitude,std::size(kFortitude));
    // --- MOD_STAT: TOTAL_VALUE, the pools follow, health does not ------------------------
    {
        Fixture f(fortitude,5,1);
        const auto before=f.stats(f.q);const auto health=f.q.maxHealth;
        f.mustCast(48161,f.q);
        const auto after=f.stats(f.q);
        assert(after[2]==before[2]+165&&after[0]==before[0]&&after[1]==before[1]&&after[3]==before[3]&&after[4]==before[4]);
        assert(f.q.maxHealth==health+1650&&f.q.health==health);
        assert(f.q.statAuras.size()==1&&f.q.statAuras[0].spellId==48161&&f.q.statAuras[0].casterGuid==f.p.guid);
        // SpellMgr::CheckSpellGroupStackRules is DEFAULT within one rank chain, so
        // no SPELL_FAILED_AURA_BOUNCED: CanStackWith's same-chain arm replaces it.
        f.mustCast(1243,f.q);
        assert(f.q.statAuras.size()==1&&f.q.statAuras[0].spellId==1243&&f.stats(f.q)[2]==before[2]+3);
        assert(f.q.maxHealth==health+30&&f.q.health==health);
        std::cout<<"PASS Power Word: Fortitude: +165 stamina, +1650 maximum health, current health kept; rank 1 over rank 8 replaces it\n";
    }
    {
        Fixture f(fortitude,5,1);
        const auto before=f.stats(f.q)[2];
        f.mustCast(1243,f.q);assert(f.stats(f.q)[2]==before+3);
        f.mustCast(48161,f.q);
        assert(f.q.statAuras.size()==1&&f.q.statAuras[0].spellId==48161);
        std::cout<<"PASS a higher rank replaces the lower one\n";
    }
    // --- aura scaling ------------------------------------------------------------------
    {
        Fixture f(fortitude,5,1,20);
        const auto before=f.stats(f.q);
        f.mustCast(48161,f.q);
        assert(f.q.statAuras.size()==1&&f.q.statAuras[0].spellId==1245&&f.stats(f.q)[2]==before[2]+20);
        f.mustCast(48161,f.p); // on the caster itself: never scaled
        assert(f.p.statAuras.size()==1&&f.p.statAuras[0].spellId==48161);
        std::cout<<"PASS aura scaling: rank 8 on a level-20 character applies rank 3 (SpellLevel 24 <= 30); the caster keeps rank 8\n";
    }
    {
        Fixture f({admitted(kKings)},2,1,9);
        assert(!f.cast(kKings,f.q)&&f.message=="Target too low level"&&f.q.statAuras.empty());
        f.q.level=10;f.mustCast(kKings,f.q);assert(f.q.statAuras.size()==1&&f.q.statAuras[0].spellId==kKings);
        std::cout<<"PASS SPELL_FAILED_LOWLEVEL: Kings (SpellLevel 20) refused on level 9, applied on level 10\n";
    }
    {
        Fixture f({admitted(1126),admitted(5232),admitted(6756)},11,1,5);
        const auto before=f.stats(f.q);
        f.mustCast(6756,f.q);
        assert(f.q.statAuras.size()==1&&f.q.statAuras[0].spellId==5232);
        const auto after=f.stats(f.q);for(size_t i=0;i<5;++i)assert(after[i]==before[i]+2);
        std::cout<<"PASS aura scaling: Mark of the Wild rank 3 on a level-5 character applies rank 2 (+2 stats, 65 armor)\n";
    }
    // --- Mark of the Wild: armor and every stat --------------------------------------------
    {
        Fixture f({admitted(6756)},11,1);
        const auto before=f.stats(f.q);const auto armor=localMeleeArmor(f.q,*f.c);
        f.mustCast(6756,f.q);
        const auto after=f.stats(f.q);for(size_t i=0;i<5;++i)assert(after[i]==before[i]+4);
        assert(localMeleeArmor(f.q,*f.c)==armor+105+2*4);
        std::cout<<"PASS Mark of the Wild rank 3: +4 every stat, +105 armor (+8 more from agility)\n";
    }
    // --- MOD_TOTAL_STAT_PERCENTAGE and its order against TOTAL_VALUE -------------------------
    {
        std::vector<LocalSpellDefinition> spells=fortitude;spells.push_back(admitted(kKings));
        Fixture f(spells,2,1);
        const auto before=f.stats(f.q);
        f.mustCast(kKings,f.q);
        auto after=f.stats(f.q);
        for(size_t i=0;i<5;++i)assert(after[i]==int32_t(float(before[i])*1.1f));
        std::cout<<"PASS Blessing of Kings: every stat x 1.1 ("<<before[2]<<" -> "<<after[2]<<" stamina)\n";
    }
    {
        // Kings on the priest's Fortitude target: (BASE + 165) x 1.1, one truncation.
        std::vector<LocalSpellDefinition> spells=fortitude;spells.push_back(admitted(kKings));
        Fixture f(spells,5,1);
        const auto before=f.stats(f.q);
        f.mustCast(48161,f.q);
        f.p.classId=2;f.mustCast(kKings,f.q);f.p.classId=5;
        const auto after=f.stats(f.q);
        assert(after[2]==int32_t((float(before[2])+165.f)*1.1f)&&after[0]==int32_t(float(before[0])*1.1f));
        assert(f.q.statAuras.size()==2);
        std::cout<<"PASS Kings over Fortitude: stamina ("<<before[2]<<" + 165) x 1.1 = "<<after[2]<<"\n";
    }
    // --- MOD_ATTACK_POWER / MOD_RANGED_ATTACK_POWER, expiry, the paladin's one blessing --------
    {
        std::vector<LocalSpellDefinition> spells=chain(kMight,std::size(kMight));spells.push_back(admitted(kKings));
        Fixture f(spells,2,1);
        const auto ap=localMeleeStats(f.q,*f.c).attackPower;const auto rap=localRangedAttackPower(f.q,*f.c);
        f.mustCast(48932,f.q);
        assert(localMeleeStats(f.q,*f.c).attackPower==ap+550&&localRangedAttackPower(f.q,*f.c)==rap+550);
        f.advance(599750);assert(localMeleeStats(f.q,*f.c).attackPower==ap+550);
        f.advance(250);assert(f.q.statAuras.empty()&&localMeleeStats(f.q,*f.c).attackPower==ap);
        f.mustCast(48932,f.q);f.mustCast(kKings,f.q);
        // spell_group 1010 (Might, Wisdom, Kings, ...): EXCLUSIVE_FROM_SAME_CASTER.
        assert(f.q.statAuras.size()==1&&f.q.statAuras[0].spellId==kKings&&localMeleeStats(f.q,*f.c).attackPower>=ap);
        std::cout<<"PASS Blessing of Might: +550 attack power and ranged attack power for 10 minutes; the same paladin's Kings replaces it\n";
    }
    // --- MOD_POWER_REGEN (mana) ----------------------------------------------------------
    {
        Fixture f(chain(kWisdom,std::size(kWisdom)),2,8);
        f.mustCast(48936,f.q);
        assert(localRegenerationAuraManaPer5(f.q,*f.c)==92);
        f.advance(6000);
        f.q.mana=0;f.advance(5000);const auto withBlessing=f.q.mana;
        f.q.statAuras.clear();f.q.mana=0;f.advance(5000);const auto without=f.q.mana;
        assert(withBlessing>=without+91&&withBlessing<=without+93);
        std::cout<<"PASS Blessing of Wisdom: 92 mana per 5 s ("<<withBlessing<<" vs "<<without<<" over 5 s)\n";
    }
    // --- MOD_STAT Intellect: the mana pool ------------------------------------------------
    {
        Fixture f(chain(kIntellect,std::size(kIntellect)),8,8);
        const auto mana=f.q.maxMana;
        f.mustCast(42995,f.q);
        assert(f.stats(f.q)[3]>=60&&f.q.maxMana==mana+900&&f.q.mana==mana);
        std::cout<<"PASS Arcane Intellect: +60 intellect, +900 maximum mana, current mana kept\n";
    }
    // --- aura scaling of a periodic heal ---------------------------------------------------
    {
        Fixture f(chain(kRenew,std::size(kRenew)),5,1,20);
        f.q.health=1;
        f.mustCast(48068,f.q);
        std::set<uint32_t> ticks;
        for(unsigned step=0;step<24;++step){f.advance(250);for(const auto& e:f.game.combatEvents())if(e.kind==LocalCombatEventKind::PeriodicHeal&&e.target==f.q.guid)ticks.insert(e.spell);}
        assert((ticks==std::set<uint32_t>{6076}));
        std::cout<<"PASS aura scaling: Renew rank 14 on a level-20 character heals with rank 4 (SpellLevel 26 <= 30)\n";
    }
    std::cout<<"ALL STAT BUFF TESTS PASSED\n";
}
