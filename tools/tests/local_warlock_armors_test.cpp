// 3.80 the next warlock trainer spells. Immolate and Unstable Affliction carry
// a SPELL_EFFECT_SCRIPT_EFFECT that does nothing in the reference (Spell::
// EffectScriptEffect has no warlock arm, spell_scripts names neither, and
// spell_warl_unstable_affliction is an AuraScript on AfterDispel); they share
// spell group 1099 (EXCLUSIVE_FROM_SAME_CASTER). Shadow Ward is
// spell_warl_shadow_ward: CalcValue plus int32(0.8068 x SpellBaseDamageBonusDone
// x CalculateLevelPenalty), no effect modifiers on the bonus and no CheckCast.
// Demon Skin and Demon Armor (SPELL_SPECIFIC_WARLOCK_ARMOR) add armor and
// SPELL_AURA_MOD_HEALING_PCT +20 %, which Unit::SpellHealingBonusTaken reads as
// the strongest positive after the strongest negative; Demonic Aegis raises
// both through SPELLMOD_ALL_EFFECTS in float. Create Healthstone is 3.81's
// (local_healthstones).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_spell_ranks.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_talents.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kImmolate[]={348,707,1094,2941,11665,11667,11668,25309,27215,47810,47811};
constexpr uint32_t kAffliction[]={30108,30404,30405,47841,47843};
constexpr uint32_t kWard[]={6229,11739,11740,28610,47890,47891};
constexpr uint32_t kSkin[]={687,696};
constexpr uint32_t kArmor[]={706,1086,11733,11734,11735,27260,47793,47889};
constexpr uint32_t kHealthstone[]={6201,6202,5699,11729,11730,27230,47871,47878};
constexpr uint32_t kStaff=50731; // item_template: ITEM_MOD_SPELL_POWER 893
constexpr uint32_t kImprovedImmolate=961,kDemonicAegis=1671;
constexpr uint32_t kMend=5; // a hand-built self heal of 400

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(){return party[0];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,std::vector<std::pair<uint32_t,uint8_t>> talents={}) {
        for(const auto& d:spells)c->spells.push_back(d);
        LocalSpellDefinition mend;mend.id=kMend;mend.name="Self mend";mend.heal=400;mend.range=40;c->spells.push_back(mend);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=0;def.armor=0;
        game.useContent(c);game.seedGameObjectRandom(380);
        auto m=rewardPlayer(1);m.classId=9;m.race=1;m.level=80;m.resourceType=LocalResourceType::Mana;
        const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=pools.health;m.maxMana=m.mana=pools.mana;
        m.equipment[15]=kStaff;m.talents=std::move(talents);
        for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
        m.knownSpells.push_back(kMend);
        party.push_back(m);
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=10;
        n.threat[0]={1,1000};n.targetGuid=1; // in combat: a creature out of combat drops its auras
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    const LocalStatAura* aura(uint32_t id){for(const auto& a:p().statAuras)if(a.spellId==id)return &a;return nullptr;}
    bool cast(uint32_t id,uint64_t target) {
        auto& m=p();m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.mana=m.maxMana;
        if(!game.execute(m,{LocalAction::CastSpell,target,id},all(),message))return false;
        for(unsigned k=0;k<40&&m.castRemainingMs;++k)game.tick(.1f,all()); // a cast time completes
        return true;
    }
    void mustCast(uint32_t id,uint64_t target){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
    bool dot(uint32_t spell) {
        game.tick(0,all());
        for(const auto& a:npc().damageAuras)if(a.spellId==spell&&a.casterGuid==1&&a.remainingMs)return true;
        return false;
    }
    // Casts until the periodic aura sits on the creature (a miss leaves none).
    void afflict(uint32_t spell) {
        for(unsigned k=0;k<40;++k){mustCast(spell,npc().guid);if(dot(spell))return;}
        std::cerr<<"no periodic aura from "<<spell<<"\n";std::abort();
    }
    // The first tick that neither crits nor is resisted.
    uint32_t plainTick(uint32_t spell) {
        for(unsigned k=0;k<200;++k){game.tick(.1f,all());
            for(const auto& e:fresh())if(e.spell==spell&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.outcome==LocalMeleeOutcome::Hit)return e.attempted;}
        std::cerr<<"no plain tick of "<<spell<<"\n";std::abort();
    }
    uint32_t mend() {
        fresh();auto& m=p();m.health=m.maxHealth/2;mustCast(kMend,m.guid);
        for(const auto& e:fresh())if(e.spell==kMend&&e.kind==LocalCombatEventKind::DirectHeal&&e.outcome==LocalMeleeOutcome::Hit)return e.attempted;
        return mend(); // a critical heal: again
    }
};
float penalty(uint32_t spellLevel,uint32_t maxLevel,uint32_t level) {
    if(!spellLevel||spellLevel>=maxLevel)return 1.f;
    const float lvlPenalty=spellLevel<20?(20.f-float(spellLevel))*3.75f:0.f;
    const float factor=std::min(1.f,(float(spellLevel)+6.f)/float(level));
    return factor+factor*-lvlPenalty/100.f;
}
// Player::ApplySpellMod's percentage in float: T(float(value) x (1 + pct / 100)).
int32_t allEffects(int32_t value,int32_t pct){return int32_t(float(value)*(1.0f+float(pct)/100.0f));}
// Unit::SpellHealingBonusTaken: AddPct(max negative), AddPct(max positive).
uint32_t taken(uint32_t heal,int32_t negative,int32_t positive) {
    float mod=1.0f;
    if(negative)mod+=mod*float(negative)/100.0f;
    if(positive)mod+=mod*float(positive)/100.0f;
    return uint32_t(std::max(float(int32_t(heal))*mod,0.0f));
}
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
    const auto refused=[&](uint32_t id)->std::string{
        for(const auto& row:imported.audit)if(row.id==id)return row.status;
        const auto* d=find(id);return d?d->unsupportedReason:"absent";
    };
    const auto* spells=t("Spell");
    const auto row=[&](uint32_t id){for(uint32_t r=0;r<spells->getRecordCount();++r)if(spells->getUInt32(r,0)==id)return r;std::abort();};
    // --- the decoder ----------------------------------------------------------------------------
    {
        for(const auto id:kImmolate){const auto& d=admitted(id);
            assert(d.damage&&localHasPeriodicDamage(d)&&d.schoolMask==4&&d.spellFamily==5&&(d.spellFamilyFlags[0]&4u));}
        for(const auto id:kAffliction){const auto& d=admitted(id);
            assert(!d.damage&&localHasPeriodicDamage(d)&&d.schoolMask==32&&d.spellFamily==5&&(d.spellFamilyFlags[1]&0x100u));}
        for(const auto id:kWard){const auto& d=admitted(id);const auto r=row(id);
            assert(d.scriptedAbsorb==3&&d.buffAbsorb==uint32_t(spells->getInt32(r,80)+1)&&d.absorbSchoolMask==32&&d.buffSelfOnly&&
                   d.absorbPerLevel==0.f&&d.durationMs==30000&&!d.buffArmor);}
        for(const auto id:kSkin)assert(localSpellSpecific(admitted(id))==LocalSpellSpecific::WarlockArmor);
        for(const auto id:kArmor)assert(localSpellSpecific(admitted(id))==LocalSpellSpecific::WarlockArmor);
        for(const auto id:{687u,696u,706u,1086u,11733u,11734u,11735u,27260u,47793u,47889u}){const auto& d=admitted(id);const auto r=row(id);
            assert(d.buffArmor==uint32_t(spells->getInt32(r,80)+1)&&d.buffHealingTakenPct==20&&d.buffSelfOnly&&d.durationMs==1800000);}
        for(const auto id:kHealthstone)assert(admitted(id).scriptCreateHealthstone); // 3.81
        // spell_dk_vampiric_blood turns its MOD_INCREASE_HEALTH into a share of
        // the health: the MOD_HEALING_PCT arm is the warlock's alone.
        assert(!refused(55233).empty()&&refused(55233).find("Supported")==std::string::npos);
        // The talents the new casts reach: Improved Immolate 1-2 (DAMAGE and
        // DOT +10 / +20 %; rank 3 adds ABILITY_PERIODIC_CRIT), Demonic Aegis
        // 1-3 (ALL_EFFECTS on the armors), Fel Concentration (pushback).
        for(const auto id:{17815u,17833u,30143u,30144u,30145u,17783u,17785u})assert(admitted(id).passive);
        assert(refused(17834)=="Unsupported effect 6 / aura 108");
        std::cout<<"PASS decoder: 11 Immolate and 5 Unstable Affliction ranks (their SCRIPT_EFFECT inert), 6 Shadow Ward ranks "
                   "(scripted shadow absorb), Demon Skin 1-2 and Demon Armor 1-8 (armor, healing taken +20 %, WARLOCK_ARMOR); "
                   "Vampiric Blood refused\n";
    }
    std::vector<LocalSpellDefinition> set;
    for(const auto& list:{std::vector<uint32_t>(std::begin(kImmolate),std::end(kImmolate)),std::vector<uint32_t>(std::begin(kAffliction),std::end(kAffliction)),
                          std::vector<uint32_t>(std::begin(kWard),std::end(kWard)),std::vector<uint32_t>(std::begin(kSkin),std::end(kSkin)),
                          std::vector<uint32_t>(std::begin(kArmor),std::end(kArmor))})
        for(const auto id:list)set.push_back(admitted(id));
    for(const auto& d:imported.spells)if(d.unsupportedReason.empty()&&!d.npcOnly&&(d.talentId==kImprovedImmolate||d.talentId==kDemonicAegis))set.push_back(d);
    // --- Immolate and Unstable Affliction on a creature --------------------------------------------------
    {
        Fixture f(set);
        f.fresh();f.afflict(47811);
        bool direct=false;for(const auto& e:f.game.combatEvents())if(e.spell==47811&&e.kind==LocalCombatEventKind::SpellDamage)direct=true;
        assert(direct);
        const auto plain=f.plainTick(47811);
        // Group 1099: Unstable Affliction removes the caster's Immolate, and back.
        f.afflict(47843);
        assert(f.dot(47843)&&!f.dot(47811));
        const auto affliction=f.plainTick(47843);
        f.afflict(47811);
        assert(f.dot(47811)&&!f.dot(47843));
        // Improved Immolate 2: SPELLMOD_DOT +20 % on each tick.
        Fixture g(set,{{kImprovedImmolate,2}});
        g.afflict(47811);
        const auto improved=g.plainTick(47811);
        assert(std::abs(float(improved)-float(plain)*1.2f)<=1.5f);
        std::cout<<"PASS Immolate 11 / Unstable Affliction 5: direct fire damage and a periodic aura (a tick of "<<plain<<", "
                 <<affliction<<" shadow), each removing the other from the same caster; Improved Immolate 2 ticks for "<<improved<<"\n";
    }
    // --- Shadow Ward ------------------------------------------------------------------------------------------
    {
        Fixture f(set);
        const auto& ward6=admitted(47891);const auto& ward1=admitted(6229);
        const auto amount=int32_t(ward6.buffAbsorb)+int32_t(0.8068f*893.f*penalty(ward6.spellLevel,ward6.maxLevel,80));
        assert(amount==3300+int32_t(0.8068f*893.f));
        f.mustCast(47891,0);
        assert(f.aura(47891)&&f.aura(47891)->absorbRemaining==uint32_t(amount));
        // Shadow only: physical damage passes, shadow damage is absorbed.
        assert(localAbsorbDamage(f.p(),*f.c,100,1)==100&&localAbsorbDamage(f.p(),*f.c,100,4)==100&&f.aura(47891)->absorbRemaining==uint32_t(amount));
        assert(localAbsorbDamage(f.p(),*f.c,1000,32)==0&&f.aura(47891)->absorbRemaining==uint32_t(amount-1000));
        // No CheckCast: rank 1 (far less) replaces rank 6 instead of bouncing.
        const auto weak=int32_t(ward1.buffAbsorb)+int32_t(0.8068f*893.f*penalty(ward1.spellLevel,ward1.maxLevel,80));
        assert(weak<amount-1000);
        f.mustCast(6229,0);
        assert(f.aura(6229)&&f.aura(6229)->absorbRemaining==uint32_t(weak)&&!f.aura(47891));
        assert(localAbsorbDamage(f.p(),*f.c,uint32_t(weak)+25,32)==25&&!f.aura(6229));
        std::cout<<"PASS Shadow Ward 6: "<<amount<<" shadow absorb (3300 + 0.8068 x 893), physical and fire pass; rank 1 ("<<weak
                 <<", the bonus x "<<penalty(ward1.spellLevel,ward1.maxLevel,80)<<") replaces it without a bounce; cooldown "
                 <<ward6.cooldownMs<<" ms, category "<<ward6.categoryCooldownMs<<" ms\n";
    }
    // --- Demon Skin, Demon Armor: armor, healing taken, the exclusivity --------------------------------------
    {
        Fixture f(set);
        const auto base=f.mend();assert(base==400);
        f.mustCast(696,0);
        assert(f.aura(696)&&localStatAuraBonus(f.p(),*f.c,true)==265);
        assert(localPlayerHealingTaken(f.p(),*f.c,400)==480&&f.mend()==480);
        // SPELL_SPECIFIC_WARLOCK_ARMOR: Demon Armor removes Demon Skin, and back.
        f.mustCast(47889,0);
        assert(f.aura(47889)&&!f.aura(696)&&localStatAuraBonus(f.p(),*f.c,true)==2100);
        f.mustCast(687,0);
        assert(f.aura(687)&&!f.aura(47889)&&localStatAuraBonus(f.p(),*f.c,true)==90);
        // The strongest negative, then the strongest positive: two creature
        // views of -50 % and -10 % and Demon Skin's +20 % leave 400 x 0.6.
        LocalHealingAuraView wound;wound.spellId=13218;wound.remainingMs=10000;wound.durationMs=15000;wound.casterGuid=10;wound.healingPct=-50;
        LocalHealingAuraView light=wound;light.spellId=13219;light.healingPct=-10;
        f.p().harmfulAuras={wound,light};
        assert(localPlayerHealingTaken(f.p(),*f.c,400)==taken(400,-50,20)&&taken(400,-50,20)==240);
        f.p().harmfulAuras.clear();
        // Demonic Aegis 3: ALL_EFFECTS +30 % in float on Demon Armor (not
        // Demon Skin, outside its mask) - rank 2's 660 armor is 857 (not
        // 858), 2100 is 2730, the +20 % healing is +26 %.
        Fixture g(set,{{kDemonicAegis,3}});
        g.mustCast(687,0);
        assert(localStatAuraBonus(g.p(),*g.c,true)==90&&g.aura(687)->effectModPct==0&&localPlayerHealingTaken(g.p(),*g.c,400)==480);
        g.mustCast(1086,0);
        assert(allEffects(660,30)==857&&localStatAuraBonus(g.p(),*g.c,true)==857&&g.aura(1086)->effectModPct==30);
        assert(allEffects(20,30)==26&&localPlayerHealingTaken(g.p(),*g.c,400)==taken(400,0,26)&&g.mend()==taken(400,0,26));
        g.mustCast(47889,0);
        assert(localStatAuraBonus(g.p(),*g.c,true)==uint32_t(allEffects(2100,30))&&allEffects(2100,30)==2730);
        std::cout<<"PASS Demon Skin / Demon Armor: 265 / 2100 / 90 armor, a 400 heal lands for 480, each armor removes the other; "
                   "-50 % and -10 % views with +20 % leave 240; Demonic Aegis 3 (Demon Armor only): 857 armor from 660, 2730 from 2100, heals x 1.26 ("
                 <<taken(400,0,26)<<")\n";
    }
    return 0;
}
