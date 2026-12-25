// 3.41 a character's next-swing attacks (Spell::IsNextMeleeSwingSpell):
// Heroic Strike, Maul and Raptor Strike decoded from the player's own
// Spell.dbc, queued as CURRENT_MELEE_SPELL and cast by the next main-hand
// swing (Unit::AttackerStateUpdate), with the SPELL_FAILED_NO_POWER fallback
// to a regular swing and the interruptions of Unit::Attack / AttackStop /
// Unit::SetCurrentCastSpell.
#include "local_group_rewards_fixture.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;

namespace {
struct Rank { uint32_t id, bonus; };
// SPELL_EFFECT_WEAPON_DAMAGE base points + 1 (a one-sided die) of every rank.
constexpr Rank kHeroicStrike[]={{78,11},{284,21},{285,32},{1608,44},{11564,60},{11565,93},{11566,136},{11567,178},
    {25286,201},{29707,234},{30324,317},{47449,432},{47450,495}};
constexpr Rank kMaul[]={{6807,18},{6808,27},{6809,37},{8972,64},{9745,103},{9880,145},{9881,192},{26996,290},{48479,472},{48480,578}};
constexpr Rank kRaptorStrike[]={{2973,5},{14260,11},{14261,21},{14262,34},{14263,50},{14264,80},{14265,110},{14266,140},
    {27014,170},{48995,275},{48996,335}};
constexpr uint32_t kHeroicStrikeTop=47450,kMaulTop=48480,kCastTimeFixture=900010;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);LocalRealmNpc n=rewardNpc(),other=rewardNpc(11);std::string message;
    uint64_t seen=0;
    explicit Fixture(const std::vector<LocalSpellDefinition>& decoded) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        LocalItemDefinition weapon;weapon.id=25;weapon.inventoryType=21;weapon.name="Worn Shortsword";weapon.stack=1;c->items.push_back(weapon);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& d:decoded)c->spells.push_back(d);
        // A generic cast-time spell: Unit::SetCurrentCastSpell interrupts the
        // queued melee spell when it starts.
        LocalSpellDefinition slow;slow.id=kCastTimeFixture;slow.name="Cast time fixture";slow.damage=10;slow.range=100;
        slow.castTimeMs=1500;slow.resourceType=1;c->spells.push_back(slow);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=1;p.level=80;p.resourceType=LocalResourceType::Rage;p.mana=p.maxMana=100;
        p.health=p.maxHealth=10000;p.inventory={{25,1}};p.equipment[15]=25;
        p.knownSpells={1,kHeroicStrikeTop,kCastTimeFixture};
        for(auto* npc:{&n,&other}){npc->health=npc->maxHealth=10000000;npc->level=80;npc->x=npc->homeX=1;npc->attackTimer=1000;}
        other.y=other.homeY=1;
        game.setRemoteNpcs({n,other});
        advance(10); // the swing timers take the equipped weapon's period once
    }
    bool run(LocalAction action,uint64_t target,uint32_t id=0) {return game.execute(p,{action,target,id},{&p},message);}
    void advance(unsigned ms) {while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    std::vector<LocalCombatEvent> events() {
        std::vector<LocalCombatEvent> result;for(const auto& e:game.combatEvents())if(e.sequence>seen)result.push_back(e);
        if(!result.empty())seen=result.back().sequence;return result;
    }
    void rest() {p.attackTimer=0;p.offHandTimer=0;} // the main hand's turn
};
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","SpellRuneCost","SpellRadius"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    // A character's definition; a creature's copy of the same row (npcOnly) is
    // the creature decoder's business.
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    // --- the decoder: every rank of the three reviewed chains -------------------
    unsigned admitted=0;
    const auto check=[&](const Rank& rank,uint32_t family) {
        const auto* d=find(rank.id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<"rank "<<rank.id<<" refused: "<<(d?d->unsupportedReason:"absent")<<'\n';std::abort();}
        assert(d->nextSwing&&d->weaponDamage&&!d->normalizedWeapon&&!d->comboProfile&&!d->meleeSpecialProfile);
        assert(d->damage==rank.bonus&&d->damageMax==rank.bonus&&d->directEffectSlot==0&&d->schoolMask==1);
        assert(d->sourceDamageClass==2&&!d->globalCooldownMs&&!d->castTimeMs&&d->spellFamily==family);
        ++admitted;
    };
    for(const auto& r:kHeroicStrike){check(r,4);const auto* d=find(r.id);assert(d->requiredItemClass==2&&d->requiredItemSubclasses==173555&&d->resourceType==1&&d->mana==15);}
    for(const auto& r:kMaul){check(r,7);const auto* d=find(r.id);assert(d->requiredItemClass<0&&d->requiredForms==0x90u&&d->resourceType==1&&d->mana==15);}
    for(const auto& r:kRaptorStrike){check(r,9);const auto* d=find(r.id);assert(d->requiredItemClass==2&&d->requiredItemSubclasses==173555&&d->resourceType==0);}
    assert(admitted==34);
    // Cleave's two chain targets are admitted since 3.43 (local_revenge_cleave);
    // 4.55 Rune Strike is the reviewed two-effect profile: its fixed weapon
    // effect followed by 150 % weapon damage, with the no-active-defense flag.
    for(const auto id:{845u,7369u,11608u,11609u,20569u,25231u,47519u,47520u}) {
        const auto* d=find(id);assert(d&&d->unsupportedReason.empty()&&d->nextSwing&&d->chainFromCaster);
    }
    {const auto* d=find(56815u);assert(d&&d->unsupportedReason.empty()&&d->nextSwing&&d->weaponDamage&&d->weaponPercent==150&&d->nextSwingAttackPowerPct==15&&
        d->resourceType==6&&d->mana==20&&d->sourceNoActiveDefense&&!d->globalCooldownMs);}
    std::cout<<"PASS decoder: "<<admitted<<" single-effect next-swing ranks (13 Heroic Strike, 10 Maul, 11 Raptor Strike), Cleave and Rune Strike's 150% two-effect profile\n";

    std::vector<LocalSpellDefinition> decoded{*find(kHeroicStrikeTop),*find(kMaulTop)};
    // --- queue: CURRENT_MELEE_SPELL, nothing paid, no global cooldown ------------
    {
        Fixture f(decoded);f.p.globalCooldownMs=1000;
        if(!f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop)){std::cerr<<f.message<<'\n';std::abort();}
        assert(f.message=="Heroic Strike on the next swing"&&f.p.nextSwingSpellId==kHeroicStrikeTop&&f.p.nextSwingTarget==f.n.guid);
        assert(f.p.attackTarget==f.n.guid&&f.p.mana==100&&f.p.globalCooldownMs==1000&&f.p.cooldowns.empty());
        for(const auto& e:f.events())assert(e.spell!=kHeroicStrikeTop);
        // A second press replaces the queued attack with itself.
        assert(f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop)&&f.p.nextSwingSpellId==kHeroicStrikeTop);
        std::cout<<"PASS queue: CURRENT_MELEE_SPELL, attack started, no power or global cooldown taken\n";
    }
    // --- the swing casts it ------------------------------------------------------
    {
        Fixture f(decoded);unsigned landed=0,avoided=0,criticals=0,blocks=0;
        for(unsigned iteration=0;iteration<400;++iteration) {
            f.p.mana=100;f.p.globalCooldownMs=700;
            assert(f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop));
            f.events();f.rest();
            const auto weapon=localWeaponAmounts(f.p,*f.c,false,false,true);
            const auto low=uint32_t(weapon.primaryLow),high=uint32_t(weapon.primaryHigh);
            const auto bonus=uint32_t(float(495)*weapon.totalPct);
            f.advance(10);
            assert(!f.p.nextSwingSpellId&&!f.p.nextSwingTarget&&f.p.globalCooldownMs==690);
            unsigned casts=0,damage=0,white=0;
            for(const auto& e:f.events()) {
                if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==kHeroicStrikeTop){++casts;assert(e.attackType==LocalCombatAttackType::Melee);}
                if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==f.p.guid&&!e.offHand)++white;
                if(e.kind!=LocalCombatEventKind::SpellDamage||e.spell!=kHeroicStrikeTop)continue;
                ++damage;assert(e.attackType==LocalCombatAttackType::Melee&&e.target==f.n.guid);
                if(localMeleeAvoided(e.outcome)){++avoided;assert(f.p.mana>=97&&f.p.mana<=100);continue;}
                ++landed;assert(f.p.mana==85);
                const bool critical=e.outcome==LocalMeleeOutcome::Critical;if(critical)++criticals;if(e.blocked)++blocks;
                const auto raw=e.attempted/(critical?2u:1u);
                if(raw<low+bonus||raw>high+bonus){std::cerr<<"raw "<<raw<<" outside "<<low+bonus<<".."<<high+bonus<<'\n';std::abort();}
            }
            assert(casts==1&&damage==1&&white==0);
        }
        assert(landed&&avoided&&criticals);
        std::cout<<"PASS swing: "<<landed<<" landed ("<<criticals<<" critical, "<<blocks<<" partly blocked), "<<avoided
                 <<" avoided; weapon roll + fixed bonus x TOTAL_PCT, 15 rage, no white main-hand swing, global cooldown untouched\n";
    }
    // --- SPELL_FAILED_NO_POWER at the swing: a regular melee attack instead -------
    {
        Fixture f(decoded);unsigned white=0;
        for(unsigned iteration=0;iteration<16;++iteration) {
            f.p.mana=100;assert(f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop));
            f.p.mana=5;f.events();f.rest();f.advance(10);
            assert(!f.p.nextSwingSpellId);
            for(const auto& e:f.events()) {
                assert(e.spell!=kHeroicStrikeTop);
                if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==f.p.guid&&!e.offHand)++white;
            }
        }
        assert(white==16);
        std::cout<<"PASS no power at the swing: 16 regular swings, the queued attack dropped\n";
    }
    // --- queueing: CheckRange before CheckPower -----------------------------------
    {
        Fixture f(decoded);f.p.mana=5;
        assert(!f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop)&&f.message=="Not enough resource"&&!f.p.nextSwingSpellId);
        // Out of reach the queue holds even without rage (SPELL_FAILED_OUT_OF_RANGE only).
        f.n.x=f.n.homeX=30;f.game.setRemoteNpcs({f.n,f.other});
        if(!f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop)){std::cerr<<f.message<<'\n';std::abort();}
        assert(f.p.nextSwingSpellId==kHeroicStrikeTop);
        std::cout<<"PASS queue checks: in reach without rage refused, out of reach queued\n";
    }
    // --- interruptions --------------------------------------------------------------
    {
        Fixture f(decoded);
        assert(f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop));
        assert(f.run(LocalAction::Attack,f.n.guid)&&f.p.nextSwingSpellId==kHeroicStrikeTop); // the same victim keeps it
        assert(f.run(LocalAction::Attack,f.other.guid)&&!f.p.nextSwingSpellId);                // Unit::Attack on another victim
        assert(f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop)&&f.p.attackTarget==f.n.guid);
        assert(f.run(LocalAction::StopAttack,0)&&!f.p.nextSwingSpellId&&!f.p.attackTarget);     // Unit::AttackStop
        f.p.mana=100;assert(f.run(LocalAction::CastSpell,f.n.guid,kHeroicStrikeTop));
        f.p.globalCooldownMs=0;
        if(!f.run(LocalAction::CastSpell,f.n.guid,kCastTimeFixture)){std::cerr<<f.message<<'\n';std::abort();}
        assert(f.p.castingSpellId==kCastTimeFixture&&!f.p.nextSwingSpellId);                   // a cast time interrupts it
        std::cout<<"PASS interruptions: another victim, attack stop and a cast-time spell drop the queued attack\n";
    }
    // --- Maul needs its forms ---------------------------------------------------------
    {
        Fixture f(decoded);f.p.classId=11;f.p.knownSpells.push_back(kMaulTop);
        assert(!f.run(LocalAction::CastSpell,f.n.guid,kMaulTop)&&f.message=="This spell cannot be used in the current form or stance");
        std::cout<<"PASS Maul outside Bear Form refused\n";
    }
    // --- the dual-wield penalty (Unit::MeleeSpellMissChance) -------------------------
    {
        LocalRealmPlayer p;p.level=80;LocalRealmNpc n=rewardNpc();n.level=80;n.x=1;
        LocalMeleeStats s;s.offHand=true;
        assert(localRollPlayerMelee(p,n,s,false,600,9999,true)==LocalMeleeOutcome::Miss);
        assert(localRollPlayerMelee(p,n,s,false,600,9999,true,{},true)!=LocalMeleeOutcome::Miss);
        assert(localRollPlayerMelee(p,n,s,false,499,9999,true,{},true)==LocalMeleeOutcome::Miss);
        std::cout<<"PASS dual-wield penalty: none for a white swing while a next-swing attack is queued\n";
    }
    std::cout<<"ALL NEXT-SWING TESTS PASSED\n";
}
