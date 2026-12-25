// 3.47 Spell::CheckItems / Spell::TakeReagents for a character's spell, and
// the raid-area buffs: TARGET_UNIT_CASTER_AREA_RAID (Prayer of Fortitude,
// Prayer of Spirit, Arcane Brilliance) and TARGET_UNIT_TARGET_AREA_RAID_CLASS
// (the Greater Blessings) - Unit::IsInRaidWith, the class of the explicit
// target, the aura scaling that drops a character too low for the first
// rank, and Unit::IsHighestExclusiveAura per recipient.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
#include "game/local_party.hpp"
#include "game/local_spell_import.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;

namespace {
constexpr uint32_t kPrayerOfFortitude[]={21562,21564,25392,48162};
constexpr int32_t kPrayerOfFortitudeAmount[]={43,54,79,165};
constexpr uint32_t kPrayerOfFortitudeReagent[]={17028,17029,17029,44615};
constexpr uint32_t kPrayerOfSpirit[]={27681,32999,48074};
constexpr uint32_t kArcaneBrilliance[]={23028,27127,43002};
constexpr uint32_t kGreaterMight[]={25782,25916,27141,48933,48934};
constexpr uint32_t kGreaterWisdom[]={25894,25918,27143,48937,48938};
constexpr uint32_t kGreaterKings=25898;
constexpr uint32_t kSoulFire[]={6353,17924,27211,30545,47824,47825};
constexpr uint32_t kBattleShout[]={6673,5242,6192,11549,11550,11551,25289,2048,47436};
constexpr uint32_t kDevoutCandle=44615,kArcanePowder=17020,kSymbolOfKings=21177,kSoulShard=6265;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;LocalRealmNpc n=rewardNpc();std::string message;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(){return party[0];}
    // Players 1.. with their classes and x positions; 1, 2 and 4 are one group, 3 is not.
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<std::pair<uint8_t,float>>& members) {
        for(const auto& [id,name]:std::vector<std::pair<uint32_t,const char*>>{{kSoulShard,"Soul Shard"},{kArcanePowder,"Arcane Powder"},
            {17028,"Holy Candle"},{17029,"Sacred Candle"},{kSymbolOfKings,"Symbol of Kings"},{kDevoutCandle,"Devout Candle"}}) {
            LocalItemDefinition item;item.id=id;item.name=name;item.stack=20;c->items.push_back(item);
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        uint64_t guid=1;
        for(const auto& [classId,x]:members) {
            auto m=rewardPlayer(guid++);m.classId=classId;m.race=classId==11?4:1;m.level=80;m.x=x;
            m.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=pools.health;
            if(classId==1){m.maxMana=100;m.mana=0;}else m.maxMana=m.mana=pools.mana;
            party.push_back(m);
        }
        for(const auto& d:spells)party[0].knownSpells.push_back(d.id);
        std::vector<uint64_t> group{1,2};if(party.size()>=4)group.push_back(4);if(party.size()>=5)group.push_back(5);
        assert(game.setPartyMembership({LocalParty{1,group}}));
        n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=5;n.y=n.homeY=5;n.attackTimer=100000;game.setRemoteNpcs({n});
    }
    bool cast(uint32_t id,uint64_t target) {
        p().globalCooldownMs=0;p().cooldowns.clear();p().categoryCooldowns.clear();p().mana=p().maxMana;
        return game.execute(p(),{LocalAction::CastSpell,target,id},all(),message);
    }
    void mustCast(uint32_t id,uint64_t target){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,all());ms-=step;}}
    std::vector<uint32_t> auras(size_t i){std::vector<uint32_t> v;for(const auto& a:party[i].statAuras)v.push_back(a.spellId);return v;}
    int32_t stat(size_t i,size_t s){return localMeleeStats(party[i],*c).attributes[s];}
};
uint32_t count(const LocalRealmPlayer& p,uint32_t id){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;}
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
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto chain=[&](const uint32_t* ids,size_t n){std::vector<LocalSpellDefinition> v;for(size_t i=0;i<n;++i)v.push_back(admitted(ids[i]));return v;};
    const auto reagent=[](const LocalSpellDefinition& d,uint32_t item){return d.reagentItems[0]==item&&d.reagentCounts[0]==1&&!d.reagentItems[1];};
    // --- the decoder ------------------------------------------------------------------
    for(size_t i=0;i<std::size(kPrayerOfFortitude);++i){const auto& d=admitted(kPrayerOfFortitude[i]);
        assert(d.areaKind==4&&d.areaRadius==100.f&&d.buffSelfOnly&&(d.buffStats==std::array<int32_t,5>{0,0,kPrayerOfFortitudeAmount[i],0,0}));
        assert(reagent(d,kPrayerOfFortitudeReagent[i])&&d.durationMs==3600000&&d.sourceAuraScaling);}
    for(const auto id:kPrayerOfSpirit){const auto& d=admitted(id);assert(d.areaKind==4&&d.buffStats[4]>0);}
    for(const auto id:kArcaneBrilliance){const auto& d=admitted(id);assert(d.areaKind==4&&d.buffStats[3]>0&&reagent(d,kArcanePowder));}
    for(const auto id:kGreaterMight){const auto& d=admitted(id);
        assert(d.areaKind==5&&!d.buffSelfOnly&&d.buffAttackPower>0&&d.buffAttackPower==d.buffRangedAttackPower&&reagent(d,kSymbolOfKings)&&d.durationMs==1800000);}
    for(const auto id:kGreaterWisdom){const auto& d=admitted(id);assert(d.areaKind==5&&d.manaPer5>0&&reagent(d,kSymbolOfKings));}
    {const auto& d=admitted(kGreaterKings);assert(d.areaKind==5&&d.buffStatPct==10&&reagent(d,kSymbolOfKings));}
    for(const auto id:kSoulFire){const auto& d=admitted(id);assert(reagent(d,kSoulShard)&&d.damage&&d.castTimeMs==6000);}
    // Battle Shout's amount grows with the caster's level (RealPointsPerLevel),
    // kept in the aura since 3.48 (local_shout_buffs).
    for(const auto id:kBattleShout){const auto* d=find(id);assert(d&&d->unsupportedReason.empty()&&d->areaKind==4&&d->buffPerLevel>0);}
    std::cout<<"PASS decoder: 4 Prayer of Fortitude, 3 Prayer of Spirit, 3 Arcane Brilliance (caster raid area), 5 + 5 + 1 Greater Blessings "
               "(target raid class), 6 Soul Fire ranks, each with its reagent\n";

    // --- Spell::CheckItems / TakeReagents --------------------------------------------------
    {
        Fixture f(chain(kPrayerOfFortitude,std::size(kPrayerOfFortitude)),{{5,0},{1,50}});
        assert(!f.cast(48162,f.p().guid)&&f.message=="Missing reagent: Devout Candle"&&f.auras(0).empty());
        f.p().inventory={{kDevoutCandle,2}};
        f.mustCast(48162,f.p().guid);
        assert(count(f.p(),kDevoutCandle)==1);
        std::cout<<"PASS reagents: refused without a Devout Candle (SPELL_FAILED_REAGENTS), one of two taken by the cast\n";
    }
    {
        Fixture f(chain(kSoulFire,std::size(kSoulFire)),{{9,0}});
        assert(!f.cast(47825,f.n.guid)&&f.message=="Missing reagent: Soul Shard");
        f.p().inventory={{kSoulShard,1}};
        f.mustCast(47825,f.n.guid);
        assert(f.p().castingSpellId==47825&&count(f.p(),kSoulShard)==1);
        f.p().inventory.clear(); // the shard leaves the bags during the cast
        f.advance(6000);
        assert(!f.p().castingSpellId&&f.p().castStatus!=LocalCastStatus::Finished);
        f.p().inventory={{kSoulShard,1}};f.p().mana=f.p().maxMana;
        f.mustCast(47825,f.n.guid);f.advance(6000);
        assert(!f.p().castingSpellId&&count(f.p(),kSoulShard)==0);
        std::cout<<"PASS Soul Fire: the shard is asked at the start and at completion (Spell::cast re-runs CheckCast), taken when the cast completes\n";
    }
    // --- TARGET_UNIT_CASTER_AREA_RAID ---------------------------------------------------------
    {
        // 1 the priest; 2 in the group 50 yd away; 3 outside the group 5 yd away; 4 in the group 150 yd away.
        Fixture f(chain(kPrayerOfFortitude,std::size(kPrayerOfFortitude)),{{5,0},{1,50},{8,5},{1,150}});
        f.p().inventory={{kDevoutCandle,5}};
        const auto before=f.stat(1,2);
        f.mustCast(48162,f.p().guid);
        assert((f.auras(0)==std::vector<uint32_t>{48162})&&(f.auras(1)==std::vector<uint32_t>{48162})&&f.auras(2).empty()&&f.auras(3).empty());
        assert(f.stat(1,2)==before+165&&f.party[1].statAuras[0].casterGuid==1);
        std::cout<<"PASS Prayer of Fortitude: the caster and its group within 100 yd; not a stranger beside it, not a member 150 yd away\n";
    }
    {
        // Aura scaling per recipient: level 40 receives rank 1 (SpellLevel 48 <= 50), level 20 none.
        Fixture f(chain(kPrayerOfFortitude,std::size(kPrayerOfFortitude)),{{5,0},{1,10},{8,5},{1,20}});
        f.party[1].level=40;f.party[3].level=20;f.p().inventory={{kDevoutCandle,5}};
        f.mustCast(48162,f.p().guid);
        assert((f.auras(0)==std::vector<uint32_t>{48162})&&(f.auras(1)==std::vector<uint32_t>{21562})&&f.auras(3).empty());
        std::cout<<"PASS aura scaling in the area: a level-40 member receives rank 1, a level-20 member is dropped\n";
    }
    {
        // Unit::IsHighestExclusiveAura (group 1084, EXCLUSIVE_HIGHEST): Power Word:
        // Fortitude 165 gives way to Prayer of Fortitude 165 (a tie is not weaker);
        // Prayer of Fortitude rank 1 (43) is not applied over it.
        std::vector<LocalSpellDefinition> spells=chain(kPrayerOfFortitude,std::size(kPrayerOfFortitude));spells.push_back(admitted(48161));
        Fixture f(spells,{{5,0},{1,10}});f.p().inventory={{kDevoutCandle,5},{17028,5}};
        f.mustCast(48161,2);
        f.mustCast(21562,f.p().guid);
        assert((f.auras(0)==std::vector<uint32_t>{21562})&&(f.auras(1)==std::vector<uint32_t>{48161}));
        f.mustCast(48162,f.p().guid);
        assert((f.auras(0)==std::vector<uint32_t>{48162})&&(f.auras(1)==std::vector<uint32_t>{48162}));
        std::cout<<"PASS EXCLUSIVE_HIGHEST per recipient: rank 1 skips the member with Fortitude 165, rank 4 replaces it\n";
    }
    // --- TARGET_UNIT_TARGET_AREA_RAID_CLASS ---------------------------------------------------
    {
        // 1 the paladin; 2 a warrior in the group; 3 a warrior outside it; 4 a warrior in the group 60 yd from 2; 5 a mage in the group.
        Fixture f(chain(kGreaterMight,std::size(kGreaterMight)),{{2,0},{1,10},{1,12},{1,70},{8,10}});
        f.p().inventory={{kSymbolOfKings,3}};
        const auto ap=localMeleeStats(f.party[1],*f.c).attackPower;
        f.mustCast(48934,2);
        assert(f.auras(0).empty()&&(f.auras(1)==std::vector<uint32_t>{48934})&&f.auras(2).empty()&&(f.auras(3)==std::vector<uint32_t>{48934})&&f.auras(4).empty());
        assert(localMeleeStats(f.party[1],*f.c).attackPower==ap+550&&count(f.p(),kSymbolOfKings)==2);
        assert(!f.cast(48934,3)&&f.message=="Invalid target"&&count(f.p(),kSymbolOfKings)==2);
        f.mustCast(48934,1); // on itself: the paladins of its group
        assert((f.auras(0)==std::vector<uint32_t>{48934}));
        std::cout<<"PASS Greater Blessing of Might: the target's group members of its class within 100 yd; a target outside the group is refused\n";
    }
    std::cout<<"ALL RAID BUFF TESTS PASSED\n";
}
