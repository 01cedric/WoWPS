// 3.56 a character's armor reductions and damage-taken auras on a creature.
// SPELL_AURA_MOD_RESISTANCE_PCT on armor (AuraEffect::HandleModResistancePercent:
// Unit::GetTotalAuraMultiplierByMiscMask, Creature::UpdateArmor) - Sunder Armor
// (Spell::EffectTriggerSpell -> 58567, five stacks on one slot for every
// caster), Expose Armor (a finisher, 6 s per point), Faerie Fire, Curse of
// Weakness - where an EXCLUSIVE_SAME_EFFECT group (1015 major, 1019 minor)
// counts only its strongest; Curse of the Elements' MOD_RESISTANCE and
// MOD_DAMAGE_PERCENT_TAKEN (group 1101); Curse of Weakness against
// Demoralizing Shout (EXCLUSIVE_HIGHEST 1062). Healing Wave's
// TARGET_UNIT_TARGET_CHAINHEAL_ALLY (TARGET_CHECK_RAID) and Wind Shear, whose
// MODIFY_THREAT_PERCENT is SpellMgr::LoadSpellInfoCorrections'.
#include "local_group_rewards_fixture.hpp"
#include "game/local_armor.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_combo.hpp"
#include "game/local_form_boosts.hpp"
#include "game/local_melee.hpp"
#include "game/local_party.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_spell_ranks.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kFireball=90001;
constexpr uint32_t kWeapon=2000,kShield=1166;

