// 3.79 the scripted absorbs: -17 Power Word: Shield (spell_pri_power_word_shield
// and its aura script) and -11426 Ice Barrier (spell_mage_ice_barrier). The
// aura's SCHOOL_ABSORB is SpellEffectInfo::CalcValue (base points + 1,
// RealPointsPerLevel, ApplyEffectModifiers) plus the script's bonus -
// 0.8068 x SpellBaseHealingBonusDone / SpellBaseDamageBonusDone through
// ApplyEffectModifiers x CalculateLevelPenalty - and Twin Disciplines for the
// shield. The scripts' CheckCast bounce a weaker cast (SPELL_FAILED_AURA_BOUNCED);
// Power Word: Shield's ExcludeTargetAuraSpell Weakened Soul refuses the target
// (SPELL_FAILED_TARGET_AURASTATE) and is added to it at the hit.
#include "local_group_rewards_fixture.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_glyph_import.hpp"
#include "game/local_spell_import.hpp"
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
constexpr uint32_t kShield[]={17,592,600,3747,6065,6066,10898,10899,10900,10901,25217,25218,48065,48066};
constexpr uint32_t kBarrier[]={11426,13031,13032,13033,27134,33405,43038,43039};
constexpr uint32_t kWeakenedSoul=6788;
constexpr uint32_t kStaff=50731; // item_template: ITEM_MOD_SPELL_POWER 893
constexpr uint32_t kTwinDisciplines=1898,kImprovedShield=343,kSoulWarding=351;
std::vector<LocalGlyphDefinition> gGlyphs;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(){return party[0];}
    LocalRealmPlayer& friendOf(){return party[1];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->glyphs=gGlyphs;
        game.useContent(c);game.seedGameObjectRandom(379);
        for(uint64_t guid:{1u,2u}) {
            auto m=rewardPlayer(guid);m.classId=guid==1?classId:1;m.race=1;m.level=80;
            m.resourceType=m.classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=pools.health;m.maxMana=m.mana=m.classId==1?100:pools.mana;
            if(guid==1){m.equipment[15]=kStaff;for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);}
            party.push_back(m);
        }
        game.setRemoteNpcs({});
    }
    const LocalStatAura* aura(const LocalRealmPlayer& who,uint32_t id){for(const auto& a:who.statAuras)if(a.spellId==id)return &a;return nullptr;}
    bool cast(uint32_t id,uint64_t target){auto& m=p();m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.mana=m.maxMana;
        return game.execute(m,{LocalAction::CastSpell,target,id},all(),message);}
    void mustCast(uint32_t id,uint64_t target){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.25f)game.tick(.25f,all());}
};
// The reference's arithmetic, step by step, from the definition's fields.
int32_t calcValue(const LocalSpellDefinition& d,uint32_t casterLevel,float allEffectsPct) {
    int32_t level=int32_t(casterLevel);
    if(level>int32_t(d.maxLevel)&&d.maxLevel>0)level=int32_t(d.maxLevel);else if(level<int32_t(d.baseLevel))level=int32_t(d.baseLevel);
    level-=int32_t(std::max<uint32_t>(d.baseLevel,d.spellLevel));
    const int32_t points=int32_t(d.buffAbsorb)+int32_t(float(level)*d.absorbPerLevel);
    return int32_t(float(points)*(1.f+allEffectsPct/100.f));
}
float penalty(const LocalSpellDefinition& d,uint32_t level) {
    if(!d.spellLevel||d.spellLevel>=d.maxLevel)return 1.f;
    const float lvlPenalty=d.spellLevel<20?(20.f-float(d.spellLevel))*3.75f:0.f;
    const float factor=std::min(1.f,(float(d.spellLevel)+6.f)/float(level));
    return factor+factor*-lvlPenalty/100.f;
}
int32_t expected(const LocalSpellDefinition& d,uint32_t level,int32_t power,float allEffectsPct,int32_t twin) {
    int32_t amount=calcValue(d,level,allEffectsPct);
    float bonus=0.8068f;bonus*=float(power);bonus*=1.f+allEffectsPct/100.f;bonus*=penalty(d,level);
    amount+=int32_t(bonus);
    if(twin)amount+=int32_t(float(amount)*float(twin)/100.f);
    return amount;
}
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius","GlyphProperties","GlyphSlot"}) {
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
    uint16_t glyphOfIceBarrier=0;for(const auto& g:gGlyphs)if(g.spellId==63095)glyphOfIceBarrier=g.id;
    assert(glyphOfIceBarrier);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto* spells=t("Spell");
    const auto row=[&](uint32_t id){for(uint32_t r=0;r<spells->getRecordCount();++r)if(spells->getUInt32(r,0)==id)return r;std::abort();};
    // --- the decoder ----------------------------------------------------------------------------
    {
        for(const auto id:kShield) {
            const auto& d=admitted(id);const auto r=row(id);
            assert(d.scriptedAbsorb==1&&d.buffAbsorb==uint32_t(spells->getInt32(r,80)+1)&&d.absorbPerLevel==spells->getFloat(r,77)&&
                   d.absorbSchoolMask==127&&!d.buffSelfOnly&&d.excludeTargetAuraSpell==kWeakenedSoul&&d.durationMs==30000&&
                   d.manaPercent==23&&d.categoryCooldownMs==4000&&d.spellFamily==6&&d.iconId==566);
        }
        for(const auto id:kBarrier) {
            const auto& d=admitted(id);const auto r=row(id);
            assert(d.scriptedAbsorb==2&&d.buffAbsorb==uint32_t(spells->getInt32(r,80)+1)&&d.absorbPerLevel==spells->getFloat(r,77)&&
                   d.absorbSchoolMask==127&&d.buffSelfOnly&&!d.excludeTargetAuraSpell&&d.durationMs==60000&&
                   d.manaPercent==21&&d.categoryCooldownMs==30000&&d.spellFamily==3&&d.iconId==32);
        }
        const auto& soul=admitted(kWeakenedSoul);
        assert(soul.triggeredOnly&&soul.buffMechanicImmunityMask==(1u<<19)&&soul.durationMs==15000&&!soul.buffSelfOnly&&
               localNegativeTimedAura(soul)&&!soul.buffAbsorb);
        // Improved Power Word: Shield's ALL_EFFECTS reaches the shield now.
        for(const auto id:{14748u,14768u,14769u})assert(admitted(id).passive);
        // ... and Glyph of Ice Barrier's (+30 %) the barrier.
        assert(admitted(63095).passive&&admitted(63095).glyphId==glyphOfIceBarrier);
        for(const auto& item:imported.glyphContent.items)if(item.glyphId==glyphOfIceBarrier)assert(item.unsupportedReason.empty());
        std::cout<<"PASS decoder: 14 Power Word: Shield ranks (healing power, Weakened Soul), 8 Ice Barrier ranks (damage power, self), "
                   "Weakened Soul (MECHANIC_IMMUNITY shield, 15 s), Improved Power Word: Shield 1-3\n";
    }
    std::vector<LocalSpellDefinition> set={admitted(kWeakenedSoul)};
    for(const auto id:kShield)set.push_back(admitted(id));
    for(const auto id:kBarrier)set.push_back(admitted(id));
    for(const auto& d:imported.spells)if(d.unsupportedReason.empty()&&!d.npcOnly&&(d.talentId==kTwinDisciplines||d.talentId==kImprovedShield||d.talentId==kSoulWarding))set.push_back(d);
    set.push_back(admitted(63095));
    const auto& shield14=admitted(48066);const auto& shield1=admitted(17);
    // --- Power Word: Shield on another character ----------------------------------------------------
    {
        Fixture f(set,5);
        const auto amount=expected(shield14,80,893,0,0);
        assert(amount==2230+int32_t(0.8068f*893.f));
        const auto manaBefore=f.p().maxMana;
        f.mustCast(48066,2);
        const auto* held=f.aura(f.friendOf(),48066);const auto* soul=f.aura(f.friendOf(),kWeakenedSoul);
        assert(held&&held->absorbRemaining==uint32_t(amount)&&held->casterGuid==1&&held->remainingMs==30000);
        assert(soul&&soul->casterGuid==1&&soul->remainingMs==15000&&!f.aura(f.p(),kWeakenedSoul));
        assert(f.p().mana==manaBefore-localResourcePools(f.p(),*f.c).baseMana*23/100);
        // The Weakened Soul row is a harmful one; a character cannot cancel it.
        bool harmful=false;
        for(size_t i=0;i<localOwnerAuraCount(f.friendOf());++i){const auto v=localOwnerAuraAt(f.friendOf(),*f.c,i);
            if(v.spellId==kWeakenedSoul)harmful=(v.flags&0x80)!=0;else if(v.spellId==48066)assert(!(v.flags&0x80));}
        assert(harmful);
        auto& other=f.friendOf();
        assert(!f.game.execute(other,{LocalAction::CancelStatAura,0,kWeakenedSoul},f.all(),f.message)&&f.message=="That aura cannot be cancelled");
        // Weakened Soul refuses the target; 1000 damage leaves 1000 less.
        assert(!f.cast(48066,2)&&f.message=="You can't do that yet");
        assert(localAbsorbDamage(f.friendOf(),*f.c,1000,1)==0&&f.aura(f.friendOf(),48066)->absorbRemaining==uint32_t(amount-1000));
        // After 15 s Weakened Soul is gone and the shield holds amount - 1000:
        // rank 1 (far less) bounces, rank 14 refreshes.
        f.run(15.f);
        assert(!f.aura(f.friendOf(),kWeakenedSoul)&&f.aura(f.friendOf(),48066));
        const auto weak=expected(shield1,80,893,0,0);
        assert(weak<amount-1000&&!f.cast(17,2)&&f.message=="A more powerful spell is already active");
        f.mustCast(48066,2);
        assert(f.aura(f.friendOf(),48066)->absorbRemaining==uint32_t(amount)&&f.aura(f.friendOf(),kWeakenedSoul)->remainingMs==15000);
        std::cout<<"PASS Power Word: Shield 14 on another character: "<<amount<<" absorb (2230 + 0.8068 x 893), Weakened Soul 15 s from "
                   "the priest (harmful, not cancellable, refuses the target), rank 1 ("<<weak<<") bounces off "<<(amount-1000)<<"\n";
    }
    // --- the level terms, the talents ------------------------------------------------------------------
    {
        Fixture f(set,5);
        // Rank 1 at level 80: 44 + int(5 x 0.8), the bonus x CalculateLevelPenalty (spell level 6).
        const auto low=expected(shield1,80,893,0,0);
        assert(calcValue(shield1,80,0)==48&&low==48+int32_t(0.8068f*893.f*penalty(shield1,80)));
        f.mustCast(17,1);assert(f.aura(f.p(),17)->absorbRemaining==uint32_t(low)&&f.aura(f.p(),kWeakenedSoul));
        // Improved Power Word: Shield 3 (ALL_EFFECTS +15 %, on CalcValue and on
        // the bonus) and Twin Disciplines 5 (+5 % last).
        Fixture g(set,5);g.p().talents={{kImprovedShield,3},{kSoulWarding,1},{kTwinDisciplines,5}}; // ascending ids
        const auto talented=expected(shield14,80,893,15,5);
        const auto plainCost=localResourcePools(g.p(),*g.c).baseMana*23/100;
        const auto cost=localSpellResourceCost(g.p(),*g.c,shield14);
        g.mustCast(48066,2);
        assert(g.aura(g.friendOf(),48066)->absorbRemaining==uint32_t(talented));
        // Soul Warding (the Improved Power Word: Shield 3 it requires): the
        // cost -15 %, the 4 s category cooldown -4 s - none is started.
        assert(cost<plainCost&&g.p().mana==g.p().maxMana-cost&&g.p().categoryCooldowns.empty());
        std::cout<<"PASS level terms and talents: rank 1 at level 80 holds "<<low<<" (48 + the penalised bonus); with Improved Power Word: "
                   "Shield 3 and Twin Disciplines 5 rank 14 holds "<<talented<<"; Soul Warding: "<<cost<<" mana (not "<<plainCost<<"), no cooldown\n";
    }
    // --- Ice Barrier ---------------------------------------------------------------------------------------
    {
        Fixture f(set,8);
        const auto& barrier8=admitted(43039);const auto& barrier1=admitted(11426);
        const auto amount=expected(barrier8,80,893,0,0);
        assert(amount==3300+int32_t(0.8068f*893.f));
        assert(!f.cast(43039,2)&&f.message=="This spell only heals its caster");
        f.mustCast(43039,0);
        assert(f.aura(f.p(),43039)->absorbRemaining==uint32_t(amount)&&!f.aura(f.p(),kWeakenedSoul));
        assert(f.p().categoryCooldowns.size()==1&&f.p().categoryCooldowns[0].category==471&&f.p().categoryCooldowns[0].remainingMs==30000);
        // Rank 1: 438 + int(6 x 2.8) (MaxLevel 46), the bonus x 0.575.
        const auto weak=expected(barrier1,80,893,0,0);
        assert(calcValue(barrier1,80,0)==454&&weak==454+int32_t(0.8068f*893.f*penalty(barrier1,80)));
        assert(localAbsorbDamage(f.p(),*f.c,uint32_t(amount-weak-1),16)==0);
        assert(!f.cast(11426,0)&&f.message=="A more powerful spell is already active");
        assert(localAbsorbDamage(f.p(),*f.c,2,32)==0);
        f.mustCast(11426,0);
        assert(f.aura(f.p(),11426)->absorbRemaining==uint32_t(weak)&&!f.aura(f.p(),43039));
        // Damage beyond it passes through and the barrier ends.
        assert(localAbsorbDamage(f.p(),*f.c,uint32_t(weak)+50,1)==50&&!f.aura(f.p(),11426));
        // Glyph of Ice Barrier: ALL_EFFECTS +30 % on CalcValue and on the bonus.
        Fixture g(set,8);g.p().glyphs[0]=glyphOfIceBarrier;
        const auto glyphed=expected(barrier8,80,893,30,0);
        g.mustCast(43039,0);assert(g.aura(g.p(),43039)->absorbRemaining==uint32_t(glyphed));
        std::cout<<"PASS Ice Barrier 8: "<<amount<<" absorb (3300 + 0.8068 x 893), the caster only, 30 s category cooldown; rank 1 ("<<weak
                 <<") bounces off "<<(weak+1)<<" and replaces "<<(weak-1)<<"; with Glyph of Ice Barrier "<<glyphed<<"\n";
    }
    return 0;
}
