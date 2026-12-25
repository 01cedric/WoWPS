// 3.55 a character's interrupts and hostile auras at one creature.
// Spell::EffectInterruptCast (Pummel, Kick, Shield Bash, Counterspell, Mind
// Freeze): only on a target the spell hit, a cast bar with
// SPELL_INTERRUPT_FLAG_INTERRUPT or a channel with CHANNEL_INTERRUPT_FLAG_INTERRUPT
// of a SPELL_PREVENTION_TYPE_SILENCE spell is interrupted and its schools
// locked for the interrupting spell's duration (Creature::ProhibitSpellSchool,
// read by Spell::CheckCast's IsSpellProhibited); Shield Bash's Dazed (29703,
// TRIGGER_SPELL). Earth Shock's SPELL_AURA_MOD_MELEE_HASTE (group 1059 with
// Thunder Clap), Insect Swarm's and Scorpid Sting's SPELL_AURA_MOD_HIT_CHANCE
// (SPELL_SPECIFIC_STING: a hunter's Scorpid Sting ends his Serpent Sting).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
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
constexpr uint32_t kEarthShock[]={8042,8044,8045,8046,10412,10413,10414,25454,49230,49231};
constexpr uint32_t kInsectSwarm[]={5570,24974,24975,24976,24977,27013,48468};
constexpr uint32_t kFireball=90001,kInstant=90002,kPacified=90003,kChannel=90004,kQuiet=90005;

