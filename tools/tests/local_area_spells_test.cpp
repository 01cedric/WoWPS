// 3.45 Spell::SelectImplicitAreaTargets for a character's spell: the enemies
// around the caster (Arcane Explosion, Swipe (Bear), Holy Nova) with each
// target's own hit result and critical, the 10-target damage split and
// MaxAffectedTargets; the caster's party around it (Holy Nova's linked heal,
// spell_linked_spell SPELL_LINK_CAST) and the explicit ally's party around it
// (Prayer of Healing).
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
constexpr uint32_t kArcaneExplosion[]={1449,8437,8438,8439,10201,10202,27080,27082,42920,42921};
constexpr uint32_t kSwipe[]={779,780,769,9754,9908,26997,48561,48562};
constexpr std::pair<uint32_t,uint32_t> kHolyNova[]={{15237,23455},{15430,23458},{15431,23459},{27799,27803},{27800,27804},
                                                   {27801,27805},{25331,25329},{48077,48075},{48078,48076}};
constexpr uint32_t kPrayerOfHealing[]={596,996,10960,10961,25316,25308,48072};
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1),ally=rewardPlayer(2),stranger=rewardPlayer(3);
    std::vector<LocalRealmNpc> npcs;std::string message;uint64_t seen=0;
    Fixture(const std::vector<const LocalSpellDefinition*>& spells,uint8_t classId,const std::vector<std::pair<float,float>>& places) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        for(const auto* d:spells){c->spells.push_back(*d);p.knownSpells.push_back(d->id);}
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        for(auto* q:{&p,&ally,&stranger}){q->classId=classId;q->level=80;q->health=1000;q->maxHealth=1000000;}
        p.mana=p.maxMana=1000000;p.orientation=0;
        ally.x=5;stranger.x=4;
        uint64_t guid=10;
        for(const auto& [x,y]:places){auto n=rewardNpc(guid++);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=x;n.y=n.homeY=y;n.attackTimer=1000;npcs.push_back(n);}
        game.setRemoteNpcs(npcs);
        assert(game.setPartyMembership({LocalParty{1,{1,2}}}));
        game.tick(.01f,players());
    }
    std::vector<LocalRealmPlayer*> players(){return {&p,&ally,&stranger};}
    bool cast(uint32_t id,uint64_t target=0){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,target,id},players(),message);}
    std::vector<LocalCombatEvent> events(){std::vector<LocalCombatEvent> r;for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);if(!r.empty())seen=r.back().sequence;return r;}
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
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id){const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}return d;};
    for(const auto id:kArcaneExplosion){const auto* d=admitted(id);assert(d->areaKind==1&&d->areaRadius==10.f&&d->sourceDamageClass==1&&!d->maxAffectedTargets);}
    for(const auto id:kSwipe){const auto* d=admitted(id);assert(d->areaKind==1&&d->areaRadius==8.f&&d->sourceDamageClass==2&&d->requiredForms==0x90);}
    for(const auto& [id,heal]:kHolyNova) {
        const auto* d=admitted(id);assert(d->areaKind==1&&d->areaRadius==10.f&&d->linkedCastSpell==heal);
        const auto* h=admitted(heal);
        assert(h->areaKind==2&&h->areaRadius==10.f&&h->heal&&h->triggeredOnly&&h->healingSelfOnly);
    }
    for(const auto id:kPrayerOfHealing){const auto* d=admitted(id);assert(d->areaKind==3&&d->areaRadius==30.f&&d->heal&&d->castTimeMs==3000);}
    // 3.67 Blood Boil: spell_dk_blood_boil's 65658 energize after the first hit.
    {const auto* d=find(48721);assert(d?d->unsupportedReason.empty()&&d->areaKind==1&&d->afterHitRunicPower==10:true);}
    std::cout<<"PASS decoder: 10 Arcane Explosion, 8 Swipe (Bear), 9 Holy Nova ranks with their linked heals, 7 Prayer of Healing ranks; Blood Boil with its script's energize\n";

    // --- the enemies around the caster, each its own roll -----------------------------
    {
        const auto* ae=find(42921);
        // Two in range - the second at 12.9 yd, inside 10 yd plus the fixture
        // creature's combat reach (DEFAULT_WORLD_OBJECT_SIZE, 0.389) plus the
        // running caster's GetLeewayBonusRadius (2.66, 3.74) - and one at
        // 13.2 yd beyond it.
        Fixture f({ae},8,{{3.f,0.f},{12.9f,0.f},{13.2f,0.f}});
        std::map<uint64_t,unsigned> hits,misses;
        for(unsigned cast=0;cast<300;++cast) {
            assert(f.cast(42921));
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==42921) {
                if(localOutcomeNullifiesDamage(e.outcome))++misses[e.target];else ++hits[e.target];
            }
        }
        assert(hits[10]&&hits[11]&&!hits[12]&&!misses[12]&&misses[10]+misses[11]);
        std::cout<<"PASS Arcane Explosion: "<<hits[10]+hits[11]<<" hits and "<<misses[10]+misses[11]
                 <<" misses or resists on the two creatures within 10 yd plus their combat reach and the caster's leeway, none on the one beyond\n";
    }
    {
        // More than ten targets share the damage (Spell::HandleLaunchPhase).
        const auto* ae=find(42921);
        std::vector<std::pair<float,float>> twelve;for(int i=0;i<12;++i)twelve.push_back({2.f+.3f*float(i),float(i%3)});
        Fixture f({ae},8,twelve);
        uint32_t full=0;{Fixture one({ae},8,{{2.f,0.f}});
            for(unsigned k=0;k<50&&!full;++k){assert(one.cast(42921));for(const auto& e:one.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.outcome==LocalMeleeOutcome::Hit)full=e.attempted;}}
        assert(full);
        bool checked=false;
        for(unsigned k=0;k<20&&!checked;++k){assert(f.cast(42921));
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.outcome==LocalMeleeOutcome::Hit){assert(e.attempted==full*10/12);checked=true;}}
        assert(checked);
        std::cout<<"PASS twelve targets: each takes "<<full*10/12<<" of "<<full<<" (x 10 / 12)\n";
    }
    {
        const auto* swipe=find(48562);
        Fixture f({swipe},11,{{2.f,0.f},{-3.f,1.f},{12.f,0.f}});
        f.p.formSpellId=9634;f.p.resourceType=LocalResourceType::Rage;f.p.maxMana=1000;
        const auto ap=localMeleeStats(f.p,*f.c).attackPower;
        const uint32_t amount=108+uint32_t(.063f*ap);
        std::set<LocalMeleeOutcome> outcomes;unsigned hitsA=0,hitsB=0,far=0;
        for(unsigned cast=0;cast<300;++cast) {
            if(!f.cast(48562)){std::cerr<<f.message<<"\n";std::abort();}
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==48562) {
                outcomes.insert(e.outcome);
                if(e.target==12)++far;
                if(e.outcome==LocalMeleeOutcome::Hit){assert(e.attempted==amount);(e.target==10?hitsA:hitsB)++;}
                if(e.outcome==LocalMeleeOutcome::Critical)assert(e.attempted==amount*2);
            }
        }
        assert(hitsA&&hitsB&&!far&&outcomes.count(LocalMeleeOutcome::Critical));
        assert(outcomes.count(LocalMeleeOutcome::Dodge)||outcomes.count(LocalMeleeOutcome::Miss));
        f.p.formSpellId=0;assert(!f.cast(48562));
        std::cout<<"PASS Swipe (Bear): "<<amount<<" (108 + 0.063 x "<<ap<<" AP) on both creatures within 8 yd - in front and behind - "
                 <<"each with its own melee roll; Dire Bear Form required\n";
    }
    // --- Holy Nova: damage around the caster, then the linked party heal ----------------
    {
        const auto* nova=find(48078);const auto* heal=find(48076);
        Fixture f({nova,heal},5,{{3.f,0.f},{20.f,0.f}});
        f.ally.x=8;f.stranger.x=4; // the ally in the party within 10 yd, the stranger outside the party
        const uint32_t amount=localSpellAmountWithBonus(f.p,*f.c,*heal,(heal->heal+heal->healMax)/2,false,true);
        unsigned damage=0,healedCaster=0,healedAlly=0,healedStranger=0;
        for(unsigned cast=0;cast<40;++cast) {
            f.p.health=f.ally.health=f.stranger.health=1000;
            assert(f.cast(48078));
            for(const auto& e:f.events()) {
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==48078){assert(e.target==10);++damage;}
                if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==48076) {
                    assert(e.attempted==amount||e.attempted==localMagicCriticalAmount(amount));
                    if(e.target==1)++healedCaster;if(e.target==2)++healedAlly;if(e.target==3)++healedStranger;
                }
            }
        }
        assert(damage==40&&healedCaster==40&&healedAlly==40&&!healedStranger);
        // 3.74 CASTER_AREA_PARTY: 10 yd, the ally's size (a character's combat
        // reach, 1.5) and the caster's leeway (2.66) - 14.16 yd.
        f.ally.x=14.f;f.cast(48078);
        {bool reached=false;for(const auto& e:f.events())reached=reached||(e.kind==LocalCombatEventKind::DirectHeal&&e.target==2);assert(reached);}
        f.ally.x=14.3f;f.cast(48078);
        for(const auto& e:f.events())assert(!(e.kind==LocalCombatEventKind::DirectHeal&&e.target==2));
        std::cout<<"PASS Holy Nova: the creature within 10 yd takes the damage roll, then 48076 heals the caster and its party "
                   "within 10 yd (plus the ally's size and the caster's leeway, 14.16 yd) for "<<amount<<" - never a player outside the party or beyond\n";
    }
    // --- Prayer of Healing: the ally's party around the ally ----------------------------
    {
        const auto* prayer=find(48072);
        Fixture f({prayer},5,{});
        f.ally.x=25;f.stranger.x=26;
        assert(f.cast(48072,f.ally.guid));
        for(unsigned step=0;step<14;++step)f.game.tick(.25f,f.players());
        std::set<uint64_t> healed;for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==48072)healed.insert(e.target);
        // Caster 25 yd from the ally: inside the ally's 30 yd; the stranger is not in the party.
        assert(healed==std::set<uint64_t>({1,2}));
        f.ally.x=35;assert(f.cast(48072,f.ally.guid));
        for(unsigned step=0;step<14;++step)f.game.tick(.25f,f.players());
        healed.clear();for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==48072)healed.insert(e.target);
        assert(healed==std::set<uint64_t>({2})); // the caster is 35 yd from the ally now
        std::cout<<"PASS Prayer of Healing: the ally's party within 30 yd of the ally, the caster included only in range\n";
    }
    std::cout<<"ALL AREA SPELL TESTS PASSED\n";
}
