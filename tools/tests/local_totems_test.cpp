// 3.82 the shaman's totems (AzerothCore 4e80596). Spell::EffectSummonType's
// SUMMON_TYPE_TOTEM arm summons the totem creature in its slot (the slot's
// previous totem goes), at max(3 yd, the caster's combat reach) in its
// caster-relative direction, with the owner's level, the summon effect's
// health, the race's display and the spell's duration; Totem::InitSummon has a
// passive totem cast its creature spell 0 on itself - here the raid area auras
// Stoneskin (armor), Strength of Earth (strength and agility) and the three
// resistance totems. UnitAura::FillTargetMap gives the aura to the owner and
// the owner's party within the radius plus both combat reaches of the totem;
// Aura::UpdateTargetMap weighs it against the recipient's EXCLUSIVE_HIGHEST
// group-mates (the scrolls, Horn of Winter). Spell::CheckItems asks for the
// spell's TotemCategory (an Earth Totem, or a Master Totem relic).
// 3.83 Mana Spring (MOD_POWER_REGEN, in EXCLUSIVE_SAME_EFFECT group 1105 with
// the Blessings of Wisdom: only the stronger counts) and Windfury Totem
// (MOD_MELEE_HASTE: the attack times divided, the running swings rescaled);
// Totemic Recall (Spell::EffectDestroyAllTotems: the totems go and 25 % of
// their base costs come back through 39104); the talents on the totem auras
// (Improved Windfury Totem, Guardian Totems, Enhancing Totems).
// 3.84 Wrath of Air (MOD_CASTING_SPEED_NOT_STACK: UNIT_MOD_CAST_SPEED on a
// MAGIC spell's cast time and on the category-133 global cooldown) and
// Flametongue (MOD_DAMAGE_DONE / MOD_HEALING_DONE: spell power), both read
// through SpellInfoCorrections' targets on the caster.
#include "local_group_rewards_fixture.hpp"
#include "game/local_area_aura.hpp"
#include "game/local_cast_speed.hpp"
#include "game/local_spell_bonus.hpp"
#include "game/local_melee.hpp"
#include "game/local_combat_reach.hpp"
#include "game/local_party.hpp"
#include "game/local_pet.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_totems.hpp"
#include "game/local_world_catalog.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kStoneskin[]={8071,8154,8155,10406,10407,10408,25508,25509,58751,58753};
constexpr uint32_t kStrength[]={8075,8160,8161,10442,25361,25528,57622,58643};
constexpr uint32_t kFireRes[]={8184,10537,10538,25563,58737,58739};
constexpr uint32_t kFrostRes[]={8181,10478,10479,25560,58741,58745};
constexpr uint32_t kNatureRes[]={10595,10600,10601,25574,58746,58749};
constexpr uint32_t kManaSpring[]={5675,10495,10496,10497,25570,58771,58773,58774};
constexpr uint32_t kManaSpringAmount[]={16,21,26,31,41,73,82,91};
constexpr uint32_t kWindfury=8512,kTotemicRecall=36936;
constexpr uint32_t kWrathOfAir=3738;
constexpr uint32_t kFlametongue[]={8227,8249,10526,16387,25557,58649,58652,58656};
constexpr uint32_t kFlametongueAmount[]={25,37,49,62,73,106,122,144};
constexpr uint32_t kEarthTotem=5175,kFireTotem=5176,kWaterTotem=5177,kAirTotem=5178,kMasterTotem=46978;
constexpr uint32_t kScrollProtection=3013,kScrollStrength=43466;
std::vector<LocalTotemCategory> gCategories;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    // members: {class, x}; the first is the shaman, the grouping `grouped` of them.
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::shared_ptr<LocalWorldCatalog>& catalog,
            const std::vector<std::pair<uint8_t,float>>& members,size_t grouped,std::vector<std::pair<uint32_t,uint8_t>> talents={}) {
        c->catalog=catalog;
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        std::string error;if(!game.setTotemCategories(gCategories,error)){std::cerr<<error<<"\n";std::abort();}
        uint64_t guid=1;
        for(const auto& [classId,x]:members) {
            auto m=rewardPlayer(guid++);m.classId=classId;m.race=2;m.level=80;m.x=x;
            m.resourceType=classId==6?LocalResourceType::RunicPower:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=pools.health;m.maxMana=m.mana=pools.mana;
            m.knownSpells.clear();for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
            m.inventory.clear();m.equipment.fill(0);
            party.push_back(m);
        }
        party[0].talents=std::move(talents);
        for(const auto id:{kEarthTotem,kFireTotem,kWaterTotem,kAirTotem})party[0].inventory.push_back({id,1});
        std::vector<uint64_t> group;for(uint64_t g=1;g<=grouped;++g)group.push_back(g);
        if(group.size()>1)assert(game.setPartyMembership({LocalParty{1,group}}));
        game.setRemoteNpcs({});
    }
    bool cast(size_t who,uint32_t id) {
        auto& p=party[who];p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,0,id},all(),message);
    }
    void mustCast(size_t who,uint32_t id){if(!cast(who,id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    bool use(size_t who,uint32_t item){auto& p=party[who];p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();return game.execute(p,{LocalAction::UseItem,0,item},all(),message);}
    void tick(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,all());ms-=step;}}
    std::vector<const LocalRealmPet*> totems(uint64_t owner=1) {
        std::vector<const LocalRealmPet*> v;
        for(const auto& t:game.pets())if(t.kind==LocalPetKind::Totem&&t.ownerGuid==owner)v.push_back(&t);
        return v;
    }
    const LocalRealmPet* totem(uint32_t spell){for(const auto& t:game.pets())if(t.kind==LocalPetKind::Totem&&t.summonSpellId==spell)return &t;return nullptr;}
    const LocalAreaAuraApplication* app(size_t who,uint32_t spell) {
        for(const auto& a:party[who].areaAuras)if(a.spellId==spell)return &a;
        return nullptr;
    }
    uint32_t armor(size_t who){return localMeleeArmor(party[who],*c);}
    std::array<int32_t,5> stats(size_t who){return localMeleeStats(party[who],*c).attributes;}
    std::array<uint16_t,6> resist(size_t who){return localPlayerResistances(party[who],*c);}
    bool setParty(std::vector<uint64_t> members){return game.setPartyMembership({LocalParty{1,std::move(members)}});}
    bool destroy(size_t who,uint8_t slot){return game.execute(party[who],{LocalAction::DestroyTotem,0,slot},all(),message);}
};
}