// A creature's spells as its import leaves them: the cast bar, the school,
// the prevention type, the interrupt flags.
LocalSpellDefinition creatureSpell(uint32_t id,uint8_t school,uint32_t castMs,uint8_t prevention,uint32_t interrupt,uint32_t channelInterrupt=0) {
    LocalSpellDefinition d;d.id=id;d.name="Creature spell "+std::to_string(id);d.npcOnly=true;d.schoolMask=school;d.castTimeMs=castMs;
    d.preventionType=prevention;d.interruptFlags=interrupt;d.sourceChannelInterruptFlags=channelInterrupt;d.damage=100;d.range=30;return d;
}

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(size_t i=0){return party[i];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<uint8_t>& classes,uint32_t npcDamage=0) {
        for(const auto& d:spells)c->spells.push_back(d);
        for(const auto& d:{creatureSpell(kFireball,4,3000,1,0xF),creatureSpell(kInstant,4,0,1,0xF),creatureSpell(kPacified,4,3000,2,0xF),
                            creatureSpell(kChannel,32,0,1,0,0x8),creatureSpell(kQuiet,32,0,1,0,0)})c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=npcDamage;
        game.useContent(c);game.seedGameObjectRandom(355);
        uint64_t guid=1;
        for(const auto classId:classes) {
            auto m=rewardPlayer(guid);m.classId=classId;m.race=classId==11?4:1;m.level=80;m.y=float(guid-1)*.5f;++guid;
            m.resourceType=classId==1?LocalResourceType::Rage:classId==4?LocalResourceType::Energy:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=std::max<uint32_t>(pools.health,1000000);
            if(classId==1||classId==4){m.maxMana=m.mana=100;}else m.maxMana=m.mana=std::max<uint32_t>(pools.mana,100000);
            for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
            party.push_back(m);
        }
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=3;n.orientation=float(M_PI);
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    // The creature in the middle of a cast (Spell::prepare's cast bar) or a channel.
    void casting(uint32_t spell,uint32_t remainingMs,bool channel=false) {
        auto n=game.npcs();n[0].npcCastingSpellId=spell;n[0].npcCastRemainingMs=remainingMs;n[0].npcCastTargetGuid=1;
        n[0].npcChanneling=channel;n[0].npcChannelRemainingMs=channel?remainingMs:0;n[0].npcSpellLaunched=false;game.setRemoteNpcs(n);
    }
    bool cast(size_t who,uint32_t id) {
        auto& m=p(who);m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.mana=m.maxMana;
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
    const LocalNpcBuff* buff(uint32_t spell){for(const auto& b:npc().npcBuffs)if(b.spellId==spell)return &b;return nullptr;}
    // Casts until the spell lands (a melee-class interrupt can be dodged),
    // restoring the creature's cast before each attempt.
    bool landInterrupt(size_t who,uint32_t id,uint32_t creatureSpellId,uint32_t remainingMs,bool channel=false) {
        for(unsigned tries=0;tries<40;++tries) {
            casting(creatureSpellId,remainingMs,channel);mustCast(who,id);
            if(!npc().npcCastingSpellId)return true;
            bool missed=false;for(const auto& e:fresh())if(e.spell==id&&localOutcomeNullifiesDamage(e.outcome))missed=true;
            if(!missed)return false;
        }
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
    // --- the decoder ------------------------------------------------------------------
    {
        for(const auto [id,duration,cls]:{std::tuple{6552u,4000u,2},std::tuple{1766u,5000u,2},std::tuple{72u,6000u,2},std::tuple{2139u,8000u,1},std::tuple{47528u,4000u,1}}) {
            const auto& d=admitted(id);
            assert(d.interruptCast&&d.durationMs==duration&&d.sourceDamageClass==cls&&!d.damage&&!d.areaKind&&!d.threatPercent);
        }
        assert(admitted(72).interruptTriggerSpell==29703&&!admitted(6552).interruptTriggerSpell);
        const auto& dazed=admitted(29703);assert(dazed.triggeredOnly&&dazed.snarePercent==50&&dazed.durationMs==6000);
        for(const auto id:kEarthShock){const auto& d=admitted(id);assert(d.debuffMeleeHastePct==-10&&d.debuffHasteSlot==0&&d.damage&&d.directEffectSlot==1&&d.durationMs==8000);}
        for(const auto id:kInsectSwarm){const auto& d=admitted(id);assert(d.debuffHitChancePct==-3&&d.debuffHitChanceSlot==1&&d.periodicDamage&&d.durationMs==12000);}
        const auto& scorpid=admitted(3043);assert(scorpid.debuffHitChancePct==-3&&scorpid.durationMs==20000&&scorpid.sourceDamageClass==3);
        std::cout<<"PASS decoder: Pummel, Kick, Shield Bash (+ Dazed 29703), Counterspell, Mind Freeze; Earth Shock 1-10 (-10 % swing),"
                   " Insect Swarm 1-7 and Scorpid Sting (-3 % hit)\n";
    }
    // --- Counterspell: the cast bar, the school lock, what it cannot interrupt ------------------
    {
        Fixture f({admitted(2139)},{8});
        assert(f.landInterrupt(0,2139,kFireball,2000));
        assert(f.npc().npcSchoolLockMs[2]==8000&&!f.npc().npcSchoolLockMs[5]&&localNpcSchoolLocked(f.npc(),4)&&!localNpcSchoolLocked(f.npc(),32));
        f.run(4.f);assert(f.npc().npcSchoolLockMs[2]>=3900&&f.npc().npcSchoolLockMs[2]<=4100&&localNpcSchoolLocked(f.npc(),4|32));
        f.run(4.2f);assert(!localNpcSchoolLocked(f.npc(),4));
        // An instant spell, a missile in flight, a PACIFY-prevented spell: nothing to interrupt.
        Fixture g({admitted(2139)},{8});
        g.casting(kInstant,0);g.mustCast(0,2139);assert(g.npc().npcCastingSpellId==kInstant&&!g.npc().npcSchoolLockMs[2]);
        g.casting(kPacified,2000);g.mustCast(0,2139);assert(g.npc().npcCastingSpellId==kPacified&&!g.npc().npcSchoolLockMs[2]);
        auto n=g.game.npcs();n[0].npcCastingSpellId=kFireball;n[0].npcCastRemainingMs=0;n[0].npcSpellLaunched=true;g.game.setRemoteNpcs(n);
        g.mustCast(0,2139);assert(g.npc().npcCastingSpellId==kFireball&&!g.npc().npcSchoolLockMs[2]);
        // A channel: only with CHANNEL_INTERRUPT_FLAG_INTERRUPT.
        assert(g.landInterrupt(0,2139,kChannel,4000,true)&&g.npc().npcSchoolLockMs[5]==8000);
        g.casting(kQuiet,4000,true);g.mustCast(0,2139);assert(g.npc().npcCastingSpellId==kQuiet);
        std::cout<<"PASS Counterspell: a fire cast bar interrupted, fire locked 8 s (shadow free); an instant, a missile, a pacify-type "
                   "spell and a channel without CHANNEL_INTERRUPT_FLAG_INTERRUPT stay\n";
    }
    // --- the melee interrupts: Kick, Pummel, Shield Bash with its Dazed ----------------------------
    {
        Fixture f({admitted(1766)},{4});
        assert(f.landInterrupt(0,1766,kFireball,2500)&&f.npc().npcSchoolLockMs[2]==5000);
        Fixture g({admitted(6552),admitted(2458)},{1});
        g.mustCast(0,2458); // Berserker Stance
        assert(g.landInterrupt(0,6552,kFireball,2500)&&g.npc().npcSchoolLockMs[2]==4000);
        Fixture h({admitted(72),admitted(29703),admitted(71)},{1});
        // Shield Bash's EquippedItemClass: a shield in the off hand (item 1166).
        LocalItemDefinition shield;shield.id=1166;shield.name="Shield";shield.inventoryType=14;h.c->items.push_back(shield);
        std::sort(h.c->items.begin(),h.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        h.p().equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=1166;
        h.mustCast(0,71); // Defensive Stance
        assert(h.landInterrupt(0,72,kFireball,2500)&&h.npc().npcSchoolLockMs[2]==6000);
        assert(h.npc().snares.size()==1&&h.npc().snares[0].spellId==29703&&h.npc().snares[0].percent==50&&h.npc().snares[0].remainingMs==6000);
        std::cout<<"PASS Kick (5 s), Pummel (4 s), Shield Bash (6 s) and its Dazed (-50 %, 6 s)\n";
    }
    // --- Earth Shock: its slow shares group 1059 with Thunder Clap -----------------------------------
    {
        Fixture f({admitted(49231),admitted(47502),admitted(2457)},{7,1},100);
        for(unsigned tries=0;tries<30&&!f.buff(49231);++tries)f.mustCast(0,49231);
        const auto* shock=f.buff(49231);assert(shock&&shock->hastePct==-10&&shock->sameEffectGroup==1059&&shock->remainingMs==8000);
        f.mustCast(1,2457);
        for(unsigned tries=0;tries<30&&!f.buff(47502);++tries)f.mustCast(1,47502);
        assert(f.buff(47502)&&f.buff(49231));
        auto n=f.game.npcs();for(auto& e:n[0].threat)e={};n[0].threat[0]={1,1000000};n[0].targetGuid=1;n[0].x=1;f.game.setRemoteNpcs(n);
        std::vector<float> swings;float now=0;f.fresh();
        for(unsigned k=0;k<70;++k){f.run(.1f);now+=.1f;for(const auto& e:f.fresh())if(e.kind==LocalCombatEventKind::NpcMelee)swings.push_back(now);}
        assert(swings.size()>=3);for(size_t k=2;k<swings.size();++k)assert(std::abs(swings[k]-swings[k-1]-2.2f)<.15f);
        std::cout<<"PASS Earth Shock: -10 % swing (group 1059); beside Thunder Clap's -10 % the swing stays 2.2 s\n";
    }
    // --- Insect Swarm and Scorpid Sting: the hit chance, SPELL_SPECIFIC_STING ---------------------------
    {
        Fixture f({admitted(48468)},{11});
        for(unsigned tries=0;tries<30&&!f.buff(48468);++tries)f.mustCast(0,48468);
        assert(f.buff(48468)&&f.buff(48468)->hitChancePct==-3&&f.buff(48468)->remainingMs==12000);
        f.fresh();f.run(4.2f);unsigned ticks=0;for(const auto& e:f.fresh())if(e.spell==48468&&e.kind==LocalCombatEventKind::PeriodicDamage)++ticks;
        assert(ticks==2&&localNpcBuffTotal(f.npc(),&LocalNpcBuff::hitChancePct)==-3);
        const auto serpent=admitted(49001);
        Fixture g({admitted(3043),serpent,admitted(75)},{3});
        // The stings' EquippedItemClass: a ranged weapon (a bow, 2504).
        LocalItemDefinition bow;bow.id=2504;bow.name="Bow";bow.inventoryType=15;g.c->items.push_back(bow);
        std::sort(g.c->items.begin(),g.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        g.p().equipment[17]=2504;
        {auto n=g.game.npcs();n[0].x=n[0].homeX=15;g.game.setRemoteNpcs(n);} // beyond the shots' minimum range
        // Serpent Sting lands unless its hit roll fails (a missed cast leaves a
        // miss event); then Scorpid Sting, before the creature closes in.
        for(unsigned tries=0;tries<30;++tries){g.fresh();g.mustCast(0,49001);
            bool missed=false;for(const auto& e:g.fresh())if(e.spell==49001&&localOutcomeNullifiesDamage(e.outcome))missed=true;
            if(!missed)break;}
        g.fresh();g.run(3.05f);
        bool ticked=false;for(const auto& e:g.fresh())if(e.spell==49001&&e.kind==LocalCombatEventKind::PeriodicDamage)ticked=true;
        assert(ticked);
        {auto n=g.game.npcs();n[0].x=15;n[0].y=0;g.game.setRemoteNpcs(n);} // back beyond the minimum range
        for(unsigned tries=0;tries<30&&!g.buff(3043);++tries)g.mustCast(0,3043);
        assert(g.buff(3043)&&g.buff(3043)->hitChancePct==-3);
        g.fresh();g.run(6.2f);for(const auto& e:g.fresh())assert(e.spell!=49001);
        std::cout<<"PASS Insect Swarm: two ticks in 4 s and -3 % hit; Scorpid Sting ends the same hunter's Serpent Sting (SPELL_SPECIFIC_STING)\n";
    }
    // --- SPELL_SPECIFIC_CURSE across the containers: Curse of Exhaustion (a snare) and Curse of Agony (a DoT) ---
    {
        const auto& exhaustion=admitted(18223);assert(exhaustion.snarePercent==30&&!exhaustion.damage);
        Fixture f({exhaustion,admitted(47864)},{9});
        {auto n=f.game.npcs();n[0].x=n[0].homeX=10;f.game.setRemoteNpcs(n);}
        for(unsigned tries=0;tries<30;++tries){f.fresh();f.mustCast(0,47864);
            bool missed=false;for(const auto& e:f.fresh())if(e.spell==47864&&localOutcomeNullifiesDamage(e.outcome))missed=true;
            if(!missed)break;}
        for(unsigned tries=0;tries<30&&f.npc().snares.empty();++tries)f.mustCast(0,18223);
        assert(f.npc().snares.size()==1&&f.npc().snares[0].spellId==18223&&f.npc().snares[0].percent==30);
        f.fresh();f.run(4.2f);for(const auto& e:f.fresh())assert(e.spell!=47864); // the agony went with the new curse
        for(unsigned tries=0;tries<30;++tries){f.fresh();f.mustCast(0,47864);
            bool missed=false;for(const auto& e:f.fresh())if(e.spell==47864&&localOutcomeNullifiesDamage(e.outcome))missed=true;
            if(!missed)break;}
        assert(f.npc().snares.empty());
        std::cout<<"PASS SPELL_SPECIFIC_CURSE: a warlock's Curse of Exhaustion ends his Curse of Agony and the agony the exhaustion\n";
    }
    std::cout<<"ALL INTERRUPT TESTS PASSED\n";
}
