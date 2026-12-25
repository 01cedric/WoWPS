// 3.49 a character's resistances and Unit::CalcAbsorbResist with the
// character as the victim: SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE from its buffs
// (the highest per school, HandleAuraModResistanceExclusive), the creature
// views' MOD_RESISTANCE, Unit::GetEffectiveResistChance (the resistance
// constant of the victim's level - a correction), and the partial resist of a
// creature's magic hit.
#include "local_npc_spell_fixture.hpp"
#include "game/local_resistance.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_stat_auras.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
using namespace wowee;

namespace {
void near(float a,float b){if(std::fabs(a-b)>1e-5f){std::cerr<<a<<" != "<<b<<"\n";std::abort();}}
LocalStatAura aura(const LocalRealmPlayer& p,uint32_t spell){LocalStatAura a{spell,600000,p.mapId,p.instanceId,p.guid};return a;}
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
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly){
            if(!d.unsupportedReason.empty()){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";std::abort();}return d;}
        std::cerr<<id<<" absent\n";std::abort();
    };
    // --- the decoder ------------------------------------------------------------------
    {
        const uint32_t mark[]={5234,8907,9884,9885,26990,48469};const int32_t markResist[]={5,10,15,20,25,54};
        for(size_t i=0;i<std::size(mark);++i){const auto& d=admitted(mark[i]);
            assert(d.buffResistMask==126&&d.buffResistExclusive==markResist[i]&&d.buffArmor>0&&d.buffStats[0]>0);}
        const uint32_t gift[]={21849,21850,26991,48470};const int32_t giftResist[]={15,20,25,54};
        for(size_t i=0;i<std::size(gift);++i){const auto& d=admitted(gift[i]);
            assert(d.areaKind==4&&d.buffResistMask==126&&d.buffResistExclusive==giftResist[i]&&d.buffArmor>0&&d.buffStats[4]>0&&d.reagentItems[0]);}
        const uint32_t shadow[]={976,10957,10958,25433,48169};const int32_t shadowResist[]={30,45,60,70,130};
        for(size_t i=0;i<std::size(shadow);++i){const auto& d=admitted(shadow[i]);assert(d.buffResistMask==32&&d.buffResistExclusive==shadowResist[i]&&!d.areaKind);}
        for(const auto id:{27683u,39374u,48170u}){const auto& d=admitted(id);assert(d.areaKind==4&&d.buffResistMask==32);}
        std::cout<<"PASS decoder: Mark of the Wild 4-9 and Gift of the Wild 1-4 (armor, stats, 5-54 on every magic school), "
                   "Shadow Protection 1-5 and its Prayer 1-3 (shadow)\n";
    }
    // --- the character's resistances ---------------------------------------------------------
    {
        auto c=std::make_shared<LocalWorldContent>();
        c->spells={admitted(48169),admitted(48469)};std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalRealmPlayer p=rewardPlayer(1);
        assert((localPlayerResistances(p,*c)==std::array<uint16_t,6>{}));
        p.statAuras={aura(p,48469)};
        assert((localPlayerResistances(p,*c)==std::array<uint16_t,6>{54,54,54,54,54,54}));
        p.statAuras.push_back(aura(p,48169)); // the highest per school, not the sum
        assert((localPlayerResistances(p,*c)==std::array<uint16_t,6>{54,54,54,54,130,54}));
        // A creature view's MOD_RESISTANCE on shadow adds (TOTAL_VALUE), and a
        // reduction may take the school below the buff, never below zero.
        LocalHealingAuraView view;view.spellId=1;view.remainingMs=1000;view.resistance=-200;view.resistanceSchool=32;p.harmfulAuras={view};
        assert(localPlayerResistances(p,*c)[4]==0&&localPlayerResistances(p,*c)[3]==54);
        // Unit::GetResistance(mask): the lowest school of the mask.
        p.harmfulAuras.clear();
        assert(localResistanceForMask(localPlayerResistances(p,*c),32|4)==54&&localResistanceForMask(localPlayerResistances(p,*c),32)==130);
        std::cout<<"PASS resistances: Mark of the Wild 54 on each school, Shadow Protection's 130 over it on shadow (the highest counts), "
                   "a creature view's -200 ends at 0\n";
    }
    // --- GetEffectiveResistChance: the victim's level sets the constant --------------------------
    {
        // A level-80 victim (constant 400) of a level-70 caster: 130 + 10 x 5 = 180 -> 180 / 580.
        near(localAverageResist(130,70,80),180.f/580.f);
        // A level-70 victim of a level-80 caster: no level term, constant 150 + 10 x 2.5 = 175.
        near(localAverageResist(130,80,70),130.f/305.f);
        near(localAverageResist(100,20,20),100.f/150.f);
        near(localAverageResist(1000,20,20),.75f); // the cap
        near(localAverageResist(130,70,80,true),130.f/530.f); // a binary spell: no level term
        assert(!localPartialResistApplies(2,false,false,false)&&localPartialResistApplies(2,true,false,false)); // holy: creatures only
        std::cout<<"PASS GetEffectiveResistChance: the constant of the victim's level (180 / 580 for 130 at 80 against 70), "
                   "the level term only above the caster, the 75 % cap\n";
    }
    // --- a creature's magic hit on the character ------------------------------------------------
    {
        const auto run=[](uint16_t resistance,uint8_t playerLevel,unsigned casts,std::vector<std::pair<uint32_t,uint32_t>>& hits) {
            NpcSpellFixture f(4323); // a fire spell, 64-86, level-20 caster
            LocalSpellDefinition warding;warding.id=900300;warding.name="Fire warding";warding.clientSpell=true;warding.durationMs=600000;
            warding.buffResistMask=4;warding.buffResistExclusive=resistance;warding.buffSelfOnly=true;warding.maxAuraStacks=1;
            f.c->spells.push_back(warding);std::sort(f.c->spells.begin(),f.c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            f.game.useContent(f.c);
            f.p.level=playerLevel;f.p.maxHealth=f.p.health=1000000;
            if(resistance)f.p.statAuras={aura(f.p,warding.id)};
            uint64_t seen=0;
            for(unsigned cast=0;cast<casts;++cast) {
                auto n=f.game.npcs()[0];localResetNpcSpellState(n);n.x=n.homeX=0;n.targetGuid=f.p.guid;n.threat[0]={f.p.guid,1000};
                f.game.setRemoteNpcs({n});f.p.health=f.p.maxHealth;f.arm();
                for(unsigned i=0;i<40&&f.game.npcs()[0].npcCastingSpellId;++i)f.game.tick(.025f,{&f.p,&f.q});
                for(const auto& e:f.spells())if(e.sequence>seen&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==f.p.guid&&e.outcome!=LocalMeleeOutcome::Miss) {
                    seen=e.sequence;hits.push_back({e.attempted,e.resisted});
                    bool tenths=false;for(uint32_t bucket=0;bucket<=10;++bucket)tenths=tenths||e.resisted==e.attempted*bucket/10;
                    assert(tenths); // whole tenths of the hit (damage * i / 10)
                    assert(e.effective+e.resisted+e.absorbed==e.attempted);
                }
            }
        };
        std::vector<std::pair<uint32_t,uint32_t>> none,warded,higher;
        run(0,20,60,none);
        for(const auto& [attempted,resisted]:none)assert(!resisted); // 0 / (0 + 50): never
        run(300,20,160,warded);
        double fraction=0;for(const auto& [attempted,resisted]:warded)fraction+=double(resisted)/double(attempted);fraction/=double(warded.size());
        assert(warded.size()>=100&&fraction>.68&&fraction<.82); // 300 / 350 capped at 0.75
        run(0,25,200,higher); // five levels above: the creature still hits 73 %
        double higherFraction=0;for(const auto& [attempted,resisted]:higher)higherFraction+=double(resisted)/double(attempted);higherFraction/=double(higher.size());
        assert(higher.size()>=100&&higherFraction>.24&&higherFraction<.33); // (25 - 20) x 5 = 25 over 25 + 62.5: 0.286
        std::cout<<"PASS a creature's fire hit: never resisted at 0 resistance and equal level, "<<int(fraction*100)<<" % resisted on average with 300 "
                   "fire resistance (0.75), "<<int(higherFraction*100)<<" % against a character five levels above (0.286), always whole tenths\n";
    }
    // --- 3.51 a creature's binary spell on the character: MagicSpellHitResult --------------
    {
        // One draw 1..10000: below the miss chance (4 % at equal level) a miss,
        // below it plus GetEffectiveResistChance x 10000 a resist of the whole
        // spell - 50 frost resistance at level 20: 50 / (50 + 50) = 50 %.
        const auto run=[](bool binary,uint16_t resistance,unsigned casts,unsigned& misses,unsigned& resists,unsigned& hits,unsigned& partial) {
            NpcSpellFixture f(4323);
            for(auto& d:f.c->spells)if(d.id==localNpcSpellProfile(4323)->spellId()){d.schoolMask=16;d.sourceBinary=binary;}
            LocalSpellDefinition warding;warding.id=900301;warding.name="Frost warding";warding.clientSpell=true;warding.durationMs=600000;
            warding.buffResistMask=16;warding.buffResistExclusive=resistance;warding.buffSelfOnly=true;warding.maxAuraStacks=1;
            f.c->spells.push_back(warding);std::sort(f.c->spells.begin(),f.c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            f.game.useContent(f.c);
            f.p.maxHealth=f.p.health=1000000;
            if(resistance)f.p.statAuras={aura(f.p,warding.id)};
            uint64_t seen=0;
            for(unsigned cast=0;cast<casts;++cast) {
                auto n=f.game.npcs()[0];localResetNpcSpellState(n);n.x=n.homeX=0;n.targetGuid=f.p.guid;n.threat[0]={f.p.guid,1000};
                f.game.setRemoteNpcs({n});f.p.health=f.p.maxHealth;f.arm();
                for(unsigned i=0;i<40&&f.game.npcs()[0].npcCastingSpellId;++i)f.game.tick(.025f,{&f.p,&f.q});
                for(const auto& e:f.spells())if(e.sequence>seen&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==f.p.guid) {
                    seen=e.sequence;
                    if(e.outcome==LocalMeleeOutcome::Miss)++misses;
                    else if(e.outcome==LocalMeleeOutcome::Resist){++resists;assert(!e.effective&&!e.attempted);}
                    else{++hits;if(e.resisted)++partial;}
                }
            }
        };
        unsigned m0=0,r0=0,h0=0,p0=0;run(true,0,200,m0,r0,h0,p0);
        assert(!r0&&!p0&&h0>150); // no resistance: no resist
        unsigned m1=0,r1=0,h1=0,p1=0;run(true,50,400,m1,r1,h1,p1);
        const double total=double(m1+r1+h1),resisted=double(r1)/total,missed=double(m1)/total;
        assert(total>=380&&resisted>.42&&resisted<.58&&missed<.09&&!p1); // a binary spell is never partially resisted
        unsigned m2=0,r2=0,h2=0,p2=0;run(false,50,200,m2,r2,h2,p2);
        assert(!r2&&p2>20); // the same spell without the binary attribute: partial resists instead
        std::cout<<"PASS a creature's binary spell: "<<int(resisted*100)<<" % resisted whole with 50 frost resistance at level 20 "
                   "(50 / 100), "<<int(missed*100)<<" % missed, none without resistance, never partially; the plain spell partially resisted\n";
    }
    std::cout<<"ALL PLAYER RESISTANCE TESTS PASSED\n";
}
