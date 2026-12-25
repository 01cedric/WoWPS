// 3.53 a character's channels, as Spell::handle_immediate starts them and
// Spell::update runs them: Drain Life 1-9 (PERIODIC_LEECH - the caster heals
// the damage dealt, HandlePeriodicHealthLeechAuraTick), Arcane Missiles 1-13
// (PERIODIC_TRIGGER_SPELL - a missile at the channel target every second) and
// Mind Flay 1-9 (PERIODIC_TRIGGER_SPELL_WITH_VALUE - the aura's amount as the
// child's base points - beside the channel target's snare). A move ends a
// channel (ChannelInterruptFlags' AURA_INTERRUPT_FLAG_MOVE) and its auras
// (Spell::cancel); so does a new cast (Unit::SetCurrentCastSpell); a hit
// takes a quarter of it, twice at most (Spell::DelayedChannel).
#include "local_group_rewards_fixture.hpp"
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
constexpr uint32_t kMissiles[]={5143,5144,5145,8416,8417,10211,10212,25345,27075,38699,38704,42843,42846};
constexpr uint32_t kMissileChildren[]={7268,7269,7270,8419,8418,10273,10274,25346,27076,38700,38703,42844,42845};
constexpr uint32_t kDrainLife[]={689,699,709,7651,11699,11700,27219,27220,47857};
constexpr uint32_t kMindFlay[]={15407,17311,17312,17313,17314,18807,25387,48155,48156};

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){return {&p};}
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId,uint32_t npcDamage=0) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].health=10000000;c->npcs[0].level=80;c->npcs[0].damage=npcDamage; // a harmless target unless a hit is wanted
        game.useContent(c);game.seedGameObjectRandom(353);
        p.classId=classId;p.race=1;p.level=80;p.maxHealth=100000;p.health=50000;
        p.resourceType=LocalResourceType::Mana;p.maxMana=p.mana=100000;
        for(const auto& d:spells)if(!d.triggeredOnly)p.knownSpells.push_back(d.id);
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=10;n.orientation=float(M_PI);
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    bool cast(uint32_t id){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();return game.execute(p,{LocalAction::CastSpell,npc().guid,id},all(),message);}
    void mustCast(uint32_t id){if(!cast(id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen){out.push_back(e);}
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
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
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly){
            if(!d.unsupportedReason.empty()){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";std::abort();}return d;}
        std::cerr<<id<<" absent\n";std::abort();
    };
    // --- the decoder ------------------------------------------------------------------
    {
        const uint32_t missileDuration[]={3000,4000,5000,5000,5000,5000,5000,5000,5000,5000,5000,5000,5000};
        for(size_t i=0;i<std::size(kMissiles);++i) {
            const auto& d=admitted(kMissiles[i]);const auto& child=admitted(kMissileChildren[i]);
            assert(d.channelProfile==2&&d.channelTriggerSpell==kMissileChildren[i]&&d.channelIntervalMs==1000&&d.durationMs==missileDuration[i]&&
                   !d.damage&&!d.periodicDamage&&(d.channelInterruptFlags&0x4008u)==0x4008u);
            assert(child.triggeredOnly&&child.damage&&child.sourceDamageClass==1&&child.schoolMask==64&&child.range==d.range);
        }
        for(const auto id:kDrainLife) {
            const auto& d=admitted(id);
            assert(d.channelProfile==1&&d.leechPermille==1000&&d.periodicDamage&&d.periodicIntervalMs==1000&&d.durationMs==5000&&d.schoolMask==32);
        }
        for(const auto id:kMindFlay) {
            const auto& d=admitted(id);
            assert(d.channelProfile==3&&d.channelTriggerSpell==58381&&d.channelTriggerValue&&d.snarePercent==50&&d.durationMs==3000&&d.channelIntervalMs==1000);
        }
        assert(admitted(15407).channelTriggerValue==15&&admitted(58381).triggeredOnly&&admitted(58381).damage==0);
        std::cout<<"PASS decoder: Arcane Missiles 1-13 with their missiles, Drain Life 1-9 (leech x 1.0), Mind Flay 1-9 "
                   "(the value "<<admitted(15407).channelTriggerValue<<" to "<<admitted(48156).channelTriggerValue<<" and the -50 % snare)\n";
    }
    // --- Arcane Missiles: five missiles over five seconds -------------------------------------
    {
        Fixture f({admitted(42846),admitted(42845)},8);
        f.fresh();f.mustCast(42846);
        assert(f.p.castChanneling&&f.p.castingSpellId==42846&&f.p.castRemainingMs==5000&&f.p.castStatus==LocalCastStatus::Casting);
        f.run(5.2f);
        unsigned missiles=0,hits=0;
        for(const auto& e:f.fresh())if(e.spell==42845&&e.kind==LocalCombatEventKind::SpellDamage){++missiles;if(e.attempted)++hits;}
        assert(missiles==5&&hits&&!f.p.castChanneling&&!f.p.castingSpellId&&f.p.castStatus==LocalCastStatus::Finished);
        std::cout<<"PASS Arcane Missiles: the channel runs 5 s and fires 5 missiles at its target ("<<hits<<" landed), then ends\n";
    }
    // --- a move ends the channel and its auras ---------------------------------------------------
    {
        Fixture f({admitted(42846),admitted(42845)},8);
        f.fresh();f.mustCast(42846);f.run(1.5f);
        f.p.x+=1;f.run(.2f);
        assert(!f.p.castChanneling&&f.p.castStatus==LocalCastStatus::Interrupted);
        f.fresh();f.run(4.f);
        for(const auto& e:f.fresh())assert(e.spell!=42845);
        std::cout<<"PASS interruption: a move ends Arcane Missiles and no missile flies after it\n";
    }
    // --- Drain Life: the leech heals the caster ----------------------------------------------------
    {
        Fixture f({admitted(47857)},9);
        f.fresh();f.mustCast(47857);
        for(unsigned tries=0;!f.p.castChanneling&&tries<20;++tries){f.fresh();f.mustCast(47857);} // a resisted cast channels nothing
        assert(f.p.castChanneling&&f.p.castRemainingMs==5000);
        const auto wounded=f.p.maxHealth/2;f.p.health=wounded;
        f.run(5.2f);
        unsigned ticks=0,heals=0;uint64_t dealt=0,healed=0;
        for(const auto& e:f.fresh()) {
            if(e.spell==47857&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.target==f.npc().guid){++ticks;dealt+=e.effective;}
            if(e.spell==47857&&e.kind==LocalCombatEventKind::PeriodicHeal&&e.target==f.p.guid){++heals;healed+=e.attempted;}
        }
        assert(ticks==5&&heals==5&&dealt&&healed>=dealt&&f.p.health==std::min<uint64_t>(f.p.maxHealth,wounded+healed));
        std::cout<<"PASS Drain Life: 5 ticks dealt "<<dealt<<" and healed the warlock "<<healed<<" (the damage x 1.0 plus its healing bonus)\n";
    }
    // --- Mind Flay: the value, the snare, a new cast breaks it ------------------------------------
    {
        Fixture f({admitted(48156),admitted(58381),admitted(48127)},5);
        f.fresh();f.mustCast(48156);
        for(unsigned tries=0;!f.p.castChanneling&&tries<20;++tries){f.fresh();f.mustCast(48156);}
        assert(f.p.castChanneling&&f.npc().snares.size()==1&&f.npc().snares[0].spellId==48156&&f.npc().snares[0].percent==50);
        f.run(2.05f);
        unsigned flays=0;for(const auto& e:f.fresh())if(e.spell==58381&&e.kind==LocalCombatEventKind::SpellDamage)++flays;
        assert(flays==2);
        f.mustCast(48127); // Mind Blast: a new cast ends the channel and the snare with it
        assert(!(f.p.castChanneling&&f.p.castingSpellId==48156));
        f.run(.2f);
        assert(f.npc().snares.empty());
        f.fresh();f.run(2.f);for(const auto& e:f.fresh())assert(e.spell!=58381);
        std::cout<<"PASS Mind Flay: two flays in two seconds at the snared target; Mind Blast ends the channel, its snare and its flays\n";
    }
    // --- Spell::DelayedChannel: a hit takes a quarter, twice at most ---------------------------------
    {
        Fixture f({admitted(47857)},9,200);
        for(unsigned tries=0;!f.p.castChanneling&&tries<20;++tries){f.fresh();f.mustCast(47857);}
        auto n=f.npc();n.x=1;n.targetGuid=f.p.guid;n.threat[0]={f.p.guid,1000000};n.attackTimer=0;f.game.setRemoteNpcs({n});
        const auto before=f.p.castRemainingMs;
        f.run(1.f);
        // One second passes; each of the creature's hits takes 1250 ms (a
        // quarter of 5000), two at most.
        const auto lost=before-f.p.castRemainingMs;
        assert(f.p.castChanneling&&f.p.castPushbackCount>=1&&lost==1000+1250u*f.p.castPushbackCount);
        const auto hits=f.p.castPushbackCount;
        f.run(1.f);
        assert(!f.p.castChanneling||f.p.castPushbackCount<=2);
        std::cout<<"PASS DelayedChannel: "<<int(hits)<<" hit(s) in the first second took "<<1250*hits<<" ms off the 5 s channel\n";
    }
    std::cout<<"ALL PLAYER CHANNEL TESTS PASSED\n";
}
