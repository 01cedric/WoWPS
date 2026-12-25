// 3.76 the warrior's Execute and Slam through their spell scripts: the parent
// is a MELEE-class DUMMY at the unit target that rolls its own hit
// (MeleeSpellHitResult); at the unit it hit, spell_warr_execute /
// spell_warr_slam cast 20647 / 50783 triggered with a custom BASE_POINT0.
// Execute uses up to 30 rage less its cost (tenths) after Spell::TakePower,
// adds rageUsed x DamageMultiplier + 20 % of the attack power, Glyph of
// Execution counts ten more rage for the damage alone; Slam passes its
// DUMMY's value as the weapon strike's fixed bonus. Both children are
// ALWAYS_HIT (SpellInfoCorrections): they still roll their critical.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_glyph_import.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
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
constexpr uint32_t kWeapon=2000; // a two-handed sword
constexpr uint32_t kExecute[]={5308,20658,20660,20661,20662,25234,25236,47470,47471};
constexpr uint32_t kSlam[]={1464,8820,11604,11605,25241,25242,47474,47475};
std::vector<LocalGlyphDefinition> gGlyphs;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(){return party[0];}
    explicit Fixture(const std::vector<LocalSpellDefinition>& spells,uint32_t seed=376) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->glyphs=gGlyphs;
        LocalItemDefinition weapon;weapon.id=kWeapon;weapon.name="Sword";weapon.inventoryType=13;c->items.push_back(weapon);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=0;def.armor=0;
        game.useContent(c);game.seedGameObjectRandom(seed);
        auto m=rewardPlayer(1);m.classId=1;m.race=1;m.level=80;m.resourceType=LocalResourceType::Rage;
        const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=std::max<uint32_t>(pools.health,1000000);
        m.maxMana=100;m.mana=100;
        m.inventory.push_back({kWeapon,1});m.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=kWeapon;
        for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
        party.push_back(m);
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=3;n.orientation=float(M_PI);
        n.threat[0]={1,1000};n.targetGuid=1;
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    void setHealthPct(uint32_t pct){auto n=game.npcs();n[0].health=n[0].maxHealth/100*pct;game.setRemoteNpcs(n);}
    bool cast(uint32_t id,uint32_t rage) {
        auto& m=p();m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.mana=rage;m.castRemainingMs=0;
        return game.execute(m,{LocalAction::CastSpell,npc().guid,id},all(),message);
    }
    void mustCast(uint32_t id,uint32_t rage){if(!cast(id,rage)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
};
bool avoided(LocalMeleeOutcome o){return o==LocalMeleeOutcome::Miss||o==LocalMeleeOutcome::Dodge||o==LocalMeleeOutcome::Parry;}
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius",
                          "GlyphProperties","GlyphSlot"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    importClientGlyphs(imported,t("GlyphProperties"),t("GlyphSlot"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    gGlyphs=imported.glyphContent.glyphs;
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto* spells=t("Spell");
    const auto row=[&](uint32_t id){for(uint32_t r=0;r<spells->getRecordCount();++r)if(spells->getUInt32(r,0)==id)return r;std::abort();};
    uint16_t glyphOfExecution=0;for(const auto& g:gGlyphs)if(g.spellId==58367)glyphOfExecution=g.id;
    assert(glyphOfExecution);
    // --- the decoder ----------------------------------------------------------------------------
    {
        for(const auto id:kExecute) {
            const auto& d=admitted(id);const auto r=row(id);
            float multiplier;const uint32_t bits=spells->getUInt32(r,216);std::memcpy(&multiplier,&bits,4);
            assert(d.scriptMeleeSpell==20647&&d.scriptEffectValue==spells->getUInt32(r,80)+1&&d.scriptRageMultiplier==multiplier&&
                   d.sourceDamageClass==2&&d.targetAuraState==2&&!d.damage&&!d.weaponStrike&&d.directEffectSlot==0);
        }
        for(const auto id:kSlam) {
            const auto& d=admitted(id);
            assert(d.scriptMeleeSpell==50783&&d.scriptEffectValue==spells->getUInt32(row(id),80)+1&&d.scriptRageMultiplier==0&&
                   d.sourceDamageClass==2&&d.sourceNoActiveDefense&&d.castTimeMs==1500&&!d.damage&&!d.weaponStrike);
        }
        assert(admitted(5308).scriptEffectValue==93&&admitted(47471).scriptEffectValue==1456&&admitted(1464).scriptEffectValue==32&&
               admitted(47475).scriptEffectValue==250);
        const auto& execute=admitted(20647);
        assert(execute.triggeredOnly&&execute.sourceAlwaysHit&&execute.damage&&!execute.weaponStrike&&execute.schoolMask==1);
        const auto& slam=admitted(50783);
        assert(slam.triggeredOnly&&slam.sourceAlwaysHit&&slam.weaponStrike&&!slam.normalizedWeapon&&slam.weaponPercent==100);
        const auto& glyph=admitted(58367);assert(glyph.passive&&glyph.glyphId==glyphOfExecution&&glyph.glyphDummyAmount==10);
        for(const auto& item:imported.glyphContent.items)if(item.glyphId==glyphOfExecution)assert(item.unsupportedReason.empty());
        std::cout<<"PASS decoder: 9 Execute ranks (20647, value 93-1456, rage x 0.3-3.8), 8 Slam ranks (50783, fixed 32-250, 1.5 s, "
                   "no active defense), both children ALWAYS_HIT and cast only by the scripts; Glyph of Execution (amount 10) socketable\n";
    }
    const std::vector<LocalSpellDefinition> set={admitted(47471),admitted(20647),admitted(47475),admitted(50783),admitted(2457),admitted(58367)};
    // --- Execute: the rage it uses, the damage it adds ------------------------------------------------
    {
        Fixture f(set);f.mustCast(2457,0);
        f.setHealthPct(50);
        assert(!f.cast(47471,100));f.setHealthPct(15);
        const float ap=localMeleeStats(f.p(),*f.c).attackPower;
        unsigned hits=0,crits=0,parentAvoided=0;
        for(unsigned k=0;k<60;++k) {
            const uint32_t rage=k%3==0?100:k%3==1?30:18;
            f.fresh();f.mustCast(47471,rage);
            const auto events=f.fresh();
            bool parentMissed=false;for(const auto& e:events)if(e.spell==47471&&avoided(e.outcome))parentMissed=true;
            const LocalCombatEvent* hit=nullptr;for(const auto& e:events)if(e.spell==20647&&e.kind==LocalCombatEventKind::SpellDamage)hit=&e;
            if(parentMissed) {
                // Spell::TakePower's irand(0, cost / 4) for a missed rage cost; nothing more is used.
                assert(!hit&&f.p().mana+3>=rage&&f.p().mana<=rage);++parentAvoided;continue;
            }
            assert(hit);
            // TakePower first (15 rage), then min(300 - 150, rage left) tenths.
            const int32_t left=int32_t(rage-15)*10,used=std::min(150,left);
            assert(f.p().mana==uint32_t((left-used)/10));
            const int32_t bp=1456+int32_t(float(used)*3.8f+ap*.2f);
            if(hit->outcome==LocalMeleeOutcome::Critical){assert(hit->attempted==uint32_t(bp)*2);++crits;}
            else {assert(hit->outcome==LocalMeleeOutcome::Hit&&hit->attempted==uint32_t(bp));++hits;}
        }
        assert(hits>=20&&crits>=1&&parentAvoided>=1);
        std::cout<<"PASS Execute: at 15 % health (refused at 50 %), 100 rage -> 70 left and +570, 30 -> 0 and +570, 18 -> 0 and +114, "
                 <<"plus 0.2 x "<<ap<<" AP; "<<hits<<" hits, "<<crits<<" criticals (x2), "<<parentAvoided<<" parent misses/dodges/parries use no more rage\n";
    }
    // --- Glyph of Execution: ten more rage for the damage, none taken -------------------------------------
    {
        Fixture f(set,377);f.mustCast(2457,0);f.setHealthPct(15);
        f.p().glyphs[0]=glyphOfExecution;
        const float ap=localMeleeStats(f.p(),*f.c).attackPower;
        unsigned checked=0;
        for(unsigned k=0;k<20;++k) {
            f.fresh();f.mustCast(47471,30);
            for(const auto& e:f.fresh())if(e.spell==20647&&e.outcome==LocalMeleeOutcome::Hit) {
                assert(e.attempted==uint32_t(1456+int32_t(float(150+100)*3.8f+ap*.2f))&&f.p().mana==0);++checked;
            }
        }
        assert(checked>=5);
        std::cout<<"PASS Glyph of Execution: 30 rage -> 0 left, the damage counts 25 rage (+950), "<<checked<<" hits\n";
    }
    // --- Slam: the cast, the weapon roll plus the DUMMY's value, only a miss ------------------------------
    {
        Fixture f(set,378);f.mustCast(2457,0);
        const auto w=localWeaponAmounts(f.p(),*f.c,false,false,true);
        const auto low=uint32_t(std::clamp(w.primaryLow,0.f,1e6f)),high=uint32_t(std::clamp(w.primaryHigh,0.f,1e6f));
        unsigned hits=0,crits=0,misses=0;
        for(unsigned k=0;k<40;++k) {
            f.fresh();f.mustCast(47475,100);assert(f.p().castRemainingMs==1500);
            f.run(1.6f);
            const auto events=f.fresh();
            bool parentMissed=false;
            for(const auto& e:events)if(e.spell==47475) {
                assert(e.outcome!=LocalMeleeOutcome::Dodge&&e.outcome!=LocalMeleeOutcome::Parry);
                if(e.outcome==LocalMeleeOutcome::Miss)parentMissed=true;
            }
            const LocalCombatEvent* hit=nullptr;for(const auto& e:events)if(e.spell==50783&&e.kind==LocalCombatEventKind::SpellDamage)hit=&e;
            if(parentMissed){assert(!hit);++misses;continue;}
            assert(hit&&(hit->outcome==LocalMeleeOutcome::Hit||hit->outcome==LocalMeleeOutcome::Critical));
            const uint32_t amount=hit->outcome==LocalMeleeOutcome::Critical?hit->attempted/2:hit->attempted;
            assert(amount>=low+250&&amount<=high+250);
            if(hit->outcome==LocalMeleeOutcome::Critical)++crits;else ++hits;
        }
        assert(hits>=20&&crits>=1);
        std::cout<<"PASS Slam: 1.5 s, then 50783 = the weapon roll "<<low<<"-"<<high<<" + 250; "<<hits<<" hits, "<<crits<<" criticals, "
                 <<misses<<" parent misses and never a dodge or parry\n";
    }
    // --- the children are the scripts' own ---------------------------------------------------------------
    {
        Fixture f(set);f.mustCast(2457,0);f.setHealthPct(15);
        assert(!f.cast(20647,100)&&!f.cast(50783,100));
        std::cout<<"PASS 20647 and 50783 are not castable by the character\n";
    }
    return 0;
}
