// 3.61 Rapid Fire: SPELL_AURA_MOD_RANGED_HASTE on the hunter
// (AuraEffect::HandleModRangedHaste: Unit::ApplyAttackTimePercentMod(
// RANGED_ATTACK, amount)) - the ranged period, the running ranged timer kept
// at its fraction (remainingTimePct) as the aura comes and goes, and Steady
// Shot's cast time (Unit::ModSpellCastTime's m_modAttackSpeedPct).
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
        const auto& d=admitted(3045);
        assert(d.buffRangedHastePct==40&&d.durationMs==15000&&!d.buffRangedAttackPower&&d.cooldownCategory==55&&d.categoryCooldownMs==300000);
        assert(!(d.interruptFlags&8u)); // no attack timer reset: the rescale alone moves the timer
        std::cout<<"PASS decoder: Rapid Fire +40 % ranged haste for 15 s, category 55 (5 min)\n";
    }
    // --- the ranged period, the running timer, Steady Shot's cast -------------------------------
    {
        const auto rapid=admitted(3045),steady=admitted(49052);
        LocalSpellDefinition autoShot;autoShot.id=75;autoShot.name="Auto Shot";autoShot.clientSpell=true;autoShot.rangedAutoProfile=1;
        autoShot.sourceDamageClass=3;autoShot.schoolMask=1;autoShot.range=35;autoShot.minRange=5;autoShot.requiredItemClass=2;
        autoShot.requiredItemSubclasses=262156;
        Fixture f({rapid,steady,autoShot});
        assert(localRangedPeriodMs(f.p,*f.c)==2300);
        // The Auto Shot fires at once and holds 2300 ms; after 1000 ms 1300 remain.
        if(!f.game.execute(f.p,{LocalAction::CastSpell,f.npc().guid,75},{&f.p},f.message)){std::cerr<<f.message<<"\n";std::abort();}
        const auto tick=[&](unsigned steps){for(unsigned k=0;k<steps;++k){f.game.tick(.01f,{&f.p});auto all=f.game.npcs();for(auto& m:all){m.x=20;m.y=0;}f.game.setRemoteNpcs(all);}};
        tick(1);
        unsigned shots=0;for(const auto& e:f.events())shots+=e.kind==LocalCombatEventKind::PlayerRanged;
        assert(shots==1&&f.p.rangedRemainingMs==2300&&f.p.rangedPeriodMs==2300);
        tick(100);assert(f.p.rangedRemainingMs==1300);
        // Rapid Fire: 2300 x 100 / 140 = 1642 ms; the next tick scales the
        // 1300 ms left to 1300 x 1642 / 2300 = 928, then runs 10 ms down.
        f.mustCast(3045,f.p.guid);
        assert(localRangedPeriodMs(f.p,*f.c)==1642&&localTimedBuffTotals(f.p,*f.c).rangedSpeed<.715f);
        tick(1);
        if(f.p.rangedRemainingMs!=918||f.p.rangedPeriodMs!=1642){std::cerr<<"rescaled "<<f.p.rangedRemainingMs<<" period "<<f.p.rangedPeriodMs<<"\n";std::abort();}
        // The next shot comes when it runs out and holds the hasted 1642 ms.
        unsigned more=0,steps=0;
        for(;steps<200&&!more;++steps){tick(1);for(const auto& e:f.events())more+=e.kind==LocalCombatEventKind::PlayerRanged;}
        assert(more==1&&steps>=91&&steps<=93&&f.p.rangedRemainingMs==1642);
        f.game.execute(f.p,{LocalAction::StopAttack},{&f.p},f.message);
        // Steady Shot under Rapid Fire: 2000 x 100 / 140 = 1428 ms.
        f.p.rangedRemainingMs=0;f.mustCast(49052);
        assert(f.p.castTotalMs==1428);
        f.finishCast();
        // The aura runs out after 15 s: the period is 2300 ms again, and a
        // running timer is scaled back up by 2300 / 1642.
        for(unsigned k=0;k<1600&&localTimedBuffTotals(f.p,*f.c).rangedSpeed<1.f;++k) {
            f.p.rangedRemainingMs=821;f.p.rangedPeriodMs=1642; // half a hasted period left
            f.game.tick(.01f,{&f.p});
        }
        assert(localTimedBuffTotals(f.p,*f.c).rangedSpeed==1.f&&localRangedPeriodMs(f.p,*f.c)==2300);
        if(f.p.rangedPeriodMs!=2300)f.game.tick(.01f,{&f.p}); // the expiry came after this tick's rescale
        // 821 x 2300 / 1642 = 1150, then 10 ms run down.
        if(f.p.rangedPeriodMs!=2300||f.p.rangedRemainingMs!=1140){std::cerr<<"after expiry "<<f.p.rangedRemainingMs<<" period "<<f.p.rangedPeriodMs<<"\n";std::abort();}
        std::cout<<"PASS Rapid Fire: the Auto Shot's 2300 ms become 1642 ms, the 1300 ms left become 928 at the next tick and the shot "
                   "holds 1642 ms; Steady Shot casts in 1428 ms; after 15 s the period is 2300 ms and a running timer scales back\n";
    }
    std::cout<<"ALL RAPID FIRE TESTS PASSED\n";
}
