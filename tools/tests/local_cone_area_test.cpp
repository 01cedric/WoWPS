// 3.74 Spell::SelectImplicitConeTargets for a character's spell (Cone of Cold,
// Shadowflame: TARGET_UNIT_CONE_ENEMY_104 - the creatures within the caster's
// boundary radius or in its 104 degree front arc, within the radius, the
// creature's size and the caster's GetLeewayBonusRadius); the hostile auras of
// an area on every unit it hit - Cone of Cold's MOD_DECREASE_SPEED, Holy
// Wrath's MOD_STUN with each target's own diminishing returns and its
// TargetCreatureType (undead and demons); spell_warl_shadowflame's triggered
// periodic damage at every unit the cone hit; SPELL_ATTR0_CU_BINARY_SPELL of
// every character spell (SpellMgr::LoadSpellInfoCustomAttributes).
#include "local_group_rewards_fixture.hpp"
#include "game/local_party.hpp"
#include "game/local_spell_bonus.hpp"
#include "game/local_spell_critical.hpp"
#include "game/local_spell_import.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace wowee;

namespace {
constexpr uint32_t kConeOfCold[]={120,8492,10159,10160,10161,27087,42930,42931};
constexpr uint32_t kHolyWrath[]={2812,10318,27139,48816,48817};
// Creature entries of the reference's creature_template by type: 3 Flesh
// Eater (undead), 49 Lesser Succubus (demon), 30 Forest Spider (beast).
constexpr uint32_t kUndead=3,kDemon=49,kBeast=30;
struct Place {float x,y;uint32_t entry=50;};
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);
    std::vector<LocalRealmNpc> npcs;std::string message;uint64_t seen=0;
    Fixture(const std::vector<const LocalSpellDefinition*>& spells,uint8_t classId,const std::vector<Place>& places,uint8_t npcLevel=80) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        for(const auto entry:{kUndead,kBeast,kDemon}){auto copy=c->npcs[0];copy.id=entry;c->npcs.push_back(copy);}
        std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto* d:spells){c->spells.push_back(*d);p.knownSpells.push_back(d->id);}
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=classId;p.level=80;p.health=1000;p.maxHealth=1000000;p.mana=p.maxMana=1000000;p.orientation=0;
        uint64_t guid=10;
        for(const auto& at:places){auto n=rewardNpc(guid++);n.entry=at.entry;n.health=n.maxHealth=10000000;n.level=npcLevel;
            n.x=n.homeX=at.x;n.y=n.homeY=at.y;n.attackTimer=1000;npcs.push_back(n);}
        game.setRemoteNpcs(npcs);
        game.tick(.01f,players());
    }
    std::vector<LocalRealmPlayer*> players(){return {&p};}
    bool cast(uint32_t id,uint64_t target=0){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;p.health=p.maxHealth;
        return game.execute(p,{LocalAction::CastSpell,target,id},players(),message);}
    std::vector<LocalCombatEvent> events(){std::vector<LocalCombatEvent> r;for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);if(!r.empty())seen=r.back().sequence;return r;}
    // LocalGameplay::tick advances at most 0.25 s a call.
    void advance(float seconds){for(float left=seconds;left>0;left-=.25f)game.tick(.25f,players());}
    const LocalRealmNpc& npc(uint64_t guid){for(const auto& n:game.npcs())if(n.guid==guid)return n;std::abort();}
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
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id){const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}return d;};

    // --- decoder -------------------------------------------------------------
    for(const auto id:kConeOfCold) {
        const auto* d=admitted(id);
        assert(d->areaKind==1&&d->areaConeDegrees==104.f&&d->areaRadius==10.f&&d->areaLeeway&&d->snarePercent==50&&d->areaSnareSlot==0);
        assert(d->damage&&d->durationMs==8000&&!d->controlProfile&&d->sourceBinary&&d->schoolMask==16);
    }
    for(const auto id:kHolyWrath) {
        const auto* d=admitted(id);
        assert(d->areaKind==1&&!d->areaConeDegrees&&d->areaRadius==10.f&&d->areaLeeway&&d->controlProfile==1&&d->controlEffectSlot==1);
        assert(d->damage&&d->durationMs==3000&&d->targetCreatureType==0x24&&!d->snarePercent&&!d->sourceBinary);
    }
    for(const auto& [id,child]:{std::pair{47897u,47960u},std::pair{61290u,61291u}}) {
        const auto* d=admitted(id);
        assert(d->areaKind==1&&d->areaConeDegrees==104.f&&d->areaHitTriggerSpell==child&&!d->sourceBinary&&d->schoolMask==32);
        const auto* dot=admitted(child);
        assert(dot->triggeredOnly&&localHasPeriodicDamage(*dot)&&dot->periodicIntervalMs==2000&&dot->durationMs==8000&&dot->schoolMask==4&&dot->sourceAlwaysHit);
    }
    // Piercing Howl (warrior talent): the same snare on the enemies around the caster.
    {const auto* d=admitted(12323);assert(d->areaKind==1&&!d->areaConeDegrees&&d->areaLeeway&&d->snarePercent==50&&d->areaSnareSlot==0&&!d->damage&&d->durationMs==6000);}
    // The binary attribute of the reference's generic rule: Frost Shock (a
    // snare of -50) and Earth Shock (a MOD_MELEE_HASTE) are binary; Frostbolt
    // is its named exception, Arcane Explosion and Holy Nova's damage have no
    // other effect, Insect Swarm's MOD_HIT_CHANCE makes it binary.
    assert(admitted(49236)->sourceBinary&&admitted(49231)->sourceBinary&&!admitted(42842)->sourceBinary);
    assert(!admitted(42921)->sourceBinary&&!admitted(48078)->sourceBinary);
    {const auto* swarm=find(48468);assert(!swarm||!swarm->unsupportedReason.empty()||swarm->sourceBinary);}
    // Still refused: Dragon's Breath's disorient (3.75 admits Blast Wave with
    // its KNOCK_BACK). 3.97 admits Frost Nova's breakable root.
    for(const auto id:{31661u,42950u}){const auto* d=find(id);assert(!d||!d->unsupportedReason.empty());}
    for(const auto id:{122u,42917u}){const auto* d=admitted(id);assert(d->controlProfile==4&&d->controlBreakable&&d->areaKind==1);}
    std::cout<<"PASS decoder: 8 Cone of Cold ranks (104 degree cone, 10 yd, 50 % snare, binary), 5 Holy Wrath ranks "
               "(10 yd, stun on undead and demons), 2 Shadowflame ranks with their periodic children, Piercing Howl; the binary rule\n";

    // --- Cone of Cold: the cone, its reach and its snare ----------------------------
    {
        const auto* cone=find(42931);
        // Guids 10.. in order: in front; at 45 degrees; at 54.5 degrees (beyond
        // the 52 degree half-arc); 1 yd behind (inside the 2 yd boundary
        // radius); 4 yd behind; 12.9 yd ahead (10 + 0.389 + 2.66 = 13.049) and
        // 13.2 yd ahead.
        Fixture f({cone},8,{{5.f,0.f},{5.f,5.f},{5.f,7.f},{-1.f,0.f},{-4.f,0.f},{12.9f,0.f},{13.2f,0.f}});
        std::map<uint64_t,unsigned> hits,misses;unsigned snared=0;
        for(unsigned cast=0;cast<200;++cast) {
            if(!f.cast(42931)){std::cerr<<"cast "<<cast<<": "<<f.message<<"\n";std::abort();}
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==42931) {
                // CU_BINARY_SPELL: never a partial resist.
                assert(!e.resisted||e.outcome==LocalMeleeOutcome::Resist);
                if(localOutcomeNullifiesDamage(e.outcome))++misses[e.target];else ++hits[e.target];
                const auto& n=f.npc(e.target);
                const bool slowed=std::any_of(n.snares.begin(),n.snares.end(),[&](const auto& s){
                    return s.spellId==42931&&s.casterGuid==1&&s.percent==50&&s.remainingMs==8000;});
                if(!localOutcomeNullifiesDamage(e.outcome)){assert(slowed);++snared;}
            }
            // The snares expire before the next cast reads them.
            f.advance(9.f);
            for(const uint64_t guid:{10ull,11ull,13ull,15ull})assert(f.npc(guid).snares.empty());
        }
        const std::set<uint64_t> reached={10,11,13,15};
        for(const auto& [guid,count]:hits)assert(reached.count(guid));
        for(const auto& [guid,count]:misses)assert(reached.count(guid));
        for(const auto guid:reached)assert(hits[guid]);
        std::cout<<"PASS Cone of Cold: "<<snared<<" hits, each slowing its creature by 50 % for 8 s, on the four creatures "
                   "in the 104 degree arc (or inside the boundary radius behind) within 13.049 yd; none at 54.5 degrees, 4 yd behind or 13.2 yd\n";
    }
    // --- CU_BINARY_SPELL: no partial resist, where a non-binary spell has one ----------
    {
        // Three levels above the caster, Unit::GetEffectiveResistChance adds 15
        // resistance for a spell that is not binary (none for a binary one).
        const auto* cone=find(42931);const auto* explosion=find(42921);
        Fixture f({cone,explosion},8,{{4.f,0.f}},83);
        unsigned partialCone=0,partialExplosion=0;
        for(unsigned cast=0;cast<150;++cast) {
            assert(f.cast(42931));assert(f.cast(42921));
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.resisted&&e.outcome!=LocalMeleeOutcome::Resist)
                ++(e.spell==42931?partialCone:partialExplosion);
            f.advance(9.f);
        }
        assert(!partialCone&&partialExplosion);
        std::cout<<"PASS binary: Cone of Cold is never partially resisted by a level 83 creature; Arcane Explosion was "
                 <<partialExplosion<<" times in 150 casts\n";
    }
    // --- Holy Wrath: undead and demons only, each with its own diminishing returns ---
    {
        const auto* wrath=find(48817);
        Fixture f({wrath},2,{{3.f,0.f,kUndead},{0.f,3.f,kDemon},{-3.f,0.f,kBeast},{0.f,-3.f,50}});
        const auto stun=[&](uint64_t guid)->uint32_t{for(const auto& a:f.npc(guid).controls)
            if(a.spellId==48817&&a.kind==uint8_t(LocalNpcControlKind::Stun))return a.remainingMs;return 0;};
        std::set<uint64_t> damaged;
        // Each creature's own record: its stuns last 3 s, 1.5 s, 0.75 s, then
        // it is immune while the damage still lands (Spell::DoSpellHitOnUnit:
        // another effect than the aura). A miss leaves its record as it was.
        const uint32_t expected[]={3000,1500,750,0};
        std::map<uint64_t,unsigned> level;
        for(unsigned cast=0;cast<40&&(level[10]<4||level[11]<4);++cast) {
            assert(f.cast(48817));
            std::set<uint64_t> hit;
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==48817) {
                damaged.insert(e.target);if(!localOutcomeNullifiesDamage(e.outcome))hit.insert(e.target);
            }
            for(const uint64_t guid:{10ull,11ull})if(hit.count(guid)&&level[guid]<4) {
                const uint32_t want=expected[level[guid]];++level[guid];
                assert(stun(guid)==want);
            }
            f.advance(3.1f);
            for(const uint64_t guid:{10ull,11ull})assert(!stun(guid));
        }
        assert(level[10]==4&&level[11]==4);
        // The beast never; the fixture's own entry 50, which the reference's
        // creature_template does not type (0), passes SpellInfo::
        // CheckTargetCreatureType as the reference's `!creatureType` does.
        assert(damaged.count(10)&&damaged.count(11)&&!damaged.count(12)&&damaged.count(13));
        std::cout<<"PASS Holy Wrath: the undead and the demon take the damage and a stun of 3 s, 1.5 s, 0.75 s, then none "
                   "(diminished to immune, the damage still landing); the beast is never a target\n";
    }
    // --- Shadowflame: the cone's damage, then 61291 at every unit it hit -------------
    {
        const auto* flame=find(61290);const auto* dot=find(61291);
        Fixture f({flame,dot},9,{{4.f,0.f},{4.f,-3.f},{-6.f,0.f}});
        unsigned landed=0;
        for(unsigned cast=0;cast<20&&landed<2;++cast) {
            assert(f.cast(61290));
            std::set<uint64_t> hit;
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==61290&&!localOutcomeNullifiesDamage(e.outcome))hit.insert(e.target);
            assert(!hit.count(12));
            f.game.tick(0,f.players());
            landed=0;
            for(const uint64_t guid:{10ull,11ull}) {
                const auto& n=f.npc(guid);
                const bool burning=std::any_of(n.damageAuras.begin(),n.damageAuras.end(),[](const auto& a){return a.spellId==61291&&a.casterGuid==1&&a.remainingMs;});
                if(hit.count(guid))assert(burning);
                landed+=burning;
            }
            assert(std::none_of(f.npc(12).damageAuras.begin(),f.npc(12).damageAuras.end(),[](const auto& a){return a.spellId==61291;}));
        }
        assert(landed==2);
        // The periodic child ticks fire damage every 2 s.
        unsigned ticks=0;
        for(unsigned k=0;k<36;++k){f.game.tick(.25f,f.players());
            for(const auto& e:f.events())if(e.spell==61291&&e.kind==LocalCombatEventKind::PeriodicDamage)++ticks;}
        assert(ticks>=4);
        std::cout<<"PASS Shadowflame: the cone's shadow damage, then 61291's fire damage over time on each creature it hit ("
                 <<ticks<<" ticks), none on the one behind\n";
    }
    std::cout<<"ALL CONE AND AREA AURA TESTS PASSED\n";
}
