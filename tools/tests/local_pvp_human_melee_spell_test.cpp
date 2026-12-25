// P4 a character's MELEE / RANGED class spells at a character in a duel, with the client's own decoded spells (Spell.dbc):
// Unit::MeleeSpellHitResult and the separate critical for a Player victim, EffectWeaponDmg / EffectSchoolDMG through
// CalculateSpellDamageTaken's MELEE / RANGED arm, combo points on the character, the control / snare / bleed / interrupt
// at the character, and the item combat spells of such a hit. Before this the realm refused every one of them at a
// character ("This human-target spell profile is not implemented"): only white swings and MAGIC class spells reached one.
#include "local_group_rewards_fixture.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_glyph_import.hpp"
#include "game/local_melee.hpp"
#include "game/local_combo.hpp"
#include "game/local_human_ratings.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_forms.hpp"
#include "game/local_cast_speed.hpp"
#include "game/local_spell_equipment.hpp"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace wowee;
using namespace wowee::game;

namespace {
// The later blocks report every failed check and fail the run at its end.
bool failedChecks=false;
#define CHECK(c) do{if(!(c)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#c<<"\n";failedChecks=true;}}while(0)
constexpr uint32_t kAxe=9485,kDagger=2092,kShield=2129,kBow=2504,kArrow=2512; // 9485 is a one-hand axe, 2092 Worn Dagger, 2129 a shield
constexpr uint32_t kGlaive=23051,kWand=4547; // P4 Glaive of the Defender (a bow: Shield Wall 871 chance-on-hit), an arcane wand
std::vector<LocalSpellDefinition> imported;
std::vector<LocalGlyphDefinition> glyphs; // P4 the client's glyphs (Glyph of Sunder Armor)
const LocalSpellDefinition* find(uint32_t id){for(const auto& d:imported)if(d.id==id&&!d.npcOnly)return &d;return nullptr;}
std::vector<LocalHumanRatingRatio> ratios() {
    std::vector<LocalHumanRatingRatio> r;
    for(unsigned clazz=1;clazz<=11;++clazz)if(clazz!=10)for(unsigned level=1;level<=80;++level)r.push_back({uint8_t(clazz),uint8_t(level),{.25f,.5f,.75f}});
    return r;
}
struct Duel {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay g;LocalRealmPlayer a=rewardPlayer(1),v=rewardPlayer(2);std::string msg;uint64_t seen=0;
    Duel(std::vector<uint32_t> spells,uint8_t clazz,LocalResourceType resource,bool behind=false,float distance=1.5f,bool ranged=false) {
        c->items.clear();
        for(uint32_t id:{kAxe,kDagger,kShield,kBow,kArrow,kGlaive,kWand}) {
            const auto* w=localMeleeItem(id);
            LocalItemDefinition item;item.id=id;item.name="Source item";item.stack=id==kArrow?1000:1;
            item.inventoryType=w&&id!=kArrow?w->inventoryType:24;c->items.push_back(item);
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& x,const auto& y){return x.id<y.id;});
        std::set<uint32_t> added;
        const auto add=[&](uint32_t id){
            if(!added.insert(id).second)return;
            const auto* d=find(id);
            if(!d)for(const auto& x:imported)if(x.id==id){d=&x;break;} // P4 a creature-side child (Blade Flurry 22482)
            if(!d){std::cerr<<"spell "<<id<<" missing from the import\n";std::abort();}
            c->spells.push_back(*d);
            for(const uint32_t child:{d->scriptMeleeSpell,d->triggerDebuffSpell,d->interruptTriggerSpell})if(child&&!added.count(child))if(const auto* k=find(child)){added.insert(child);c->spells.push_back(*k);}
        };
        for(const auto id:spells)add(id);
        add(3127); // Parry (the victim's SPELL_AURA... passiveCanParry)
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& x,const auto& y){return x.id<y.id;});
        c->glyphs=glyphs;
        g.useContent(c);g.seedGameObjectRandom(4242);std::string error;assert(g.setHumanRatingRatios(ratios(),error));
        a.classId=clazz;a.race=1;a.level=80;a.resourceType=resource;a.maxMana=resource==LocalResourceType::Mana?100000:100;a.mana=a.maxMana;
        a.health=a.maxHealth=1000000;a.knownSpells=spells;a.orientation=0;
        a.inventory={{kAxe,1}};a.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=kAxe;a.meleeWeaponMain=kAxe;
        if(ranged){a.inventory.push_back({kBow,1});a.inventory.push_back({kArrow,1000});a.equipment[17]=kBow;}
        a.meleePeriodMain=localMeleeSpeed(a,*c);
        v.classId=1;v.race=2;v.knownSpells={3127};v.level=80;v.resourceType=LocalResourceType::Rage;v.maxMana=100;v.mana=0;
        v.inventory={{kAxe,1}};v.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=kAxe;v.meleeWeaponMain=kAxe; // a weapon to parry with
        v.health=v.maxHealth=100000000;v.x=distance;v.orientation=behind?0.f:3.14159265f;
        g.setDuelPairs({{a.guid,v.guid}});
        drain();
    }
    std::vector<LocalRealmPlayer*> live(){return {&a,&v};}
    // P4 a second opponent of the caster (its own duel pair) at (x, y), facing the caster.
    LocalRealmPlayer second(float x,float y) {
        LocalRealmPlayer w=rewardPlayer(3);
        w.classId=1;w.race=2;w.level=80;w.knownSpells={3127};w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=100000000;w.x=x;w.y=y;w.orientation=3.14159265f;
        g.setDuelPairs({{a.guid,v.guid},{a.guid,w.guid}});
        return w;
    }
    bool cast(uint32_t id) {
        a.globalCooldownMs=0;a.cooldowns.clear();a.categoryCooldowns.clear();a.mana=a.maxMana;a.castingSpellId=0;
        return g.execute(a,{LocalAction::CastSpell,v.guid,id},live(),msg);
    }
    void dagger(){a.inventory={{kDagger,1}};a.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=a.meleeWeaponMain=kDagger;a.meleePeriodMain=localMeleeSpeed(a,*c);}
    void mustCast(uint32_t id){if(!cast(id)){std::cerr<<"cast "<<id<<" at the character refused: "<<msg<<"\n";std::abort();}}
    std::vector<LocalCombatEvent> drain() {
        std::vector<LocalCombatEvent> r;
        for(const auto& e:g.combatEvents())if(e.sequence>seen){r.push_back(e);seen=e.sequence;}
        return r;
    }
    // The cast's own SpellDamage event at the character (the spell or its script child).
    std::vector<LocalCombatEvent> hits(uint32_t spell) {
        std::vector<LocalCombatEvent> r;
        for(const auto& e:drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.source==a.guid&&e.target==v.guid&&(!spell||e.spell==spell))r.push_back(e);
        return r;
    }
};
struct Tally{unsigned hit=0,crit=0,miss=0,dodge=0,parry=0,deflect=0,block=0,damaged=0;uint64_t total=0;};
Tally strikes(Duel& t,uint32_t id,unsigned casts,uint32_t eventSpell=0,LocalCombatAttackType type=LocalCombatAttackType::Melee) {
    Tally r;
    for(unsigned k=0;k<casts;++k) {
        t.v.health=t.v.maxHealth;t.mustCast(id);
        const auto rows=t.hits(eventSpell?eventSpell:id);
        assert(rows.size()==1);
        const auto& e=rows[0];
        assert(e.attackType==type);
        switch(e.outcome){case LocalMeleeOutcome::Hit:++r.hit;break;case LocalMeleeOutcome::Critical:++r.crit;break;
            case LocalMeleeOutcome::Miss:++r.miss;break;case LocalMeleeOutcome::Dodge:++r.dodge;break;case LocalMeleeOutcome::Parry:++r.parry;break;
            case LocalMeleeOutcome::Deflect:++r.deflect;break;default:break;}
        if(e.blocked)++r.block;
        if(localOutcomeNullifiesDamage(e.outcome))assert(!e.effective&&!e.attempted);
        if(e.effective){++r.damaged;r.total+=e.effective;assert(t.v.health==t.v.maxHealth-e.effective);}
    }
    return r;
}
void print(const char* name,const Tally& r) {
    std::cout<<"  "<<name<<": hit "<<r.hit<<" crit "<<r.crit<<" miss "<<r.miss<<" dodge "<<r.dodge<<" parry "<<r.parry
             <<" deflect "<<r.deflect<<" partial block "<<r.block<<" damaged "<<r.damaged<<" (avg "<<(r.damaged?r.total/r.damaged:0)<<")\n";
}
// A spell that may miss / be dodged: cast until the character takes the spell's effect.
template<class F> void castUntil(Duel& t,uint32_t id,F landed,unsigned tries=200) {
    for(unsigned k=0;k<tries;++k){t.mustCast(id);t.drain();if(landed())return;}
    std::cerr<<"spell "<<id<<" never landed at the character\n";std::abort();
}
// Stealth's form (30) or Prowl's MOD_STEALTH aura.
bool stealthed(const LocalRealmPlayer& p) {
    if(const auto* f=localActiveForm(p);f&&f->form==30)return true;
    return std::any_of(p.statAuras.begin(),p.statAuras.end(),[](const auto& a){return a.spellId==5215&&a.remainingMs;});
}
// Out of combat (SPELL_ATTR0_NOT_IN_COMBAT_ONLY_PEACEFUL), then Stealth / Prowl on the attacker.
void enterStealth(Duel& d,uint32_t id) {
    d.a.attackTarget=d.v.attackTarget=0;
    for(unsigned k=0;k<80&&(d.g.combatActive(d.a)||d.g.combatActive(d.v));++k){d.v.health=d.v.maxHealth;d.g.tick(.5f,d.live());}
    d.drain();
    d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.categoryCooldowns.clear();d.a.mana=d.a.maxMana;
    if(!d.g.execute(d.a,{LocalAction::CastSpell,d.a.guid,id},d.live(),d.msg)){std::cerr<<"stealth "<<id<<" refused: "<<d.msg<<"\n";std::abort();}
}
bool snared(const LocalRealmPlayer& v,uint32_t spell,uint8_t& slow) {
    for(const auto& h:v.harmfulAuras)if(h.spellId==spell&&h.remainingMs){slow=h.slowPercent;return true;}
    return false;
}
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::cout<<std::unitbuf;
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius","SummonProperties","GlyphProperties","GlyphSlot"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    {
        auto all=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
            t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"),t("SummonProperties"));
        importClientGlyphs(all,t("GlyphProperties"),t("GlyphSlot"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
            t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
        // P4 the talents' spells (Improved Revenge) after the starter ones: find() still returns a starter rank first.
        game::detail::importClientTalents(all,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
            t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
        imported=std::move(all.spells);glyphs=all.glyphContent.glyphs;
    }
    // Warrior: Mortal Strike 47486 (a weapon strike), from the front and from behind.
    {
        Duel front({47486},1,LocalResourceType::Rage);
        const auto r=strikes(front,47486,600);print("Mortal Strike, front",r);
        assert(r.hit&&r.crit&&r.miss&&r.dodge&&r.parry&&r.damaged);
        Duel back({47486},1,LocalResourceType::Rage,true);back.a.x=-1.5f;back.v.x=0.f; // the warrior behind the character, both facing +x
        const auto b=strikes(back,47486,600);print("Mortal Strike, behind",b);
        assert(b.hit&&b.miss&&!b.dodge&&!b.parry&&!b.block); // MeleeSpellHitResult: no dodge, parry or block from behind a player
        assert(front.g.combatActive(front.a)&&front.g.combatActive(front.v));
        // Mortal Strike's MOD_HEALING_PCT on the character it hit.
        bool wounded=false;for(const auto& h:front.v.harmfulAuras)if(h.spellId==47486&&h.remainingMs&&h.healingPct<0)wounded=true;
        assert(wounded);
        std::cout<<"PASS warrior Mortal Strike at a duel opponent: miss / dodge / parry / critical from the front, no dodge or parry from behind\n";
    }
    // Warrior: Heroic Strike 47450 queued on the next swing, cast by the duel's white swing at the character (tickHumanMelee).
    {
        Duel d({47450},1,LocalResourceType::Rage);
        d.mustCast(47450);assert(d.a.nextSwingSpellId==47450&&d.a.attackTarget==d.v.guid);
        unsigned struck=0;
        for(unsigned k=0;k<600&&struck<5;++k) {
            d.a.mana=d.a.maxMana;d.v.health=d.v.maxHealth;d.a.regenerationTickMs=d.v.regenerationTickMs=0;d.g.tick(.1f,d.live());
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==47450&&e.source==d.a.guid&&e.target==d.v.guid){
                assert(e.attackType==LocalCombatAttackType::Melee);++struck;}
            if(!d.a.nextSwingSpellId){d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.mustCast(47450);}
        }
        assert(struck>=5);
        std::cout<<"PASS warrior Heroic Strike on the next swing at a duel opponent ("<<struck<<" strikes)\n";
    }
    // Warrior: Hamstring 1715 (a snare alone), Pummel 6552 (the interrupt and its lockout), Rend 47465 (a bleed), Execute 47471.
    {
        Duel d({1715,6552,47465,47471,133},1,LocalResourceType::Rage);
        d.a.formSpellId=2457; // Battle Stance
        uint8_t slow=0;
        castUntil(d,1715,[&]{return snared(d.v,1715,slow);});
        assert(slow==50);
        for(const auto& h:d.v.harmfulAuras)if(h.spellId==1715)assert(h.remainingMs&&h.remainingMs<=10000); // DIMINISHING_LIMITONLY: 15 s, 10 s in PvP
        std::cout<<"PASS warrior Hamstring at a duel opponent: MOD_DECREASE_SPEED "<<unsigned(slow)<<" % on the character\n";
        bool locked=false;d.a.formSpellId=2458; // Pummel: Berserker Stance
        for(unsigned k=0;k<200&&!locked;++k) {
            d.v.castingSpellId=133;d.v.castRemainingMs=3000;d.v.castChanneling=false;d.v.schoolLockouts.clear();
            d.mustCast(6552);d.drain();
            locked=!d.v.castingSpellId&&std::any_of(d.v.schoolLockouts.begin(),d.v.schoolLockouts.end(),[](const auto& l){return (l.schoolMask&4u)&&l.remainingMs;});
        }
        assert(locked);
        std::cout<<"PASS warrior Pummel at a casting duel opponent: the cast interrupted, the fire school locked ("
                 <<d.v.schoolLockouts.front().remainingMs<<" ms)\n";
        d.v.castingSpellId=0;d.v.schoolLockouts.clear();d.a.formSpellId=2457;
        castUntil(d,47465,[&]{uint8_t s=0;return snared(d.v,47465,s);});
        unsigned ticks=0;uint64_t bled=0;
        for(unsigned k=0;k<40;++k){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.source==d.a.guid&&e.target==d.v.guid&&e.spell==47465){
                assert(e.attackType==LocalCombatAttackType::Melee);++ticks;bled+=e.effective;}}
        assert(ticks>=3&&bled);
        std::cout<<"PASS warrior Rend at a duel opponent: "<<ticks<<" bleed ticks, "<<bled<<" damage (no armor)\n";
        d.v.maxHealth=100000;d.v.health=10000; // under 20 %
        bool executed=false;
        for(unsigned k=0;k<200&&!executed;++k){d.v.maxHealth=100000;d.v.health=10000;d.mustCast(47471);
            for(const auto& e:d.hits(0))if(e.effective)executed=true;}
        assert(executed);
        d.v.maxHealth=100000;d.v.health=d.v.maxHealth;assert(!d.cast(47471)); // above 20 %: TargetAuraState HEALTHLESS_20_PERCENT
        std::cout<<"PASS warrior Execute at a duel opponent below 20 % health: its script child's damage; refused above\n";
    }
    // Rogue: Sinister Strike 48638 (combo points on the character), Eviscerate 48668, Kidney Shot 8643, Kick 1766, Backstab 48657.
    {
        Duel d({48638,48668,8643,1766,133},4,LocalResourceType::Energy);
        const auto r=strikes(d,48638,300);print("Sinister Strike",r);
        assert(r.hit&&r.damaged);
        assert(d.a.comboTarget==d.v.guid&&d.a.comboPoints); // Spell::EffectAddComboPoints at the character
        // Build five points, then Eviscerate spends them.
        for(unsigned k=0;k<200&&d.a.comboPoints<5;++k){d.v.health=d.v.maxHealth;d.mustCast(48638);d.drain();}
        assert(d.a.comboPoints==5&&d.a.comboTarget==d.v.guid);
        d.g.tick(.1f,d.live());assert(d.a.comboPoints==5); // the tick keeps a living character's points
        bool spent=false;
        for(unsigned k=0;k<50&&!spent;++k){d.v.health=d.v.maxHealth;d.mustCast(48668);for(const auto& e:d.hits(48668))if(e.effective)spent=true;}
        assert(spent&&!d.a.comboPoints);
        std::cout<<"PASS rogue Sinister Strike / Eviscerate at a duel opponent: five combo points on the character, spent by the finisher\n";
        bool stunned=false;
        for(unsigned k=0;k<100&&!stunned;++k) {
            for(unsigned j=0;j<200&&d.a.comboPoints<2;++j){d.v.health=d.v.maxHealth;d.mustCast(48638);d.drain();}
            d.mustCast(8643);d.drain();stunned=(localPlayerControl(d.v,d.g.content())&1u)!=0;
        }
        assert(stunned);
        std::cout<<"PASS rogue Kidney Shot at a duel opponent: the character is stunned\n";
        d.g.tick(10.f,d.live());
        bool kicked=false;
        for(unsigned k=0;k<200&&!kicked;++k){
            d.v.castingSpellId=133;d.v.castRemainingMs=3000;d.v.castChanneling=false;d.v.schoolLockouts.clear();
            d.mustCast(1766);d.drain();kicked=!d.v.castingSpellId&&!d.v.schoolLockouts.empty();
        }
        assert(kicked);
        std::cout<<"PASS rogue Kick at a casting duel opponent: interrupted and locked out\n";
        Duel back({48657},4,LocalResourceType::Energy,true);back.a.x=-1.5f;back.v.x=0.f;back.dagger(); // Backstab: EquippedItemSubClassMask dagger
        const auto b=strikes(back,48657,300);print("Backstab",b);
        assert(b.damaged&&!b.dodge&&!b.parry);
        Duel facing({48657},4,LocalResourceType::Energy);facing.dagger();assert(!facing.cast(48657)); // Backstab needs the character's back
        std::cout<<"PASS rogue Backstab behind a duel opponent; refused from the front\n";
    }
    // Rogue: Kidney Shot 8643 at five points, three times at one character: DIMINISHING_STUN halves the stun each time
    // (Unit::ApplyDiminishingToDuration), the fourth lands immune. (Cheap Shot / Garrote from Stealth: below.)
    {
        Duel d({8643},4,LocalResourceType::Energy);
        const auto kidney=[&]()->uint32_t{
            for(unsigned k=0;k<200;++k){
                d.a.comboTarget=d.v.guid;d.a.comboTargetEpoch=0;d.a.comboPositionRevision=d.a.positionRevision;d.a.comboPoints=5;
                d.mustCast(8643);
                for(const auto& e:d.drain())if(e.target==d.v.guid&&e.spell==8643&&e.outcome==LocalMeleeOutcome::Immune)return 1;
                for(const auto& h:d.v.harmfulAuras)if(h.spellId==8643&&h.remainingMs)return h.remainingMs;
            }
            return 0;
        };
        const auto expire=[&]{for(unsigned k=0;k<40;++k){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());}
            for(const auto& h:d.v.harmfulAuras)assert(h.spellId!=8643||!h.remainingMs);};
        const uint32_t first=kidney();expire();const uint32_t second=kidney();expire();const uint32_t third=kidney();expire();
        std::cout<<"  Kidney Shot at five points: "<<first<<" / "<<second<<" / "<<third<<" ms\n";
        assert(first==6000&&second==3000&&third==1500);
        assert(kidney()==1); // DIMINISHING_LEVEL_IMMUNE
        std::cout<<"PASS rogue Kidney Shot diminishing returns at a duel opponent: 6 / 3 / 1.5 s, then immune\n";
    }
    // Warrior: Shield Bash 72 (the interrupt and its TRIGGER_SPELL Dazed 29703 at the character; a shield on the warrior).
    {
        Duel d({72,133},1,LocalResourceType::Rage);
        d.a.formSpellId=71; // Defensive Stance
        d.a.inventory.push_back({kShield,1});d.a.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=kShield;
        bool bashed=false,dazed=false;uint8_t slow=0;
        for(unsigned k=0;k<200&&!(bashed&&dazed);++k){
            d.v.castingSpellId=133;d.v.castRemainingMs=3000;d.v.castChanneling=false;d.v.schoolLockouts.clear();
            d.mustCast(72);d.drain();
            if(!d.v.castingSpellId&&!d.v.schoolLockouts.empty())bashed=true;
            if(snared(d.v,29703,slow))dazed=true;
        }
        assert(bashed&&dazed&&slow==50);
        d.a.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=0;assert(!d.cast(72)); // EquippedItemClass: a shield
        std::cout<<"PASS warrior Shield Bash at a casting duel opponent: interrupted, locked out and Dazed ("<<unsigned(slow)<<" %); refused without a shield\n";
    }
    // Hunter: Arcane Shot 49045 (RANGED: miss and deflect only, never dodged or parried), Aimed Shot 49050, Wing Clip 2974.
    {
        Duel d({49045,49050},3,LocalResourceType::Mana,false,10.f,true);
        d.v.level=70; // a level-80 hunter's base ranged critical is under 1 %: SpellTakenCritChance's level term adds 50 x 0.04 = 2 %
        const auto r=strikes(d,49045,400,0,LocalCombatAttackType::Ranged);print("Arcane Shot",r);
        assert(r.hit&&r.crit&&r.miss&&!r.dodge&&!r.parry&&r.damaged);
        const auto aimed=strikes(d,49050,200,0,LocalCombatAttackType::Ranged);print("Aimed Shot",aimed);
        assert(aimed.damaged&&!aimed.dodge&&!aimed.parry);
        Duel melee({2974},3,LocalResourceType::Mana);
        uint8_t slow=0;castUntil(melee,2974,[&]{return snared(melee.v,2974,slow);});
        assert(slow==50);
        std::cout<<"PASS hunter Arcane Shot / Aimed Shot / Wing Clip at a duel opponent\n";
    }
    // Paladin: Hammer of Wrath 48806 (RANGED class without a ranged weapon: holy, no armor, level x 5 skill, below 20 % health).
    // Death knight: Blood Strike 49930. Druid (Cat Form): Claw 48570 (a combo point) and Rake 48574 (direct and a bleed).
    {
        Duel pal({48806},2,LocalResourceType::Mana,false,10.f);
        pal.v.maxHealth=100000;pal.v.health=pal.v.maxHealth;assert(!pal.cast(48806)); // TargetAuraState HEALTHLESS_20_PERCENT
        Tally r;
        for(unsigned k=0;k<200;++k){pal.v.maxHealth=100000;pal.v.health=10000;pal.mustCast(48806); // stats() recomputes the max after a hit
           
            for(const auto& e:pal.hits(48806)){assert(e.attackType==LocalCombatAttackType::Ranged&&!e.blocked);
                if(e.outcome==LocalMeleeOutcome::Dodge||e.outcome==LocalMeleeOutcome::Parry)++r.dodge;if(e.effective)++r.damaged;}}
        assert(r.damaged&&!r.dodge);
        std::cout<<"PASS paladin Hammer of Wrath at a duel opponent under 20 % ("<<r.damaged<<" of 200 landed, never dodged or parried)\n";
        Duel dk({49930},6,LocalResourceType::RunicPower);
        unsigned landed=0;
        for(unsigned k=0;k<100;++k){dk.v.health=dk.v.maxHealth;dk.a.runeCooldownMs={};if(!dk.cast(49930)){std::cerr<<"Blood Strike: "<<dk.msg<<"\n";std::abort();}
            for(const auto& e:dk.hits(49930))if(e.effective)++landed;}
        assert(landed);
        std::cout<<"PASS death knight Blood Strike at a duel opponent ("<<landed<<" of 100 landed)\n";
        Duel dr({48570,48574},11,LocalResourceType::Energy);dr.a.formSpellId=768;
        const auto claw=strikes(dr,48570,100);print("Claw",claw);assert(claw.damaged&&dr.a.comboTarget==dr.v.guid&&dr.a.comboPoints);
        castUntil(dr,48574,[&]{uint8_t s=0;return snared(dr.v,48574,s);});
        unsigned ticks=0;
        for(unsigned k=0;k<40;++k){dr.v.health=dr.v.maxHealth;dr.g.tick(.25f,dr.live());
            for(const auto& e:dr.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==48574&&e.target==dr.v.guid&&e.effective)++ticks;}
        assert(ticks>=2);
        std::cout<<"PASS druid Claw / Rake in Cat Form at a duel opponent: a combo point on the character, "<<ticks<<" bleed ticks\n";
    }
    // A MELEE class hit casts the attacker's item combat spells at the character (Fiery Weapon 803's 13897 fire damage).
    {
        Duel d({47486,13897},1,LocalResourceType::Rage);
        d.a.inventory[0].instance.permanentEnchantId=803;
        unsigned fire=0;
        for(unsigned k=0;k<400&&!fire;++k){d.v.health=d.v.maxHealth;d.mustCast(47486);
            for(const auto& e:d.drain())if(e.spell==13897&&e.source==d.a.guid&&e.target==d.v.guid&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted)++fire;}
        assert(fire);
        std::cout<<"PASS item combat spells: Mortal Strike's hit at a duel opponent procs Fiery Weapon at the character\n";
    }
    // Rogue Stealth 1784 / druid Prowl 5215 at a duel opponent: SPELL_ATTR0_ONLY_STEALTHED openers - Cheap Shot 1833 (stun, two
    // combo points), Garrote 48676 (bleed, Garrote - Silence 1330, a combo point), Ravage 48579 and Pounce 49803 (stun, Pounce
    // Bleed 49804) - each ending the attacker's stealth; the stealthed character's detection (CanDetectStealthOf).
    {
        Duel d({1784,1833,48676},4,LocalResourceType::Energy);
        assert(!d.cast(1833)); // SPELL_ATTR0_ONLY_STEALTHED (the stealth form)
        bool stunned=false;
        for(unsigned k=0;k<30&&!stunned;++k){
            enterStealth(d,1784);assert(stealthed(d.a));
            d.mustCast(1833);d.drain();assert(!stealthed(d.a)); // Spell::cast: no SPELL_ATTR1_NOT_BREAK_STEALTH
            stunned=(localPlayerControl(d.v,d.g.content())&1u)!=0;
        }
        assert(stunned&&d.a.comboTarget==d.v.guid&&d.a.comboPoints==2);
        std::cout<<"PASS rogue Cheap Shot from Stealth at a duel opponent: stunned, two combo points; refused out of Stealth\n";
        Duel b({1784,48676},4,LocalResourceType::Energy,true);b.a.x=-1.5f;b.v.x=0.f;
        bool silenced=false;
        for(unsigned k=0;k<30&&!silenced;++k){
            enterStealth(b,1784);b.mustCast(48676);b.drain();assert(!stealthed(b.a));
            for(const auto& h:b.v.harmfulAuras)if(h.spellId==1330&&h.remainingMs&&h.controlKind==5)silenced=true;
        }
        assert(silenced&&b.a.comboPoints>=1);
        unsigned ticks=0;
        for(unsigned k=0;k<40;++k){b.v.health=b.v.maxHealth;b.g.tick(.25f,b.live());
            for(const auto& e:b.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==48676&&e.target==b.v.guid&&e.effective)++ticks;}
        assert(ticks>=2);
        std::cout<<"PASS rogue Garrote from Stealth behind a duel opponent: silenced (1330), "<<ticks<<" bleed ticks\n";
        // Detection: a level-80 seer sees Stealth 400 within (30 + 395 - 400) x 0.3 + 1.5 = 9 yd in front, inside 1.5 yd always.
        Duel s({1784},4,LocalResourceType::Energy);
        enterStealth(s,1784);assert(stealthed(s.a));
        const auto attack=[&](float x,float o){s.v.x=x;s.v.orientation=o;const bool ok=s.g.execute(s.v,{LocalAction::Attack,s.a.guid},s.live(),s.msg);
            if(ok)assert(s.g.execute(s.v,{LocalAction::StopAttack,0},s.live(),s.msg));return ok;};
        assert(!attack(12.f,3.14159265f));assert(attack(5.f,3.14159265f));assert(!attack(5.f,0.f));assert(attack(1.f,0.f));
        std::cout<<"PASS a stealthed rogue: undetected 12 yd in front and 5 yd behind, detected 5 yd in front and inside the combat reach\n";
    }
    {
        Duel d({5215,48579,49803},11,LocalResourceType::Energy,true);d.a.formSpellId=768;d.a.x=-1.5f;d.v.x=0.f; // behind, Cat Form
        assert(!d.cast(48579));
        bool ravaged=false;
        for(unsigned k=0;k<30&&!ravaged;++k){enterStealth(d,5215);assert(stealthed(d.a));d.mustCast(48579);
            for(const auto& e:d.hits(48579))if(e.effective)ravaged=true;assert(!stealthed(d.a));}
        assert(ravaged&&d.a.comboPoints>=1);
        bool pounced=false;
        for(unsigned k=0;k<30&&!pounced;++k){enterStealth(d,5215);d.mustCast(49803);d.drain();assert(!stealthed(d.a));
            pounced=(localPlayerControl(d.v,d.g.content())&1u)!=0;}
        assert(pounced);
        unsigned ticks=0;
        for(unsigned k=0;k<40;++k){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==49804&&e.target==d.v.guid&&e.effective)++ticks;}
        assert(ticks>=2);
        std::cout<<"PASS druid Prowl: Ravage and Pounce (stun, "<<ticks<<" Pounce Bleed ticks) behind a duel opponent; refused out of Prowl\n";
    }
    // Death knight diseases at a duel opponent: Plague Strike 49921's Blood Plague 55078, Icy Touch 49909's Frost Fever 55095 (its
    // -14 % melee and ranged attack speed), Blood Strike 49930's disease bonus, Obliterate 51425 consuming them, Death Strike 49924's
    // 45470 heal per disease.
    {
        Duel dk({49921,49909,49930,51425,49924,45470},6,LocalResourceType::RunicPower);
        const auto castDk=[&](uint32_t id){dk.a.runeCooldownMs={};if(!dk.cast(id)){std::cerr<<"cast "<<id<<": "<<dk.msg<<"\n";std::abort();}};
        const auto diseased=[&](uint32_t spell){for(const auto& h:dk.v.harmfulAuras)if(h.spellId==spell&&h.casterGuid==dk.a.guid&&h.remainingMs)return &h;
            return (const LocalHealingAuraView*)nullptr;};
        const float speedBefore=localMeleeSpeed(dk.v,*dk.c);
        for(unsigned k=0;k<100&&!diseased(55078);++k){castDk(49921);dk.drain();}
        assert(diseased(55078));
        for(unsigned k=0;k<100&&!diseased(55095);++k){castDk(49909);dk.drain();}
        const auto* fever=diseased(55095);assert(fever&&fever->hastePct==-14&&fever->hasteRanged);
        assert(localMeleeSpeed(dk.v,*dk.c)>speedBefore*1.13f);
        unsigned plague=0,frost=0;
        for(unsigned k=0;k<16;++k){dk.v.health=dk.v.maxHealth;dk.g.tick(.25f,dk.live());
            for(const auto& e:dk.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.source==dk.a.guid&&e.target==dk.v.guid&&e.effective)
                {if(e.spell==55078)++plague;if(e.spell==55095)++frost;}}
        assert(plague&&frost);
        std::cout<<"PASS death knight Plague Strike / Icy Touch at a duel opponent: Blood Plague and Frost Fever tick, the fever slows its swing ("
                 <<speedBefore<<" -> "<<localMeleeSpeed(dk.v,*dk.c)<<" s)\n";
        const auto bloodStrikes=[&](unsigned casts){uint64_t total=0;unsigned n=0;
            for(unsigned k=0;k<casts;++k){dk.v.health=dk.v.maxHealth;castDk(49930);
                for(const auto& e:dk.hits(49930))if(e.outcome==LocalMeleeOutcome::Hit&&e.effective){total+=e.effective;++n;}}
            return n?double(total)/n:0.;};
        const double withDiseases=bloodStrikes(150);
        bool healed=false;
        for(unsigned k=0;k<100&&!healed;++k){dk.a.health=dk.a.maxHealth/2;castDk(49924);
            for(const auto& e:dk.drain())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==45470&&e.target==dk.a.guid&&e.effective)healed=true;}
        assert(healed);
        for(unsigned k=0;k<100&&diseased(55078);++k){castDk(51425);dk.drain();dk.g.tick(.01f,dk.live());dk.drain();}
        assert(!diseased(55078)&&!diseased(55095)); // Obliterate: diseases consumed (no Annihilation)
        const double without=bloodStrikes(150);
        std::cout<<"  Blood Strike average hit: "<<withDiseases<<" with two diseases, "<<without<<" without\n";
        assert(withDiseases>without*1.05);
        bool bare=false;dk.a.health=dk.a.maxHealth/2;
        for(unsigned k=0;k<20;++k){castDk(49924);for(const auto& e:dk.drain())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==45470)bare=true;}
        assert(!bare);
        std::cout<<"PASS death knight Blood Strike's disease bonus, Death Strike's heal and Obliterate's consumption at a duel opponent\n";
    }
    // Rogue Envenom 57993 at a duel opponent: Deadly Poison IX 57970 (the weapon's temporary enchantment 3771) on the character
    // gives up its doses (at most the points), refused without one (TargetAuraState DEADLY_POISON).
    {
        Duel d({48638,57993,57970},4,LocalResourceType::Energy);
        d.a.inventory[0].instance.temporaryEnchantId=3771;d.a.inventory[0].instance.temporaryEnchantRemainingMs=3600000;
        const auto doses=[&]()->unsigned{for(const auto& h:d.v.harmfulAuras)if(h.spellId==57970&&h.casterGuid==d.a.guid&&h.remainingMs)return h.stacks;return 0;};
        const auto five=[&]{d.a.comboTarget=d.v.guid;d.a.comboTargetEpoch=0;d.a.comboPositionRevision=d.a.positionRevision;d.a.comboPoints=5;};
        five();assert(!d.cast(57993));
        for(unsigned k=0;k<400&&doses()<3;++k){d.v.health=d.v.maxHealth;d.mustCast(48638);d.drain();}
        const unsigned held=doses();assert(held>=3);
        bool envenomed=false;
        for(unsigned k=0;k<50&&!envenomed;++k){five();d.v.health=d.v.maxHealth;d.mustCast(57993);d.g.tick(.01f,d.live());
            for(const auto& e:d.hits(57993))if(e.effective)envenomed=true;}
        assert(envenomed&&doses()<held&&d.a.envenomSpellId==57993); // its own hit may poison again
        std::cout<<"PASS rogue Envenom at a duel opponent: "<<held<<" Deadly Poison doses spent; refused without the poison\n";
    }
    // Warrior Sunder Armor 7386 and Devastate 47498 at a duel opponent: Sunder Armor 58567 (MOD_RESISTANCE_PCT -4 % armor a stack,
    // StackAmount 5) lands through the TRIGGER_SPELL and Devastate's EffectWeaponDmg arm, one more stack each (ModStackAmount), the
    // character's armor read through the stacks; Devastate's (stacks - 1) x CalculateSpellDamage(EFFECT_2) bonus.
    {
        Duel d({7386,47498,58567},1,LocalResourceType::Rage);
        d.a.inventory.push_back({kShield,1});d.a.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=kShield; // Devastate needs a shield
        const auto sunder=[&]()->const LocalHealingAuraView*{for(const auto& h:d.v.harmfulAuras)if(h.spellId==58567&&h.remainingMs)return &h;return nullptr;};
        const uint32_t armorBefore=localMeleeArmor(d.v,*d.c);
        castUntil(d,7386,[&]{return sunder()!=nullptr;});
        CHECK(sunder()&&sunder()->stacks==1&&sunder()->armorPercent==-4&&sunder()->casterGuid==d.a.guid);
        // A fresh Devastate hit (one stack before it, none of the bonus) against the strikes at five stacks.
        double freshTotal=0;unsigned fresh=0;
        for(unsigned k=0;k<300&&fresh<40;++k) {
            for(unsigned t=0;t<200&&sunder();++t){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());} // 30 s: the aura expires (a tick is at most 0.25 s)
            d.drain();CHECK(!sunder());
            d.v.health=d.v.maxHealth;d.mustCast(47498);
            for(const auto& e:d.hits(47498))if(e.outcome==LocalMeleeOutcome::Hit&&e.effective){freshTotal+=e.effective;++fresh;CHECK(sunder()&&sunder()->stacks==1);}
        }
        for(unsigned k=0;k<100&&(!sunder()||sunder()->stacks<5);++k){d.v.health=d.v.maxHealth;d.mustCast(47498);d.drain();}
        CHECK(sunder()&&sunder()->stacks==5&&sunder()->armorPercent==-20);
        const uint32_t armorAfter=localMeleeArmor(d.v,*d.c);
        CHECK(armorBefore==0||(armorAfter<armorBefore&&std::abs(double(armorAfter)-armorBefore*.8)<=2.0));
        double fullTotal=0;unsigned full=0;
        for(unsigned k=0;k<300&&full<40;++k){d.v.health=d.v.maxHealth;d.mustCast(47498);
            for(const auto& e:d.hits(47498))if(e.outcome==LocalMeleeOutcome::Hit&&e.effective){fullTotal+=e.effective;++full;}}
        CHECK(fresh>=20&&full>=20&&sunder()&&sunder()->stacks==5);
        std::cout<<"  Devastate average hit: "<<freshTotal/fresh<<" at one stack, "<<fullTotal/full<<" at five (armor "<<armorBefore<<" -> "<<armorAfter<<")\n";
        CHECK(fullTotal/full>freshTotal/fresh+2*242);
        std::cout<<"PASS warrior Sunder Armor and Devastate at a duel opponent: 58567 stacks to five (-20 % armor), Devastate's stack bonus\n";
    }
    // Death knight Heart Strike 55262 at a duel opponent beside a second opponent: SPELL_ATTR2_CHAIN_FROM_CASTER's ChainTarget 2 jumps
    // to the nearest attackable character in front of the knight - its own MeleeSpellHitResult and EffectWeaponDmg x 0.5.
    {
        Duel d({55262},6,LocalResourceType::RunicPower);
        LocalRealmPlayer w=rewardPlayer(3);
        w.classId=1;w.race=2;w.level=80;w.knownSpells={3127};w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=100000000;w.x=1.5f;w.y=1.f;w.orientation=3.14159265f;
        d.g.setDuelPairs({{d.a.guid,d.v.guid},{d.a.guid,w.guid}}); // the fixture's second opponent: an attackable character beside the first
        const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        uint64_t mainTotal=0,jumpTotal=0;unsigned mainHits=0,jumpHits=0,jumpEvents=0;
        for(unsigned k=0;k<200;++k) {
            d.a.runeCooldownMs={};d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.categoryCooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,55262},three,d.msg)){std::cerr<<"Heart Strike refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==55262&&e.source==d.a.guid) {
                if(e.target==w.guid)++jumpEvents;
                if(e.outcome!=LocalMeleeOutcome::Hit||!e.effective)continue;
                if(e.target==d.v.guid){mainTotal+=e.effective;++mainHits;}
                if(e.target==w.guid){jumpTotal+=e.effective;++jumpHits;}
            }
        }
        CHECK(mainHits>20&&jumpHits>20&&jumpEvents==200);
        const double ratio=(double(jumpTotal)/jumpHits)/(double(mainTotal)/mainHits);
        std::cout<<"  Heart Strike average hit: "<<double(mainTotal)/mainHits<<" at the target, "<<double(jumpTotal)/jumpHits<<" at the jump (x"<<ratio<<")\n";
        CHECK(ratio>.4&&ratio<.6);
        std::cout<<"PASS death knight Heart Strike at a duel opponent: the chain's jump strikes the second character at half damage\n";
    }
    // Hunter's Mark 53338 at a duel opponent: SPELL_AURA_MOD_STALKED keeps the stealthed rogue detectable by the hunter far beyond
    // the stealth detection range (Unit::IsAlwaysDetectableFor); RANGED_ATTACK_POWER_ATTACKER_BONUS raises Arcane Shot 49045 at it.
    {
        Duel d({53338,49045,1784},3,LocalResourceType::Mana,false,20.f,true); // 1784: the rogue opponent's Stealth in the content
        d.v.classId=4;d.v.knownSpells={1784,3127};d.v.resourceType=LocalResourceType::Energy;d.v.maxMana=d.v.mana=100;
        const auto vStealth=[&]{
            for(unsigned k=0;k<80&&(d.g.combatActive(d.a)||d.g.combatActive(d.v));++k){d.v.health=d.v.maxHealth;d.g.tick(.5f,d.live());}
            d.drain();d.v.globalCooldownMs=0;d.v.cooldowns.clear();d.v.categoryCooldowns.clear();
            if(!d.g.execute(d.v,{LocalAction::CastSpell,d.v.guid,1784},d.live(),d.msg)){std::cerr<<"stealth refused: "<<d.msg<<"\n";std::abort();}
            CHECK(stealthed(d.v));};
        const auto unstealth=[&]{if(const auto* f=localActiveForm(d.v);f&&f->form==30)leaveLocalForm(d.v);CHECK(!stealthed(d.v));};
        const auto attack=[&]{const bool ok=d.g.execute(d.a,{LocalAction::Attack,d.v.guid},d.live(),d.msg);
            if(ok)CHECK(d.g.execute(d.a,{LocalAction::StopAttack,0},d.live(),d.msg));return ok;};
        const auto arcane=[&](unsigned n){uint64_t total=0;unsigned hits=0;
            for(unsigned k=0;k<n;++k){d.v.health=d.v.maxHealth;d.mustCast(49045);
                for(const auto& e:d.hits(49045))if(e.outcome==LocalMeleeOutcome::Hit&&e.effective){total+=e.effective;++hits;}}
            CHECK(hits>n/2);return double(total)/hits;};
        vStealth();CHECK(!attack()); // 20 yd: beyond the 9 yd a level-80 seer reaches
        unstealth();
        const double plain=arcane(60);
        d.mustCast(53338);d.drain();
        bool marked=false;for(const auto& h:d.v.harmfulAuras)if(h.spellId==53338&&h.casterGuid==d.a.guid&&h.remainingMs)marked=true;
        CHECK(marked);
        const double underMark=arcane(60);
        std::cout<<"  Arcane Shot average hit: "<<plain<<" unmarked, "<<underMark<<" under Hunter's Mark\n";
        CHECK(underMark>plain+30);
        vStealth();CHECK(stealthed(d.v)&&attack()); // the hunter still sees the marked rogue at 20 yd
        std::cout<<"PASS hunter Hunter's Mark at a duel opponent: the stealthed rogue stays detectable at 20 yd, Arcane Shot gains its ranged attack power\n";
    }
    // A white swing in progress stops when its target stealths beyond detection (the attacker's client loses the object).
    {
        Duel d({1784},1,LocalResourceType::Rage,false,12.f); // 1784: the opponent's Stealth in the content
        d.v.classId=4;d.v.knownSpells={1784,3127};d.v.resourceType=LocalResourceType::Energy;d.v.maxMana=d.v.mana=100;
        CHECK(d.g.execute(d.a,{LocalAction::Attack,d.v.guid},d.live(),d.msg)&&d.a.attackTarget==d.v.guid);
        for(unsigned k=0;k<80&&(d.g.combatActive(d.a)||d.g.combatActive(d.v));++k)d.g.tick(.5f,d.live());
        d.v.globalCooldownMs=0;CHECK(d.g.execute(d.v,{LocalAction::CastSpell,d.v.guid,1784},d.live(),d.msg)&&stealthed(d.v));
        d.g.tick(.1f,d.live());
        CHECK(!d.a.attackTarget); // 12 yd: undetected
        Duel near({1784},1,LocalResourceType::Rage,false,5.f);
        near.v.classId=4;near.v.knownSpells={1784,3127};near.v.resourceType=LocalResourceType::Energy;near.v.maxMana=near.v.mana=100;
        CHECK(near.g.execute(near.a,{LocalAction::Attack,near.v.guid},near.live(),near.msg));
        for(unsigned k=0;k<80&&(near.g.combatActive(near.a)||near.g.combatActive(near.v));++k)near.g.tick(.5f,near.live());
        near.v.globalCooldownMs=0;CHECK(near.g.execute(near.v,{LocalAction::CastSpell,near.v.guid,1784},near.live(),near.msg)&&stealthed(near.v));
        near.g.tick(.1f,near.live());
        CHECK(near.a.attackTarget==near.v.guid); // 5 yd in front: still detected
        std::cout<<"PASS a white swing stops when its duel opponent stealths beyond detection, and holds while it stays detected\n";
    }
    // A reflected Icy Touch 49909 (the opponent's frost ward reflecting it) hits the death knight and carries Frost Fever 55095 onto
    // her: Spell::DoAllEffectOnLaunchTarget handles the launch effects at the caster when the reflection hits.
    {
        Duel d({49909,43012},6,LocalResourceType::RunicPower);
        LocalStatAura ward{43012,30000,d.v.mapId,d.v.instanceId,d.v.guid};ward.absorbRemaining=1000000;ward.reflectChanceBasisPointsSnapshot=10000;
        d.v.statAuras={ward};
        d.a.runeCooldownMs={};d.mustCast(49909);
        bool reflected=false;for(const auto& e:d.drain())if(e.reflectionOnly&&e.spell==49909&&e.reflectionSource==d.v.guid)reflected=true;
        CHECK(reflected);
        const auto fever=[&](const LocalRealmPlayer& p){for(const auto& h:p.harmfulAuras)if(h.spellId==55095&&h.casterGuid==d.a.guid&&h.remainingMs)return true;return false;};
        CHECK(fever(d.a)&&!fever(d.v));
        unsigned ticks=0;
        for(unsigned k=0;k<20;++k){d.a.health=d.a.maxHealth;d.g.tick(.25f,d.live());
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==55095&&e.source==d.a.guid&&e.target==d.a.guid&&e.effective)++ticks;}
        CHECK(ticks>=1);
        std::cout<<"PASS a reflected Icy Touch carries Frost Fever onto the death knight herself ("<<ticks<<" ticks)\n";
    }
    // Worn items at a duel opponent: Crest of Retribution 13375's 17495 (TAKEN_MELEE_AUTO_ATTACK, spell_proc HitMask BLOCK) strikes the
    // swinging character with 17496 on a swing the holder blocked only; item 38675's 52423 (spell_proc HitMask PARRY, 30 %) gives its
    // holder 52424 on a parry of the character's swing only.
    {
        Duel d({17495,17496,52423,52424},1,LocalResourceType::Rage); // the equip procs and their children in the content
        d.v.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=13375;d.v.equipment[localEquipmentIndex(LocalEquipmentSlot::Finger1)]=38675;
        CHECK(d.g.execute(d.a,{LocalAction::Attack,d.v.guid},d.live(),d.msg));
        bool struck=false,parried=false,buffed=false,hitBeforeParry=false,blockedSwing=false;
        const auto holds=[&]{return std::any_of(d.v.statAuras.begin(),d.v.statAuras.end(),[](const auto& a){return a.spellId==52424&&a.remainingMs;});};
        for(unsigned k=0;k<4000&&!(struck&&buffed);++k) {
            d.a.health=d.a.maxHealth;d.v.health=d.v.maxHealth;d.g.tick(.1f,d.live());
            bool parryNow=false,blockNow=false;
            for(const auto& e:d.drain()) {
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==17496&&e.source==d.v.guid&&e.target==d.a.guid){CHECK(blockNow);struck=true;}
                if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==d.a.guid&&e.target==d.v.guid) {
                    if(e.blocked){blockNow=true;blockedSwing=true;}
                    if(e.outcome==LocalMeleeOutcome::Parry){parryNow=true;parried=true;}
                    else if(e.effective&&!parried)hitBeforeParry=true;
                }
            }
            if(!buffed&&holds()){CHECK(parryNow);buffed=true;}
        }
        std::cout<<"  worn items: struck "<<struck<<" blocked "<<blockedSwing<<" hit before a parry "<<hitBeforeParry<<" parried "<<parried<<" buffed "<<buffed<<"\n";
        CHECK(!struck&&!blockedSwing&&hitBeforeParry&&buffed); // 13375 carries no block value: never blocked, never struck back
        const auto* crest=find(17495);CHECK(crest&&crest->itemProcHitMask==0x40&&crest->itemProcOnBlock);
        const auto* blade=find(37519);CHECK(blade&&blade->itemProcHitMask==0x30&&blade->itemProcAvoidMask==0x30);
        // The same 17495 held beside a shield that blocks (2129): only a blocked swing procs it.
        Duel b({17495,17496},1,LocalResourceType::Rage);
        b.v.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=kShield;b.v.inventory.push_back({kShield,1});
        b.v.statAuras={LocalStatAura{17495,3600000,b.v.mapId,b.v.instanceId,b.v.guid}};
        CHECK(b.g.execute(b.a,{LocalAction::Attack,b.v.guid},b.live(),b.msg));
        bool blockStruck=false,plainHit=false;
        for(unsigned k=0;k<6000&&!blockStruck;++k) {
            b.a.health=b.a.maxHealth;b.v.health=b.v.maxHealth;b.g.tick(.1f,b.live());
            bool blockNow=false;
            for(const auto& e:b.drain()) {
                if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==b.a.guid&&e.target==b.v.guid){if(e.blocked)blockNow=true;else if(e.effective)plainHit=true;}
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==17496&&e.source==b.v.guid&&e.target==b.a.guid){CHECK(blockNow);blockStruck=true;}
            }
        }
        CHECK(blockStruck&&plainHit);
        std::cout<<"PASS worn item procs at a duel opponent: a BLOCK HitMask proc strikes the attacker on a blocked swing only, a parry's proc buffs the holder\n";
    }

    // Hunter Auto Shot 75 at a duel opponent 20 yd away: Unit::_UpdateAutoRepeatSpell's repeat at the ranged timer - one arrow a shot,
    // MeleeSpellHitResult's RANGED arm (miss or hit, never dodged or parried), the ranged critical; Hunter's Mark's
    // RANGED_ATTACK_POWER_ATTACKER_BONUS raises every shot (MeleeDamageBonusDone).
    {
        Duel d({75,53338},3,LocalResourceType::Mana,false,20.f,true);
        const auto arrows=[&]{uint32_t n=0;for(const auto& s:d.a.inventory)if(s.itemId==kArrow)n+=s.count;return n;};
        if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,75},d.live(),d.msg)){std::cerr<<"Auto Shot refused: "<<d.msg<<"\n";std::abort();}
        CHECK(d.a.rangedAutoSpellId==75&&d.a.rangedTarget==d.v.guid);
        const auto shoot=[&](unsigned want,Tally& r){unsigned n=0;const uint32_t before=arrows();
            for(unsigned k=0;k<40000&&n<want;++k){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());
                for(const auto& e:d.hits(75)) {
                    ++n;CHECK(e.attackType==LocalCombatAttackType::Ranged);
                    switch(e.outcome){case LocalMeleeOutcome::Hit:++r.hit;break;case LocalMeleeOutcome::Critical:++r.crit;break;
                        case LocalMeleeOutcome::Miss:++r.miss;break;case LocalMeleeOutcome::Dodge:++r.dodge;break;case LocalMeleeOutcome::Parry:++r.parry;break;default:break;}
                    if(e.outcome==LocalMeleeOutcome::Hit&&e.effective){++r.damaged;r.total+=e.effective;}
                }}
            CHECK(n==want&&before-arrows()==n&&d.a.rangedAutoSpellId==75);};
        Tally plain;shoot(150,plain);print("Auto Shot",plain);
        CHECK(plain.hit&&plain.miss&&!plain.dodge&&!plain.parry&&plain.damaged);
        d.mustCast(53338);d.drain();
        CHECK(d.a.rangedAutoSpellId==75); // an instant cast leaves Auto Shot running
        Tally marked;shoot(150,marked);
        const double before=double(plain.total)/plain.damaged,after=double(marked.total)/marked.damaged;
        std::cout<<"  Auto Shot average hit: "<<before<<" unmarked, "<<after<<" under Hunter's Mark\n";
        CHECK(after>before+30);
        // Out of range the repeat only waits (CheckCast fails; Auto Shot is not interrupted), and shoots again in range.
        d.a.x=-30.f;
        for(unsigned k=0;k<40;++k){d.g.tick(.25f,d.live());CHECK(d.hits(75).empty());}
        CHECK(d.a.rangedAutoSpellId==75);
        d.a.x=0.f;bool again=false;
        for(unsigned k=0;k<40&&!again;++k){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());again=!d.hits(75).empty();}
        CHECK(again);
        std::cout<<"PASS hunter Auto Shot at a duel opponent: ranged miss / hit / critical, one arrow a shot, Hunter's Mark's bonus\n";
    }
    // Warrior Cleave 47520 queued on the next swing at a duel opponent beside a second one: the next swing's chain from the caster
    // jumps to the nearest attackable character in front (Spell::SearchChainTargets), its own roll and next-swing amount.
    {
        Duel d({47520},1,LocalResourceType::Rage);
        auto w=d.second(1.5f,1.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned mainEvents=0,jumpEvents=0,jumpHits=0;
        for(unsigned k=0;k<60;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,47520},three,d.msg)){std::cerr<<"Cleave refused: "<<d.msg<<"\n";std::abort();}
            bool swung=false;
            for(unsigned s=0;s<60&&!swung;++s){d.a.mana=d.a.maxMana;d.v.health=d.v.maxHealth;w.health=w.maxHealth;d.g.tick(.1f,three);
                for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==47520&&e.source==d.a.guid) {
                    swung=true;if(e.target==d.v.guid)++mainEvents;
                    if(e.target==w.guid){++jumpEvents;if(e.effective)++jumpHits;}
                }}
        }
        std::cout<<"  Cleave: "<<mainEvents<<" at the target, "<<jumpEvents<<" jumps ("<<jumpHits<<" dealt damage)\n";
        CHECK(mainEvents>40&&jumpEvents==mainEvents&&jumpHits>20);
        std::cout<<"PASS warrior Cleave at a duel opponent: the next swing's chain strikes the second character\n";
    }
    // Hunter Multi-Shot 49048 at a duel opponent with a second one 3 yd from it: the RANGED class chain from the target (7.5 yd,
    // the hunter's front arc), each its own ranged roll and weapon roll, one arrow per target.
    {
        Duel d({49048},3,LocalResourceType::Mana,false,20.f,true);
        auto w=d.second(20.f,3.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        const auto arrows=[&]{uint32_t n=0;for(const auto& s:d.a.inventory)if(s.itemId==kArrow)n+=s.count;return n;};
        unsigned mainEvents=0,jumpEvents=0,jumpHits=0;
        for(unsigned k=0;k<40;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.categoryCooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            const uint32_t before=arrows();
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,49048},three,d.msg)){std::cerr<<"Multi-Shot refused: "<<d.msg<<"\n";std::abort();}
            for(unsigned s=0;s<40&&d.a.castingSpellId;++s)d.g.tick(.1f,three);
            unsigned targets=0;
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49048&&e.source==d.a.guid) {
                ++targets;if(e.target==d.v.guid)++mainEvents;
                if(e.target==w.guid){++jumpEvents;if(e.effective)++jumpHits;CHECK(e.attackType==LocalCombatAttackType::Ranged);}
            }
            CHECK(targets==2&&before-arrows()==2);
        }
        std::cout<<"  Multi-Shot: "<<mainEvents<<" at the target, "<<jumpEvents<<" jumps ("<<jumpHits<<" dealt damage)\n";
        CHECK(mainEvents==40&&jumpEvents==40&&jumpHits>20);
        std::cout<<"PASS hunter Multi-Shot at a duel opponent: the chain's jump shoots the second character\n";
    }
    // Warrior Sunder Armor 7386 under Glyph of Sunder Armor 58387 (SPELLMOD_JUMP_TARGETS +1) at a duel opponent with a second one
    // 2 yd from it: the chain from the target's jump carries its own 58567 (spell_warr_glyph_of_sunder_armor, the jump's own roll).
    {
        Duel d({7386,58567,58387},1,LocalResourceType::Rage);
        uint16_t glyph=0;for(const auto& g:glyphs)if(g.spellId==58387)glyph=g.id;
        CHECK(glyph!=0);d.a.glyphs[0]=glyph;
        auto w=d.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        const auto sundered=[&](const LocalRealmPlayer& who){for(const auto& h:who.harmfulAuras)if(h.spellId==58567&&h.casterGuid==d.a.guid&&h.remainingMs)return true;return false;};
        for(unsigned k=0;k<200&&!(sundered(d.v)&&sundered(w));++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,7386},three,d.msg)){std::cerr<<"Sunder Armor refused: "<<d.msg<<"\n";std::abort();}
            d.drain();d.g.tick(.01f,three);d.drain();
        }
        CHECK(sundered(d.v)&&sundered(w));
        std::cout<<"PASS warrior Glyph of Sunder Armor at a duel opponent: the jump sunders the second character\n";
    }
    // Hunter's Mark 53338 is SPELL_ATTR5_LIMIT_N: marking the duel opponent removes the hunter's mark from a creature, marking the
    // creature removes it from the character (Unit::_AddAura's single-cast auras, whichever unit holds them).
    {
        Duel d({53338},3,LocalResourceType::Mana,false,20.f,true);
        auto n=rewardNpc(10);n.health=n.maxHealth=1000000;n.x=15.f;n.level=80;d.g.setRemoteNpcs({n});
        const auto creatureMarked=[&]{for(const auto& m:d.g.npcs())for(const auto& b:m.npcBuffs)if(b.spellId==53338&&b.casterGuid==d.a.guid&&b.remainingMs)return true;return false;};
        const auto characterMarked=[&]{for(const auto& h:d.v.harmfulAuras)if(h.spellId==53338&&h.casterGuid==d.a.guid&&h.remainingMs)return true;return false;};
        const auto mark=[&](uint64_t target){d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.mana=d.a.maxMana;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,target,53338},d.live(),d.msg)){std::cerr<<"Hunter's Mark refused: "<<d.msg<<"\n";std::abort();}
            d.g.tick(.01f,d.live());d.drain();};
        mark(10);CHECK(creatureMarked()&&!characterMarked());
        mark(d.v.guid);CHECK(!creatureMarked()&&characterMarked());
        mark(10);CHECK(creatureMarked()&&!characterMarked());
        std::cout<<"PASS Hunter's Mark keeps one mark across a creature and a duel opponent (SPELL_ATTR5_LIMIT_N)\n";
    }
    // Heart Strike's jump to a second character: that character's own worn items proc on the hit it took (Crest of Retribution's
    // 17495 needs a block, which a spell strike's partial block gives: isSpellBlocked) - its holder casts 17496 at the knight.
    {
        Duel d({55262,17495,17496},6,LocalResourceType::RunicPower);
        auto w=d.second(1.5f,1.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        w.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=kShield;w.inventory.push_back({kShield,1});
        w.statAuras={LocalStatAura{17495,3600000,w.mapId,w.instanceId,w.guid}};
        bool struck=false,blocked=false;
        for(unsigned k=0;k<1500&&!struck;++k) {
            d.a.runeCooldownMs={};d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.categoryCooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;d.a.health=d.a.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,55262},three,d.msg)){std::cerr<<"Heart Strike refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain()) {
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==55262&&e.target==w.guid&&e.blocked)blocked=true;
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==17496&&e.source==w.guid&&e.target==d.a.guid)struck=true;
            }
        }
        std::cout<<"  Heart Strike jump: blocked "<<blocked<<" struck back "<<struck<<"\n";
        CHECK(blocked&&struck);
        std::cout<<"PASS Heart Strike's jump target's own worn item procs on the hit it took\n";
    }
    // A set bonus of a done-hit avoidance HitMask: 37519 (DONE_MELEE_AUTO_ATTACK | DONE_SPELL_MELEE_DMG_CLASS, spell_proc HitMask
    // DODGE | PARRY) casts 37521 for the attacker only when the duel opponent dodged or parried its swing.
    {
        Duel d({37519,37521},1,LocalResourceType::Rage);
        LocalStatAura bonus{37519,3600000,d.a.mapId,d.a.instanceId,d.a.guid};d.a.statAuras={bonus};
        CHECK(d.g.execute(d.a,{LocalAction::Attack,d.v.guid},d.live(),d.msg));
        bool procced=false,hitOnly=false;
        for(unsigned k=0;k<4000&&!procced;++k) {
            d.a.health=d.a.maxHealth;d.v.health=d.v.maxHealth;d.a.mana=0;d.g.tick(.1f,d.live());
            bool avoided=false,proc=false;
            for(const auto& e:d.drain()) {
                if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==d.a.guid&&e.target==d.v.guid) {
                    if(e.outcome==LocalMeleeOutcome::Dodge||e.outcome==LocalMeleeOutcome::Parry)avoided=true;else if(e.effective)hitOnly=true;
                }
                if(e.spell==37521&&e.source==d.a.guid)proc=true;
            }
            if(proc){CHECK(avoided);procced=true;}
        }
        CHECK(procced&&hitOnly);
        std::cout<<"PASS a done-hit DODGE | PARRY HitMask set bonus procs on the duel opponent's avoidance of the attacker's swing only\n";
    }
    // spell_proc HitMask CRITICAL / NORMAL at a duel opponent (SpellMgr::CanSpellTriggerProcOnEvent with DamageInfo's hit mask): Tears
    // of Anguish 58901 (HitMask CRITICAL, DONE melee / ranged, 10 %) gives its holder 58904 on a critical swing only, Aura of Wrath
    // 39442 (HitMask NORMAL, 100 %) gives 39443 on a normal hit only, never on a critical one.
    {
        Duel d({58901,58904,39442,39443},1,LocalResourceType::Rage);
        d.a.statAuras={LocalStatAura{58901,3600000,d.a.mapId,d.a.instanceId,d.a.guid},LocalStatAura{39442,3600000,d.a.mapId,d.a.instanceId,d.a.guid}};
        CHECK(d.g.execute(d.a,{LocalAction::Attack,d.v.guid},d.live(),d.msg));
        unsigned critProcs=0,normalProcs=0,crits=0,normals=0,wrong=0;
        for(unsigned k=0;k<12000&&(critProcs<3||normalProcs<10);++k) {
            d.a.health=d.a.maxHealth;d.v.health=d.v.maxHealth;d.a.mana=0;d.g.tick(.1f,d.live());
            int swing=-1;bool critProc=false,normalProc=false;
            for(const auto& e:d.drain()) {
                if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==d.a.guid&&e.target==d.v.guid)
                    swing=e.outcome==LocalMeleeOutcome::Critical?2:!localOutcomeNullifiesDamage(e.outcome)&&e.effective?1:0;
                if(e.source==d.a.guid&&e.spell==58904&&e.kind==LocalCombatEventKind::SpellCast)critProc=true;
                if(e.source==d.a.guid&&e.spell==39443&&e.kind==LocalCombatEventKind::SpellCast)normalProc=true;
            }
            if(swing==2)++crits;
            if(swing==1)++normals;
            if(critProc){++critProcs;if(swing!=2)++wrong;}
            if(normalProc){++normalProcs;if(swing!=1)++wrong;}
            if(swing==1&&!normalProc)++wrong; // 100 %: every normal hit
        }
        std::cout<<"  hit masks: "<<crits<<" critical swings ("<<critProcs<<" CRITICAL procs), "<<normals<<" normal ("<<normalProcs<<" NORMAL procs), "<<wrong<<" wrong\n";
        CHECK(critProcs>=3&&normalProcs>=10&&!wrong);
        std::cout<<"PASS spell_proc HitMask CRITICAL / NORMAL at a duel opponent: crits told apart from normal hits\n";
    }
    // Hunter Auto Shot 75 at a duel opponent: the attacker's PROC_FLAG_DONE_RANGED_AUTO_ATTACK procs (Aura of Wrath 39442, HitMask
    // NORMAL, gives 39443 on every shot that hit without a critical); the ranged chance-on-hit spells with the melee timers reset at the launch (Glaive of the Defender
    // 23051's Shield Wall 871 of ProcChance 101 - Unit::GetWeaponProcChance - never procs off Auto Shot).
    {
        Duel d({75,39442,39443,871},3,LocalResourceType::Mana,false,20.f,true);
        d.a.inventory={{kGlaive,1},{kArrow,1000}};d.a.equipment[17]=kGlaive;
        d.a.statAuras={LocalStatAura{39442,3600000,d.a.mapId,d.a.instanceId,d.a.guid}};
        d.mustCast(75);
        unsigned shots=0,landed=0,blessed=0,missedBlessed=0,walls=0;
        for(unsigned k=0;k<3000&&shots<200;++k) {
            for(auto& s:d.a.inventory)if(s.itemId==kArrow)s.count=1000;
            d.v.health=d.v.maxHealth;d.a.health=d.a.maxHealth;d.g.tick(.1f,d.live());
            bool shot=false,hit=false,proc=false;
            for(const auto& e:d.drain()) {
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==75&&e.source==d.a.guid&&e.target==d.v.guid){shot=true;hit=!localOutcomeNullifiesDamage(e.outcome)&&e.outcome!=LocalMeleeOutcome::Critical;}
                if(e.source==d.a.guid&&e.spell==39443&&e.kind==LocalCombatEventKind::SpellCast)proc=true;
            }
            shots+=shot;landed+=shot&&hit;blessed+=proc;missedBlessed+=proc&&!hit;
            for(const auto& a:d.a.statAuras)if(a.spellId==871&&a.remainingMs)++walls;
        }
        std::cout<<"  Auto Shot: "<<shots<<" shots, "<<landed<<" landed, "<<blessed<<" DONE_RANGED_AUTO_ATTACK procs, "<<walls<<" Shield Wall ticks\n";
        CHECK(shots>=120&&blessed==landed&&landed>100&&!missedBlessed&&!walls);
        std::cout<<"PASS Auto Shot at a duel opponent: the attacker's done-ranged-auto procs, no reset-timer weapon proc\n";
    }
    // A wand's Shoot 5019 at a duel opponent (a priest's arcane wand): the MAGIC class autorepeat shot - MagicSpellHitResult (miss,
    // never dodged, parried or blocked), the spell critical's +50 %, RANGED_ATTACK; moving interrupts it (_UpdateAutoRepeatSpell).
    {
        Duel d({5019},5,LocalResourceType::Mana,false,20.f);
        d.a.inventory={{kWand,1}};d.a.equipment[17]=kWand;
        d.mustCast(5019);
        unsigned shots=0,hits=0,crits=0,misses=0,avoided=0;uint64_t hitSum=0,critSum=0;
        for(unsigned k=0;k<4000&&shots<400;++k) {
            d.v.health=d.v.maxHealth;d.a.health=d.a.maxHealth;d.a.mana=d.a.maxMana;d.g.tick(.1f,d.live());
            if(!d.a.rangedAutoSpellId)d.mustCast(5019);
            for(const auto& e:d.hits(5019)) {
                ++shots;CHECK(e.attackType==LocalCombatAttackType::Ranged&&e.schoolMask==64u&&!e.blocked);
                if(e.outcome==LocalMeleeOutcome::Critical){++crits;critSum+=e.attempted;}
                else if(e.outcome==LocalMeleeOutcome::Hit){++hits;hitSum+=e.attempted;}
                else if(e.outcome==LocalMeleeOutcome::Miss)++misses;
                else if(e.outcome==LocalMeleeOutcome::Dodge||e.outcome==LocalMeleeOutcome::Parry)++avoided;
            }
        }
        std::cout<<"  wand Shoot: "<<shots<<" shots, hit "<<hits<<" crit "<<crits<<" miss "<<misses<<" (avg hit "<<(hits?hitSum/hits:0)<<", crit "<<(crits?critSum/crits:0)<<")\n";
        CHECK(shots>=300&&hits&&crits&&misses&&!avoided);
        if(hits&&crits)CHECK(double(critSum)/crits>1.3*double(hitSum)/hits&&double(critSum)/crits<1.7*double(hitSum)/hits);
        d.a.x+=1.f;++d.a.positionRevision;d.g.tick(.1f,d.live());
        CHECK(!d.a.rangedAutoSpellId);
        std::cout<<"PASS wand Shoot at a duel opponent: magic hit table, +50 % criticals, interrupted by moving\n";
    }
    // Warrior Revenge 57823 at a duel opponent (Defensive Stance, AURA_STATE_DEFENSE): its SCHOOL_DAMAGE at the character; with
    // Improved Revenge 2 (talent 147, SPELLMOD_JUMP_TARGETS) the chain from the target jumps to a second character 2 yd from it, in
    // front - its own MeleeSpellHitResult and EffectSchoolDMG.
    {
        Duel d({57823,12799},1,LocalResourceType::Rage);
        d.a.formSpellId=71;
        CHECK(!d.cast(57823)); // CasterAuraState DEFENSE
        unsigned plain=0;
        for(unsigned k=0;k<40;++k){d.a.defenseStateMs=5000;d.v.health=d.v.maxHealth;d.mustCast(57823);for(const auto& e:d.hits(57823))if(e.effective)++plain;}
        CHECK(plain>20);
        auto w=d.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        d.a.talents={{147,2}};
        unsigned mainHits=0,jumpEvents=0,jumpHits=0;
        for(unsigned k=0;k<60;++k) {
            d.a.defenseStateMs=5000;d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,57823},three,d.msg)){std::cerr<<"Revenge refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==57823&&e.source==d.a.guid) {
                if(e.target==d.v.guid&&e.effective)++mainHits;
                if(e.target==w.guid){++jumpEvents;if(e.effective)++jumpHits;}
            }
        }
        std::cout<<"  Revenge: "<<plain<<" of 40 alone, "<<mainHits<<" at the target with Improved Revenge, "<<jumpEvents<<" jumps ("<<jumpHits<<" dealt damage)\n";
        CHECK(mainHits>30&&jumpEvents==60&&jumpHits>30);
        std::cout<<"PASS warrior Revenge at a duel opponent, Improved Revenge's jump to a second character\n";
    }
    // Paladin Avenger's Shield 48827 at a duel opponent 10 yd away with a second one 4 yd beyond it: the bouncing RANGED class chain
    // (SPELL_ATTR4_BOUNCY_CHAIN_MISSILES, no arc) - each character its own roll, its own holy damage and the daze (-50 %).
    // Hammer of the Righteous 53595 at a duel opponent beside a second one: the bouncing MELEE class chain, each its own roll.
    {
        Duel d({48827},2,LocalResourceType::Mana,false,10.f);
        d.a.inventory.push_back({kShield,1});d.a.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=kShield;
        auto w=d.second(14.f,0.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned mainHits=0,jumpHits=0,jumpEvents=0;bool dazedMain=false,dazedJump=false;
        for(unsigned k=0;k<40;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.categoryCooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,48827},three,d.msg)){std::cerr<<"Avenger's Shield refused: "<<d.msg<<"\n";std::abort();}
            for(unsigned s=0;s<5;++s)d.g.tick(.1f,three);
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==48827&&e.source==d.a.guid) {
                CHECK(e.attackType==LocalCombatAttackType::Ranged&&e.schoolMask==2u);
                if(e.target==d.v.guid&&e.effective)++mainHits;
                if(e.target==w.guid){++jumpEvents;if(e.effective)++jumpHits;}
            }
            uint8_t slow=0;
            if(snared(d.v,48827,slow)&&slow==50)dazedMain=true;
            if(snared(w,48827,slow)&&slow==50)dazedJump=true;
        }
        std::cout<<"  Avenger's Shield: "<<mainHits<<" at the target, "<<jumpEvents<<" jumps ("<<jumpHits<<" dealt damage)\n";
        CHECK(mainHits>30&&jumpEvents==40&&jumpHits>30&&dazedMain&&dazedJump);
        std::cout<<"PASS paladin Avenger's Shield at a duel opponent: the bouncing chain strikes and dazes the second character\n";
        Duel h({53595},2,LocalResourceType::Mana);
        auto x=h.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> hammer{&h.a,&h.v,&x};
        unsigned hMain=0,hJump=0,hJumpEvents=0;
        for(unsigned k=0;k<60;++k) {
            h.a.mana=h.a.maxMana;h.a.globalCooldownMs=0;h.a.cooldowns.clear();h.a.categoryCooldowns.clear();h.v.health=h.v.maxHealth;x.health=x.maxHealth;
            if(!h.g.execute(h.a,{LocalAction::CastSpell,h.v.guid,53595},hammer,h.msg)){std::cerr<<"Hammer of the Righteous refused: "<<h.msg<<"\n";std::abort();}
            for(unsigned s=0;s<5;++s)h.g.tick(.1f,hammer);
            for(const auto& e:h.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==53595&&e.source==h.a.guid) {
                CHECK(e.attackType==LocalCombatAttackType::Melee);
                if(e.target==h.v.guid&&e.effective)++hMain;
                if(e.target==x.guid){++hJumpEvents;if(e.effective)++hJump;}
            }
        }
        std::cout<<"  Hammer of the Righteous: "<<hMain<<" at the target, "<<hJumpEvents<<" jumps ("<<hJump<<" dealt damage)\n";
        CHECK(hMain>30&&hJumpEvents==60&&hJump>30);
        std::cout<<"PASS paladin Hammer of the Righteous at a duel opponent: the chain strikes the second character\n";
    }
    // Warlock Shadow Cleave 50581 (Metamorphosis 47241) queued on the next swing at a duel opponent beside a second one: the MELEE
    // class shadow SCHOOL_DAMAGE chain from the target (10 yd, the front arc), each its own roll and EffectSchoolDMG.
    {
        Duel d({50581,47241},9,LocalResourceType::Mana);
        d.dagger();d.a.formSpellId=47241;
        auto w=d.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned mainEvents=0,jumpEvents=0,jumpHits=0,mainLanded=0;uint64_t mainSum=0;
        for(unsigned k=0;k<40;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.categoryCooldowns.clear();
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,50581},three,d.msg)){std::cerr<<"Shadow Cleave refused: "<<d.msg<<"\n";std::abort();}
            bool swung=false;
            for(unsigned s=0;s<60&&!swung;++s){d.a.mana=d.a.maxMana;d.v.health=d.v.maxHealth;w.health=w.maxHealth;d.g.tick(.1f,three);
                for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==50581&&e.source==d.a.guid) {
                    swung=true;CHECK(e.schoolMask==32u);
                    if(e.target==d.v.guid){++mainEvents;if(e.effective&&e.outcome==LocalMeleeOutcome::Hit){mainSum+=e.attempted;++mainLanded;}}
                    if(e.target==w.guid){++jumpEvents;if(e.effective)++jumpHits;}
                }}
        }
        std::cout<<"  Shadow Cleave: "<<mainEvents<<" at the target (avg "<<(mainLanded?mainSum/mainLanded:0)<<"), "<<jumpEvents<<" jumps ("<<jumpHits<<" dealt damage)\n";
        CHECK(mainEvents>30&&jumpEvents==mainEvents&&jumpHits>20);
        std::cout<<"PASS warlock Shadow Cleave at a duel opponent: the next swing's chain strikes the second character\n";
    }
    // Druid Swipe (Cat) 62078 at a duel opponent with a second one in front and a third behind: the chain from the caster takes every
    // enemy in front within the 10 yd jump radius (ChainTarget 1000), each its own roll and the full weapon percent; never the one behind.
    {
        Duel d({62078},11,LocalResourceType::Energy);
        d.a.formSpellId=768;
        auto w=d.second(1.5f,1.f);
        LocalRealmPlayer z=rewardPlayer(4);z.classId=1;z.race=2;z.level=80;z.knownSpells={3127};z.resourceType=LocalResourceType::Rage;z.maxMana=100;z.mana=0;
        z.health=z.maxHealth=100000000;z.x=-1.5f;z.orientation=0.f;
        d.g.setDuelPairs({{d.a.guid,d.v.guid},{d.a.guid,w.guid},{d.a.guid,z.guid}});
        const std::vector<LocalRealmPlayer*> four{&d.a,&d.v,&w,&z};
        unsigned mainEvents=0,jumpEvents=0,jumpHits=0,behind=0;
        for(unsigned k=0;k<60;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;z.health=z.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,62078},four,d.msg)){std::cerr<<"Swipe (Cat) refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==62078&&e.source==d.a.guid) {
                if(e.target==d.v.guid)++mainEvents;
                if(e.target==w.guid){++jumpEvents;if(e.effective)++jumpHits;}
                if(e.target==z.guid)++behind;
            }
        }
        std::cout<<"  Swipe (Cat): "<<mainEvents<<" at the target, "<<jumpEvents<<" at the second ("<<jumpHits<<" dealt damage), "<<behind<<" behind\n";
        CHECK(mainEvents==60&&jumpEvents==60&&jumpHits>30&&!behind);
        std::cout<<"PASS druid Swipe (Cat) at a duel opponent: every character in front, never the one behind\n";
    }
    // P4 areas at characters (humanAreaProfile): Warrior Thunder Clap 47502 (Battle Stance) with two duel opponents within 8 yd and a third
    // 20 yd away: each character in the area its own MeleeSpellHitResult (the RANGED class), its damage through
    // CalculateAOEDamageReduction, then the MOD_MELEE_HASTE aura at each one hit (a slower swing); never the one outside.
    const auto viewOf=[](const LocalRealmPlayer& v,uint32_t spell)->const LocalHealingAuraView*{
        for(const auto& h:v.harmfulAuras)if(h.spellId==spell&&h.remainingMs)return &h;
        return nullptr;};
    {
        Duel d({47502},1,LocalResourceType::Rage);d.a.formSpellId=2457;
        auto w=d.second(1.5f,2.f);
        LocalRealmPlayer z=rewardPlayer(4);z.classId=1;z.race=2;z.level=80;z.knownSpells={3127};z.resourceType=LocalResourceType::Rage;z.maxMana=100;
        z.health=z.maxHealth=100000000;z.x=20.f;d.g.setDuelPairs({{d.a.guid,d.v.guid},{d.a.guid,w.guid},{d.a.guid,z.guid}});
        const std::vector<LocalRealmPlayer*> four{&d.a,&d.v,&w,&z};
        const float swingBefore=localMeleeSpeed(d.v,*d.c);
        unsigned atV=0,atW=0,atZ=0,landedV=0;
        for(unsigned k=0;k<30;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,47502},four,d.msg)){std::cerr<<"Thunder Clap refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==47502&&e.source==d.a.guid) {
                if(e.target==d.v.guid){++atV;if(e.effective)++landedV;CHECK(e.attackType==LocalCombatAttackType::Ranged);}
                if(e.target==w.guid)++atW;
                if(e.target==z.guid)++atZ;
            }
        }
        const auto* clap=viewOf(d.v,47502);
        std::cout<<"  Thunder Clap: "<<atV<<" at the first ("<<landedV<<" dealt damage), "<<atW<<" at the second, "<<atZ<<" outside; haste "<<(clap?clap->hastePct:0)
                 <<", swing "<<swingBefore<<" -> "<<localMeleeSpeed(d.v,*d.c)<<"\n";
        CHECK(atV==30&&atW==30&&!atZ&&landedV>15&&clap&&clap->hastePct<0&&viewOf(w,47502)&&!viewOf(z,47502));
        CHECK(localMeleeSpeed(d.v,*d.c)>swingBefore);
        std::cout<<"PASS warrior Thunder Clap at duel opponents: each character in the area struck and slowed, none outside\n";
    }
    // Warrior Demoralizing Shout 47437 (an aura-only MAGIC class area): MOD_ATTACK_POWER at each duel opponent around the warrior.
    {
        Duel d({47437},1,LocalResourceType::Rage);
        auto w=d.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        for(unsigned k=0;k<20&&!(viewOf(d.v,47437)&&viewOf(w,47437));++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();
            if(!d.g.execute(d.a,{LocalAction::CastSpell,0,47437},three,d.msg)){std::cerr<<"Demoralizing Shout refused: "<<d.msg<<"\n";std::abort();}
        }
        const auto* shout=viewOf(d.v,47437);
        std::cout<<"  Demoralizing Shout: attack power "<<(shout?shout->attackPower:0)<<"\n";
        CHECK(shout&&shout->attackPower<0&&viewOf(w,47437)&&viewOf(w,47437)->attackPower==shout->attackPower);
        std::cout<<"PASS warrior Demoralizing Shout at duel opponents: the attack power aura on each character\n";
    }
    // Warrior Whirlwind 1680 (Berserker Stance): EffectWeaponDmg at each character around, its own weapon roll.
    {
        Duel d({1680,44949},1,LocalResourceType::Rage);d.a.formSpellId=2458;
        auto w=d.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned atV=0,atW=0,dealt=0;
        for(unsigned k=0;k<20;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,1680},three,d.msg)){std::cerr<<"Whirlwind refused: "<<d.msg<<"\n";std::abort();}
            for(unsigned s=0;s<4;++s)d.g.tick(.1f,three);
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1680&&e.source==d.a.guid){if(e.target==d.v.guid)++atV;if(e.target==w.guid){++atW;if(e.effective)++dealt;}}
        }
        std::cout<<"  Whirlwind: "<<atV<<" at the first, "<<atW<<" at the second ("<<dealt<<" dealt damage)\n";
        CHECK(atV==20&&atW==20&&dealt>10);
        std::cout<<"PASS warrior Whirlwind at duel opponents: the weapon strike reaches every character around\n";
    }
    // Mage Arcane Explosion 42921: the MAGIC class area, MagicSpellHitResult and the spell critical at each character.
    {
        Duel d({42921},8,LocalResourceType::Mana);
        auto w=d.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned atV=0,atW=0,dealt=0;
        for(unsigned k=0;k<20;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,0,42921},three,d.msg)){std::cerr<<"Arcane Explosion refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==42921&&e.source==d.a.guid){
                if(e.target==d.v.guid){++atV;if(e.effective)++dealt;CHECK(e.attackType==LocalCombatAttackType::Magic);}
                if(e.target==w.guid)++atW;}
        }
        std::cout<<"  Arcane Explosion: "<<atV<<" at the first ("<<dealt<<" dealt damage), "<<atW<<" at the second\n";
        CHECK(atV==20&&atW==20&&dealt>10);
        std::cout<<"PASS mage Arcane Explosion at duel opponents: each character in the area takes its own magic hit\n";
    }
    // Rogue Fan of Knives 51723 with a dagger: the area's weapon strike at each character.
    {
        Duel d({51723,52874},4,LocalResourceType::Energy);d.dagger();
        auto w=d.second(1.5f,2.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned atW=0;
        for(unsigned k=0;k<10;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();w.health=w.maxHealth;d.v.health=d.v.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,0,51723},three,d.msg)){std::cerr<<"Fan of Knives refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==51723&&e.source==d.a.guid&&e.target==w.guid)++atW;
        }
        std::cout<<"  Fan of Knives: "<<atW<<" at the second character\n";
        CHECK(atW==10);
        std::cout<<"PASS rogue Fan of Knives at duel opponents\n";
    }
    // P4 hostile stat auras at a character (humanDebuffSpellProfile): Druid Faerie Fire 770 (armor), Warlock Curse of the Elements
    // 47865 (resistances and damage taken) and Curse of Tongues 11719 (casting speed), Rogue Expose Armor 8647 (a finisher's armor aura).
    {
        Duel d({770},11,LocalResourceType::Mana,false,10.f);
        castUntil(d,770,[&]{return viewOf(d.v,770)!=nullptr;});
        CHECK(viewOf(d.v,770)->armorPercent==-5);
        std::cout<<"  Faerie Fire: armor "<<int(viewOf(d.v,770)->armorPercent)<<" %\n";
        Duel e({47865,11719},9,LocalResourceType::Mana,false,10.f);
        castUntil(e,47865,[&]{return viewOf(e.v,47865)!=nullptr;});
        const auto elements=*viewOf(e.v,47865);
        std::cout<<"  Curse of the Elements: resistance "<<elements.resistance<<" damage taken "<<elements.damageTakenPct<<" %\n";
        CHECK(elements.resistance<0&&elements.damageTakenPct>0&&localPlayerViewModifiers(e.v,4).damageTakenPct==elements.damageTakenPct);
        const float castBefore=localPlayerModCastSpeed(e.v,*e.c);
        castUntil(e,11719,[&]{return viewOf(e.v,11719)!=nullptr;});
        std::cout<<"  Curse of Tongues: cast speed factor "<<castBefore<<" -> "<<localPlayerModCastSpeed(e.v,*e.c)<<"\n";
        CHECK(localPlayerModCastSpeed(e.v,*e.c)>castBefore);
        CHECK(viewOf(e.v,47865)==nullptr); // a warlock's curses: one per caster (Aura::CanStackWith)
        Duel r({8647},4,LocalResourceType::Energy);
        const auto combo=[&]{r.a.comboPoints=5;r.a.comboTarget=r.v.guid;r.a.comboTargetEpoch=0;r.a.comboPositionRevision=r.a.positionRevision;};
        combo();castUntil(r,8647,[&]{const bool held=viewOf(r.v,8647)!=nullptr;combo();return held;});
        std::cout<<"  Expose Armor: armor "<<int(viewOf(r.v,8647)->armorPercent)<<" %, "<<viewOf(r.v,8647)->remainingMs<<" ms\n";
        CHECK(viewOf(r.v,8647)->armorPercent==-20);
        std::cout<<"PASS stat auras at a duel opponent: Faerie Fire, Curse of the Elements, Curse of Tongues, Expose Armor\n";
    }
    // P4 a DoT's stat aura and a leech DoT at a character: Druid Insect Swarm 48468 (MOD_HIT_CHANCE beside its ticks), Priest
    // Devouring Plague 48300 (PERIODIC_LEECH: the priest heals by its ticks).
    {
        Duel d({48468},11,LocalResourceType::Mana,false,10.f);
        castUntil(d,48468,[&]{return viewOf(d.v,48468)!=nullptr;});
        std::cout<<"  Insect Swarm: hit chance "<<int(viewOf(d.v,48468)->hitChancePct)<<" %\n";
        CHECK(viewOf(d.v,48468)->hitChancePct<0);
        Duel p({48300},5,LocalResourceType::Mana,false,10.f);
        castUntil(p,48300,[&]{return viewOf(p.v,48300)!=nullptr;});
        p.a.health=p.a.maxHealth/2;
        unsigned ticks=0,heals=0;
        for(unsigned s=0;s<16;++s){p.v.health=p.v.maxHealth;p.g.tick(.25f,p.live());for(const auto& e:p.drain()){
            if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==48300&&e.target==p.v.guid&&e.effective)++ticks;
            if(e.kind==LocalCombatEventKind::PeriodicHeal&&e.spell==48300&&e.target==p.a.guid&&e.effective)++heals;}}
        std::cout<<"  Devouring Plague: "<<ticks<<" ticks, "<<heals<<" heals of the priest\n";
        CHECK(ticks>=1&&heals==ticks);
        std::cout<<"PASS Insect Swarm / Devouring Plague at a duel opponent\n";
    }
    // P4 missiles at a character (humanMagicRiderProfile): Mage Frostbolt 42842 from 25 yd - the hit and its snare after the travel
    // time (25 yd / 28 yd/s); Fireball 42833's direct hit, then its PERIODIC_DAMAGE ticks.
    {
        Duel d({42842,42833},8,LocalResourceType::Mana,false,25.f);
        bool snaredHit=false,flew=false;
        for(unsigned k=0;k<40&&!snaredHit;++k) {
            d.mustCast(42842);
            for(unsigned s=0;s<40&&d.a.castingSpellId;++s)d.g.tick(.1f,d.live());
            const bool atOnce=!d.hits(42842).empty();
            bool hit=false;
            for(unsigned s=0;s<12&&!hit;++s){d.g.tick(.1f,d.live());for(const auto& e:d.hits(42842))if(e.effective)hit=true;}
            if(hit&&!atOnce)flew=true;
            uint8_t slow=0;snaredHit=hit&&snared(d.v,42842,slow)&&slow>0;
        }
        CHECK(snaredHit&&flew);
        bool ticked=false;
        for(unsigned k=0;k<40&&!ticked;++k) {
            d.mustCast(42833);
            for(unsigned s=0;s<60&&!ticked;++s){d.g.tick(.25f,d.live());for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==42833&&e.target==d.v.guid)ticked=true;}
        }
        CHECK(ticked);
        std::cout<<"PASS mage Frostbolt / Fireball at a duel opponent: the missile lands after its flight, the snare and the DoT with it\n";
    }
    // P4 Shaman Chain Lightning 49271 at a duel opponent with a second one 4 yd from it: the bouncing chain's jump at the second
    // character, its own hit roll and the jump's DamageMultiplier.
    {
        Duel d({49271},7,LocalResourceType::Mana,false,15.f);
        auto w=d.second(15.f,4.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned atV=0,atW=0,nV=0,nW=0;uint64_t sumV=0,sumW=0;
        for(unsigned k=0;k<30;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.castingSpellId=0;d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,49271},three,d.msg)){std::cerr<<"Chain Lightning refused: "<<d.msg<<"\n";std::abort();}
            for(unsigned s=0;s<12&&d.a.castingSpellId;++s)d.g.tick(.25f,three);
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49271&&e.source==d.a.guid) {
                if(e.target==d.v.guid){++atV;if(e.outcome==LocalMeleeOutcome::Hit){sumV+=e.attempted;++nV;}}
                if(e.target==w.guid){++atW;if(e.outcome==LocalMeleeOutcome::Hit){sumW+=e.attempted;++nW;}}
            }
        }
        std::cout<<"  Chain Lightning: "<<atV<<" at the target (avg "<<(nV?sumV/nV:0)<<"), "<<atW<<" jumps (avg "<<(nW?sumW/nW:0)<<")\n";
        CHECK(atV==30&&atW+3>=atV&&nV&&nW&&sumW/nW<sumV/nV); // a missed explicit target leaves no jump (the creature path's early return)
        std::cout<<"PASS shaman Chain Lightning at a duel opponent: the chain jumps to the second character for less\n";
    }
    // P4 a persistent area aura at characters: Paladin Consecration 48819 around the paladin - its PERIODIC_DAMAGE ticks at the duel
    // opponent standing in it (no hit roll), none at one 20 yd away.
    {
        Duel d({48819},2,LocalResourceType::Mana);
        auto w=d.second(20.f,0.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        if(!d.g.execute(d.a,{LocalAction::CastSpell,0,48819},three,d.msg)){std::cerr<<"Consecration refused: "<<d.msg<<"\n";std::abort();}
        unsigned atV=0,atW=0,dealt=0;
        for(unsigned s=0;s<36;++s){d.g.tick(.25f,three);d.v.health=d.v.maxHealth;
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==48819&&e.source==d.a.guid){if(e.target==d.v.guid){++atV;if(e.effective)++dealt;}if(e.target==w.guid)++atW;}}
        std::cout<<"  Consecration: "<<atV<<" ticks at the character inside ("<<dealt<<" dealt damage), "<<atW<<" outside\n";
        CHECK(atV>=7&&dealt>=7&&!atW);
        std::cout<<"PASS paladin Consecration at a duel opponent: the ground's ticks reach the character inside\n";
    }
    // P4 Shaman Purge 8012 at a duel opponent holding Arcane Intellect 42995: EffectDispel takes the character's helpful magic aura;
    // with none left the cast is refused (SPELL_FAILED_NOTHING_TO_DISPEL).
    {
        Duel d({8012,42995},7,LocalResourceType::Mana,false,10.f);
        d.v.statAuras={LocalStatAura{42995,1800000,d.v.mapId,d.v.instanceId,d.v.guid}};
        const auto held=[&]{return std::any_of(d.v.statAuras.begin(),d.v.statAuras.end(),[](const auto& a){return a.spellId==42995&&a.remainingMs;});};
        castUntil(d,8012,[&]{return !held();});
        d.g.tick(.1f,d.live());
        CHECK(!held()&&!d.cast(8012)&&d.msg=="Nothing to dispel");
        std::cout<<"PASS shaman Purge at a duel opponent: the character's Arcane Intellect dispelled, then nothing to dispel\n";
    }
    // P4 Rogue Blade Flurry 13877 with two duel opponents side by side: a Sinister Strike 48638 that dealt damage at the first casts
    // 22482 with its damage at the second character (spell_rog_blade_flurry's SelectNearbyNoTotemTarget).
    {
        Duel d({48638,13877,22482},4,LocalResourceType::Energy);
        auto w=d.second(1.5f,1.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        d.a.statAuras={LocalStatAura{13877,600000,d.a.mapId,d.a.instanceId,d.a.guid}};
        unsigned struck=0,flurry=0;
        for(unsigned k=0;k<30;++k) {
            d.a.mana=d.a.maxMana;d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.v.health=d.v.maxHealth;w.health=w.maxHealth;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,48638},three,d.msg)){std::cerr<<"Sinister Strike refused: "<<d.msg<<"\n";std::abort();}
            for(const auto& e:d.drain()){if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==48638&&e.target==d.v.guid&&e.effective)++struck;
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==22482&&e.target==w.guid&&e.effective)++flurry;}
        }
        std::cout<<"  Blade Flurry: "<<struck<<" Sinister Strikes dealt damage, "<<flurry<<" extra hits at the second character\n";
        CHECK(struck>10&&flurry==struck);
        std::cout<<"PASS rogue Blade Flurry at duel opponents: the strike's damage reaches the character beside\n";
    }
    // P4 channels at a character (humanChannelProfile): Priest Mind Flay 48156 - its snare and the 58381 ticks at the duel opponent
    // while the channel holds it; Mage Arcane Missiles 42846 - its 42845 missiles; the channel ends when the character leaves range.
    {
        Duel d({48156,58381},5,LocalResourceType::Mana,false,10.f);
        bool started=false;
        for(unsigned k=0;k<40&&!started;++k){d.mustCast(48156);started=d.a.castChanneling&&d.a.castingSpellId==48156;}
        CHECK(started);
        uint8_t slow=0;CHECK(snared(d.v,48156,slow)&&slow>0);
        unsigned ticks=0;
        for(unsigned s=0;s<14;++s){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==58381&&e.target==d.v.guid)++ticks;}
        std::cout<<"  Mind Flay: "<<ticks<<" ticks at the character, channeling "<<d.a.castChanneling<<"\n";
        CHECK(ticks>=2&&!d.a.castChanneling&&!snared(d.v,48156,slow));
        Duel m({42846,42845},8,LocalResourceType::Mana,false,10.f);
        m.mustCast(42846);CHECK(m.a.castChanneling);
        unsigned missiles=0;
        for(unsigned s=0;s<6;++s){m.v.health=m.v.maxHealth;m.g.tick(.25f,m.live());for(const auto& e:m.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==42845&&e.target==m.v.guid)++missiles;}
        m.v.x=60.f;m.g.tick(.25f,m.live());
        std::cout<<"  Arcane Missiles: "<<missiles<<" missiles before the character left range, channeling "<<m.a.castChanneling<<"\n";
        CHECK(missiles>=1&&!m.a.castChanneling);
        // Warlock Drain Life 47857: the PERIODIC_LEECH at the character heals the warlock.
        Duel w({47857},9,LocalResourceType::Mana,false,10.f);
        bool draining=false;
        for(unsigned k=0;k<40&&!draining;++k){w.mustCast(47857);draining=w.a.castChanneling;}
        w.a.health=w.a.maxHealth/2;
        unsigned leeched=0,healed=0;
        for(unsigned s=0;s<24;++s){w.v.health=w.v.maxHealth;w.g.tick(.25f,w.live());for(const auto& e:w.drain()){
            if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==47857&&e.target==w.v.guid&&e.effective)++leeched;
            if(e.kind==LocalCombatEventKind::PeriodicHeal&&e.spell==47857&&e.target==w.a.guid&&e.effective)++healed;}}
        std::cout<<"  Drain Life: "<<leeched<<" ticks at the character, "<<healed<<" heals of the warlock\n";
        CHECK(draining&&leeched>=3&&healed==leeched);
        std::cout<<"PASS Mind Flay / Arcane Missiles / Drain Life at a duel opponent: the channel's children at the character, its end out of range\n";
    }
    // P4 interrupts, taunts and threat alone at a character (humanSpellHitOnlyProfile): Mage Counterspell 2139 and Death Knight Mind
    // Freeze 47528 at a casting duel opponent - EffectInterruptCast stops the cast and locks its school; Paladin Hand of Reckoning
    // 62124 - the MOD_TAUNT aura held (no threat list), EffectTaunt's 67485 damage only while the character's victim is not the
    // paladin; Rogue Feint 48658 - a spell hit of no effect (EffectThreat: no threat list); Warrior Mocking Blow 694 - its weapon
    // strike and the MOD_TAUNT aura.
    {
        Duel d({2139,133},8,LocalResourceType::Mana,false,10.f);
        bool locked=false;
        for(unsigned k=0;k<100&&!locked;++k) {
            d.v.castingSpellId=133;d.v.castRemainingMs=3000;d.v.castChanneling=false;d.v.schoolLockouts.clear();
            d.mustCast(2139);d.drain();
            locked=!d.v.castingSpellId&&std::any_of(d.v.schoolLockouts.begin(),d.v.schoolLockouts.end(),[](const auto& l){return (l.schoolMask&4u)&&l.remainingMs;});
        }
        CHECK(locked);
        d.v.castingSpellId=0;d.v.schoolLockouts.clear();
        unsigned hits=0;for(unsigned k=0;k<5;++k){d.mustCast(2139);for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellHit&&e.spell==2139&&e.target==d.v.guid)++hits;}
        CHECK(hits>=4&&d.v.schoolLockouts.empty()); // a character not casting: the hit, no lockout
        Duel m({47528,133},6,LocalResourceType::RunicPower);
        bool frozen=false;
        for(unsigned k=0;k<100&&!frozen;++k) {
            m.v.castingSpellId=133;m.v.castRemainingMs=3000;m.v.castChanneling=false;m.v.schoolLockouts.clear();
            m.a.runeCooldownMs={};m.mustCast(47528);m.drain();frozen=!m.v.castingSpellId&&!m.v.schoolLockouts.empty();
        }
        CHECK(frozen);
        std::cout<<"PASS Counterspell / Mind Freeze at a casting duel opponent: interrupted, the fire school locked\n";
        Duel p({62124,67485},2,LocalResourceType::Mana,false,10.f);
        castUntil(p,62124,[&]{return viewOf(p.v,62124)!=nullptr;});
        CHECK(viewOf(p.v,62124)&&viewOf(p.v,62124)->remainingMs<=3000&&!viewOf(p.v,62124)->controlKind);
        for(unsigned s=0;s<16;++s)p.g.tick(.25f,p.live());CHECK(!viewOf(p.v,62124));
        unsigned damaged=0,attacking=0;
        for(unsigned k=0;k<20;++k){p.v.attackTarget=0;p.mustCast(62124);for(const auto& e:p.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==67485&&e.target==p.v.guid)++damaged;}
        for(unsigned k=0;k<20;++k){p.v.attackTarget=p.a.guid;p.mustCast(62124);for(const auto& e:p.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==67485)++attacking;}
        std::cout<<"  Hand of Reckoning: 67485 "<<damaged<<" / 20 while the character attacks another, "<<attacking<<" while it attacks the paladin\n";
        CHECK(damaged>=15&&!attacking);
        Duel f({48658},4,LocalResourceType::Energy);
        unsigned feinted=0;const auto health=f.v.health;
        for(unsigned k=0;k<20;++k){f.mustCast(48658);for(const auto& e:f.drain())if(e.kind==LocalCombatEventKind::SpellHit&&e.spell==48658&&e.target==f.v.guid&&!localOutcomeNullifiesDamage(e.outcome))++feinted;}
        CHECK(feinted>=10&&f.v.health==health);
        Duel b({694},1,LocalResourceType::Rage);b.a.formSpellId=2457; // Battle Stance
        bool mocked=false;
        for(unsigned k=0;k<100&&!mocked;++k){b.v.health=b.v.maxHealth;b.mustCast(694);mocked=!b.hits(694).empty()&&viewOf(b.v,694);}
        CHECK(mocked);
        std::cout<<"PASS Hand of Reckoning / Feint / Mocking Blow at a duel opponent: the taunt aura held, 67485 off-target only, Feint a plain hit\n";
    }
    // P4 mixed controls at a character: Druid Entangling Roots 53308 (MOD_ROOT and its PERIODIC_DAMAGE on one aura: the character
    // rooted, the ticks), Warlock Death Coil 47860 (the shadow damage, the warlock healed by the HEALTH_LEECH, the horror's MOD_FEAR),
    // Rogue Kidney Shot 408 (rank 1: 1 s a combo point).
    {
        Duel d({53308},11,LocalResourceType::Mana,false,10.f);
        for(unsigned k=0;k<40&&!viewOf(d.v,53308);++k){d.mustCast(53308);for(unsigned s=0;s<8&&d.a.castingSpellId;++s)d.g.tick(.25f,d.live());d.drain();}
        CHECK(viewOf(d.v,53308)!=nullptr);
        CHECK((localPlayerControl(d.v,d.g.content())&2u)!=0);
        unsigned ticks=0;
        for(unsigned s=0;s<40;++s){d.g.tick(.25f,d.live());for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==53308&&e.target==d.v.guid)++ticks;}
        std::cout<<"  Entangling Roots: rooted, "<<ticks<<" ticks in 10 s\n";
        CHECK(ticks>=2);
        Duel w({47860},9,LocalResourceType::Mana,false,10.f);
        bool coiled=false,healed=false;
        for(unsigned k=0;k<60&&!(coiled&&healed);++k) {
            w.a.health=w.a.maxHealth/2;w.mustCast(47860);
            for(unsigned s=0;s<10;++s){w.g.tick(.1f,w.live());for(const auto& e:w.drain()){
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==47860&&e.target==w.v.guid&&e.effective)coiled=true;
                if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==47860&&e.target==w.a.guid&&e.effective)healed=true;}}
        }
        CHECK(coiled&&healed&&viewOf(w.v,47860)&&viewOf(w.v,47860)->controlKind==3);
        Duel r({408},4,LocalResourceType::Energy);
        bool stunned=false;
        for(unsigned k=0;k<100&&!stunned;++k){r.a.comboTarget=r.v.guid;r.a.comboTargetEpoch=0;r.a.comboPositionRevision=r.a.positionRevision;r.a.comboPoints=5;
            r.mustCast(408);r.drain();stunned=(localPlayerControl(r.v,r.g.content())&1u)!=0;}
        CHECK(stunned&&viewOf(r.v,408)&&viewOf(r.v,408)->remainingMs==5000);
        std::cout<<"PASS Entangling Roots / Death Coil / Kidney Shot (rank 1) at a duel opponent\n";
    }
    // P4 Warlock Curse of Agony 47864 at a character: spell_warl_curse_of_agony's ramp - the first four ticks half the later ones.
    {
        Duel d({47864},9,LocalResourceType::Mana,false,10.f);
        castUntil(d,47864,[&]{return viewOf(d.v,47864)!=nullptr;});
        std::vector<uint32_t> ticks;
        for(unsigned s=0;s<100;++s){d.v.health=d.v.maxHealth;d.g.tick(.25f,d.live());for(const auto& e:d.drain())
            if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==47864&&e.target==d.v.guid&&e.outcome==LocalMeleeOutcome::Hit)ticks.push_back(e.attempted);}
        std::cout<<"  Curse of Agony:";for(auto t:ticks)std::cout<<' '<<t;std::cout<<'\n';
        CHECK(ticks.size()>=10&&ticks[0]*2<=ticks[5]+2&&ticks[9]>ticks[5]);
        std::cout<<"PASS Curse of Agony at a duel opponent: the ticks ramp\n";
    }
    // P4 areas at characters: Mage Blast Wave 42945 and Shaman Thunderstorm 59159 knock the duel opponent back (Spell::EffectKnockBack,
    // not a rooted one); Priest Holy Nova 48078; Warlock Shadowflame 61290's cone and spell_warl_shadowflame's 61291 ticks; Death
    // Knight Blood Boil 49941 more at a diseased character (Icy Touch 49909's Frost Fever).
    {
        Duel d({42945},8,LocalResourceType::Mana,false,5.f);
        const auto seq=d.v.knockbackSequence;
        castUntil(d,42945,[&]{return d.v.knockbackSequence!=seq;});
        CHECK(viewOf(d.v,42945)&&d.v.knockbackSpeedXY>0.f&&d.v.knockbackCos>0.9f); // away from the mage (east)
        Duel t({59159},7,LocalResourceType::Mana,false,5.f);
        const auto tseq=t.v.knockbackSequence;
        castUntil(t,59159,[&]{return t.v.knockbackSequence!=tseq;});
        Duel n({48078,48076},5,LocalResourceType::Mana,false,5.f);
        castUntil(n,48078,[&]{return n.v.health<n.v.maxHealth;});
        Duel s({61290,61291},9,LocalResourceType::Mana,false,5.f);
        castUntil(s,61290,[&]{return viewOf(s.v,61291)!=nullptr;});
        unsigned burns=0;
        for(unsigned k=0;k<40;++k){s.v.health=s.v.maxHealth;s.g.tick(.25f,s.live());for(const auto& e:s.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==61291&&e.target==s.v.guid)++burns;}
        CHECK(burns>=3);
        Duel b({49941,49909,55095},6,LocalResourceType::RunicPower,false,5.f);
        uint64_t plain=0,diseased=0;unsigned np=0,nd=0;
        for(unsigned k=0;k<30;++k){b.v.health=b.v.maxHealth;b.a.runeCooldownMs={};b.a.mana=0;b.mustCast(49941);
            for(const auto& e:b.hits(49941))if(e.outcome==LocalMeleeOutcome::Hit){plain+=e.attempted;++np;}}
        CHECK(np&&b.a.mana>0); // spell_dk_blood_boil's runic power for a character alone hit
        castUntil(b,49909,[&]{return viewOf(b.v,55095)!=nullptr;});
        for(unsigned k=0;k<30&&viewOf(b.v,55095);++k){b.v.health=b.v.maxHealth;b.a.runeCooldownMs={};b.mustCast(49941);
            for(const auto& e:b.hits(49941))if(e.outcome==LocalMeleeOutcome::Hit){diseased+=e.attempted;++nd;}}
        std::cout<<"  Blood Boil: avg "<<(np?plain/np:0)<<" plain, "<<(nd?diseased/nd:0)<<" at the diseased character\n";
        CHECK(nd&&diseased/nd>plain/np);
        std::cout<<"PASS Blast Wave / Thunderstorm knock back, Holy Nova, Shadowflame's DoT, Blood Boil at duel opponents\n";
    }
    // P4 Death Knight Scourge Strike 55271 at a character holding the knight's Frost Fever 55095: spell_dk_scourge_strike's 70890
    // shadow damage per disease, none without one; Hunter Scatter Shot 19503 (its disorient at the character); Priest Mind Soothe 453
    // (MOD_DETECT_RANGE held inert on the humanoid character).
    {
        Duel d({55271,70890,49909,55095},6,LocalResourceType::RunicPower);
        unsigned bare=0;
        for(unsigned k=0;k<10;++k){d.v.health=d.v.maxHealth;d.a.runeCooldownMs={};d.mustCast(55271);for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==70890)++bare;}
        castUntil(d,49909,[&]{return viewOf(d.v,55095)!=nullptr;});
        unsigned extra=0;
        for(unsigned k=0;k<20&&viewOf(d.v,55095);++k){d.v.health=d.v.maxHealth;d.a.runeCooldownMs={};d.mustCast(55271);
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==70890&&e.target==d.v.guid&&e.effective)++extra;}
        std::cout<<"  Scourge Strike: 70890 "<<bare<<" times without a disease, "<<extra<<" with Frost Fever\n";
        CHECK(!bare&&extra>=5);
        Duel h({19503},3,LocalResourceType::Mana,false,15.f,true);
        castUntil(h,19503,[&]{return viewOf(h.v,19503)!=nullptr;});
        CHECK(viewOf(h.v,19503)->controlKind==4);
        Duel m({453},5,LocalResourceType::Mana,false,10.f);
        castUntil(m,453,[&]{return viewOf(m.v,453)!=nullptr;});
        CHECK(!viewOf(m.v,453)->controlKind);
        std::cout<<"PASS Scourge Strike's disease damage, Scatter Shot, Mind Soothe at a duel opponent\n";
    }
    // P4 disarms at a character: Warrior Disarm 676 (Defensive Stance: MOD_DISARM and MOD_DISARM_RANGED), Rogue Dismantle 51722 (the
    // three hands) - Unit::CanUseAttackType false for the hand, so a spell needing a weapon there finds none
    // (HasItemFitToSpellRequirements' GetUseableItemByPos) and the disarmed main hand parries nothing.
    {
        Duel d({676,47486},1,LocalResourceType::Rage);d.a.formSpellId=71;
        CHECK(localSpellEquipmentReady(d.v,*d.c,*find(47486)));
        castUntil(d,676,[&]{return viewOf(d.v,676)!=nullptr;});
        const auto* disarm=viewOf(d.v,676);
        CHECK(disarm&&disarm->disarmed&&!disarm->disarmedOffHand&&disarm->disarmedRanged);
        CHECK(localPlayerDisarmed(d.v)&&localPlayerDisarmedRanged(d.v)&&!localSpellEquipmentReady(d.v,*d.c,*find(47486))&&localMeleeStats(d.v,*d.c).parry==0);
        Duel r({51722},4,LocalResourceType::Energy);
        castUntil(r,51722,[&]{return viewOf(r.v,51722)!=nullptr;});
        const auto* dismantle=viewOf(r.v,51722);
        CHECK(dismantle&&dismantle->disarmed&&dismantle->disarmedOffHand&&dismantle->disarmedRanged&&localPlayerDisarmedOffHand(r.v));
        for(unsigned s=0;s<48;++s)r.g.tick(.25f,r.live());
        CHECK(!viewOf(r.v,51722)&&!localPlayerDisarmed(r.v)&&localSpellEquipmentReady(r.v,*r.c,*find(47486)));
        std::cout<<"PASS Disarm / Dismantle at a duel opponent: main hand, off hand and ranged disarmed, weapon spells refused\n";
    }
    // P4 Priest Psychic Horror 64044: the horror (MOD_STUN) and its TRIGGER_SPELL 64058's disarms at the character it hit.
    {
        Duel d({64044,64058},5,LocalResourceType::Mana,false,10.f);
        castUntil(d,64044,[&]{return viewOf(d.v,64044)!=nullptr;});
        CHECK(viewOf(d.v,64044)->controlKind==1); // MOD_STUN of mechanic horror
        const auto* horror=viewOf(d.v,64058);
        CHECK(horror&&horror->disarmed&&horror->disarmedRanged);
        std::cout<<"PASS Psychic Horror at a duel opponent: horrified and disarmed (64058)\n";
    }
    // P4 Rogue Hemorrhage 48660: its strike, then MOD_DAMAGE_TAKEN (+physical) on the character with ten charges - each landed hit of
    // the aura's ProcFlags the character takes spends one (Sinister Strike 48638 here), the tenth ends it.
    {
        Duel d({48660,48638},4,LocalResourceType::Energy);
        castUntil(d,48660,[&]{return viewOf(d.v,48660)!=nullptr;});
        CHECK(viewOf(d.v,48660)->damageTakenFlat>0&&(viewOf(d.v,48660)->schoolMask&1u));
        unsigned landed=0;
        for(unsigned k=0;k<60&&viewOf(d.v,48660);++k) {
            d.v.health=d.v.maxHealth;d.mustCast(48638);
            for(const auto& e:d.hits(48638))if(!localOutcomeNullifiesDamage(e.outcome))++landed;
        }
        std::cout<<"  Hemorrhage: ended after "<<landed<<" landed Sinister Strikes\n";
        CHECK(landed==10&&!viewOf(d.v,48660));
        std::cout<<"PASS Hemorrhage at a duel opponent: the bonus held for ten landed hits\n";
    }
    // P4 Warrior Shattering Throw 64382 at a character under Divine Shield 642: 64380 (spell_linked_spell) removes the
    // MECHANIC_IMMUNE_SHIELD aura, whatever 64382's own hit result.
    {
        Duel d({64382,642},1,LocalResourceType::Rage,false,10.f);d.a.formSpellId=2457; // Battle Stance
        d.v.statAuras.push_back({642,12000,d.v.mapId,d.v.instanceId,d.v.guid});
        d.mustCast(64382);for(unsigned s=0;s<12&&d.a.castingSpellId;++s)d.g.tick(.25f,d.live());
        bool shielded=false;for(const auto& a:d.v.statAuras)if(a.spellId==642&&a.remainingMs)shielded=true;
        CHECK(!shielded);
        std::cout<<"PASS Shattering Throw at a duel opponent: Divine Shield removed\n";
    }
    // P4 Death Knight Mark of Blood 49005 on a character: each damaging swing of the marked character heals its victim (the knight)
    // through 61607 - 4 % of the victim's maximum health - and spends one of the 20 charges.
    {
        Duel d({49005},6,LocalResourceType::RunicPower,false,1.5f);
        castUntil(d,49005,[&]{return viewOf(d.v,49005)!=nullptr;});
        d.a.health=d.a.maxHealth/2;d.v.attackTarget=d.a.guid;
        unsigned heals=0;uint32_t healed=0;
        for(unsigned s=0;s<80;++s){d.g.tick(.25f,d.live());for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==61607&&e.target==d.a.guid){++heals;healed=e.attempted;}}
        std::cout<<"  Mark of Blood: "<<heals<<" heals of "<<healed<<"\n";
        CHECK(heals>=3&&healed>=d.a.maxHealth*4/100*9/10);
        std::cout<<"PASS Mark of Blood on a duel opponent: its swings heal the knight\n";
    }
    // P4 Death Knight Chains of Ice 45524: the slow at the character lifts by 10 every second (spell_dk_chains_of_ice_aura).
    {
        Duel d({45524,55095},6,LocalResourceType::RunicPower,false,10.f);
        castUntil(d,45524,[&]{return viewOf(d.v,45524)!=nullptr;});
        CHECK(viewOf(d.v,55095)!=nullptr); // spell_dk_chains_of_ice's Frost Fever
        const unsigned first=viewOf(d.v,45524)->slowPercent;
        for(unsigned s=0;s<8;++s)d.g.tick(.25f,d.live());
        const unsigned later=viewOf(d.v,45524)?viewOf(d.v,45524)->slowPercent:0;
        std::cout<<"  Chains of Ice: "<<first<<" % then "<<later<<" % two seconds later\n";
        CHECK(first>=90&&later+15<=first&&later+25>=first);
        std::cout<<"PASS Chains of Ice at a duel opponent: the slow decays\n";
    }
    // P4 Warlock Haunt 48181 at a character: its MOD_DAMAGE_FROM_CASTER and, when the aura goes, 48210 heals the warlock with the hit's
    // damage (spell_warl_haunt / spell_warl_haunt_aura).
    {
        Duel d({48181},9,LocalResourceType::Mana,false,10.f);
        for(unsigned k=0;k<40&&!viewOf(d.v,48181);++k){d.mustCast(48181);for(unsigned s=0;s<16;++s)d.g.tick(.25f,d.live());d.drain();}
        CHECK(viewOf(d.v,48181)!=nullptr);
        d.a.health=d.a.maxHealth/2;unsigned heal=0;
        for(unsigned s=0;s<60;++s){d.g.tick(.25f,d.live());for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==48210&&e.target==d.a.guid)heal+=e.attempted;}
        std::cout<<"  Haunt: healed "<<heal<<" at the aura's end\n";
        CHECK(!viewOf(d.v,48181)&&heal>0);
        std::cout<<"PASS Haunt at a duel opponent: the warlock healed as the aura ends\n";
    }
    // P4 Warlock Drain Soul 47855 at a character: its channel's PERIODIC_DAMAGE, four times as much at a character at 25 % health.
    {
        const auto firstTick=[&](uint32_t pct){
            Duel d({47855},9,LocalResourceType::Mana,false,10.f);uint32_t amount=0;
            for(unsigned k=0;k<40&&!amount;++k) {
                d.v.health=uint32_t(uint64_t(d.v.maxHealth)*pct/100);d.mustCast(47855);
                for(unsigned s=0;s<16&&!amount;++s){d.g.tick(.25f,d.live());for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==47855&&e.outcome==LocalMeleeOutcome::Hit&&!amount)amount=e.attempted;}
                d.a.castingSpellId=0;d.a.castChanneling=false;
            }
            return amount;};
        const auto full=firstTick(100),low=firstTick(20);
        std::cout<<"  Drain Soul: tick "<<full<<" at full health, "<<low<<" at 20 %\n";
        CHECK(full&&low>=full*3);
        std::cout<<"PASS Drain Soul at a duel opponent: its ticks x4 under 25 % health\n";
    }
    // P4 Hunter Chimera Shot 53209 at a character holding the hunter's Serpent Sting 49001: the sting refreshed and 53353's damage.
    {
        Duel d({49001,53209,53353,53359},3,LocalResourceType::Mana,false,15.f,true);
        castUntil(d,49001,[&]{return viewOf(d.v,49001)!=nullptr;});
        for(unsigned s=0;s<16;++s)d.g.tick(.25f,d.live());d.drain();
        const auto before=viewOf(d.v,49001)?viewOf(d.v,49001)->remainingMs:0;
        unsigned serpent=0;
        for(unsigned k=0;k<40&&!serpent&&viewOf(d.v,49001);++k){d.mustCast(53209);for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==53353&&e.target==d.v.guid)++serpent;}
        CHECK(serpent&&viewOf(d.v,49001)&&viewOf(d.v,49001)->remainingMs>before);
        std::cout<<"PASS Chimera Shot at a duel opponent: Serpent Sting refreshed, 53353 dealt\n";
    }
    // P4 Mage Improved Counterspell 12598 (spell_proc -11255): Counterspell's hit casts 55021's silence at the character and at a creature.
    {
        Duel d({2139,12598,55021},8,LocalResourceType::Mana,false,10.f);d.a.talents={{88,2}};
        castUntil(d,2139,[&]{return viewOf(d.v,55021)!=nullptr;});
        CHECK(viewOf(d.v,55021)->controlKind==5);
        Duel m({2139,12598,55021},8,LocalResourceType::Mana,false,10.f);m.a.talents={{88,2}};
        auto n=rewardNpc(10);n.health=n.maxHealth=1000000;n.x=10.f;n.level=80;n.orientation=3.14159265f;m.g.setRemoteNpcs({n});
        bool silenced=false;
        for(unsigned k=0;k<40&&!silenced;++k) {
            m.a.globalCooldownMs=0;m.a.cooldowns.clear();m.a.mana=m.a.maxMana;
            if(!m.g.execute(m.a,{LocalAction::CastSpell,10,2139},m.live(),m.msg)){std::cerr<<"Counterspell at the creature refused: "<<m.msg<<"\n";std::abort();}
            m.drain();for(const auto& c:m.g.npcs().front().controls)if(c.spellId==55021)silenced=true;
        }
        CHECK(silenced);
        std::cout<<"PASS Improved Counterspell: the silence at a duel opponent and at a creature\n";
    }
    // P4 Shaman Hex 51514 at a character: MOD_PACIFY_SILENCE - silenced and pacified, free to move.
    {
        Duel d({51514},7,LocalResourceType::Mana,false,10.f);
        for(unsigned k=0;k<20&&!viewOf(d.v,51514);++k){d.mustCast(51514);for(unsigned s=0;s<8&&d.a.castingSpellId;++s)d.g.tick(.25f,d.live());d.drain();} // its cast time
        CHECK(viewOf(d.v,51514)!=nullptr);
        if(viewOf(d.v,51514))
        CHECK(viewOf(d.v,51514)->controlKind==5&&localPlayerViewSpellEffects(d.v,*d.c).pacify==2&&!localPlayerMovementHeld(d.v));
        std::cout<<"PASS Hex at a duel opponent: pacified and silenced\n";
    }
    // P4 Priest Mind Sear 48045 at a character with a second one 4 yd from it: the channel's 49821 hits the second, never the target.
    {
        Duel d({48045,49821},5,LocalResourceType::Mana,false,10.f);
        auto w=d.second(14.f,0.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        unsigned atV=0,atW=0;
        for(unsigned k=0;k<20&&!atW;++k) {
            d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.mana=d.a.maxMana;d.a.castingSpellId=0;d.a.castChanneling=false;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,48045},three,d.msg)){std::cerr<<"Mind Sear refused: "<<d.msg<<"\n";std::abort();}
            for(unsigned s=0;s<24;++s){d.g.tick(.25f,three);for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49821){if(e.target==d.v.guid)++atV;if(e.target==w.guid)++atW;}}
        }
        std::cout<<"  Mind Sear: "<<atW<<" hits at the second character, "<<atV<<" at the target\n";
        CHECK(atW>0&&!atV);
        std::cout<<"PASS Mind Sear at a duel opponent: its area around the target\n";
    }
    // P4 Warlock Seed of Corruption 47836 on a character: the hits it takes spend the buffer, then 47834 strikes the characters around
    // its place - the holder and a second one 4 yd away.
    {
        Duel d({47836,47834,47809},9,LocalResourceType::Mana,false,10.f);
        auto w=d.second(14.f,0.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        const auto cast=[&](uint32_t id){d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.mana=d.a.maxMana;d.a.castingSpellId=0;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,id},three,d.msg)){std::cerr<<"cast "<<id<<" refused: "<<d.msg<<"\n";std::abort();}
            for(unsigned s=0;s<16&&d.a.castingSpellId;++s)d.g.tick(.25f,three);};
        for(unsigned k=0;k<20&&!viewOf(d.v,47836);++k){cast(47836);for(unsigned s=0;s<4;++s)d.g.tick(.25f,three);d.drain();}
        CHECK(viewOf(d.v,47836)!=nullptr);
        unsigned atV=0,atW=0;
        for(unsigned k=0;k<12&&!atW;++k) {
            cast(47809);for(unsigned s=0;s<8;++s)d.g.tick(.25f,three);
            for(const auto& e:d.drain())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==47834){if(e.target==d.v.guid)++atV;if(e.target==w.guid)++atW;}
        }
        std::cout<<"  Seed of Corruption: detonation at the holder "<<atV<<", at the second "<<atW<<"\n";
        CHECK(atW&&atV&&!viewOf(d.v,47836));
        std::cout<<"PASS Seed of Corruption on a duel opponent: the detonation around it\n";
    }
    // P4 Warrior Intimidating Shout 5246 at a character with a second one 3 yd from the warrior: 20511's cower (MOD_STUN) at the target,
    // the fear at the second, never the fear at the target (FilterTargets).
    {
        Duel d({5246,20511},1,LocalResourceType::Rage);
        auto w=d.second(0.f,3.f);const std::vector<LocalRealmPlayer*> three{&d.a,&d.v,&w};
        for(unsigned k=0;k<40&&!(viewOf(d.v,20511)&&viewOf(w,5246));++k) {
            d.a.globalCooldownMs=0;d.a.cooldowns.clear();d.a.mana=d.a.maxMana;
            if(!d.g.execute(d.a,{LocalAction::CastSpell,d.v.guid,5246},three,d.msg)){std::cerr<<"Intimidating Shout refused: "<<d.msg<<"\n";std::abort();}
            d.drain();
        }
        CHECK(viewOf(d.v,20511)&&viewOf(d.v,20511)->controlKind==1&&!viewOf(d.v,5246)&&viewOf(w,5246)&&viewOf(w,5246)->controlKind==3);
        std::cout<<"PASS Intimidating Shout at a duel opponent: the target cowers, the one beside the warrior flees\n";
    }
    assert(!failedChecks);
    std::cout<<"ALL PVP HUMAN MELEE SPELL TESTS PASSED\n";
}