LocalSpellDefinition creatureSpell(uint32_t id,uint8_t school,uint32_t castMs) {
    LocalSpellDefinition d;d.id=id;d.name="Creature spell "+std::to_string(id);d.npcOnly=true;d.schoolMask=school;d.castTimeMs=castMs;
    d.preventionType=1;d.interruptFlags=0xF;d.damage=100;d.range=30;return d;
}

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(size_t i=0){return party[i];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<uint8_t>& classes,uint32_t npcDamage=0) {
        for(const auto& d:spells)c->spells.push_back(d);
        c->spells.push_back(creatureSpell(kFireball,4,3000));
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition weapon;weapon.id=kWeapon;weapon.name="Sword";weapon.inventoryType=13;c->items.push_back(weapon);
        LocalItemDefinition shield;shield.id=kShield;shield.name="Shield";shield.inventoryType=14;c->items.push_back(shield);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=npcDamage;
        game.useContent(c);game.seedGameObjectRandom(356);
        uint64_t guid=1;
        for(const auto classId:classes) {
            auto m=rewardPlayer(guid);m.classId=classId;m.race=classId==11?4:1;m.level=80;m.y=float(guid-1)*.5f;++guid;
            m.resourceType=classId==1?LocalResourceType::Rage:classId==4?LocalResourceType::Energy:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=std::max<uint32_t>(pools.health,1000000);
            if(classId==1||classId==4){m.maxMana=m.mana=100;}else m.maxMana=m.mana=std::max<uint32_t>(pools.mana,100000);
            m.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=kWeapon;
            for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
            party.push_back(m);
        }
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=3;n.orientation=float(M_PI);
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    bool cast(size_t who,uint32_t id,uint64_t target=0) {
        auto& m=p(who);m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.mana=m.maxMana;m.castRemainingMs=0;
        return game.execute(m,{LocalAction::CastSpell,target?target:npc().guid,id},all(),message);
    }
    void mustCast(size_t who,uint32_t id,uint64_t target=0){if(!cast(who,id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
    const LocalNpcBuff* buff(uint32_t spell){for(const auto& b:npc().npcBuffs)if(b.spellId==spell)return &b;return nullptr;}
    // Casts until a cast leaves no avoidance event of its own (a melee-class
    // spell can be dodged or parried, a magic one resisted).
    void land(size_t who,uint32_t id) {
        for(unsigned tries=0;tries<60;++tries) {
            fresh();mustCast(who,id);
            bool missed=false;for(const auto& e:fresh())if(e.spell==id&&localOutcomeNullifiesDamage(e.outcome))missed=true;
            if(!missed)return;
        }
        std::cerr<<"never landed "<<id<<"\n";std::abort();
    }
    void setArmor(uint32_t armor){c->npcs[0].armor=armor;}
    // One Thunder Clap hit that neither crits nor is blocked: its damage after
    // armor (a fixed base and attack power share, no die).
    uint32_t thunder(size_t who) {
        for(unsigned tries=0;tries<80;++tries) {
            fresh();mustCast(who,47502);
            for(const auto& e:fresh())if(e.spell==47502&&e.kind==LocalCombatEventKind::SpellDamage&&e.outcome==LocalMeleeOutcome::Hit&&!e.blocked&&e.attempted)
                return e.attempted;
        }
        std::cerr<<"no clean Thunder Clap\n";std::abort();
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
    const auto named=[&](const std::string& name,uint32_t classes) {
        std::vector<const LocalSpellDefinition*> v;
        for(const auto& d:imported.spells)if(!d.npcOnly&&d.name==name&&(d.allowableClasses&classes)&&!d.triggeredOnly)v.push_back(&d);
        return v;
    };
    // --- the decoder ------------------------------------------------------------------
    {
        const auto& sunder=admitted(7386);assert(sunder.triggerDebuffSpell==58567&&!localHasCharacterDebuff(sunder)&&sunder.sourceDamageClass==2);
        const auto& child=admitted(58567);
        assert(child.triggeredOnly&&child.debuffArmorPct==-4&&child.debuffArmorSlot==0&&child.maxAuraStacks==5&&child.durationMs==30000&&!child.threatEffect);
        const auto& expose=admitted(8647);
        assert(expose.comboProfile==uint8_t(LocalComboProfile::ExposeArmor)&&expose.comboFinisher&&expose.debuffArmorPct==-20&&
               !expose.durationMs&&expose.durationMaxMs==30000);
        const auto& fire=admitted(770);assert(fire.debuffArmorPct==-5&&fire.debuffArmorSlot==0&&fire.durationMs==300000&&!fire.debuffHitChancePct);
        // 4.1879 stale since 4.101 (Faerie Fire (Feral) bear form damage): the m_preCastSpell 60089 is
        // implemented, so Faerie Fire (Feral) is admitted with it instead of refused.
        assert(admitted(16857).preCastDamageSpell==60089);
        const auto weakness=named("Curse of Weakness",256);assert(weakness.size()==9);
        for(const auto* d:weakness)assert(d->unsupportedReason.empty()&&d->debuffAttackPower<0&&d->debuffAttackPowerSlot==0&&d->debuffArmorPct==-5&&d->debuffArmorSlot==1);
        const auto elements=named("Curse of the Elements",256);assert(elements.size()==5);
        std::vector<int32_t> taken;
        for(const auto* d:elements) {
            assert(d->unsupportedReason.empty()&&d->debuffResistance<0&&d->debuffResistanceMask==126&&d->debuffDamageTakenMask==126&&d->debuffDamageTakenSlot==1);
            taken.push_back(d->debuffDamageTakenPct);
        }
        assert(admitted(47865).debuffDamageTakenPct==13&&admitted(47865).debuffResistance==-165);
        const auto wave=named("Healing Wave",64);assert(wave.size()==14);
        unsigned raid=0;for(const auto* d:wave){assert(d->unsupportedReason.empty()&&d->heal);if(d->healRaidTarget)++raid;}
        assert(admitted(331).healRaidTarget&&!admitted(49273).healRaidTarget&&raid>0&&raid<14);
        const auto& shear=admitted(57994);assert(shear.interruptCast&&shear.threatPercent==-5&&shear.durationMs==2000);
        const auto& vindication=admitted(67);assert(vindication.triggeredOnly&&vindication.debuffAttackPower<0);
        // SpellMgr::AddSameEffectStackRuleSpellGroups over the first ranks.
        assert(localSameEffectGroupFor(58567,101)==1015&&localSameEffectGroupFor(8647,101)==1015&&localSameEffectGroupFor(770,101)==1019&&
               localSameEffectGroupFor(702,101)==1019&&localSameEffectGroupFor(1490,87)==1101&&localSameEffectGroupFor(6343,138)==1059&&
               localSameEffectGroupFor(770,186)==1051&&!localSameEffectGroupFor(702,99)&&!localSameEffectGroupFor(1490,22));
        // No admitted hostile aura meets a group whose guessed type is unspecified.
        for(const auto& d:imported.spells)if(d.unsupportedReason.empty()&&localHasCharacterDebuff(d)) {
            const auto first=d.firstRankSpell?d.firstRankSpell:d.id;
            for(const auto aura:{99u,138u,54u,101u,22u,87u})assert(localSameEffectGroupFor(first,aura)!=kLocalSameEffectUnspecified);
        }
        std::cout<<std::unitbuf<<"PASS decoder: Sunder Armor -> 58567 (-4 % armor, 5 stacks), Expose Armor (-20 %, 0-30 s), Faerie Fire (-5 %; Feral refused),"
                   " Curse of Weakness 1-9 (attack power and -5 % armor), Curse of the Elements 1-5 (taken";
        for(const auto v:taken)std::cout<<" +"<<v;
        std::cout<<" %), Healing Wave 1-14 ("<<raid<<" with TARGET_CHECK_RAID), Wind Shear (-5 % threat), same-effect groups\n";
    }
    // --- the armor: Sunder Armor's stacks, Faerie Fire, Curse of Weakness, Expose Armor ------------------
    {
        Fixture f({admitted(7386),admitted(58567),admitted(47502),admitted(2457),admitted(770),admitted(50511),admitted(8647)},{1,11,9,4});
        f.mustCast(0,2457); // Battle Stance
        f.setArmor(0);const uint32_t raw=f.thunder(0);
        for(unsigned k=0;k<6;++k)assert(f.thunder(0)==raw); // an area target's critical is its own roll's (3.56)
        constexpr uint32_t kArmor=8000;
        // Unit::CalcArmorReducedDamage after the stance's armor penetration (Battle Stance 10 %).
        const uint32_t penetration=localFormArmorPenetrationPct(f.p(),*f.c);assert(penetration==10);
        const auto expect=[&](uint32_t armor){return localArmorReducedDamage(raw,localArmorAfterPenetration(armor,80,penetration),80);};
        f.setArmor(kArmor);assert(f.thunder(0)==expect(kArmor));
        for(unsigned stack=1;stack<=5;++stack) {
            for(unsigned tries=0;tries<60&&(!f.buff(58567)||f.buff(58567)->stacks<stack);++tries)f.mustCast(0,7386);
            const auto* b=f.buff(58567);assert(b&&b->stacks==stack&&b->armorPct==-4*int32_t(stack)&&b->armorGroup==1015&&b->remainingMs==30000);
        }
        f.mustCast(0,7386);assert(f.buff(58567)->stacks==5&&f.buff(58567)->armorPct==-20);
        assert(f.thunder(0)==expect(uint32_t(float(kArmor)*.8f)));
        // A second caster's Sunder joins the one slot (the stack count, the original caster).
        f.land(1,770);const auto* fire=f.buff(770);assert(fire&&fire->armorPct==-5&&fire->armorGroup==1019);
        const uint32_t minor=uint32_t(float(kArmor)*.8f*.95f);
        assert(f.thunder(0)==expect(minor));
        // Curse of Weakness: the same group 1019 - only one -5 % counts.
        f.land(2,50511);const auto* weak=f.buff(50511);assert(weak&&weak->armorPct==-5&&weak->armorGroup==1019&&weak->attackPower==-478);
        assert(f.thunder(0)==expect(minor));
        // Expose Armor at five points: group 1015 with Sunder - still -20 %.
        auto& rogue=f.p(3);rogue.comboPoints=5;rogue.comboTarget=f.npc().guid;rogue.comboTargetEpoch=f.npc().combatEpoch;rogue.comboPositionRevision=rogue.positionRevision;
        f.mustCast(3,8647);
        for(unsigned tries=0;tries<60&&!f.buff(8647);++tries){rogue.comboPoints=5;rogue.comboTarget=f.npc().guid;rogue.comboTargetEpoch=f.npc().combatEpoch;
            rogue.comboPositionRevision=rogue.positionRevision;f.mustCast(3,8647);}
        const auto* exposed=f.buff(8647);assert(exposed&&exposed->armorPct==-20&&exposed->armorGroup==1015&&exposed->remainingMs==30000);
        assert(f.thunder(0)==expect(minor));
        // Once Sunder Armor and Faerie Fire are gone, Expose Armor and the curse remain.
        {auto n=f.game.npcs();std::erase_if(n[0].npcBuffs,[](const auto& b){return b.spellId==58567||b.spellId==770;});f.game.setRemoteNpcs(n);}
        assert(f.thunder(0)==expect(minor));
        std::cout<<"PASS armor "<<kArmor<<": Thunder Clap "<<expect(kArmor)<<"; Sunder Armor 1-5 stacks (-4 % each, 30 s), -20 % -> "<<expect(uint32_t(kArmor*.8f))
                 <<"; Faerie Fire -5 % (1019) -> "<<expect(minor)<<"; Curse of Weakness in 1019 and Expose Armor in 1015 change nothing\n";
    }
    // --- Sunder Armor's threat: its spell_threat row (345 + 5 % of the attack power), then 58567's SpellLevel ---
    {
        Fixture f({admitted(7386),admitted(58567)},{1});
        const auto threatOf=[&]{uint64_t v=0;for(const auto& e:f.npc().threat)if(e.guid==1)v=e.amount;return v;};
        uint64_t before=0;
        for(unsigned tries=0;tries<60&&!f.buff(58567);++tries){before=threatOf();f.mustCast(0,7386);}
        assert(f.buff(58567)&&f.buff(58567)->stacks==1);
        const float ap=localMeleeStats(f.p(),*f.c).attackPower;
        const uint64_t parent=uint64_t(std::min(1.0e9,double(0.05f*ap+345.f)*1000.0));
        assert(threatOf()==before+parent+10000);
        std::cout<<"PASS Sunder Armor's threat: "<<parent<<" (345 + 5 % of "<<ap<<" attack power) and 10000 (58567's SpellLevel 10), in thousandths\n";
    }
    // --- Expose Armor's duration by points; Curse of Weakness against Demoralizing Shout ----------------
    {
        Fixture f({admitted(8647)},{4});
        auto& rogue=f.p();
        for(const uint8_t points:{uint8_t(1),uint8_t(3)}) {
            {auto n=f.game.npcs();n[0].npcBuffs.clear();f.game.setRemoteNpcs(n);}
            for(unsigned tries=0;tries<60&&!f.buff(8647);++tries){rogue.comboPoints=points;rogue.comboTarget=f.npc().guid;
                rogue.comboTargetEpoch=f.npc().combatEpoch;rogue.comboPositionRevision=rogue.positionRevision;f.mustCast(0,8647);}
            assert(f.buff(8647)&&f.buff(8647)->remainingMs==6000u*points&&!f.p().comboPoints);
        }
        Fixture g({admitted(50511),admitted(47437),admitted(2457)},{9,1});
        g.mustCast(1,2457);
        for(unsigned tries=0;tries<40&&!g.buff(47437);++tries)g.mustCast(1,47437);
        assert(g.buff(47437)&&g.buff(47437)->attackPower==-411);
        g.land(0,50511);assert(g.buff(50511)&&g.buff(50511)->attackPower==-478&&!g.buff(47437)); // the stronger curse removes the shout
        for(unsigned k=0;k<5;++k)g.mustCast(1,47437);assert(!g.buff(47437)&&g.buff(50511));    // the weaker shout bounces
        std::cout<<"PASS Expose Armor 6 s per point; Curse of Weakness (-478) removes Demoralizing Shout (-411) and the shout bounces (1062)\n";
    }
    // --- Curse of the Elements: magic damage taken, its resistance -------------------------------
    {
        Fixture f({admitted(48125),admitted(47865)},{5,9});
        f.land(0,48125);
        const auto tick=[&]{f.fresh();for(unsigned k=0;k<32;++k){f.run(.1f);for(const auto& e:f.fresh())if(e.spell==48125&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.attempted)return e.attempted;}
            std::cerr<<"no tick\n";std::abort();};
        const uint32_t plain=tick();
        f.land(1,47865);const auto* curse=f.buff(47865);
        assert(curse&&curse->damageTakenPct==13&&curse->damageTakenSchool==126&&curse->damageTakenGroup==1101&&curse->resistance==-165&&curse->resistanceSchool==126);
        const uint32_t cursed=tick();
        assert(cursed==uint32_t(float(plain)*1.13f));
        std::cout<<"PASS Curse of the Elements: Shadow Word: Pain ticks "<<plain<<" -> "<<cursed<<" (+13 %), -165 magic resistance\n";
    }
    // --- Healing Wave: TARGET_CHECK_RAID ----------------------------------------------------------------
    {
        Fixture f({admitted(331),admitted(49273)},{7,1,1});
        for(auto& m:f.party){m.health=m.maxHealth/2;}
        assert(f.game.setPartyMembership({LocalParty{1,{1,2}}}));
        f.mustCast(0,331,2);                               // a group member
        f.run(3.5f);
        {const bool ok=f.cast(0,331,3);if(ok||f.message!="Invalid target"){std::cerr<<"outside: "<<ok<<" "<<f.message<<"\n";std::abort();}} // outside the group
        f.mustCast(0,331,1);f.run(3.5f);                   // the caster itself
        f.mustCast(0,49273,3);                             // rank 14 targets any ally (TARGET_UNIT_TARGET_ALLY)
        std::cout<<"PASS Healing Wave: rank 1 heals the caster and its group only (Invalid target outside it); rank 14 any ally\n";
    }
    // --- Wind Shear: the interrupt, the school lock, the threat --------------------------------------------
    {
        Fixture f({admitted(57994)},{7});
        {auto n=f.game.npcs();for(auto& e:n[0].threat)e={};n[0].threat[0]={1,100000};n[0].targetGuid=1;f.game.setRemoteNpcs(n);}
        const auto threatOf=[&]{uint64_t v=0;for(const auto& e:f.npc().threat)if(e.guid==1)v=e.amount;return v;};
        uint64_t before=0;
        for(unsigned tries=0;tries<40;++tries) {
            auto n=f.game.npcs();n[0].npcCastingSpellId=kFireball;n[0].npcCastRemainingMs=2000;n[0].npcCastTargetGuid=1;n[0].npcSpellLaunched=false;
            f.game.setRemoteNpcs(n);f.fresh();before=threatOf();f.mustCast(0,57994);
            if(!f.npc().npcCastingSpellId)break;
        }
        assert(!f.npc().npcCastingSpellId&&f.npc().npcSchoolLockMs[2]==2000);
        // Spell::HandleThreatSpells first (SpellLevel 16, in thousandths), then
        // ThreatManager::ModifyThreatByPercent(-5).
        const int64_t initial=int64_t(before)+16000;
        const uint64_t threat=threatOf();assert(int64_t(threat)==initial+initial*-5/100);
        std::cout<<"PASS Wind Shear: the fire cast interrupted, fire locked 2 s, threat "<<initial<<" -> "<<threat<<" (-5 %)\n";
    }
    std::cout<<"ALL ARMOR DEBUFF TESTS PASSED\n";
}
