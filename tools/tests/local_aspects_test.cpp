// 3.62 Aspect of the Hawk: an indefinite MOD_RANGED_ATTACK_POWER on the
// hunter (SpellDuration -1: Aura::Update never counts it down), its Quick
// Shots proc at chance 0 (spell_proc -13165: Chance 0, so
// Aura::CalcProcChance is 0 without SPELLMOD_CHANCE_OF_SUCCESS), one aspect
// per caster (SpellInfo::IsAuraExclusiveBySpecificPerCasterWith,
// SPELL_SPECIFIC_ASPECT) across the stat and area containers, and a timed
// buff's duration past ten minutes (Power Word: Fortitude's 30 min).
// 3.63 the dodge aspects (the Monkey, the Dragonhawk's SPELL_LINK_AURA child
// 61848) and the auras a character keeps across a map change.
#include "local_group_rewards_fixture.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_ranged.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_spell_ranks.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_spell_linked.hpp"
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;

namespace {
constexpr uint32_t kHawk[]={13165,14318,14319,14320,14321,14322,25296,27044};
constexpr int32_t kHawkAp[]={20,35,50,70,90,110,120,155};
constexpr uint32_t kBow=2504,kArrow=2512;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId=3) {
        c->items.clear();
        for(const auto id:{kBow,kArrow}) {
            const auto* w=localMeleeItem(id);
            LocalItemDefinition item;item.id=id;item.name="Source item";item.stack=id==kArrow?1000:1;
            item.inventoryType=id==kArrow?24:w?w->inventoryType:0;c->items.push_back(item);
            p.inventory.push_back({id,uint16_t(id==kArrow?1000:1)});
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);game.seedGameObjectRandom(362);
        p.classId=classId;p.level=80;p.knownSpells.clear();for(const auto& d:spells)p.knownSpells.push_back(d.id);
        p.equipment[17]=kBow;
        p.mana=p.maxMana=100000;p.resourceType=LocalResourceType::Mana;p.health=p.maxHealth=100000;
        game.setRemoteNpcs({});
    }
    bool cast(uint32_t id) {
        p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,p.guid,id},{&p},message);
    }
    void mustCast(uint32_t id){if(!cast(id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    const LocalStatAura* aura(uint32_t id)const{for(const auto& a:p.statAuras)if(a.spellId==id)return &a;return nullptr;}
    float rap(){return localRangedAttackPower(p,*c);}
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
    const auto refused=[&](uint32_t id){const auto* d=find(id);return !d||!d->unsupportedReason.empty();};
    std::cout<<std::unitbuf;
    // --- the decoder ------------------------------------------------------------------------
    {
        for(size_t i=0;i<std::size(kHawk);++i) {
            const auto& d=admitted(kHawk[i]);
            assert(d.buffRangedAttackPower==kHawkAp[i]&&!d.buffAttackPower&&!d.buffRangedHastePct&&!d.durationMs&&d.indefiniteDuration);
            assert(d.proc.effect==LocalProcEffect::None&&d.cooldownCategory==47&&d.categoryCooldownMs==1000&&!(d.interruptFlags&8u));
            assert(localSpellSpecific(d)==LocalSpellSpecific::Aspect&&!d.areaAuraProfile);
        }
        // 4.1879 stale since 4.798 (Improved Aspect of the Hawk with Quick Shots) and 4.799 (Aspect Mastery):
        // both talents' modifiers now reach implemented consumers, so they are admitted rather than refused.
        for(const auto id:{19552u,19553u,19554u,19555u,19556u,53265u})assert(!refused(id)&&admitted(id).id==id);
        std::cout<<"PASS decoder: Aspect of the Hawk 1-8 (+20 .. +155 ranged attack power, indefinite, category 47 (1 s), "
                   "Quick Shots at chance 0 inert); Improved Aspect of the Hawk and Aspect Mastery admitted\n";
    }
    // --- the indefinite aura ------------------------------------------------------------------
    {
        const auto hawk7=admitted(25296),hawk8=admitted(27044),wild=admitted(20043);
        Fixture f({hawk7,hawk8,wild});
        const auto base=f.rap();
        f.mustCast(27044);
        const auto* a=f.aura(27044);
        assert(a&&a->remainingMs==kLocalIndefiniteStatAuraMs&&a->casterGuid==f.p.guid&&validLocalStatAuras(f.p));
        assert(f.rap()==base+155);
        // Two hours later it holds the same value (LocalGameplay::tick runs
        // at most 250 ms a call: 28800 calls).
        for(unsigned k=0;k<28800;++k)f.game.tick(.25f,{&f.p});
        a=f.aura(27044);
        assert(a&&a->remainingMs==kLocalIndefiniteStatAuraMs&&f.rap()==base+155);
        // Drawn with no duration at all, as the area auras are.
        bool shown=false;
        for(size_t i=0;i<localOwnerAuraCount(f.p);++i){const auto v=localOwnerAuraAt(f.p,*f.c,i);
            if(v.spellId==27044){shown=true;assert(!v.remainingMs&&!v.durationMs&&v.casterGuid==f.p.guid);}}
        assert(shown);
        // A save of another build's value is not one of this build's (4.229: timed values up to 2 h, the item buffs).
        auto copy=f.p;copy.statAuras[0].remainingMs=7200001;assert(!validLocalStatAuras(copy));
        copy.statAuras[0].remainingMs=7200000;assert(validLocalStatAuras(copy));
        // ... and the tick drops a timed value on the indefinite spell.
        f.p.statAuras[0].remainingMs=60000;f.game.tick(.1f,{&f.p});assert(!f.aura(27044)&&f.rap()==base);
        std::cout<<"PASS indefinite: Aspect of the Hawk 8 adds 155 ranged attack power and holds it after two hours; "
                   "drawn with no duration; a timed value on it is dropped\n";
    }
    // --- one aspect per caster -------------------------------------------------------------------
    {
        const auto hawk7=admitted(25296),hawk8=admitted(27044),wild=admitted(20043);
        Fixture f({hawk7,hawk8,wild});
        const auto base=f.rap();
        f.mustCast(27044);f.mustCast(25296);
        assert(!f.aura(27044)&&f.aura(25296)&&f.rap()==base+120);
        // Aspect of the Wild ends the hawk; the hawk ends Aspect of the Wild.
        f.mustCast(20043);
        assert(!f.aura(25296)&&f.p.areaEmitters.size()==1&&f.p.areaEmitters[0].spellId==20043&&f.rap()==base);
        f.mustCast(27044);
        assert(f.aura(27044)&&f.p.areaEmitters.empty()&&f.rap()==base+155);
        f.game.tick(1.f,{&f.p});
        assert(std::none_of(f.p.areaAuras.begin(),f.p.areaAuras.end(),[](const auto& x){return x.spellId==20043;}));
        // The hunter cancels it (CMSG_CANCEL_AURA: not SPELL_ATTR0_CANT_CANCEL).
        assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,27044},{&f.p},f.message));
        assert(!f.aura(27044)&&f.rap()==base);
        std::cout<<"PASS one aspect per caster: rank 7 replaces rank 8; Aspect of the Wild ends the hawk and the hawk "
                   "ends Aspect of the Wild (its application on the hunter too); cancelled by the hunter\n";
    }
    // --- a buff of 30 minutes ------------------------------------------------------------------
    {
        const auto fortitude=admitted(48161);
        Fixture f({fortitude},5);
        f.mustCast(48161);
        const auto* a=f.aura(48161);
        assert(a&&a->remainingMs==1800000);
        std::cout<<"PASS duration: Power Word: Fortitude 8 lasts its 30 minutes (1800000 ms), not ten\n";
    }
    // --- 3.63 the dodge aspects and SPELL_LINK_AURA ---------------------------------------------
    {
        const auto& monkey=admitted(13163);
        assert(monkey.buffDodgePct==18&&monkey.indefiniteDuration&&!monkey.durationMs&&monkey.proc.effect==LocalProcEffect::None&&
               localSpellSpecific(monkey)==LocalSpellSpecific::Aspect&&!monkey.linkedAuraSpell);
        const auto& dh1=admitted(61846);const auto& dh2=admitted(61847);
        assert(dh1.buffRangedAttackPower==230&&dh2.buffRangedAttackPower==300&&dh1.linkedAuraSpell==61848&&dh2.linkedAuraSpell==61848&&
               !dh1.buffDodgePct&&dh1.indefiniteDuration&&localSpellSpecific(dh2)==LocalSpellSpecific::Aspect);
        const auto& child=admitted(61848);
        assert(child.triggeredOnly&&child.linkedAuraChild&&child.buffDodgePct==18&&child.indefiniteDuration&&
               localSpellSpecific(child)==LocalSpellSpecific::Normal);
        // Evasion 1 is one MOD_DODGE_PERCENT for 15 s; rank 2 adds
        // MOD_ATTACKER_RANGED_HIT_CHANCE, admitted since 4.31 (buffAttackerRangedHitPct).
        const auto& evasion=admitted(5277);
        const auto& evasion2=admitted(26669);
        assert(evasion.buffDodgePct==50&&evasion.durationMs==15000&&!evasion.buffAttackerRangedHitPct);
        assert(evasion2.buffDodgePct==50&&evasion2.durationMs==15000&&evasion2.buffAttackerRangedHitPct==-25);
        // 4.662 Improved Aspect of the Monkey: SPELLMOD_EFFECT1 +2/4/6 on Aspect of the Monkey and the Dragonhawk's dodge child.
        for(const uint32_t rank:{1u,2u,3u}){const auto& imp=admitted(19548u+rank);
            assert(imp.passive&&imp.passiveCastModifiers[0].active&&imp.passiveCastModifiers[0].amount==int32_t(2*rank));}
        std::cout<<"PASS decoder (3.63): Aspect of the Monkey +18 % dodge; Aspect of the Dragonhawk 1-2 (+230 / +300) linking 61848 "
                   "(+18 % dodge, a triggered child, not an aspect); Evasion 1 +50 % for 15 s, rank 2 also -25 % ranged hit taken; Improved Aspect of the Monkey +2/4/6 % on the dodge aspects\n";
        Fixture f({admitted(13163),admitted(61846),admitted(61847),admitted(27044),child});
        const auto dodge=[&]{return localMeleeStats(f.p,*f.c).dodge;};
        const auto base=dodge();const auto baseAp=f.rap();
        f.mustCast(13163);
        // The hunter's own dodge is below zero here (the class base of -5.45 %
        // with this agility) and Player::UpdateDodgePercentage floors the total
        // at 0; the aura's 18 % is added before that floor.
        const auto buff=[&]{return localTimedBuffTotals(f.p,*f.c).dodgePct;};
        assert(f.aura(13163)&&buff()==18&&base==0.f&&dodge()>15.9f&&dodge()<18.f);
        const auto monkeyDodge=dodge();
        f.mustCast(61846);
        assert(!f.aura(13163)&&f.aura(61846)&&f.aura(61848)&&f.aura(61848)->casterGuid==f.p.guid&&
               f.aura(61848)->remainingMs==kLocalIndefiniteStatAuraMs&&buff()==18&&dodge()==monkeyDodge&&f.rap()==baseAp+230);
        f.mustCast(61847);
        assert(!f.aura(61846)&&f.aura(61847)&&f.aura(61848)&&f.rap()==baseAp+300&&
               std::count_if(f.p.statAuras.begin(),f.p.statAuras.end(),[](const auto& a){return a.spellId==61848;})==1);
        for(unsigned k=0;k<10;++k)f.game.tick(1.f,{&f.p});
        assert(f.aura(61847)&&f.aura(61848));
        // The hawk ends the dragonhawk, and the dragonhawk's 61848 goes with it.
        f.mustCast(27044);
        assert(!f.aura(61847)&&!f.aura(61848)&&!buff()&&dodge()==base&&f.rap()==baseAp+155);
        // Cancelling the dragonhawk takes its child too.
        f.mustCast(61847);assert(f.aura(61848));
        assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,61847},{&f.p},f.message));
        assert(!f.aura(61847)&&!f.aura(61848)&&!buff()&&dodge()==base);
        std::cout<<"PASS dodge aspects: the monkey adds 18 % dodge (16.01 % over a floored -1.99 %); the dragonhawk replaces it with +230 ranged attack power and "
                   "its linked 61848 (+18 %); rank 2 keeps one child; the hawk and a cancel remove the dragonhawk and its child\n";
    }
    // --- 3.63 a map change keeps the auras (Player::TeleportTo) ------------------------------------
    {
        const auto hawk=admitted(27044),wild=admitted(20043),fortitude=admitted(48161),shield=admitted(974);
        const auto inInstance=[](Fixture& f){
            f.p.mapId=36;f.p.instanceId=5;f.p.hasInstanceReturn=true;f.p.returnMapId=0;f.p.returnInstanceId=0;
            f.p.returnX=-11208;f.p.returnY=1672;f.p.returnZ=24;f.p.returnOrientation=1;};
        Fixture f({hawk,wild,fortitude,shield});inInstance(f);
        f.mustCast(27044);
        // A priest's Fortitude and a shaman's Earth Shield, applied in the instance.
        LocalStatAura fort{48161,1200000,36,5,99};fort.casterLevel=80;f.p.statAuras.push_back(fort);
        LocalStatAura earth{974,300000,36,5,98};earth.procCharges=6;f.p.statAuras.push_back(earth);
        f.game.tick(.1f,{&f.p});
        if(!(f.aura(27044)&&f.aura(48161)&&f.aura(974))){std::cerr<<"before "<<(f.aura(27044)!=nullptr)<<(f.aura(48161)!=nullptr)<<(f.aura(974)!=nullptr)<<"\n";std::abort();}
        const auto ap=f.rap();
        assert(f.game.execute(f.p,{LocalAction::LeaveInstance},{&f.p},f.message));
        assert(f.p.mapId==0&&f.p.instanceId==0);
        // Earth Shield carries AURA_INTERRUPT_FLAG_CHANGE_MAP; the others move along.
        assert(!f.aura(974)&&f.aura(27044)&&f.aura(48161)&&f.aura(27044)->mapId==0&&f.aura(48161)->mapId==0&&f.aura(48161)->instanceId==0);
        for(unsigned k=0;k<40;++k)f.game.tick(.25f,{&f.p});
        if(!(f.aura(27044)&&f.aura(48161)&&f.aura(48161)->remainingMs==1200000-10100&&f.rap()==ap)){std::cerr<<"after "<<(f.aura(27044)!=nullptr)<<(f.aura(48161)!=nullptr)<<" rem "<<(f.aura(48161)?f.aura(48161)->remainingMs:0)<<" rap "<<f.rap()<<" vs "<<ap<<"\n";std::abort();}
        // The hunter's own Aspect of the Wild moves along too.
        Fixture g({hawk,wild,fortitude,shield});inInstance(g);
        g.mustCast(20043);g.game.tick(1.f,{&g.p});
        assert(g.p.areaEmitters.size()==1&&std::any_of(g.p.areaAuras.begin(),g.p.areaAuras.end(),[](const auto& a){return a.spellId==20043;}));
        assert(g.game.execute(g.p,{LocalAction::LeaveInstance},{&g.p},g.message));
        assert(g.p.areaEmitters.size()==1&&g.p.areaEmitters[0].mapId==0&&g.p.areaEmitters[0].instanceId==0);
        for(unsigned k=0;k<4;++k)g.game.tick(1.f,{&g.p});
        assert(g.p.areaEmitters.size()==1&&std::any_of(g.p.areaAuras.begin(),g.p.areaAuras.end(),[](const auto& a){return a.spellId==20043&&a.mapId==0;}));
        std::cout<<"PASS map change: leaving the instance keeps Aspect of the Hawk and another caster's Fortitude (still counting "
                   "down) and moves the hunter's Aspect of the Wild with its application; Earth Shield (CHANGE_MAP) ends\n";
    }
    // --- census: the other SPELL_LINK_AURA parents among the admitted spells ------------------------
    {
        std::vector<std::string> unhandled;
        for(const auto& d:imported.spells)if(d.unsupportedReason.empty()&&!d.npcOnly&&!d.linkedAuraSpell&&
            std::none_of(std::begin(kLocalFormLinkedAuras),std::end(kLocalFormLinkedAuras),[&](const auto& l){return l.parent==d.id;})) { // 3.64 the form passives'
            const auto links=game::localSpellLinkedAuras(d.id);
            if(!links.empty())unhandled.push_back(std::to_string(d.id)+" "+d.name);
        }
        std::cout<<"PASS census: "<<unhandled.size()<<" admitted spells carry a SPELL_LINK_AURA row not applied here:";
        for(const auto& u:unhandled)std::cout<<" ["<<u<<"]";
        std::cout<<"\n";
    }
    std::cout<<"ALL ASPECT TESTS PASSED\n";
}
