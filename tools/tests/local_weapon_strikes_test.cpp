// 3.58 a character's weapon strikes (Spell::EffectWeaponDmg without a combo
// profile or a next swing): Mortal Strike (NORMALIZED_WEAPON_DMG and
// SPELL_AURA_MOD_HEALING_PCT, EXCLUSIVE_HIGHEST group 1061), Mocking Blow (the
// strike beside the taunt), Devastate (WEAPON_PERCENT_DAMAGE first, Sunder
// Armor's 58567 cast at the target and (stacks - 1) x EFFECT_2 as spell_bonus),
// Mangle (Cat) and (Bear) (WEAPON_DAMAGE then WEAPON_PERCENT_DAMAGE,
// SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT on bleed, group 1033, the cat's
// combo point). The creature's healing taken follows
// GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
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

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(size_t i=0){return party[i];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<uint8_t>& classes) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition weapon;weapon.id=kWeapon;weapon.name="Sword";weapon.inventoryType=13;c->items.push_back(weapon);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=0;def.armor=0;
        game.useContent(c);game.seedGameObjectRandom(358);
        uint64_t guid=1;
        for(const auto classId:classes) {
            auto m=rewardPlayer(guid);m.classId=classId;m.race=classId==11?4:1;m.level=80;m.y=float(guid-1)*.5f;++guid;
            m.resourceType=classId==1?LocalResourceType::Rage:classId==11?LocalResourceType::Mana:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=std::max<uint32_t>(pools.health,1000000);
            m.maxMana=m.mana=classId==1?1000:std::max<uint32_t>(pools.mana,100000);
            m.inventory.push_back({kWeapon,1});m.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=kWeapon;
            for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
            party.push_back(m);
        }
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=3;n.orientation=float(M_PI);
        n.threat[0]={1,1000};n.targetGuid=1; // in combat: a creature out of combat drops its auras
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
    // One cast's own damage event: its outcome and attempted amount.
    std::pair<LocalMeleeOutcome,uint32_t> strike(size_t who,uint32_t id) {
        fresh();mustCast(who,id);
        for(const auto& e:fresh())if(e.spell==id&&e.kind==LocalCombatEventKind::SpellDamage)return {e.outcome,e.attempted};
        std::cerr<<"no damage event for "<<id<<"\n";std::abort();
    }
    void inCombat(){auto n=game.npcs();n[0].targetGuid=1;if(!n[0].threat[0].guid)n[0].threat[0]={1,1000};game.setRemoteNpcs(n);}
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
    const auto refused=[&](uint32_t id){const auto* d=find(id);return d?d->unsupportedReason:std::string("absent");};
    // --- the decoder ----------------------------------------------------------------------------
    {
        for(const auto id:{12294u,21551u,21552u,21553u,25248u,30330u,47485u,47486u}) {
            const auto& d=admitted(id);
            if(!(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==100&&d.directEffectSlot==1&&d.debuffHealingPct==-50&&d.debuffHealingSlot==0)){
                std::cerr<<id<<" strike="<<d.weaponStrike<<" norm="<<d.normalizedWeapon<<" pct="<<d.weaponPercent<<" slot="<<unsigned(d.directEffectSlot)
                         <<" heal="<<d.debuffHealingPct<<" hslot="<<unsigned(d.debuffHealingSlot)<<" dmg="<<d.damage<<"\n";std::abort();}
        }
        assert(admitted(21551).damage==110);
        const auto& mocking=admitted(694);assert(mocking.weaponStrike&&mocking.normalizedWeapon&&!mocking.damage&&mocking.tauntProfile==1);
        for(const auto id:{20243u,30016u,30022u,47497u,47498u}) {
            const auto& d=admitted(id);assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==120&&d.weaponPercentFirst&&d.directEffectSlot==2);
        }
        for(const auto id:{33876u,33982u,33983u,48565u,48566u}) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&!d.normalizedWeapon&&d.weaponPercent==200&&!d.weaponPercentFirst&&d.comboGain==1&&
                   d.debuffMechanicTakenPct==30&&d.debuffMechanicTakenMechanic==15);
        }
        for(const auto id:{33878u,33986u,33987u,48563u,48564u}) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&!d.normalizedWeapon&&d.weaponPercent==115&&!d.comboGain&&d.debuffMechanicTakenPct==30);
        }
        // 3.59 the RANGED class strikes (Aimed Shot, Kill Shot, Multi-Shot) are local_ranged_strikes' own.
        assert(refused(20900).empty()&&refused(53351).empty());
        assert(!find(26654)||!find(26654)->unsupportedReason.empty()); // Sweeping Strikes' hidden strike stays refused
        unsigned strikes=0;
        std::vector<uint32_t> others;
        for(const auto& d:imported.spells)if(!d.npcOnly&&d.unsupportedReason.empty()&&d.weaponStrike) {
            ++strikes;
            const auto first=d.firstRankSpell?d.firstRankSpell:d.id;
            if(d.spellFamily==9)continue; // 3.59 local_ranged_strikes
            if(first!=12294&&d.id!=694&&first!=20243&&first!=33876&&first!=33878)others.push_back(d.id);
        }
        std::cout<<std::unitbuf<<"PASS decoder: "<<strikes<<" admitted weapon strikes (Mortal Strike 1-8 with -50 % healing, Mocking Blow,"
                   " Devastate 1-5 120 % first, Mangle (Cat) 1-5 200 % and a combo point, Mangle (Bear) 1-5 115 %, +30 % bleed);"
                   " others:";for(const auto id:others)std::cout<<" "<<id<<" "<<find(id)->name;std::cout<<"; Overpower: "<<refused(7384)<<"; Ambush: "<<refused(8676)<<"; Ravage: "<<refused(6785)<<"\n";
    }
    // --- Mortal Strike: the normalized weapon roll plus fixed_bonus, in lockstep ranks 2 and 8 ----------
    {
        const auto series=[&](uint32_t id){
            Fixture f({admitted(id),admitted(2457)},{1});f.mustCast(0,2457);
            const auto w=localWeaponAmounts(f.p(),*f.c,false,true,true);
            std::vector<std::pair<LocalMeleeOutcome,uint32_t>> out;
            for(unsigned k=0;k<16;++k)out.push_back(f.strike(0,id));
            return std::pair{out,std::pair{uint32_t(w.low+w.magicLow),uint32_t(w.high+w.magicHigh)}};
        };
        const auto low=series(21551),high=series(47486);
        const int64_t fixedLow=110,fixedHigh=int64_t(admitted(47486).damage);
        unsigned hits=0;
        for(size_t k=0;k<low.first.size();++k) {
            assert(low.first[k].first==high.first[k].first);
            if(low.first[k].first!=LocalMeleeOutcome::Hit)continue;
            const int64_t weapon=int64_t(low.first[k].second)-fixedLow;
            assert(weapon>=low.second.first&&weapon<=low.second.second);
            assert(int64_t(high.first[k].second)-int64_t(low.first[k].second)==fixedHigh-fixedLow);++hits;
        }
        assert(hits>=6);
        std::cout<<"PASS Mortal Strike: the normalized roll "<<low.second.first<<"-"<<low.second.second<<" (3.3 s) + 110 (rank 2) / +"<<fixedHigh
                 <<" (rank 8), "<<hits<<" hits in lockstep\n";
    }
    // --- Death Wish: its +20 % is in the roll and the fixed bonus once, not again at the hit ------------
    {
        Fixture f({admitted(21551),admitted(2457),admitted(12292)},{1});f.mustCast(0,2457);
        f.p().talents={{165,1}};f.mustCast(0,12292,1); // Death Wish, on the warrior
        const auto w=localWeaponAmounts(f.p(),*f.c,false,true,true);
        assert(std::abs(w.totalPct-1.2f)<1e-4f);
        const int64_t fixed=int32_t(110.f*w.totalPct);
        unsigned hits=0;
        for(unsigned k=0;k<16;++k) {
            const auto [o,a]=f.strike(0,21551);if(o!=LocalMeleeOutcome::Hit)continue;
            const int64_t weapon=int64_t(a)-fixed;
            if(weapon<int64_t(uint32_t(w.low+w.magicLow))||weapon>int64_t(uint32_t(w.high+w.magicHigh))){
                std::cerr<<"Death Wish strike "<<a<<" weapon "<<weapon<<" outside "<<uint32_t(w.low+w.magicLow)<<"-"<<uint32_t(w.high+w.magicHigh)<<"\n";std::abort();}
            ++hits;
        }
        assert(hits>=6);
        std::cout<<"PASS Death Wish: Mortal Strike's roll "<<uint32_t(w.low+w.magicLow)<<"-"<<uint32_t(w.high+w.magicHigh)<<" and fixed bonus "<<fixed
                 <<" carry its 1.2 once (MeleeDamageBonusDone adds no physical modifier again), "<<hits<<" hits\n";
    }
    // --- the creature's healing: Mortal Strike halves it; a second warrior's ties and stays -------------
    {
        Fixture f({admitted(47486),admitted(2457)},{1,1});
        f.mustCast(0,2457);f.mustCast(1,2457);
        {auto n=f.game.npcs();n[0].health=n[0].maxHealth/2;LocalNpcBuff heal;heal.spellId=139;heal.casterGuid=n[0].guid;heal.durationMs=heal.remainingMs=120000;
         heal.periodicHeal=1001;heal.periodicIntervalMs=1000;heal.periodicNextMs=1000;n[0].npcBuffs.push_back(heal);f.game.setRemoteNpcs(n);}
        const auto healTick=[&]{f.fresh();for(unsigned k=0;k<12;++k){f.run(.1f);for(const auto& e:f.fresh())if(e.kind==LocalCombatEventKind::PeriodicHeal&&e.spell==139)return e.attempted;}
            std::cerr<<"no heal tick\n";std::abort();};
        assert(healTick()==1001);
        for(unsigned k=0;k<40&&!f.buff(47486);++k)f.strike(0,47486);
        const auto* ms=f.buff(47486);assert(ms&&ms->healingPct==-50&&ms->casterGuid==1&&ms->remainingMs==10000);
        assert(healTick()==500);
        // A tie in EXCLUSIVE_HIGHEST (Unit::IsHighestExclusiveAura keeps both,
        // Aura::CanStackWith refuses the pair): the second warrior's replaces it.
        for(unsigned k=0;k<40;++k){f.strike(1,47486);bool second=false;for(const auto& b:f.npc().npcBuffs)if(b.spellId==47486&&b.casterGuid==2)second=true;if(second)break;}
        unsigned held=0;uint64_t caster=0;for(const auto& b:f.npc().npcBuffs)if(b.spellId==47486){++held;caster=b.casterGuid;}
        assert(held==1&&caster==2&&healTick()==500);
        std::cout<<"PASS healing taken: a 1001 tick -> 500 under Mortal Strike (-50 %); a second warrior's Mortal Strike replaces the first (1061), the tick stays 500\n";
    }
    // --- Mocking Blow: the weapon roll alone, then the taunt ------------------------------------------
    {
        Fixture f({admitted(694),admitted(2457)},{1,1});
        f.mustCast(0,2457);
        {auto n=f.game.npcs();n[0].threat={};n[0].threat[0]={2,50000};n[0].threat[1]={1,1000};n[0].targetGuid=2;f.game.setRemoteNpcs(n);}
        const auto w=localWeaponAmounts(f.p(),*f.c,false,true,true);
        bool landed=false;
        for(unsigned k=0;k<30&&!landed;++k) {
            const auto [outcome,amount]=f.strike(0,694);
            if(outcome!=LocalMeleeOutcome::Hit)continue;
            assert(amount>=uint32_t(w.low+w.magicLow)&&amount<=uint32_t(w.high+w.magicHigh));landed=true;
        }
        assert(landed);
        bool taunted=false;for(const auto& tt:f.npc().taunts)if(tt.spellId==694&&tt.casterGuid==1)taunted=true;
        assert(taunted&&f.npc().targetGuid==1);
        std::cout<<"PASS Mocking Blow: the normalized weapon roll with no fixed bonus, then the creature taunted onto the warrior\n";
    }
    // --- Devastate: x 1.2 first, then 96 per Sunder Armor stack -------------------------------------
    {
        auto plainPct=admitted(47498);plainPct.weaponPercent=100; // the same strike without its percentage, to read the roll
        const auto series=[&](const LocalSpellDefinition& d){
            Fixture f({d,admitted(58567),admitted(2457)},{1});
            // Devastate's EquippedItemClass: a shield in the off hand (item 1166).
            LocalItemDefinition shield;shield.id=1166;shield.name="Shield";shield.inventoryType=14;f.c->items.push_back(shield);
            std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            f.p().inventory.push_back({1166,1});f.p().equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=1166;
            f.mustCast(0,2457); // Battle Stance (Defensive Stance's -5 % applies to the whole hit here, see VALIDATION)
            std::vector<std::tuple<LocalMeleeOutcome,uint32_t,uint8_t>> out;
            for(unsigned k=0;k<12;++k){const auto [o,a]=f.strike(0,d.id);const auto* s=f.buff(58567);out.emplace_back(o,a,s?s->stacks:0);}
            return std::pair{out,localWeaponAmounts(f.p(),*f.c,false,true,true).totalPct};
        };
        const auto [real,totalPct]=series(admitted(47498));const auto plain=series(plainPct).first;
        const int64_t fixed=int64_t(admitted(47498).damage);
        unsigned hits=0;uint8_t top=0;
        for(size_t k=0;k<real.size();++k) {
            const auto [o,a,stacks]=real[k];const auto [po,pa,ps]=plain[k];
            assert(o==po&&stacks==ps);
            if(o!=LocalMeleeOutcome::Hit)continue;
            // fixed_bonus and spell_bonus ((stacks - 1) x EFFECT_2) each x the main
            // hand's TOTAL_PCT, truncated.
            const int64_t bonus=int32_t(float(fixed)*totalPct)+int32_t(float(fixed*(stacks-1))*totalPct);
            const int64_t weapon=int64_t(pa)-bonus;
            if(int64_t(a)!=int64_t(int32_t(float(int32_t(weapon))*120.f/100.f))+bonus){
                for(size_t j=0;j<real.size();++j)std::cerr<<int(std::get<0>(real[j]))<<" "<<std::get<1>(real[j])<<" "<<unsigned(std::get<2>(real[j]))<<" | "<<std::get<1>(plain[j])<<"\n";
                std::cerr<<"fixed "<<fixed<<" totalPct "<<totalPct<<" row "<<k<<" bonus "<<bonus<<" weapon "<<weapon<<"\n";std::abort();}
            ++hits;top=std::max(top,stacks);
        }
        assert(hits>=6&&top==5);
        std::cout<<"PASS Devastate (rank 5): roll x 1.2, then +"<<fixed<<" x stacks of the Sunder Armor it casts (up to 5), each x "<<totalPct
                 <<" (TOTAL_PCT), "<<hits<<" hits in lockstep\n";
    }
    // --- Mangle: +30 % bleed (Rake's tick, Shred), the cat's combo point, one bleed debuff ----------------
    {
        Fixture f({admitted(48566),admitted(48564),admitted(48574),admitted(48572),admitted(768),admitted(9634)},{11});
        {auto n=f.game.npcs();n[0].orientation=0;f.game.setRemoteNpcs(n);} // the druid stands behind it
        f.p().orientation=0;
        f.mustCast(0,768);
        const auto rakeTick=[&]{
            for(unsigned k=0;k<40;++k){f.fresh();f.mustCast(0,48574);bool on=false;for(const auto& a:f.npc().damageAuras)if(a.spellId==48574)on=true;if(on)break;}
            f.fresh();for(unsigned k=0;k<40;++k){f.run(.1f);for(const auto& e:f.fresh())if(e.spell==48574&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.attempted)return e.attempted;}
            std::cerr<<"no Rake tick\n";std::abort();};
        const auto shred=[&]{for(unsigned k=0;k<60;++k){
                {auto n=f.game.npcs();n[0].orientation=0;f.game.setRemoteNpcs(n);} // it turned to its target meanwhile
                const auto [o,a]=f.strike(0,48572);if(o==LocalMeleeOutcome::Hit)return a;}std::cerr<<"no Shred hit\n";std::abort();};
        const uint32_t tick=rakeTick(),plainShred=shred();
        f.p().comboPoints=0;f.p().comboTarget=0;
        for(unsigned k=0;k<40&&!f.buff(48566);++k)f.strike(0,48566);
        const auto* mangle=f.buff(48566);assert(mangle&&mangle->mechanicTakenPct==30&&mangle->mechanicTaken==15);
        assert(f.p().comboPoints>=1);
        const uint32_t mangledTick=rakeTick(),mangledShred=shred();
        assert(mangledTick==uint32_t(float(tick)*1.3f)&&mangledShred==uint32_t(float(plainShred)*1.3f));
        // Mangle (Bear) replaces it (SPELL_GROUP_STACK_RULE_EXCLUSIVE, 1033).
        f.mustCast(0,9634);
        for(unsigned k=0;k<40&&!f.buff(48564);++k)f.strike(0,48564);
        assert(f.buff(48564)&&!f.buff(48566));
        std::cout<<"PASS Mangle: Rake's tick "<<tick<<" -> "<<mangledTick<<", Shred "<<plainShred<<" -> "<<mangledShred
                 <<" (+30 % bleed), the cat's combo point; Mangle (Bear) replaces Mangle (Cat) (1033)\n";
    }
    std::cout<<"ALL WEAPON STRIKE TESTS PASSED\n";
}
