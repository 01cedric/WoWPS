// 3.60 Steady Shot and the attack timers after a cast: SpellInfo::CalcCastTime's
// 500 ms for a USES_RANGED_SLOT spell and Unit::ModSpellCastTime's ranged
// attack speed for DmgClass RANGED; Spell::EffectSchoolDMG's hunter arm (the
// ranged weapon's roll, the ammunition, EFFECT_1 at a dazed target); the Auto
// Shot waiting through the cast; Spell::_cast's resetAttackTimers
// (Spell::IsAutoActionResetSpell: SPELL_INTERRUPT_FLAG_INTERRUPT, not
// SPELL_ATTR2_DO_NOT_RESET_COMBAT_TIMERS, not an instant cast with
// SPELL_ATTR6_DOESNT_RESET_SWING_TIMER_IF_INSTANT).
#include "local_group_rewards_fixture.hpp"
#include "game/local_ranged.hpp"
#include "game/local_spell_bonus.hpp"
#include "game/local_spell_import.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;

namespace {
constexpr uint32_t kSteadyShot[]={56641,34120,49051,49052};
constexpr uint32_t kBow=2504,kArrow=2512,kHasteBelt=30895,kStaff=2000;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);LocalRealmNpc n;std::string message;uint64_t seen=0;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId=3,std::vector<uint32_t> worn={kBow}) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        c->items.clear();
        std::vector<uint32_t> ids=worn;ids.push_back(kArrow);
        for(const auto id:ids) {
            const auto* w=localMeleeItem(id);
            LocalItemDefinition item;item.id=id;item.name="Source item";item.stack=id==kArrow?1000:1;
            item.inventoryType=id==kArrow?24:w?w->inventoryType:0;c->items.push_back(item);
            p.inventory.push_back({id,uint16_t(id==kArrow?1000:1)});
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);game.seedGameObjectRandom(360);
        p.classId=classId;p.level=80;p.knownSpells.clear();for(const auto& d:spells)p.knownSpells.push_back(d.id);
        for(const auto id:worn) {
            const auto type=localMeleeItem(id)->inventoryType;
            p.equipment[type==15||type==25||type==26?17:type==6?5:15]=id;
        }
        p.mana=p.maxMana=100000;p.resourceType=LocalResourceType::Mana;p.orientation=0;p.health=p.maxHealth=100000;
        n=rewardNpc(10);n.level=80;n.x=n.homeX=20;n.y=n.homeY=0;n.health=n.maxHealth=10000000;n.attackTimer=1000;
        n.threat[0]={1,1000};n.targetGuid=1;
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    bool cast(uint32_t id,uint64_t target=0) {
        p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,target?target:npc().guid,id},{&p},message);
    }
    void mustCast(uint32_t id,uint64_t target=0){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    // Ticks until the cast in progress completes; the creature stays at 20 yd.
    void finishCast() {
        for(unsigned step=0;step<400&&p.castingSpellId;++step) {
            game.tick(.01f,{&p});
            auto all=game.npcs();for(auto& m:all){m.x=20;m.y=0;}game.setRemoteNpcs(all);
        }
        assert(!p.castingSpellId);
    }
    uint32_t arrows()const{uint32_t k=0;for(const auto& s:p.inventory)if(s.itemId==kArrow)k+=s.count;return k;}
    std::vector<LocalCombatEvent> events() {
        std::vector<LocalCombatEvent> r;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);
        if(!r.empty())seen=r.back().sequence;
        return r;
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
    const auto audit=[&](uint32_t id){for(const auto& r:imported.audit)if(r.id==id)return r.status;return std::string("absent");};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:audit(id))<<"\n";std::abort();}
        return *d;
    };
    std::cout<<std::unitbuf;
    // --- the decoder ------------------------------------------------------------------------
    {
        for(const auto id:kSteadyShot) {
            const auto& d=admitted(id);
            if(!(d.castTimeMs==2000&&d.rangedHasteCast&&d.sourceDamageClass==3&&d.sourceNoResetCombatTimers&&(d.interruptFlags&8u)&&
                 d.hunterDazedBonus>0&&d.damage>0&&localSpellRangedAttackType(d)&&!d.weaponStrike)) {
                std::cerr<<"Steady Shot "<<id<<" cast="<<d.castTimeMs<<" ranged="<<d.rangedHasteCast<<" dazed="<<d.hunterDazedBonus<<" damage="<<d.damage<<"\n";std::abort();
            }
        }
        assert(admitted(49052).damage==252&&admitted(49052).hunterDazedBonus==175);
        // The reset exceptions as the client rows carry them.
        const auto& fireball=admitted(42833);assert((fireball.interruptFlags&8u)&&!fireball.sourceNoResetCombatTimers&&!fireball.sourceNoResetIfInstant);
        const auto& flash=admitted(48785);assert((flash.interruptFlags&8u)&&flash.sourceNoResetIfInstant&&flash.castTimeMs==1500);
        const auto& rejuvenation=admitted(48441);assert((rejuvenation.interruptFlags&8u)&&!rejuvenation.sourceNoResetCombatTimers&&!rejuvenation.castTimeMs);
        for(const auto id:{49045u,49050u,49048u,61006u})assert(admitted(id).sourceNoResetCombatTimers);
        assert(!(admitted(47486).interruptFlags&8u)); // Mortal Strike: no reset
        // 4.746 admits Maelstrom Weapon's 53817 as the shaman's triggered stack aura (local_spell_import.hpp), never a cast.
        assert(find(53817)&&find(53817)->triggeredOnly);
        std::cout<<"PASS decoder: 4 Steady Shot ranks (1500 + 500 ms, the ranged attack speed, 252 + 175 at a dazed target for rank 4); "
                   "Fireball, Flash of Light (ATTR6 instant exception) and Rejuvenation reset the timers, the hunter's shots and Mortal Strike do not\n";
    }
    // --- Steady Shot: the cast time, the roll, the ammunition, the Auto Shot waiting ----------------
    {
        const auto steady=admitted(49052);
        LocalSpellDefinition autoShot;autoShot.id=75;autoShot.name="Auto Shot";autoShot.clientSpell=true;autoShot.rangedAutoProfile=1;
        autoShot.sourceDamageClass=3;autoShot.schoolMask=1;autoShot.range=35;autoShot.minRange=5;autoShot.requiredItemClass=2;
        autoShot.requiredItemSubclasses=262156;
        Fixture f({steady,autoShot});
        const auto rap=localRangedAttackPower(f.p,*f.c);assert(rap>0);
        const auto w=localSteadyShotWeapon(f.p,*f.c);assert(w.active&&w.low<=w.high&&w.ammo>0);
        const int32_t apBonus=int32_t(.1f*rap);
        const uint32_t low=uint32_t(252+w.low+w.ammo+apBonus),high=uint32_t(252+w.high+w.ammo+apBonus);
        unsigned hits=0,crits=0,misses=0;uint32_t seenLow=~0u,seenHigh=0;
        for(unsigned cast=0;cast<150;++cast) {
            const auto before=f.arrows();
            f.mustCast(49052);
            assert(f.p.castingSpellId==49052&&f.p.castTotalMs==2000);
            f.finishCast();
            assert(f.arrows()+1==before);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49052) {
                if(e.outcome==LocalMeleeOutcome::Miss){++misses;continue;}
                const bool crit=e.outcome==LocalMeleeOutcome::Critical;
                const uint32_t lo=crit?low*2:low,hi=crit?high*2:high;
                if(e.attempted<lo||e.attempted>hi){std::cerr<<"Steady Shot "<<e.attempted<<" outside "<<lo<<"-"<<hi<<"\n";std::abort();}
                if(crit)++crits;else{++hits;seenLow=std::min(seenLow,e.attempted);seenHigh=std::max(seenHigh,e.attempted);}
            }
        }
        assert(hits&&misses&&hits+crits+misses==150);
        // The Auto Shot waits through the cast: none fires while Steady Shot is
        // cast, and the shot keeps its timer (DO_NOT_RESET_COMBAT_TIMERS).
        f.events();
        if(!f.game.execute(f.p,{LocalAction::CastSpell,f.npc().guid,75},{&f.p},f.message)){std::cerr<<f.message<<"\n";std::abort();}
        f.game.tick(.01f,{&f.p});
        unsigned shots=0;for(const auto& e:f.events())shots+=e.kind==LocalCombatEventKind::PlayerRanged;
        assert(shots==1&&f.p.rangedRemainingMs);
        const auto remaining=f.p.rangedRemainingMs;
        f.mustCast(49052);assert(f.p.rangedRemainingMs==remaining);
        unsigned during=0;
        for(unsigned step=0;step<400&&f.p.castingSpellId;++step) {
            f.game.tick(.01f,{&f.p});
            for(const auto& e:f.events())during+=e.kind==LocalCombatEventKind::PlayerRanged;
            auto all=f.game.npcs();for(auto& m:all){m.x=20;m.y=0;}f.game.setRemoteNpcs(all);
        }
        assert(!f.p.castingSpellId&&!during);
        // The bow's 2300 ms outlast the 2000 ms cast: the timer ran on through
        // it and the next shot fires when it runs out.
        const auto left=f.p.rangedRemainingMs;
        if(left+2000>remaining+20||left+2000+20<remaining){std::cerr<<"ranged timer "<<remaining<<" -> "<<left<<"\n";std::abort();}
        unsigned after=0,ticks=0;
        for(;ticks<100&&!after;++ticks){f.game.tick(.01f,{&f.p});for(const auto& e:f.events())after+=e.kind==LocalCombatEventKind::PlayerRanged;}
        assert(after==1&&ticks*10>=left&&ticks*10<=left+20);
        f.game.execute(f.p,{LocalAction::StopAttack},{&f.p},f.message);
        // CR_HASTE_RANGED: 37 rating at level 80 is 1.128 %: 2000 x 100 / 101.128.
        Fixture haste({steady},3,{kBow,kHasteBelt});
        const float pct=localRangedHasteRatingPct(haste.p,*haste.c);assert(pct>1.12f&&pct<1.14f);
        haste.mustCast(49052);
        const auto hasted=uint32_t(float(2000)*(100.f/(100.f+pct)));
        assert(haste.p.castTotalMs==hasted&&hasted==1977);
        std::cout<<"PASS Steady Shot: a 2000 ms cast (1977 ms with 37 haste rating), "<<hits<<" hits "<<seenLow<<"-"<<seenHigh<<" inside "
                 <<low<<"-"<<high<<" (252 + the bow's "<<w.low<<"-"<<w.high<<" + the arrows' "<<w.ammo<<" + 0.1 x "<<rap<<" RAP), "<<crits
                 <<" critical, "<<misses<<" misses, one arrow a shot; the Auto Shot waits through the cast, its timer running on\n";
    }
    // --- the dazed bonus: Concussive Shot (SpellIconID 15, no dispel type) -------------------------
    {
        const auto steady=admitted(49052),concussive=admitted(5116),wingClip=admitted(2974);
        assert(concussive.iconId==15&&!concussive.dispelType&&wingClip.iconId!=15);
        Fixture f({steady,concussive});
        const auto rap=localRangedAttackPower(f.p,*f.c);
        const auto w=localSteadyShotWeapon(f.p,*f.c);
        const int32_t apBonus=int32_t(.1f*rap);
        const uint32_t low=uint32_t(252+175+w.low+w.ammo+apBonus),high=uint32_t(252+175+w.high+w.ammo+apBonus);
        unsigned dazedHits=0;
        for(unsigned attempt=0;attempt<60&&dazedHits<10;++attempt) {
            f.mustCast(5116);
            const bool snared=std::any_of(f.npc().snares.begin(),f.npc().snares.end(),[](const auto& s){return s.spellId==5116&&s.remainingMs;});
            f.mustCast(49052);f.finishCast();
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49052&&e.outcome==LocalMeleeOutcome::Hit&&snared) {
                if(e.attempted<low||e.attempted>high){std::cerr<<"dazed Steady Shot "<<e.attempted<<" outside "<<low<<"-"<<high<<"\n";std::abort();}
                ++dazedHits;
            }
        }
        assert(dazedHits);
        std::cout<<"PASS dazed: "<<dazedHits<<" Steady Shots at a creature under Concussive Shot inside "<<low<<"-"<<high<<" (+175)\n";
    }
    // --- the attack timers after a cast ----------------------------------------------------------
    {
        const auto rejuvenation=admitted(48441),steady=admitted(49052),flash=admitted(48785);
        // A druid with a weapon: Rejuvenation (instant, SPELL_INTERRUPT_FLAG_INTERRUPT) restarts the swing.
        Fixture druid({rejuvenation},11,{kStaff});
        druid.p.attackTimer=.3f;
        druid.mustCast(48441,druid.p.guid);
        assert(druid.p.attackTimer==localMeleeSpeed(druid.p,*druid.c)&&druid.p.attackTimer>.3f);
        // Flash of Light: after its 1.5 s cast the swing restarts; made instant
        // (SPELL_ATTR6_DOESNT_RESET_SWING_TIMER_IF_INSTANT) it does not.
        Fixture paladin({flash},2,{kStaff});
        paladin.mustCast(48785,paladin.p.guid);assert(paladin.p.castingSpellId==48785);
        paladin.p.attackTimer=0.f;paladin.finishCast();
        assert(std::fabs(paladin.p.attackTimer-localMeleeSpeed(paladin.p,*paladin.c))<.02f);
        auto instant=flash;instant.castTimeMs=0;
        Fixture quick({instant},2,{kStaff});
        quick.p.attackTimer=.3f;quick.mustCast(48785,quick.p.guid);
        assert(quick.p.attackTimer==.3f);
        // A hunter: Steady Shot keeps the ranged timer; the same shot without
        // DO_NOT_RESET_COMBAT_TIMERS restarts it at the bow's period.
        Fixture keep({steady});
        keep.p.rangedRemainingMs=100;keep.mustCast(49052);keep.p.rangedRemainingMs=100;keep.finishCast();
        assert(keep.p.rangedRemainingMs<100);
        auto resetting=steady;resetting.sourceNoResetCombatTimers=false;
        Fixture reset({resetting});
        reset.mustCast(49052);reset.p.rangedRemainingMs=0;reset.finishCast();
        // Reset as the cast completes; the same 10 ms tick then runs it down.
        const auto period=localRangedPeriodMs(reset.p,*reset.c);
        assert(period==2300&&reset.p.rangedRemainingMs==period-10);
        std::cout<<"PASS attack timers: Rejuvenation restarts the swing at "<<localMeleeSpeed(druid.p,*druid.c)
                 <<" s, Flash of Light after its cast (not when instant), Steady Shot keeps the ranged timer, the same shot "
                   "without DO_NOT_RESET_COMBAT_TIMERS restarts it at 2300 ms\n";
    }
    std::cout<<"ALL STEADY SHOT TESTS PASSED\n";
}
