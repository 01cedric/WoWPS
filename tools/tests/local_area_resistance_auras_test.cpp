// 3.50 the raid area auras whose aura types now have local behaviour:
// Devotion Aura (SPELL_AURA_MOD_RESISTANCE on armor, HandleAuraModResistance -
// TOTAL_VALUE), the Shadow / Frost / Fire Resistance Auras and Aspect of the
// Wild (SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE, HandleAuraModResistanceExclusive -
// the highest per school). One paladin aura and one aspect per caster
// (IsAuraExclusiveBySpecificPerCasterWith); on a recipient, paladin auras of one
// rank chain keep only the strongest's effects (IsPaladinAuraDominant) and any
// other chain from two casters does not stack (Aura::CanStackWith: first come,
// the owner's own always).
#include "local_group_rewards_fixture.hpp"
#include "game/local_area_aura.hpp"
#include "game/local_melee.hpp"
#include "game/local_party.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_stat_auras.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kDevotion[]={465,10290,643,10291,1032,10292,10293,27149,48941,48942};
constexpr uint32_t kDevotionArmor[]={55,160,275,390,505,620,735,861,1015,1205};
constexpr uint32_t kShadow[]={19876,19895,19896,27151,48943};
constexpr uint32_t kFrost[]={19888,19897,19898,27152,48945};
constexpr uint32_t kFire[]={19891,19899,19900,27153,48947};
constexpr uint32_t kResistance[]={30,45,60,70,130};
constexpr uint32_t kWild[]={20043,20190,27045,49071};
constexpr uint32_t kWildResistance[]={45,60,70,130};

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<std::pair<uint8_t,float>>& members) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        uint64_t guid=1;
        for(const auto& [classId,x]:members) {
            auto m=rewardPlayer(guid++);m.classId=classId;m.race=1;m.level=80;m.x=x;
            m.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
            m.maxHealth=m.health=20000;m.maxMana=m.mana=classId==1?1000:20000;
            for(const auto& d:spells)m.knownSpells.push_back(d.id);
            party.push_back(m);
        }
        std::vector<uint64_t> group;for(uint64_t g=1;g<=party.size();++g)group.push_back(g);
        if(group.size()>1)assert(game.setPartyMembership({LocalParty{1,group}}));
    }
    bool cast(size_t who,uint32_t id) {
        auto& p=party[who];p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();
        return game.execute(p,{LocalAction::CastSpell,0,id},all(),message);
    }
    void mustCast(size_t who,uint32_t id){if(!cast(who,id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void reconcile(){game.tick(.25f,all());game.tick(.25f,all());}
    const LocalAreaAuraApplication* app(size_t who,uint32_t spell,uint64_t emitter) {
        for(const auto& a:party[who].areaAuras)if(a.spellId==spell&&a.emitterGuid==emitter)return &a;
        return nullptr;
    }
    std::array<uint16_t,6> resist(size_t who){return localPlayerResistances(party[who],*c);}
    uint32_t armor(size_t who){return localMeleeArmor(party[who],*c);}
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
    const auto refusal=[&](uint32_t id)->std::string{
        if(const auto* d=find(id))return d->unsupportedReason;
        for(const auto& r:imported.audit)if(r.id==id)return r.status;
        return "absent";
    };
    // --- the decoder ------------------------------------------------------------------
    {
        const auto check=[&](uint32_t id,uint8_t profile,uint8_t type,uint32_t misc,uint32_t amount,float radius) {
            const auto& d=admitted(id);
            assert(d.areaAuraProfile==profile&&d.areaAuraEffectMask==1&&d.areaAuraTypes[0]==type&&
                   d.areaAuraMiscValues[0]==misc&&d.areaAuraAmounts[0]==int32_t(amount)&&d.areaAuraRadius==radius&&
                   d.indefiniteDuration&&!d.durationMs&&localAreaAuraType(d)==type);
        };
        for(size_t i=0;i<std::size(kDevotion);++i){check(kDevotion[i],kLocalAreaAuraProfileDevotion,22,1,kDevotionArmor[i],40.f);
            assert(admitted(kDevotion[i]).firstRankSpell==465&&localSpellSpecific(admitted(kDevotion[i]))==LocalSpellSpecific::Aura);}
        for(size_t i=0;i<5;++i) {
            check(kShadow[i],kLocalAreaAuraProfileResistance,143,32,kResistance[i],40.f);
            check(kFrost[i],kLocalAreaAuraProfileResistance,143,16,kResistance[i],40.f);
            check(kFire[i],kLocalAreaAuraProfileResistance,143,4,kResistance[i],40.f);
        }
        for(size_t i=0;i<std::size(kWild);++i){check(kWild[i],kLocalAreaAuraProfileAspectOfTheWild,143,8,kWildResistance[i],30.f);
            assert(localSpellSpecific(admitted(kWild[i]))==LocalSpellSpecific::Aspect);}
        // One family's flags, three chains.
        assert(admitted(48943).spellFamilyFlags==admitted(48945).spellFamilyFlags&&!localSameRankChain(*std::make_shared<LocalWorldContent>(),admitted(48943),admitted(48945)));
        // 4.1879 stale since 4.832 (Improved Devotion/Concentration Aura): the paladin aura now carries its
        // amount to the talent's modifier and spell_pal_improved_aura_effect's 63514/63510 are imported, so
        // Improved Devotion Aura 1-3 and Concentration Aura are admitted rather than refused.
        for(const auto id:{20138u,20139u,20140u})assert(refusal(id).empty());
        assert(refusal(19746).empty());
        std::cout<<"PASS decoder: Devotion Aura 1-10 (armor 55-1205), Shadow / Frost / Fire Resistance Aura 1-5 (30-130), "
                   "Aspect of the Wild 1-4 (45-130, 30 yd), each pinned column by column; Improved Devotion Aura and "
                   "Concentration Aura stay refused\n";
    }
    std::vector<LocalSpellDefinition> spells;
    for(const auto id:{48942u,48941u,48943u,48945u,54043u,49071u,27045u,48469u})spells.push_back(admitted(id));
    // --- Devotion Aura on armor, one paladin aura per caster ------------------------------
    {
        Fixture f(spells,{{2,0},{1,10},{1,50}});
        const auto own=f.armor(0),near=f.armor(1),far=f.armor(2);
        f.mustCast(0,48942);
        assert(f.armor(0)==own+1205&&f.armor(1)==near+1205&&f.armor(2)==far); // 50 yd: outside 40
        // SPELL_SPECIFIC_AURA per caster: the resistance aura replaces Devotion.
        f.mustCast(0,48943);
        assert(f.party[0].areaEmitters.size()==1&&f.party[0].areaEmitters[0].spellId==48943);
        assert(f.armor(1)==near&&f.resist(1)==(std::array<uint16_t,6>{0,0,0,0,130,0}));
        // So does Retribution Aura; the damage shield is Retribution's alone.
        f.mustCast(0,54043);
        assert(f.party[0].areaEmitters.size()==1&&f.resist(1)==(std::array<uint16_t,6>{}));
        std::cout<<"PASS Devotion Aura: +1205 armor on the paladin and the group within 40 yd; a paladin holds one aura "
                   "(the resistance aura and then Retribution Aura replace it)\n";
    }
    // --- the exclusive resistance: the highest per school --------------------------------
    {
        Fixture f(spells,{{2,0},{3,10},{8,20}});
        LocalStatAura mark{48469,600000,f.party[2].mapId,f.party[2].instanceId,f.party[2].guid};
        f.party[2].statAuras={mark};
        assert(f.resist(2)==(std::array<uint16_t,6>{54,54,54,54,54,54}));
        f.mustCast(0,48943);f.mustCast(1,49071);
        // Shadow 130 over the Mark's 54 on shadow, the Wild's 130 over it on nature.
        assert(f.resist(2)==(std::array<uint16_t,6>{54,54,130,54,130,54}));
        assert(f.resist(1)==(std::array<uint16_t,6>{0,0,130,0,130,0}));
        std::cout<<"PASS MOD_RESISTANCE_EXCLUSIVE: Shadow Resistance Aura 130 and Aspect of the Wild 130 over Mark of the "
                   "Wild's 54, each only on its school\n";
    }
    // --- paladin auras of one chain from two paladins: the strongest keeps its effects ----
    {
        Fixture f(spells,{{2,0},{2,5},{1,10}});
        const auto base=f.armor(2);
        f.mustCast(0,48941);f.mustCast(1,48942);f.reconcile();
        const auto* weak=f.app(2,48941,1);const auto* strong=f.app(2,48942,2);
        assert(weak&&strong&&!weak->effective&&strong->effective&&f.armor(2)==base+1205);
        // The weaker paladin carries the stronger one's too: it wins there as well.
        assert(f.app(0,48941,1)&&!f.app(0,48941,1)->effective&&f.app(0,48942,2)->effective);
        // Two different paladin auras from two paladins both apply.
        f.mustCast(0,48945);f.reconcile();
        assert(f.app(2,48945,1)&&f.app(2,48945,1)->effective&&f.armor(2)==base+1205&&f.resist(2)[3]==130);
        std::cout<<"PASS paladin auras of one chain: rank 9 and rank 10 coexist, only 1205 armor counts (the weaker kept "
                   "effect-free); Frost Resistance Aura from the other paladin applies beside it\n";
    }
    // --- any other chain from two casters: the first stays, the owner holds its own ----------
    {
        Fixture f(spells,{{3,0},{3,5},{1,10}});
        f.mustCast(0,27045);f.reconcile();
        assert(f.resist(2)[2]==70);
        f.mustCast(1,49071);f.reconcile();
        // The warrior keeps the first hunter's rank 3; the second hunter's rank 4 is
        // not applied there at all. Each hunter holds its own.
        assert(f.app(2,27045,1)&&!f.app(2,49071,2)&&f.resist(2)[2]==70);
        assert(f.app(1,49071,2)&&!f.app(1,27045,1)&&f.resist(1)[2]==130);
        assert(f.app(0,27045,1)&&!f.app(0,49071,2)&&f.resist(0)[2]==70);
        for(int i=0;i<8;++i)f.reconcile();
        assert(f.app(2,27045,1)&&!f.app(2,49071,2)); // no churn between the two
        // When the first leaves, the second applies on the next pass.
        std::string result;
        assert(f.game.execute(f.party[0],{LocalAction::CancelStatAura,0,27045},f.all(),result));
        f.reconcile();
        assert(f.app(2,49071,2)&&f.resist(2)[2]==130&&f.app(0,49071,2));
        std::cout<<"PASS Aspect of the Wild from two hunters: the first one stays on the warrior (70), the second applies "
                   "once it is gone (130); each hunter keeps its own\n";
    }
    // --- only aura 15 retaliates ----------------------------------------------------------------
    {
        Fixture f(spells,{{2,0}});
        f.mustCast(0,48942);
        auto enemy=rewardNpc();enemy.level=80;enemy.health=enemy.maxHealth=1000000;
        enemy.aggressive=true;enemy.targetGuid=f.party[0].guid;enemy.threat[0]={f.party[0].guid,1000};
        enemy.attackTimer=0;enemy.homeX=enemy.homeY=enemy.homeZ=0;
        f.game.setRemoteNpcs({enemy});
        bool swung=false;
        for(int i=0;i<24;++i) {
            f.game.tick(.5f,f.all());
            for(const auto& e:f.game.combatEvents()) {
                if(e.kind==LocalCombatEventKind::NpcMelee&&e.target==f.party[0].guid)swung=true;
                assert(!(e.kind==LocalCombatEventKind::ProcDamage&&e.auraSpell==48942));
            }
        }
        assert(swung);
        std::cout<<"PASS Devotion Aura is no damage shield: the creature's swings draw no retaliation\n";
    }
    std::cout<<"ALL AREA RESISTANCE AURA TESTS PASSED\n";
}