int main(int argc,char** argv) {
    assert(argc==3);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab",
                          "SpellRuneCost","SpellRadius","SummonProperties","TotemCategory"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    std::cout<<std::unitbuf;
    // --- TotemCategory.dbc, as the application reads it (fields 0, 1, 18, 19) ----------------------
    {
        const auto* dbc=t("TotemCategory");assert(dbc->getFieldCount()==20);
        for(uint32_t row=0;row<dbc->getRecordCount();++row)
            gCategories.push_back({dbc->getUInt32(row,0),dbc->getUInt32(row,18),dbc->getUInt32(row,19),dbc->getString(row,1)});
        const auto find=[&](uint32_t id){for(const auto& c:gCategories)if(c.id==id)return c;std::abort();};
        assert(gCategories.size()==32);
        assert(find(2).name=="Earth Totem"&&find(2).type==2&&find(2).mask==1&&find(3).name=="Air Totem"&&find(3).mask==2&&
               find(4).name=="Fire Totem"&&find(4).mask==4&&find(5).name=="Water Totem"&&find(5).mask==8&&
               find(21).name=="Master Totem"&&find(21).type==2&&find(21).mask==0xf);
        LocalGameplay g;std::string error;
        auto bad=gCategories;bad.push_back(bad.front());
        assert(!g.setTotemCategories(bad,error)&&error=="Invalid or duplicate TotemCategory.dbc row");
        std::cout<<"PASS TotemCategory.dbc: 32 rows; Earth / Air / Fire / Water Totem type 2 masks 1 / 2 / 4 / 8, Master Totem "
                   "type 2 mask 15; a duplicate row is refused\n";
    }
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),t("SpellIcon"),
        t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"),t("SummonProperties"));
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::retireUnreachablePassives(imported);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto refusal=[&](uint32_t id)->std::string{
        if(const auto* d=find(id))return d->unsupportedReason;
        for(const auto& r:imported.audit)if(r.id==id)return r.status;
        return "absent";
    };
    auto catalog=std::make_shared<LocalWorldCatalog>();
    {std::string error;if(!catalog->load(argv[2],error)){std::cerr<<"catalog: "<<error<<"\n";return 1;}}
    // --- the decoder ---------------------------------------------------------------------------------
    std::vector<LocalSpellDefinition> set;
    {
        struct Family { const uint32_t* ids; size_t count; uint8_t slot, target; uint32_t category; };
        const Family families[]={{kStoneskin,std::size(kStoneskin),2,41,2},{kStrength,std::size(kStrength),2,41,2},
            {kFireRes,std::size(kFireRes),3,42,5},{kFrostRes,std::size(kFrostRes),1,44,4},{kNatureRes,std::size(kNatureRes),4,43,3},
            {kManaSpring,std::size(kManaSpring),3,42,5},{&kWindfury,1,4,43,3},
            {&kWrathOfAir,1,4,43,3},{kFlametongue,std::size(kFlametongue),1,44,4}};
        size_t ranks=0;
        for(const auto& f:families)for(size_t i=0;i<f.count;++i) {
            const auto& d=admitted(f.ids[i]);++ranks;
            assert(d.totemSlot==f.slot&&d.totemTarget==f.target&&d.totemHealth==5&&d.totemCategories[0]==f.category&&!d.totemCategories[1]);
            assert(d.totemEntry&&localTotemCreature(d.totemEntry)&&localTotemCreature(d.totemEntry)->spell0==d.totemAuraSpell);
            assert(!d.damage&&!d.heal&&!d.areaAuraProfile&&d.durationMs);
            const auto& a=admitted(d.totemAuraSpell);
            assert(a.areaAuraProfile==kLocalAreaAuraProfileTotem&&a.triggeredOnly&&a.areaAuraRadius==30.f&&!a.durationMs&&!a.indefiniteDuration);
            set.push_back(d);
            if(std::none_of(set.begin(),set.end(),[&](const auto& s){return s.id==a.id;}))set.push_back(a);
        }
        assert(ranks==54);
        // Stoneskin: armor (22, misc 1); Strength of Earth: strength and
        // agility (29, misc 0 and 1) and the zero-amount marker (52); the
        // resistance totems: one school each (143).
        const auto& stoneskin=admitted(58754);
        assert(stoneskin.areaAuraEffectMask==1&&stoneskin.areaAuraTypes[0]==22&&stoneskin.areaAuraMiscValues[0]==1&&stoneskin.areaAuraAmounts[0]==1150);
        const auto& strength=admitted(58646);
        assert(strength.areaAuraEffectMask==7&&strength.areaAuraTypes==(std::array<uint8_t,3>{29,29,52})&&
               strength.areaAuraMiscValues[0]==0&&strength.areaAuraMiscValues[1]==1&&strength.areaAuraAmounts==(std::array<int32_t,3>{155,155,0}));
        // SpellInfoCorrections: rank 1's strength effect keeps effect 0's 30 yd, not its own 20.
        assert(admitted(8076).areaAuraRadius==30.f&&admitted(8076).areaAuraAmounts[0]==10);
        assert(admitted(58740).areaAuraTypes[0]==143&&admitted(58740).areaAuraMiscValues[0]==4&&admitted(58740).areaAuraAmounts[0]==130);
        assert(admitted(58744).areaAuraMiscValues[0]==16&&admitted(58750).areaAuraMiscValues[0]==8);
        // 3.83 Mana Spring: MOD_POWER_REGEN on POWER_MANA (85, misc 0), 16..91 per 5 s;
        // Windfury Totem: MOD_MELEE_HASTE (138) 16 %; both 30 yd.
        for(size_t i=0;i<std::size(kManaSpring);++i) {
            const auto& a=admitted(admitted(kManaSpring[i]).totemAuraSpell);
            assert(a.areaAuraEffectMask==1&&a.areaAuraTypes[0]==85&&a.areaAuraMiscValues[0]==0&&a.areaAuraAmounts[0]==int32_t(kManaSpringAmount[i]));
            assert(admitted(kManaSpring[i]).manaPercent==4);
        }
        assert(admitted(kManaSpring[0]).totemAuraSpell==5677&&admitted(58774).totemAuraSpell==58777);
        assert(admitted(kWindfury).totemAuraSpell==8515&&admitted(8515).areaAuraTypes[0]==138&&admitted(8515).areaAuraAmounts[0]==16&&
               admitted(kWindfury).manaPercent==11);
        // 3.84 Wrath of Air: MOD_CASTING_SPEED_NOT_STACK (65) 5 %; Flametongue:
        // MOD_DAMAGE_DONE on the magic schools (13, 126) and MOD_HEALING_DONE
        // (135, 127), 25..144 - both on the totem once SpellInfoCorrections set
        // their TargetA (the DBC's 18 / 22).
        {const auto& a=admitted(2895);assert(a.areaAuraEffectMask==1&&a.areaAuraTypes[0]==65&&a.areaAuraAmounts[0]==5&&a.areaAuraRadius==30.f);}
        for(size_t i=0;i<std::size(kFlametongue);++i) {
            const auto& a=admitted(admitted(kFlametongue[i]).totemAuraSpell);
            assert(a.areaAuraEffectMask==3&&a.areaAuraTypes[0]==13&&a.areaAuraTypes[1]==135&&a.areaAuraMiscValues[0]==126&&
                   a.areaAuraMiscValues[1]==127&&a.areaAuraAmounts[0]==int32_t(kFlametongueAmount[i])&&a.areaAuraAmounts[1]==a.areaAuraAmounts[0]);
        }
        assert(admitted(58656).totemAuraSpell==58655&&admitted(kWrathOfAir).totemAuraSpell==2895);
        // Totemic Recall: SPELL_EFFECT_DESTROY_ALL_TOTEMS (110), CalcValue 25, no cost.
        {const auto& r=admitted(kTotemicRecall);assert(r.totemRecallPct==25&&r.totemRecallSlot==0&&!r.mana&&!r.manaPercent&&!r.totemSlot);}
        // Totemic Focus now has its affected spells (the admitted totems' cost); 3.83
        // Improved Windfury Totem (EFFECT1 +2/+4 on 8515), Guardian Totems (ALL_EFFECTS
        // +10/+20 % on Stoneskin) and Enhancing Totems (+5/+10 % on Strength of Earth).
        for(const auto id:{16173u,16222u,16223u,16224u,16225u,29192u,29193u,16258u,16293u,16259u,16295u})(void)admitted(id);
        // Every other totem keeps its own reason.
        assert(refusal(3599)=="Totem creature spell 3606: A totem aura with a cast time, a cost or a proc is not implemented");
        // 3.87 Healing Stream Totem and 3.89 Tremor and Cleansing Totem are
        // admitted (local_pulse_totems).
        for(const auto id:{8143u,8170u})(void)admitted(id);
        // 4.112 Earth Elemental Totem: 5 yd away, its guardian for two minutes with Angered Earth.
        {const auto& r=admitted(2062);assert(r.totemPlaceDistance==5.f&&r.totemGuardianEntry==15352&&r.totemGuardianDurationMs==120000&&
            r.guardianTauntRadius==15.f&&r.guardianTauntThreat==1100);}
        // 4.113 Fire Elemental Totem: its guardian with Fire Blast, Fire Nova and Fire Shield.
        {const auto& r=admitted(2894);assert(r.totemGuardianEntry==15438&&r.guardianBlastMin==110&&r.guardianBlastMax==130&&
            r.guardianNovaMin==148&&r.guardianNovaMax==170&&r.guardianNovaCastMs==2000&&r.guardianShieldBase==1&&!r.guardianTauntRadius);}
        // 4.109 Stoneclaw Totem: the threat pulse, the scripted totem absorb and the stun proc.
        {const auto& r=admitted(5730);assert(r.totemPulseSpell==5729&&r.totemPulseMs==2000&&r.stoneclawAbsorb==21&&
            r.stoneclawAbsorbSpell==55277&&r.stoneclawStunSpell==39796&&r.stoneclawStunChance==50);}
        // 4.110 Grounding Totem: SPELL_MAGNET in 30 yd, cast afresh every 10 s.
        {const auto& r=admitted(8177);assert(r.totemMagnetRadius==30.f&&r.totemMagnetRefreshMs==10000&&!r.totemAuraSpell&&!r.totemPulseSpell);}
        assert(refusal(6495)=="A totem summon beside another effect is not implemented");
        // 3.86 Magma Totem is admitted (local_pulse_totems).
        // Restorative Totems' Healing Stream part is a dummy (a script).
        assert(refusal(16206).rfind("Unsupported effect 6",0)==0);
        // The catalog: the four element totems, a Master Totem relic, a tool with its skill.
        LocalItemDefinition item;std::string error;
        assert(catalog->item(kEarthTotem,item,error)&&item.totemCategory==2&&!item.requiredSkill);
        assert(catalog->item(kFireTotem,item,error)&&item.totemCategory==4);
        assert(catalog->item(kMasterTotem,item,error)&&item.totemCategory==21);
        assert(catalog->item(25,item,error)&&!item.totemCategory);
        std::cout<<"PASS decoder: 54 totem ranks - Stoneskin 1-10 and Strength of Earth 1-8 (earth, front right), Fire Resistance "
                   "1-6 and Mana Spring 1-8 (water, back right), Frost Resistance 1-6 and Flametongue 1-8 (fire, front left), "
                   "Nature Resistance 1-6, Windfury and Wrath of Air (air, back left) - health 5, their TotemCategory, their "
                   "creature spell 0 a 30 yd raid aura (Mana Spring 16..91 mana per 5 s, Windfury 16 % melee haste, Wrath of "
                   "Air 5 % casting speed, Flametongue 25..144 spell power); Totemic Recall 25 %; Totemic Focus, Improved "
                   "Windfury Totem, Guardian and Enhancing Totems admitted; the other totems refused each for its own reason; "
                   "the catalog's element totems and Master Totem relics\n";
    }
    for(const auto id:{16225u,29193u,16293u,16295u,kTotemicRecall})set.push_back(admitted(id));
    for(const auto id:{8091u,58449u,57623u,48935u,48936u,2060u,1243u})set.push_back(admitted(id));
    // --- Spell::CheckItems: the TotemCategory ----------------------------------------------------------
    {
        Fixture f(set,catalog,{{7,0}},1);
        auto& p=f.party[0];
        p.inventory.clear();
        assert(!f.cast(0,58753)&&f.message=="Requires Earth Totem"&&f.totems().empty());
        p.inventory.push_back({kFireTotem,1});
        assert(!f.cast(0,58753)&&f.message=="Requires Earth Totem");
        // The bank is not asked (HasItemTotemCategory walks the bags and the equipment).
        p.bank[0]={kEarthTotem,1};
        assert(!f.cast(0,58753)&&f.message=="Requires Earth Totem");
        p.bank[0]={};
        // A Master Totem (type 2, mask 15) holds every element.
        p.inventory.push_back({kMasterTotem,1});
        f.mustCast(0,58753);f.mustCast(0,58739);f.mustCast(0,58745);f.mustCast(0,58749);
        assert(f.totems().size()==4);
        // The relic equipped counts too.
        p.inventory.clear();p.inventory.push_back({kMasterTotem,1});p.equipment[17]=kMasterTotem;
        f.mustCast(0,58643);
        p.inventory.clear();p.equipment[17]=0;p.inventory.push_back({kEarthTotem,1});
        f.mustCast(0,58753);
        std::cout<<"PASS CheckItems: no Earth Totem is \"Requires Earth Totem\" (a Fire Totem or one in the bank does not "
                   "serve); an Earth Totem or a Master Totem relic (in the bags or equipped) serves every element\n";
    }
    // --- the summon: slot, place, display, level, health, duration ------------------------------------
    {
        Fixture f(set,catalog,{{7,0}},1);
        auto& p=f.party[0];p.orientation=0.5f;
        f.mustCast(0,58753);
        const auto* totem=f.totem(58753);assert(totem&&f.totems().size()==1);
        const float angle=0.5f-3.14159265f/4.f;
        assert(std::abs(totem->x-3.f*std::cos(angle))<1e-4f&&std::abs(totem->y-3.f*std::sin(angle))<1e-4f&&totem->z==p.z);
        assert(totem->orientation==0.5f&&totem->entry==31176&&totem->displayId==30757&&totem->level==80&&
               totem->health==5&&totem->maxHealth==5&&totem->remainingMs==admitted(58753).durationMs&&
               totem->react==LocalPetReact::Passive&&totem->name=="Stoneskin Totem X"&&validLocalPet(*totem));
        // Each element in its own slot; the display by slot for the Orc.
        f.mustCast(0,58739);f.mustCast(0,58745);f.mustCast(0,58749);
        assert(f.totems().size()==4&&f.totem(58739)->displayId==30759&&f.totem(58745)->displayId==30758&&f.totem(58749)->displayId==30756);
        // A Tauren's are 4588..; a Human has no row and display 0.
        assert(localTotemModel(2,6)==4588&&localTotemModel(2,1)==0&&localTotemCombatReach(4588)==1.f&&localTotemCombatReach(30757)==kLocalTotemDefaultReach);
        // The slot's previous totem goes: Strength of Earth replaces Stoneskin.
        const auto stoneskinGuid=totem->guid;
        f.mustCast(0,58643);
        assert(f.totems().size()==4&&!f.totem(58753)&&f.totem(58643)&&!f.game.pets().empty());
        for(const auto& v:f.game.pets())assert(v.guid!=stoneskinGuid);
        // The duration runs out: 5 minutes.
        assert(admitted(58753).durationMs==300000);
        f.tick(299000);assert(f.totems().size()==4);
        f.tick(1500);assert(f.totems().empty()&&p.areaAuras.empty());
        std::cout<<"PASS summon: 3 yd from the shaman at facing -45 deg (earth), the owner's level, 5 health, the Orc display "
                   "of each slot, 5 minutes; one totem per slot - the new one replaces the old\n";
    }
    // --- the raid aura: the owner, the party, the radius from the totem ------------------------------
    {
        // 0 the shaman at the origin; 1 in the party 31.4 yd from the totem; 2 in the party 32.1 yd away;
        // 3 in the party 30.5 yd from the shaman but 32.7 yd from the totem; 4 not grouped, 5 yd away.
        Fixture f(set,catalog,{{7,0},{1,33.5f},{1,34.2f},{1,-30.5f},{1,5}},4);
        std::array<uint32_t,5> before{};for(size_t i=0;i<5;++i)before[i]=f.armor(i);
        f.mustCast(0,58753);
        const auto* totem=f.totem(58753);
        const auto reach=30.f+kLocalTotemDefaultReach+kLocalDefaultCombatReach;
        const auto dist=[&](size_t i){const auto& m=f.party[i];return std::sqrt((m.x-totem->x)*(m.x-totem->x)+(m.y-totem->y)*(m.y-totem->y));};
        assert(dist(1)<reach&&dist(2)>reach&&dist(3)>reach&&std::abs(f.party[3].x)<reach);
        assert(f.armor(0)==before[0]+1150&&f.armor(1)==before[1]+1150&&f.armor(2)==before[2]&&f.armor(3)==before[3]&&f.armor(4)==before[4]);
        const auto* a=f.app(0,58754);assert(a&&a->emitterGuid==totem->guid&&a->amount==1150&&a->effective);
        // Moving in and out: the 500 ms reconciliation.
        f.party[2].x=33.5f;f.tick(500);assert(f.armor(2)==before[2]+1150);
        f.party[1].x=60;f.tick(500);assert(f.armor(1)==before[1]);
        // The owner takes it ungrouped too, and a dead recipient takes none.
        f.party[2].dead=true;f.party[2].health=0;f.tick(500);assert(!f.app(2,58754));
        std::cout<<"PASS raid aura: +1150 armor on the shaman and the party within 30 yd + both combat reaches of the TOTEM "
                   "(not of the shaman); none outside the group; entering and leaving within 500 ms; a dead member none\n";
    }
    {
        // Strength of Earth: strength and agility; the resistance totems.
        Fixture f(set,catalog,{{7,0},{1,5}},2);
        const auto s0=f.stats(1);
        f.mustCast(0,58643);f.mustCast(0,58739);f.mustCast(0,58745);f.mustCast(0,58749);
        const auto s1=f.stats(1);
        assert(s1[0]==s0[0]+155&&s1[1]==s0[1]+155&&s1[2]==s0[2]&&s1[3]==s0[3]&&s1[4]==s0[4]);
        assert(f.resist(1)==(std::array<uint16_t,6>{0,130,130,130,0,0}));
        // Destroying one (CMSG_TOTEM_DESTROYED, slot 1-4) ends its aura at once.
        assert(!f.destroy(0,5)&&f.message=="Invalid totem slot");
        assert(f.destroy(0,3)&&f.message=="Totem destroyed"&&!f.totem(58739)&&f.resist(1)==(std::array<uint16_t,6>{0,0,130,130,0,0}));
        assert(!f.destroy(0,3)&&f.message=="No totem in that slot");
        // Another member's request names its own slots only.
        assert(!f.destroy(1,1)&&f.message=="No totem in that slot"&&f.totem(58745));
        std::cout<<"PASS Strength of Earth +155 strength and agility; Fire / Frost / Nature Resistance 130 each; DestroyTotem "
                   "unsummons the caster's own slot and nothing else\n";
    }
    // --- EXCLUSIVE_HIGHEST: the scrolls and Horn of Winter ----------------------------------------------
    {
        Fixture f(set,catalog,{{7,0},{6,5}},2);
        auto& dk=f.party[1];
        dk.inventory.push_back({kScrollProtection,2});dk.inventory.push_back({kScrollStrength,2});
        const auto armor0=f.armor(1);
        // A held weaker group-mate is outweighed and removed when the totem arrives (1150 > 65).
        assert(f.use(1,kScrollProtection)&&f.armor(1)==armor0+65);
        f.mustCast(0,58753);
        assert(f.armor(1)==armor0+1150&&std::none_of(dk.statAuras.begin(),dk.statAuras.end(),[](const auto& a){return a.spellId==8091;}));
        // Now the scroll bounces on the stronger totem aura.
        assert(!f.use(1,kScrollProtection)&&f.message=="A more powerful spell is already active"&&f.armor(1)==armor0+1150);
        // Horn of Winter (155 strength and agility, two aura effects) against Strength of Earth
        // (155, three): the tie goes to the aura of more effects. The Horn targets an area,
        // so the cast is not bounced (Spell::CheckCast) - its aura on the knight is.
        f.mustCast(0,58643);
        const auto s=f.stats(1);
        f.mustCast(1,57623);
        assert(std::none_of(dk.statAuras.begin(),dk.statAuras.end(),[](const auto& a){return a.spellId==57623;})&&f.stats(1)==s&&f.app(1,58646));
        // A scroll of strength (30) bounces too.
        assert(!f.use(1,kScrollStrength)&&f.message=="A more powerful spell is already active"&&f.stats(1)==s);
        // Without the totem the Horn applies; the totem dropped again outweighs the held
        // Horn (equal amounts, three effects to two) and removes it.
        assert(f.destroy(0,2));
        dk.categoryCooldowns.clear();f.mustCast(1,57623);
        assert(std::any_of(dk.statAuras.begin(),dk.statAuras.end(),[](const auto& a){return a.spellId==57623;}));
        const auto horn=f.stats(1);
        f.mustCast(0,58643);f.tick(500);
        assert(f.stats(1)==horn&&std::none_of(dk.statAuras.begin(),dk.statAuras.end(),[](const auto& a){return a.spellId==57623;})&&f.app(1,58646));
        std::cout<<"PASS EXCLUSIVE_HIGHEST: Stoneskin outweighs a held Scroll of Protection and bounces a new one; Strength of "
                   "Earth bounces Horn of Winter (equal amount, more effects) and a Scroll of Strength, and outweighs a held Horn\n";
    }
    // --- the owner: death, a map change, the specialization switch; never saved -------------------------
    {
        Fixture f(set,catalog,{{7,0},{1,5}},2);
        auto& p=f.party[0];
        f.mustCast(0,58753);assert(f.app(1,58754));
        p.mapId=1;f.tick(250);assert(f.totems().empty()&&!f.app(1,58754));
        p.mapId=0;f.mustCast(0,58753);assert(f.totems().size()==1);
        p.dead=true;p.health=0;f.tick(250);assert(f.totems().empty()&&!f.app(1,58754));
        p.dead=false;p.health=p.maxHealth;
        // A taxi flight on the same map keeps it (only the owner's death, logout or map change end it).
        f.mustCast(0,58753);p.flight.active=true;f.tick(250);assert(f.totems().size()==1);p.flight.active=false;
        // Logout: the owner leaves the players.
        {std::vector<LocalRealmPlayer*> rest{&f.party[1]};f.game.tick(.25f,rest);}
        assert(f.totems().empty());
        // The summon at the pet bound: a totem does not count against the pets.
        assert(kLocalMaxOwnedCreatures==kLocalMaxPets+kLocalMaxTotems);
        std::cout<<"PASS lifetime: a map change, the owner's death and logout unsummon the totems; a flight keeps them\n";
    }
    {
        // Totemic Focus 5/5: 25 % off a totem's mana cost.
        const auto& talent=admitted(16225);
        Fixture plain(set,catalog,{{7,0}},1),focus(set,catalog,{{7,0}},1,{{talent.talentId,talent.talentRank}});
        auto& a=plain.party[0];auto& b=focus.party[0];
        a.mana=a.maxMana;b.mana=b.maxMana;
        a.globalCooldownMs=0;b.globalCooldownMs=0;
        assert(plain.game.execute(a,{LocalAction::CastSpell,0,58753},plain.all(),plain.message));
        assert(focus.game.execute(b,{LocalAction::CastSpell,0,58753},focus.all(),focus.message));
        const auto full=a.maxMana-a.mana,cheap=b.maxMana-b.mana;
        // 10 % of the shaman's base mana (4396), then SPELLMOD_COST -25 % (Player::ApplySpellMod: float, truncated).
        assert(full==439&&cheap==uint32_t(float(full)*0.75f)&&cheap==329);
        std::cout<<"PASS Totemic Focus 5/5: Stoneskin Totem X costs 329 mana instead of 439\n";
    }
    // --- 3.83 Mana Spring: MOD_POWER_REGEN, only the stronger of it and a Blessing of Wisdom ----------
    {
        // 0 the shaman; 1 a paladin in the party; 2 the same paladin outside it (the control).
        Fixture f(set,catalog,{{7,0},{2,5},{2,5}},2);
        auto& in=f.party[1];auto& out=f.party[2];
        const auto run=[&](unsigned ms){in.mana=out.mana=0;f.tick(ms);return int64_t(in.mana)-int64_t(out.mana);};
        assert(run(5000)==0);
        f.mustCast(0,58774);
        const auto* a=f.app(1,58777);assert(a&&a->amount==91&&!f.app(2,58777)&&f.app(0,58777));
        // 91 per 5 s, whatever the step (the remainder carries).
        assert(run(5000)==91&&run(2500)==45&&run(2500)==46);
        // Blessing of Wisdom 8 (73) beside Mana Spring 8 (91): one group (1105), 91 counts.
        f.mustCast(1,48935);f.mustCast(2,48935);
        assert(run(5000)==91-73);
        // Blessing of Wisdom 9 (92): the Blessing counts, the totem adds nothing.
        f.mustCast(1,48936);f.mustCast(2,48936);
        assert(run(5000)==0&&f.app(1,58777));
        // The totem gone: nothing either way.
        assert(f.destroy(0,3));
        assert(run(5000)==0);
        // A lower rank beside the Blessing: rank 1 (16) under Blessing of Wisdom 9.
        f.mustCast(0,5675);assert(f.app(1,5677)&&f.app(1,5677)->amount==16);
        assert(run(5000)==0);
        std::cout<<"PASS Mana Spring: 91 mana per 5 s to the party (the remainder carried across steps); beside Blessing of "
                   "Wisdom (EXCLUSIVE_SAME_EFFECT 1105) only the stronger counts - 91 over 73, 92 over 91\n";
    }
    // --- 3.83 Windfury Totem: MOD_MELEE_HASTE, the running swing rescaled -------------------------------
    {
        // 0 the shaman; 1 a warrior in the party; 2 a second shaman, grouped later.
        Fixture f(set,catalog,{{7,0},{1,5},{7,-5}},2);
        auto& in=f.party[1];
        const float base=localMeleeSpeed(in,*f.c);assert(base>0);
        in.meleePeriodMain=base;in.attackTimer=base/2;
        f.mustCast(0,kWindfury);
        const auto* a=f.app(1,8515);assert(a&&a->amount==16&&!f.app(2,8515));
        const float fast=localMeleeSpeed(in,*f.c);
        assert(std::abs(fast-float(double(base)/1.16))<1e-5f);
        // ApplyAttackTimePercentMod: the running swing keeps its fraction.
        assert(std::abs(in.attackTimer-fast/2)<1e-5f&&in.meleePeriodMain==fast);
        // A second shaman's Windfury Totem does not stack (the same rank chain).
        f.party[2].inventory.push_back({kAirTotem,1});
        assert(f.setParty({1,2,3}));
        f.mustCast(2,kWindfury);
        assert(std::count_if(in.areaAuras.begin(),in.areaAuras.end(),[](const auto& x){return x.spellId==8515;})==1&&
               std::abs(localMeleeSpeed(in,*f.c)-fast)<1e-6f);
        // Both gone: the swing slows back.
        assert(f.destroy(0,4)&&f.destroy(2,4));
        assert(!f.app(1,8515)&&localMeleeSpeed(in,*f.c)==base&&std::abs(in.attackTimer-base/2)<1e-4f);
        std::cout<<"PASS Windfury Totem: the party's melee attack time divided by 1.16 and the running swing rescaled, on arrival "
                   "and departure; a second shaman's Windfury Totem does not stack\n";
    }
    // --- 3.83 the talents on the totem auras ------------------------------------------------------------
    {
        const auto rank=[&](uint32_t id){const auto& d=admitted(id);return std::pair<uint32_t,uint8_t>{d.talentId,d.talentRank};};
        // The allocation in talent order (Guardian 609, Enhancing 610, Improved Windfury 1647).
        Fixture f(set,catalog,{{7,0},{1,5}},2,{rank(16293),rank(16295),rank(29193)});
        const auto armor0=f.armor(1);const auto s0=f.stats(1);const float base=localMeleeSpeed(f.party[1],*f.c);
        f.mustCast(0,kWindfury);f.mustCast(0,58753);
        // Improved Windfury Totem 2/2: EFFECT1 +4 -> 20 %. Guardian Totems 2/2: +20 % -> 1380 armor.
        assert(f.app(1,8515)->amount==20&&std::abs(localMeleeSpeed(f.party[1],*f.c)-float(double(base)/1.2))<1e-5f);
        assert(f.app(1,58754)->amount==1380&&f.armor(1)==armor0+1380);
        // Enhancing Totems 2/2: +10 % -> 170 strength and agility (float, truncated).
        f.mustCast(0,58643);
        assert(f.app(1,58646)->amount==170&&f.stats(1)[0]==s0[0]+170&&f.stats(1)[1]==s0[1]+170);
        std::cout<<"PASS talents: Improved Windfury Totem 20 % haste, Guardian Totems 1380 armor, Enhancing Totems 170 strength "
                   "and agility - the owner's modifiers set once at the summon\n";
    }
    // --- 3.83 Totemic Recall: the totems go, 25 % of their base costs come back ---------------------------
    {
        Fixture f(set,catalog,{{7,0},{1,5}},2);
        auto& p=f.party[0];
        const auto recall=[&](uint32_t mana){p.mana=mana;p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();
            return f.game.execute(p,{LocalAction::CastSpell,0,kTotemicRecall},f.all(),f.message);};
        // Nothing to recall: the cast lands, no mana.
        assert(recall(1000)&&p.mana==1000);
        // Mana Spring (4 % of 4396 = 175) and Windfury (11 % = 483): 658, 25 % -> 164.
        f.mustCast(0,58774);f.mustCast(0,kWindfury);
        assert(f.totems().size()==2&&f.app(1,58777)&&f.app(1,8515));
        assert(recall(1000)&&p.mana==1000+164&&f.totems().empty()&&!f.app(1,58777)&&!f.app(1,8515));
        // Stoneskin alone (10 % = 439): 109; the refund stops at the maximum.
        f.mustCast(0,58753);assert(recall(p.maxMana-50)&&p.mana==p.maxMana&&f.totems().empty());
        f.mustCast(0,58753);assert(recall(0)&&p.mana==109);
        std::cout<<"PASS Totemic Recall: Mana Spring + Windfury refund 164 mana (25 % of 175 + 483), Stoneskin 109, capped at "
                   "the maximum; the totems and their auras gone at once\n";
    }
    // --- 3.84 Wrath of Air: UNIT_MOD_CAST_SPEED on the cast time and the global cooldown -----------------
    {
        // 0 the shaman; 1 a priest in the party; 2 the same priest outside it.
        Fixture f(set,catalog,{{7,0},{5,5},{5,5}},2);
        auto& in=f.party[1];auto& out=f.party[2];
        const auto& heal=admitted(2060);
        assert(heal.sourceDamageClass==1&&heal.globalCooldownCategory==133&&heal.globalCooldownMs==1500&&localSpellCastTime(in,*f.c,heal)==3000);
        f.mustCast(0,kWrathOfAir);
        const auto* a=f.app(1,2895);assert(a&&a->amount==5&&!f.app(2,2895));
        // UNIT_MOD_CAST_SPEED x 100 / 105: Greater Heal 3000 -> 2857, the 1500 global cooldown -> 1428.
        assert(std::abs(localPlayerModCastSpeed(in,*f.c)-100.f/105.f)<1e-6f&&localPlayerModCastSpeed(out,*f.c)==1.f);
        assert(localPlayerHastedCastTime(in,*f.c,heal,3000)==2857&&localPlayerHastedGlobalCooldown(in,*f.c,heal)==1428);
        f.mustCast(1,2060);assert(in.castTotalMs==2857&&in.globalCooldownMs==1428);
        f.mustCast(2,2060);assert(out.castTotalMs==3000&&out.globalCooldownMs==1500);
        // An instant MAGIC buff: the global cooldown only.
        in.castingSpellId=0;in.castRemainingMs=0;f.mustCast(1,1243);assert(in.globalCooldownMs==1428);
        // Unit::ModSpellCastTime by the DmgClass: NONE only with SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC, MELEE never;
        // TriggerGlobalCooldown: not MELEE / RANGED, not IS_ABILITY, only category 133 at 1500 ms.
        auto none=heal;none.sourceDamageClass=0;assert(localPlayerHastedCastTime(in,*f.c,none,3000)==3000);
        none.sourceHasteAffectsPeriodic=true;assert(localPlayerHastedCastTime(in,*f.c,none,3000)==2857);
        auto melee=heal;melee.sourceDamageClass=2;assert(localPlayerHastedCastTime(in,*f.c,melee,3000)==3000&&localPlayerHastedGlobalCooldown(in,*f.c,melee)==1500);
        auto ability=heal;ability.sourceAbility=true;assert(localPlayerHastedGlobalCooldown(in,*f.c,ability)==1500);
        auto other=heal;other.globalCooldownCategory=0;assert(localPlayerHastedGlobalCooldown(in,*f.c,other)==1500);
        auto shortGcd=heal;shortGcd.globalCooldownMs=1000;assert(localPlayerHastedGlobalCooldown(in,*f.c,shortGcd)==1000);
        // The totem gone: the field back to 1.
        assert(f.destroy(0,4)&&localPlayerModCastSpeed(in,*f.c)==1.f&&localPlayerHastedCastTime(in,*f.c,heal,3000)==3000);
        std::cout<<"PASS Wrath of Air: UNIT_MOD_CAST_SPEED x 100/105 - Greater Heal 3000 -> 2857 ms, the global cooldown 1500 -> "
                   "1428 ms, outside the party neither; NONE spells only with HASTE_AFFECTS_PERIODIC, MELEE never; the global "
                   "cooldown only for category 133 at 1500 ms, not an IS_ABILITY, MELEE or RANGED spell\n";
    }
    // --- 3.84 Flametongue: spell power of the magic schools and healing ---------------------------------
    {
        const auto rank=[&](uint32_t id){const auto& d=admitted(id);return std::pair<uint32_t,uint8_t>{d.talentId,d.talentRank};};
        Fixture f(set,catalog,{{7,0},{8,5}},2);
        auto& mage=f.party[1];
        const auto fire0=localPlayerSpellPower(mage,*f.c,false,4),phys0=localPlayerSpellPower(mage,*f.c,false,1),heal0=localPlayerSpellPower(mage,*f.c,true,127);
        f.mustCast(0,58656);
        assert(f.app(1,58655)&&f.app(1,58655)->amount==144);
        assert(localPlayerSpellPower(mage,*f.c,false,4)==fire0+144&&localPlayerSpellPower(mage,*f.c,false,32)==fire0+144&&
               localPlayerSpellPower(mage,*f.c,false,1)==phys0&&localPlayerSpellPower(mage,*f.c,true,127)==heal0+144);
        // The equipment-only term stays as it was.
        assert(localPlayerSpellPower(mage,false)==fire0);
        // Enhancing Totems 2/2: +10 % -> 158.
        Fixture g(set,catalog,{{7,0},{8,5}},2,{rank(16295)});
        g.mustCast(0,58656);
        assert(g.app(1,58655)->amount==158&&localPlayerSpellPower(g.party[1],*g.c,false,4)==localPlayerSpellPower(g.party[1],false)+158);
        std::cout<<"PASS Flametongue: +144 spell power on the magic schools and +144 healing to the party, nothing on physical; "
                   "Enhancing Totems 2/2 158\n";
    }
    std::cout<<"ALL TOTEM TESTS PASSED\n";
}
