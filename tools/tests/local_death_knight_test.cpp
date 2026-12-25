// 3.65 the death knight's basics: the runes as Spell::TakeRunePower and
// Player::RegenerateAll spend and recover them (RUNE_MISS_COOLDOWN when the
// spell missed, the runic power only on a hit, the grace of a rune that came
// off cooldown in combat), Icy Touch and Plague Strike with their triggered
// diseases (Spell::EffectTriggerSpell at LAUNCH_TARGET: Frost Fever and Blood
// Plague, periodic damage all RealPointsPerLevel with spell_bonus_data's
// 0.06325 attack power, Frost Fever's MOD_MELEE_HASTE - EXCLUSIVE_SAME_EFFECT
// group 1059 - and MOD_RANGED_HASTE), and the death knight's arm of
// Spell::EffectWeaponDmg: Blood Strike and Obliterate add 12.5 % per disease
// of the caster (Unit::GetDiseasesByCaster), Obliterate consuming them.
// 3.66 Death Strike (spell_dk_death_strike: 5 % of the maximum health per
// disease, healed by 45470 before the strike's damage), Death Coil
// (spell_dk_death_coil: 47632 with the DUMMY's value), Frost Strike (a frost
// weapon strike: both weapon entries without TOTAL_PCT), Heart Strike (the
// melee chain with 10 % per disease), Horn of Winter (a raid-area stat buff
// with its runic power), and the refund of Spell::TakePower on any miss of
// the unit target.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
#include "game/local_runes.hpp"
#include "game/local_spell_amount.hpp"
#include "game/local_spell_import.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kWeapon=2000; // a 63-95 two-handed sword, 3.3 s
constexpr uint32_t kIcyTouch[]={45477,49896,49903,49904,49909},kPlagueStrike[]={45462,49917,49918,49919,49920,49921};
constexpr uint32_t kBloodStrike[]={45902,49926,49927,49928,49929,49930},kObliterate[]={49020,51423,51424,51425};
constexpr uint32_t kFrostFever=55095,kBloodPlague=55078;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(size_t i=0){return party[i];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,unsigned knights=1,uint8_t immuneSchools=0,uint32_t armor=0,bool second=false) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition weapon;weapon.id=kWeapon;weapon.name="Sword";weapon.inventoryType=13;c->items.push_back(weapon);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=0;def.armor=armor;def.immuneSchoolMask=immuneSchools;
        game.useContent(c);game.seedGameObjectRandom(365);
        for(uint64_t guid=1;guid<=knights;++guid) {
            auto m=rewardPlayer(guid);m.classId=6;m.race=1;m.level=80;m.y=float(guid-1)*.5f;
            m.resourceType=LocalResourceType::RunicPower;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=std::max<uint32_t>(pools.health,1000000);
            m.maxMana=100;m.mana=0;
            m.inventory.push_back({kWeapon,1});m.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=kWeapon;
            for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
            party.push_back(m);
        }
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=3;n.orientation=3.14159265358979323846f;
        n.threat[0]={1,1000};n.targetGuid=1; // in combat: a creature out of combat drops its auras
        std::vector<LocalRealmNpc> list{n};
        if(second){auto m=n;m.guid=11;m.y=m.homeY=1.f;list.push_back(m);}
        game.setRemoteNpcs(list);
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    // A cast with every rune ready and no cooldown; the runic power is kept.
    bool cast(size_t who,uint32_t id) {
        auto& m=p(who);m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.runeCooldownMs.fill(0);m.castRemainingMs=0;
        return game.execute(m,{LocalAction::CastSpell,npc().guid,id},all(),message);
    }
    void mustCast(size_t who,uint32_t id){if(!cast(who,id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
    const LocalNpcBuff* buff(uint32_t spell,uint64_t caster=1){for(const auto& b:npc().npcBuffs)if(b.spellId==spell&&b.casterGuid==caster)return &b;return nullptr;}
    // One cast's own damage event.
    std::pair<LocalMeleeOutcome,uint32_t> strike(size_t who,uint32_t id) {
        fresh();mustCast(who,id);
        for(const auto& e:fresh())if(e.spell==id&&e.kind==LocalCombatEventKind::SpellDamage)return {e.outcome,e.attempted};
        std::cerr<<"no damage event for "<<id<<"\n";std::abort();
    }
    // Casts until the disease of `caster` sits on the creature (a miss leaves none).
    void infect(size_t who,uint32_t parent,uint32_t disease) {
        for(unsigned k=0;k<40;++k){fresh();mustCast(who,parent);if(buffOrDot(disease,p(who).guid))return;}
        std::cerr<<"no "<<disease<<" from "<<parent<<"\n";std::abort();
    }
    // The periodic view (damageAuras) is refreshed by the tick.
    bool buffOrDot(uint32_t spell,uint64_t caster) {
        game.tick(0,all());
        for(const auto& a:npc().damageAuras)if(a.spellId==spell&&a.casterGuid==caster&&a.remainingMs)return true;
        return false;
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
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::retireUnreachablePassives(imported);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto refused=[&](uint32_t id){
        if(const auto* d=find(id))return d->unsupportedReason;
        for(const auto& r:imported.audit)if(r.id==id)return r.status;
        return std::string("absent");};
    std::cout<<std::unitbuf;
    // --- the runes -------------------------------------------------------------------------------
    {
        LocalRuneCooldowns runes{};LocalRuneGrace grace{};
        consumeLocalRunes(runes,0b010000,false,&grace);assert(runes[4]==kLocalRuneMissCooldownMs&&kLocalRuneMissCooldownMs==1500);
        consumeLocalRunes(runes,0b100000,true,&grace);assert(runes[5]==10000);
        // Off cooldown in combat: the grace starts at elapsed - remaining + 1 and grows to 2500.
        runes.fill(0);runes[0]=250;
        assert(advanceLocalRunes(runes,100,&grace,true)&&runes[0]==150&&!grace[0]);
        advanceLocalRunes(runes,200,&grace,true);assert(!runes[0]&&grace[0]==51);
        advanceLocalRunes(runes,1000,&grace,false);assert(grace[0]==1051); // a ready rune's grace grows in or out of combat
        for(unsigned k=0;k<40;++k)advanceLocalRunes(runes,100,&grace,true);
        assert(grace[0]==kLocalRuneGracePeriodMs&&kLocalRuneGracePeriodMs==2500);
        assert(localRuneBaseCooldown(0)==10000&&localRuneBaseCooldown(250)==10000&&localRuneBaseCooldown(251)==9999&&localRuneBaseCooldown(2500)==7750);
        // The use reads the grace and keeps it (Player::SetRuneCooldown never clears it).
        consumeLocalRunes(runes,0b000001,true,&grace);assert(runes[0]==7750&&grace[0]==2500);
        // Off cooldown out of combat: no grace starts; the kept one stays.
        grace[1]=0;runes[1]=100;advanceLocalRunes(runes,300,&grace,false);assert(!runes[1]&&!grace[1]);
        advanceLocalRunes(runes,7750,&grace,false);assert(!runes[0]&&grace[0]==2500);
        std::cout<<"PASS runes: a miss 1500 ms, a hit 10000 ms less the grace past 250 ms (7750 at the 2500 cap); the grace starts only in combat,"
                   " grows while the rune is ready and survives the use\n";
    }
    // --- the decoder ----------------------------------------------------------------------------
    {
        for(size_t i=0;i<std::size(kIcyTouch);++i) {
            const auto& d=admitted(kIcyTouch[i]);
            assert(d.schoolMask==16&&d.sourceDamageClass==1&&d.directEffectSlot==0&&d.triggerDebuffSpell==kFrostFever&&d.triggerDebuffSlot==1);
            assert(d.resourceType==5&&d.runeCost==(LocalRuneCost{0,0,1})&&d.runicPowerGain==10&&!d.weaponStrike);
        }
        assert(admitted(45477).damage==127&&admitted(45477).damageMax==137&&admitted(49909).damage==227&&admitted(49909).damageMax==245);
        const auto& fever=admitted(kFrostFever);
        assert(fever.triggeredOnly&&fever.triggeredChild&&!fever.periodicDamage&&std::abs(fever.periodicDamagePerLevel-.32f)<1e-6f&&localHasPeriodicDamage(fever));
        assert(fever.periodicIntervalMs==3000&&fever.durationMs==15000&&fever.periodicEffectSlot==0&&fever.schoolMask==16&&fever.dispelType==3);
        assert(fever.debuffMeleeHastePct==-14&&fever.debuffHasteSlot==1&&fever.debuffRangedHastePct==-14&&fever.debuffRangedHasteSlot==2&&fever.sourceAlwaysHit);
        for(size_t i=0;i<std::size(kPlagueStrike);++i) {
            const auto& d=admitted(kPlagueStrike[i]);
            assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==50&&d.deathKnightStrikeArm==1&&!d.strikeDiseaseAmount);
            assert(d.triggerDebuffSpell==kBloodPlague&&d.triggerDebuffSlot==2&&d.runeCost==(LocalRuneCost{0,1,0})&&d.runicPowerGain==10);
        }
        assert(admitted(45462).damage==125&&admitted(49921).damage==378);
        const auto& plague=admitted(kBloodPlague);
        assert(plague.triggeredOnly&&!plague.periodicDamage&&std::abs(plague.periodicDamagePerLevel-.394f)<1e-6f&&plague.periodicIntervalMs==3000);
        assert(plague.durationMs==15000&&plague.schoolMask==32&&plague.dispelType==3&&!localHasCharacterDebuff(plague)&&plague.sourceAlwaysHit);
        for(const auto id:kBloodStrike) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==40&&d.deathKnightStrikeArm==2&&d.strikeDiseaseAmount==25&&!d.triggerDebuffSpell);
            assert(d.runeCost==(LocalRuneCost{1,0,0}));
        }
        for(const auto id:kObliterate) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==80&&d.deathKnightStrikeArm==3&&d.strikeDiseaseAmount==25);
            assert(d.runeCost==(LocalRuneCost{0,1,1})&&d.runicPowerGain==15);
        }
        // 3.66 Death Strike (arm 4, spell_dk_death_strike: 5 % per disease, 45470),
        // Frost Strike (frost, no arm), Death Coil (spell_dk_death_coil, 47632).
        for(const auto id:{49998u,49999u,45463u,49923u,49924u}) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==75&&d.deathKnightStrikeArm==4&&d.deathStrikeHealPct==5&&d.scriptHealSpell==45470);
            assert(d.runeCost==(LocalRuneCost{0,1,1})&&d.runicPowerGain==15&&!d.strikeDiseaseAmount);
        }
        const auto& strikeHeal=admitted(45470);assert(strikeHeal.triggeredOnly&&strikeHeal.heal&&!strikeHeal.sourceDamageClass);
        for(const auto id:{49143u,51416u,51417u,51418u,51419u,55268u}) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==55&&d.schoolMask==16&&!d.deathKnightStrikeArm&&d.resourceType==6&&d.mana==40);
        }
        for(const auto id:{47541u,49892u,49893u,49894u,49895u}) {
            const auto& d=admitted(id);
            assert(d.scriptDamageSpell==47632&&d.sourceBinary&&d.schoolMask==32&&d.sourceDamageClass==1&&d.resourceType==6&&d.mana==40&&!d.damage);
        }
        assert(admitted(47541).scriptEffectValue==167&&admitted(49895).scriptEffectValue==443);
        const auto& coil=admitted(47632);
        if(!(coil.triggeredOnly&&coil.sourceAlwaysHit&&coil.schoolMask==32&&coil.damage==600))
            std::cerr<<"47632 triggered="<<coil.triggeredOnly<<" alwaysHit="<<coil.sourceAlwaysHit<<" school="<<coil.schoolMask<<" damage="<<coil.damage<<"\n";
        assert(coil.triggeredOnly&&coil.sourceAlwaysHit&&coil.schoolMask==32&&coil.damage==600);
        // 3.67 Scourge Strike 1-4 (spell_dk_scourge_strike: 70890 AfterHit, 12 % per disease).
        for(const auto id:{55090u,55265u,55270u,55271u}) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==70&&!d.deathKnightStrikeArm&&d.afterHitDamageSpell==70890&&d.afterHitDiseasePct==12);
            assert(d.runeCost==(LocalRuneCost{0,1,1})&&d.runicPowerGain==15&&d.schoolMask==1);
        }
        assert(admitted(55271).damage==800);
        const auto& scourge=admitted(70890);
        assert(scourge.triggeredOnly&&scourge.sourceAlwaysHit&&scourge.sourceCantCrit&&scourge.schoolMask==32&&scourge.sourceDamageClass==2);
        // 4.55 Rune Strike: fixed weapon effect followed by 150 %, the
        // no-active-defense rule and its own dodge/parry opportunity at runtime.
        {const auto& d=admitted(56815);assert(d.nextSwing&&d.weaponDamage&&d.weaponPercent==150&&d.nextSwingAttackPowerPct==15&&d.sourceNoActiveDefense&&d.resourceType==6&&d.mana==20);}
        // 4.56 the remaining learned presences. Their LocalSpellSpecific::Presence
        // group makes them replace one another at runtime.
        {const auto& d=admitted(48263);assert(d.buffBaseArmorPct==60&&d.buffThreatPct==45&&d.buffThreatSchoolMask==127&&d.buffDamageTakenPct==-8);}
        {const auto& d=admitted(48265);assert(d.buffMeleeHastePct==15&&d.buffThreatPct==-20&&d.buffThreatSchoolMask==127&&
            d.passiveCastModifiers[1].active&&d.passiveCastModifiers[1].operation==21&&d.passiveCastModifiers[1].amount==-500);}
        // 4.57 spell_dk_anti_magic_shell_self: 75% per magic hit, capped by
        // 50% of maximum health; absorbed damage grants 20% runic power.
        {const auto& d=admitted(48707);assert(d.buffAbsorb&&d.absorbSchoolMask==126&&d.antiMagicAbsorbPct==75&&d.antiMagicHealthPct==50);}
        {const auto& d=admitted(50842);assert(d.pestilenceProfile&&d.areaKind==1&&d.areaAtTarget&&d.areaRadius>0&&d.runeCost==(LocalRuneCost{1,0,0}));}
        for(const auto id:{66198u,66215u,66216u})assert(refused(id).empty()||refused(id)=="absent"||refused(id)=="Off-hand weapon strikes are not implemented"); // admitted since the off-hand strikes
        // A trigger beside other effects whose child is no aura of either kind.
        // (4.838 every player talent is admitted: Shadowburn 18867 and its rank 1 now hold their child too.)
        assert(refused(17877)==refused(18867)); // the talent's rank 1 judged alike (importClientTalents)
        // No admitted talent keeps a trigger child the talent import never judged.
        for(const auto& d:imported.spells)if(!d.npcOnly&&d.unsupportedReason.empty()&&d.talentId)assert(!d.interruptTriggerSpell&&!d.tauntDamageSpell);
        std::vector<uint32_t> parents;
        for(const auto& d:imported.spells)if(!d.npcOnly&&d.unsupportedReason.empty()&&d.triggerDebuffSpell)parents.push_back(d.id);
        std::cout<<"PASS decoder: Icy Touch 1-5 (frost, trigger 55095 at EFFECT_1, 1 frost rune, +10 runic power), Frost Fever (0 + 0.32 per level,"
                   " 3 s for 15 s, -14 % melee and ranged haste, disease, ALWAYS_HIT), Plague Strike 1-6 (arm 1, trigger 55078 at EFFECT_2),"
                   " Blood Plague (0 + 0.394 per level, shadow, the dummy inert), Blood Strike 1-6 and Obliterate 1-4 (disease_amt 25);"
                   " Death Strike 1-5 (5 %, 45470), Frost Strike 1-6 (frost), Death Coil 1-5 (167 .. 443, 47632, binary);"
                   " Scourge Strike 1-4 (70890 AfterHit, 12 %); Rune Strike (150 %, dodge/parry window); trigger parents:";
        for(const auto id:parents)std::cout<<" "<<id;std::cout<<"\n";
    }
    // --- Icy Touch and Frost Fever ------------------------------------------------------------------
    {
        Fixture f({admitted(49909),admitted(kFrostFever)});
        const float ap=localMeleeStats(f.p(),*f.c).attackPower;
        f.p().mana=0;f.p().runeGraceMs.fill(0);
        uint32_t hitAmount=0;
        for(unsigned k=0;k<40&&!f.buffOrDot(kFrostFever,1);++k) {
            f.fresh();f.p().globalCooldownMs=0;f.p().runeCooldownMs.fill(0);const auto before=f.p().mana;
            f.mustCast(0,49909);
            for(const auto& e:f.fresh())if(e.spell==49909&&e.kind==LocalCombatEventKind::SpellDamage) {
                if(e.outcome==LocalMeleeOutcome::Hit)hitAmount=e.attempted;
                // A hit gains 10 runic power; the frost rune takes 10 s.
                if(e.outcome==LocalMeleeOutcome::Hit||e.outcome==LocalMeleeOutcome::Critical)assert(f.p().mana==std::min<uint32_t>(100,before+10)&&f.p().runeCooldownMs[4]==10000);
            }
        }
        assert(f.buffOrDot(kFrostFever,1));
        const auto* b=f.buff(kFrostFever);
        assert(b&&b->hastePct==-14&&b->rangedHastePct==-14&&b->sameEffectGroup==1059&&b->remainingMs==15000);
        assert(std::abs(f.npc().npcHasteApplied-1.14f)<1e-5f);
        // The direct part: the dice's midpoint 236 and spell_bonus_data's 0.1 x attack power.
        if(hitAmount)assert(hitAmount==236+uint32_t(int32_t(.1f*ap)));
        // Five ticks of 25 + 0.06325 x attack power (80 x 0.32 = 25.6, truncated).
        const uint32_t tick=25+uint32_t(int32_t(.06325f*ap));
        std::vector<uint32_t> ticks;f.fresh();
        for(unsigned k=0;k<170;++k){f.game.tick(.1f,f.all());for(const auto& e:f.fresh())if(e.spell==kFrostFever&&e.kind==LocalCombatEventKind::PeriodicDamage)ticks.push_back(e.attempted);}
        if(ticks.size()!=5||std::any_of(ticks.begin(),ticks.end(),[&](uint32_t v){return v!=tick;})){
            std::cerr<<"Frost Fever ticks "<<ticks.size()<<" expected "<<tick<<":";for(auto v:ticks)std::cerr<<" "<<v;std::cerr<<"\n";std::abort();}
        assert(!f.buff(kFrostFever)&&!f.buffOrDot(kFrostFever,1)&&f.npc().npcHasteApplied==1.f);
        std::cout<<"PASS Icy Touch: "<<(hitAmount?std::to_string(hitAmount):std::string("(no plain hit)"))<<" frost and Frost Fever before it: 5 ticks of "<<tick
                 <<" (25 + 0.06325 x "<<ap<<" attack power), the creature's swings x 1.14 for 15 s; +10 runic power and a 10 s frost rune on a hit\n";
    }
    // --- a miss: RUNE_MISS_COOLDOWN, no runic power, no disease ------------------------------------
    {
        Fixture f({admitted(49909),admitted(kFrostFever)},1,16);
        f.p().mana=20;f.fresh();f.mustCast(0,49909);
        bool immune=false;for(const auto& e:f.fresh())if(e.spell==49909)immune=immune||e.outcome==LocalMeleeOutcome::Immune;
        assert(immune&&f.p().mana==20&&f.p().runeCooldownMs[4]==1500&&!f.p().runeCooldownMs[5]&&!f.buffOrDot(kFrostFever,1)&&!f.buff(kFrostFever));
        std::cout<<"PASS miss: Icy Touch at a frost-immune creature puts the frost rune on 1500 ms and gains no runic power\n";
    }
    // --- the grace in combat -------------------------------------------------------------------------
    {
        Fixture f({admitted(49909),admitted(kFrostFever)},1,16);
        f.mustCast(0,49909); // immune: 1500 ms, still a use
        f.p().runeCooldownMs.fill(0);f.p().runeGraceMs.fill(0);
        f.p().globalCooldownMs=0;f.game.execute(f.p(),{LocalAction::CastSpell,f.npc().guid,49909},f.all(),f.message);
        assert(f.p().runeCooldownMs[4]==1500&&!f.p().runeGraceMs[4]);
        f.run(1.5f);assert(!f.p().runeCooldownMs[4]&&f.p().runeGraceMs[4]>0&&f.p().runeGraceMs[4]<=101);
        f.run(1.f);const auto grace=f.p().runeGraceMs[4];assert(grace>1000&&grace<=1101);
        f.p().globalCooldownMs=0;f.p().cooldowns.clear();f.p().categoryCooldowns.clear();
        // The second frost rune (index 5) is ready without a grace: the first ready one is taken.
        f.p().runeCooldownMs[5]=5000;
        assert(f.game.execute(f.p(),{LocalAction::CastSpell,f.npc().guid,49909},f.all(),f.message));
        assert(f.p().runeCooldownMs[4]==1500&&f.p().runeGraceMs[4]==grace); // a miss: the grace is not read
        std::cout<<"PASS grace: a rune off cooldown in combat carries "<<grace<<" ms of grace one second later\n";
    }
    {
        Fixture f({admitted(49909),admitted(kFrostFever)});
        f.p().runeCooldownMs.fill(0);f.p().runeGraceMs.fill(0);f.p().runeGraceMs[4]=1300;
        f.p().globalCooldownMs=0;
        for(unsigned k=0;k<40;++k) {
            f.p().runeCooldownMs.fill(0);f.p().runeGraceMs[4]=1300;f.p().globalCooldownMs=0;f.fresh();
            assert(f.game.execute(f.p(),{LocalAction::CastSpell,f.npc().guid,49909},f.all(),f.message));
            bool hit=false;for(const auto& e:f.fresh())if(e.spell==49909&&e.kind==LocalCombatEventKind::SpellDamage)hit=!localOutcomeNullifiesDamage(e.outcome);
            if(hit){assert(f.p().runeCooldownMs[4]==10000-1050);break;}
        }
        std::cout<<"PASS grace: a hit with 1300 ms of grace puts the rune on 8950 ms\n";
    }
    // --- a dead knight's runes stand still ------------------------------------------------------------
    {
        Fixture f({admitted(49909),admitted(kFrostFever)});
        f.p().runeCooldownMs[0]=5000;f.p().dead=true;f.p().health=0;
        f.game.tick(.25f,f.all());assert(f.p().runeCooldownMs[0]==5000);
        f.p().dead=false;f.p().health=f.p().maxHealth;f.game.tick(.25f,f.all());assert(f.p().runeCooldownMs[0]==4750);
        std::cout<<"PASS death: the runes recover only while the knight lives (Player::Update regenerates the living)\n";
    }
    // --- Plague Strike and Blood Plague --------------------------------------------------------------
    {
        Fixture f({admitted(49921),admitted(kBloodPlague)});
        const float ap=localMeleeStats(f.p(),*f.c).attackPower;
        f.infect(0,49921,kBloodPlague);
        const uint32_t tick=31+uint32_t(int32_t(.06325f*ap)); // (80 - 1) x 0.394 = 31.1
        std::vector<uint32_t> ticks;f.fresh();
        for(unsigned k=0;k<170;++k){f.game.tick(.1f,f.all());for(const auto& e:f.fresh())if(e.spell==kBloodPlague&&e.kind==LocalCombatEventKind::PeriodicDamage)ticks.push_back(e.attempted);}
        if(ticks.size()!=5||std::any_of(ticks.begin(),ticks.end(),[&](uint32_t v){return v!=tick;})){
            std::cerr<<"Blood Plague ticks "<<ticks.size()<<" expected "<<tick<<":";for(auto v:ticks)std::cerr<<" "<<v;std::cerr<<"\n";std::abort();}
        assert(!f.buff(kBloodPlague));
        std::cout<<"PASS Plague Strike: Blood Plague 5 ticks of "<<tick<<" (31 + 0.06325 x "<<ap<<"), no hostile aura beside it\n";
    }
    // --- Blood Strike: 12.5 % per disease of its caster, in lockstep with another knight's diseases ---
    {
        const std::vector<LocalSpellDefinition> spells{admitted(49909),admitted(kFrostFever),admitted(49921),admitted(kBloodPlague),admitted(49930),admitted(51425)};
        const auto series=[&](size_t infector,unsigned diseases,uint32_t strikeId,unsigned count){
            Fixture f(spells,2);
            if(diseases>=1)f.infect(infector,49909,kFrostFever);
            if(diseases>=2)f.infect(infector,49921,kBloodPlague);
            std::vector<std::pair<LocalMeleeOutcome,uint32_t>> out;
            for(unsigned k=0;k<count;++k)out.push_back(f.strike(0,strikeId));
            return out;
        };
        for(const unsigned diseases:{1u,2u}) {
            const auto own=series(0,diseases,49930,24),other=series(1,diseases,49930,24);
            const float pct=100.f+100.f*(25.f*float(diseases)/2.f)/100.f;
            unsigned hits=0;
            for(size_t k=0;k<own.size();++k) {
                assert(own[k].first==other[k].first);
                if(own[k].first!=LocalMeleeOutcome::Hit)continue;
                const auto expected=uint32_t(int32_t(float(int32_t(other[k].second))*pct/100.f));
                if(own[k].second!=expected){std::cerr<<"Blood Strike "<<own[k].second<<" expected "<<expected<<" from "<<other[k].second<<"\n";std::abort();}
                ++hits;
            }
            assert(hits>=6);
            std::cout<<"PASS Blood Strike: "<<diseases<<" disease(s) of its own caster x "<<pct/100.f<<" ("<<hits<<" hits in lockstep); another knight's count nothing\n";
        }
    }
    // --- Obliterate: the same arm, consuming the caster's diseases -----------------------------------
    {
        const std::vector<LocalSpellDefinition> spells{admitted(49909),admitted(kFrostFever),admitted(49921),admitted(kBloodPlague),admitted(51425)};
        struct Run{std::vector<std::pair<LocalMeleeOutcome,uint32_t>> out;std::vector<bool> own,other;};
        const auto series=[&](size_t infector){
            Fixture f(spells,2);Run r;
            f.infect(infector,49909,kFrostFever);f.infect(infector,49921,kBloodPlague);
            for(unsigned k=0;k<16;++k) {
                r.out.push_back(f.strike(0,51425));
                r.own.push_back(f.buffOrDot(kFrostFever,1)||f.buffOrDot(kBloodPlague,1)||f.buff(kFrostFever,1));
                r.other.push_back(f.buffOrDot(kFrostFever,2)&&f.buffOrDot(kBloodPlague,2)&&f.buff(kFrostFever,2));
            }
            return r;
        };
        const auto own=series(0),other=series(1);
        bool consumed=false;unsigned hits=0;
        for(size_t k=0;k<own.out.size();++k) {
            assert(own.out[k].first==other.out[k].first);
            const bool landed=!localOutcomeNullifiesDamage(own.out[k].first);
            if(own.out[k].first==LocalMeleeOutcome::Hit) {
                const float pct=consumed?100.f:125.f;
                const auto expected=uint32_t(int32_t(float(int32_t(other.out[k].second))*pct/100.f));
                if(own.out[k].second!=expected){std::cerr<<"Obliterate "<<own.out[k].second<<" expected "<<expected<<"\n";std::abort();}
                ++hits;
            }
            if(landed)consumed=true;
            assert(own.own[k]==!consumed); // gone with the first landed strike, both auras whole
            assert(other.other[k]);        // another knight's diseases stay
        }
        assert(consumed&&hits>=4);
        std::cout<<"PASS Obliterate: x 1.25 with both diseases, which the first landed strike consumes (Frost Fever's haste with them);"
                   " another knight's diseases count nothing and stay ("<<hits<<" hits in lockstep)\n";
    }
    // --- two knights' Frost Fever: the melee haste of group 1059 once, the ranged haste twice ----------
    {
        Fixture f({admitted(49909),admitted(kFrostFever)},2);
        f.infect(0,49909,kFrostFever);f.infect(1,49909,kFrostFever);
        assert(f.buff(kFrostFever,1)&&f.buff(kFrostFever,2)&&std::abs(f.npc().npcHasteApplied-1.14f)<1e-5f);
        int32_t ranged=0;unsigned count=0;for(const auto& b:f.npc().npcBuffs)if(b.spellId==kFrostFever){ranged+=b.rangedHastePct;++count;}
        assert(count==2&&ranged==-28);
        std::cout<<"PASS two knights: both Frost Fevers held; the swings x 1.14 once (EXCLUSIVE_SAME_EFFECT 1059), both ranged hastes kept\n";
    }
    // --- 3.66 Death Strike: 5 % of the maximum health per disease of its caster, before its damage ---
    {
        const std::vector<LocalSpellDefinition> spells{admitted(49909),admitted(kFrostFever),admitted(49921),admitted(kBloodPlague),
                                                        admitted(49924),admitted(45470)};
        Fixture f(spells,2);
        const auto heals=[&]{std::vector<uint32_t> v;for(const auto& e:f.fresh())if(e.spell==45470&&e.kind==LocalCombatEventKind::DirectHeal)v.push_back(e.attempted);return v;};
        f.p().health=f.p().maxHealth/4;
        // Without a disease no heal.
        for(unsigned k=0;k<8;++k){f.fresh();f.mustCast(0,49924);assert(heals().empty());}
        // Another knight's diseases count nothing.
        f.infect(1,49909,kFrostFever);f.infect(1,49921,kBloodPlague);
        for(unsigned k=0;k<8;++k){f.fresh();f.mustCast(0,49924);assert(heals().empty());}
        f.infect(0,49909,kFrostFever);f.infect(0,49921,kBloodPlague);
        const auto per=uint32_t(float(f.p().maxHealth)*5.f/100.f);
        unsigned healed=0;
        for(unsigned k=0;k<16&&!healed;++k) {
            f.p().health=f.p().maxHealth/4;const auto before=f.p().health;
            f.fresh();f.mustCast(0,49924);
            bool landed=false;
            for(const auto& e:f.game.combatEvents())if(e.spell==49924&&e.kind==LocalCombatEventKind::SpellDamage&&e.sequence>0)landed=!localOutcomeNullifiesDamage(e.outcome);
            const auto h=[&]{std::vector<uint32_t> v;for(const auto& e:f.game.combatEvents())if(e.spell==45470&&e.kind==LocalCombatEventKind::DirectHeal)v.push_back(e.attempted);return v;}();
            if(!h.empty()){assert(h.back()==2*per&&f.p().health==before+2*per);++healed;}
        }
        assert(healed&&f.buffOrDot(kFrostFever,1)&&f.buffOrDot(kBloodPlague,1)); // not consumed
        std::cout<<"PASS Death Strike: "<<2*per<<" healed (2 diseases x 5 % of "<<f.p().maxHealth<<"), none without or with another knight's; the diseases stay\n";
    }
    // --- 3.66 Death Coil: 47632 with the DUMMY's value and 0.15 x attack power; facing; the refund of a miss ---
    {
        Fixture f({admitted(49895),admitted(47632)});
        const float ap=localMeleeStats(f.p(),*f.c).attackPower;
        const auto expected=443+uint32_t(int32_t(.15f*ap));
        unsigned hits=0;
        for(unsigned k=0;k<24;++k) {
            f.p().mana=100;f.fresh();f.mustCast(0,49895);assert(f.p().mana<=60||f.p().mana>=90);
            for(const auto& e:f.fresh())if(e.spell==47632&&e.kind==LocalCombatEventKind::SpellDamage) {
                assert(f.p().mana==60);
                if(e.outcome==LocalMeleeOutcome::Hit){assert(e.attempted==expected);++hits;}
                if(e.outcome==LocalMeleeOutcome::Critical)assert(e.attempted==uint32_t(float(expected)*1.5f)||e.attempted==expected+expected/2);
            }
        }
        assert(hits>=8);
        // Facing away: SPELL_FAILED_UNIT_NOT_INFRONT.
        f.p().orientation=3.14159265358979323846f;f.p().mana=100;f.p().globalCooldownMs=0;
        assert(!f.game.execute(f.p(),{LocalAction::CastSpell,f.npc().guid,49895},f.all(),f.message)&&f.message=="Face the enemy"&&f.p().mana==100);
        f.p().orientation=0;
        // A friendly target: no heal for a character (not undead).
        assert(!f.game.execute(f.p(),{LocalAction::CastSpell,f.p().guid,49895},f.all(),f.message));
        std::cout<<"PASS Death Coil: "<<expected<<" shadow (443 + 0.15 x "<<ap<<") as 47632, 40 runic power; facing away and a friendly character refused\n";
    }
    // --- 4.940 Death Coil at a friendly undead: a character in Lichborne takes 47633 with int32(443 x 1.5) ---
    {
        Fixture f({admitted(49895),admitted(47632),admitted(47633)});
        LocalStatAura lich;lich.spellId=49039;lich.remainingMs=10000;lich.casterGuid=f.p().guid;lich.mapId=f.p().mapId;lich.instanceId=f.p().instanceId;
        f.p().statAuras.push_back(lich);
        f.p().health=f.p().maxHealth/4;const auto before=f.p().health;f.p().mana=100;f.p().globalCooldownMs=0;
        const bool coiled=f.game.execute(f.p(),{LocalAction::CastSpell,f.p().guid,49895},f.all(),f.message);
        if(!coiled)std::cout<<"Death Coil refused: "<<f.message<<"\n";
        assert(coiled);
        assert(f.p().health>=before+664||f.p().health==f.p().maxHealth);
        std::cout<<"PASS Death Coil: a character in Lichborne is healed by 47633 ("<<f.p().health-before<<", at least 443 x 1.5)\n";
    }
    {
        Fixture f({admitted(49895),admitted(47632)},1,32);
        unsigned refunds=0;
        for(unsigned k=0;k<12;++k) {
            f.p().mana=100;f.fresh();f.mustCast(0,49895);
            bool immune=false;for(const auto& e:f.fresh())if(e.spell==49895||e.spell==47632)immune=immune||e.outcome==LocalMeleeOutcome::Immune;
            assert(immune&&f.p().mana>=90&&f.p().mana<=100);if(f.p().mana>90)++refunds;
        }
        std::cout<<"PASS miss refund: Death Coil at a shadow-immune creature pays irand(0, 40 / 4) runic power (Spell::TakePower)\n";
    }
    // --- 3.66 Frost Strike: both weapon entries without TOTAL_PCT, frost, no armor ---------------------
    {
        Fixture f({admitted(55268)},1,0,20000);
        const auto w=localWeaponAmounts(f.p(),*f.c,false,true,false);
        const int64_t fixed=250;
        const auto lo=int64_t(int32_t(float(int32_t(uint32_t(w.low+w.magicLow)+fixed))*55.f/100.f));
        const auto hi=int64_t(int32_t(float(int32_t(uint32_t(w.high+w.magicHigh)+fixed))*55.f/100.f));
        unsigned hits=0;
        for(unsigned k=0;k<20;++k) {
            f.p().mana=100;const auto [o,a]=f.strike(0,55268);assert(f.p().mana==60||localOutcomeNullifiesDamage(o));
            if(o!=LocalMeleeOutcome::Hit)continue;
            if(int64_t(a)<lo||int64_t(a)>hi){std::cerr<<"Frost Strike "<<a<<" outside "<<lo<<"-"<<hi<<"\n";std::abort();}
            ++hits;
        }
        assert(hits>=6);
        std::cout<<"PASS Frost Strike: "<<lo<<"-"<<hi<<" frost (the normalized roll without TOTAL_PCT + 250, x 55 %) through 20000 armor, 40 runic power\n";
    }
    // --- 3.66 Heart Strike: 10 % per disease of its caster at each target, the second x 0.5 --------
    {
        for(const auto id:{55050u,55258u,55259u,55260u,55261u,55262u}) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&d.deathKnightStrikeArm==5&&d.strikeDiseaseAmount==10&&d.chainTargets==2&&d.chainFromCaster&&d.chainMultiplierPermille==500);
        }
        const std::vector<LocalSpellDefinition> spells{admitted(49909),admitted(kFrostFever),admitted(49921),admitted(kBloodPlague),admitted(55262)};
        const auto series=[&](size_t infector){
            Fixture f(spells,2,0,0,true);
            f.infect(infector,49909,kFrostFever);f.infect(infector,49921,kBloodPlague);
            std::vector<std::array<std::pair<LocalMeleeOutcome,uint32_t>,2>> out;
            for(unsigned k=0;k<20;++k) {
                f.fresh();f.mustCast(0,55262);
                std::array<std::pair<LocalMeleeOutcome,uint32_t>,2> row{};
                for(const auto& e:f.fresh())if(e.spell==55262&&e.kind==LocalCombatEventKind::SpellDamage)row[e.target==10?0:1]={e.outcome,e.attempted};
                out.push_back(row);
            }
            return out;
        };
        const auto own=series(0),other=series(1);
        unsigned primary=0,secondary=0;
        for(size_t k=0;k<own.size();++k) {
            for(unsigned t=0;t<2;++t)assert(own[k][t].first==other[k][t].first);
            if(own[k][0].first==LocalMeleeOutcome::Hit) {
                const auto expected=uint32_t(int32_t(float(int32_t(other[k][0].second))*120.f/100.f));
                if(own[k][0].second!=expected){std::cerr<<"Heart Strike "<<own[k][0].second<<" expected "<<expected<<"\n";std::abort();}
                ++primary;
            }
            if(own[k][1].first==LocalMeleeOutcome::Hit){assert(own[k][1].second==other[k][1].second&&own[k][1].second);++secondary;}
        }
        assert(primary>=6&&secondary>=6);
        std::cout<<"PASS Heart Strike: x 1.2 at the target with both of its caster's diseases ("<<primary<<" hits in lockstep), the second target"
                   " without them struck alike ("<<secondary<<" hits)\n";
    }
    // --- 3.67 Blood Boil: +95 and 1.5835 x the attack power row at a target with its caster's disease; 10 runic power after a hit ---
    {
        for(const auto id:{48721u,49939u,49940u,49941u}) {
            const auto& d=admitted(id);
            assert(d.areaKind==1&&d.areaRadius==10.f&&d.afterHitRunicPower==10&&d.schoolMask==32&&d.runeCost==(LocalRuneCost{1,0,0})&&!d.runicPowerGain);
        }
        assert(admitted(49941).damage==180&&admitted(49941).damageMax==220);
        const std::vector<LocalSpellDefinition> spells{admitted(49909),admitted(kFrostFever),admitted(49921),admitted(kBloodPlague),admitted(49941)};
        Fixture f(spells,1,0,0,true);
        f.infect(0,49909,kFrostFever);f.infect(0,49921,kBloodPlague);
        const float ap=localMeleeStats(f.p(),*f.c).attackPower;
        const int64_t extra=95+int32_t(.06f*1.5835f*ap)-int32_t(.06f*ap);
        unsigned pairs=0,gains=0;
        for(unsigned k=0;k<24;++k) {
            f.p().mana=0;f.fresh();f.mustCast(0,49941);
            uint32_t own=0,other=0;bool hit=false;
            for(const auto& e:f.fresh())if(e.spell==49941&&e.kind==LocalCombatEventKind::SpellDamage) {
                if(!localOutcomeNullifiesDamage(e.outcome))hit=true;
                if(e.outcome==LocalMeleeOutcome::Hit)(e.target==10?own:other)=e.attempted;
            }
            assert(f.p().mana==(hit?10u:0u));gains+=hit;
            if(own&&other){
                if(int64_t(own)-int64_t(other)!=extra){std::cerr<<"Blood Boil "<<own<<" / "<<other<<" expected +"<<extra<<"\n";std::abort();}
                ++pairs;
            }
        }
        assert(pairs>=8&&gains>=20);
        // Nothing hit (both creatures shadow-immune): no 65658.
        Fixture g(spells,1,32,0,true);
        for(unsigned k=0;k<4;++k){g.p().mana=0;g.fresh();g.mustCast(0,49941);assert(g.p().mana==0);}
        std::cout<<"PASS Blood Boil: the diseased target takes "<<extra<<" more (95 + 0.06 x 1.5835 x "<<ap<<" in place of 0.06 x it, "
                 <<pairs<<" pairs), 10 runic power once a unit is hit, none when both are immune\n";
    }
    // --- 3.67 Scourge Strike: 70890 with the hit's damage x 12 % per disease of its caster -----------
    {
        const std::vector<LocalSpellDefinition> spells{admitted(49909),admitted(kFrostFever),admitted(49921),admitted(kBloodPlague),
                                                       admitted(55271),admitted(70890)};
        Fixture f(spells,2);
        const auto series=[&](unsigned diseases,unsigned casts) {
            unsigned checked=0;
            for(unsigned k=0;k<casts;++k) {
                f.fresh();f.mustCast(0,55271);
                uint32_t hit=0,shadow=0;bool landed=false,child=false;
                for(const auto& e:f.fresh()) {
                    if(e.spell==55271&&e.kind==LocalCombatEventKind::SpellDamage&&!localOutcomeNullifiesDamage(e.outcome)) {
                        landed=true;hit=e.attempted-e.blocked-e.resisted-e.absorbed;
                    }
                    if(e.spell==70890){child=true;shadow=e.attempted;assert(e.outcome==LocalMeleeOutcome::Hit&&e.target==10);}
                }
                const auto expected=uint32_t(int32_t(float(int32_t(hit))*(float(12)*float(diseases)/100.f)));
                if(!landed){assert(!child);continue;}
                if(!expected){assert(!child);++checked;continue;}
                if(!child||shadow!=expected){std::cerr<<"Scourge Strike hit "<<hit<<" shadow "<<shadow<<" expected "<<expected<<"\n";std::abort();}
                ++checked;
            }
            return checked;
        };
        const auto none=series(0,6);
        f.infect(1,49909,kFrostFever);f.infect(1,49921,kBloodPlague); // another knight's count nothing
        const auto others=series(0,6);
        f.infect(0,49909,kFrostFever);
        const auto one=series(1,10);
        f.infect(0,49921,kBloodPlague);
        const auto two=series(2,10);
        assert(none>=3&&others>=3&&one>=5&&two>=5);
        std::cout<<"PASS Scourge Strike: 70890 deals int32(the strike's damage after armor x 0.12 per own disease) shadow, ALWAYS_HIT and"
                   " never critical ("<<one<<" strikes with one disease, "<<two<<" with two); nothing without its own diseases\n";
    }
    // --- 3.66 Horn of Winter: strength and agility on the raid within 30 yd, 10 runic power -----------
    {
        const auto& r1=admitted(57330);const auto& r2=admitted(57623);
        assert(r1.buffStats[0]==86&&r1.buffStats[1]==86&&!r1.buffStats[2]&&!r1.buffStats[3]&&!r1.buffStats[4]);
        assert(r2.buffStats[0]==155&&r2.buffStats[1]==155&&r2.areaKind==4&&r2.areaRadius==30.f&&r2.durationMs==120000);
        assert(r2.runicPowerGain==10&&r2.categoryCooldownMs==20000&&!r2.mana);
        Fixture f({r1,r2},3);
        f.p(2).x=40; // outside the 30 yd
        assert(f.game.setPartyMembership({LocalParty{1,{1,2,3}}}));
        const auto before=localMeleeStats(f.p(1),*f.c).attributes;
        auto& m=f.p(0);m.mana=0;m.globalCooldownMs=0;
        assert(f.game.execute(m,{LocalAction::CastSpell,m.guid,57623},f.all(),f.message));
        const auto after=localMeleeStats(f.p(1),*f.c).attributes;
        assert(after[0]==before[0]+155&&after[1]==before[1]+155&&after[2]==before[2]&&after[3]==before[3]&&after[4]==before[4]);
        assert(m.mana==10&&m.statAuras.size()==1&&f.p(1).statAuras.size()==1&&f.p(2).statAuras.empty());
        // Category 1253 holds it for 20 s.
        m.globalCooldownMs=0;
        assert(!f.game.execute(m,{LocalAction::CastSpell,m.guid,57623},f.all(),f.message)&&m.mana==10);
        f.run(120.f);
        assert(m.statAuras.empty()&&f.p(1).statAuras.empty()&&localMeleeStats(f.p(1),*f.c).attributes==before);
        std::cout<<"PASS Horn of Winter: rank 1 86 / rank 2 155 strength and agility on the group within 30 yd (the agility"
                   " effect's CASTER_AREA_RAID as its second target), 10 runic power, 20 s category cooldown, 2 minutes\n";
    }
    std::cout<<"ALL DEATH KNIGHT TESTS PASSED\n";
}
