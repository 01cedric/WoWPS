// 3.57 the reference's spell scripts on admitted character spells
// (spell_script_names): spell_warl_curse_of_agony's tick ramp,
// spell_warr_rend's weapon and attack power bonus (through
// Unit::ApplyEffectModifiers), spell_sha_chain_heal consuming the first
// target's Riptide for +25 % on every heal, spell_warr_heroic_strike's +35 %
// against a dazed target (ranks 10-13 only). And the class trainer spells whose
// SkillLineAbility row names no class (the class of the trainer teaching them).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
#include "game/local_party.hpp"
#include "game/local_spell_amount.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_spell_scripts.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kWeapon=2000; // a 63-95 sword, 3.3 s
std::filesystem::path gDbc;
// The client's faction templates and race factions, as the application
// installs them: Chain Heal's jumps want a friendly faction.
void installFactions(LocalGameplay& game) {
    const auto bytes=[](const std::filesystem::path& path){std::ifstream file(path,std::ios::binary);return std::vector<uint8_t>{std::istreambuf_iterator<char>(file),{}};};
    static pipeline::DBCFile factionDbc,raceDbc;static bool loaded=false;
    if(!loaded){assert(factionDbc.load(bytes(gDbc/"FactionTemplate.dbc"))&&raceDbc.load(bytes(gDbc/"ChrRaces.dbc")));loaded=true;}
    std::vector<LocalFactionTemplate> templates;
    for(uint32_t row=0;row<factionDbc.getRecordCount();++row) {
        LocalFactionTemplate v;v.id=factionDbc.getUInt32(row,0);v.faction=factionDbc.getUInt32(row,1);v.flags=factionDbc.getUInt32(row,2);
        v.factionGroup=factionDbc.getUInt32(row,3);v.friendGroup=factionDbc.getUInt32(row,4);v.enemyGroup=factionDbc.getUInt32(row,5);
        for(uint32_t i=0;i<4;++i){v.enemies[i]=factionDbc.getUInt32(row,6+i);v.friends[i]=factionDbc.getUInt32(row,10+i);}
        templates.push_back(v);
    }
    std::array<uint32_t,12> races{};
    for(uint32_t row=0;row<raceDbc.getRecordCount();++row){const auto race=raceDbc.getUInt32(row,0);if(race<races.size())races[race]=raceDbc.getUInt32(row,2);}
    std::string error;assert(game.setFactionTemplates(templates,races,error));
}

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(size_t i=0){return party[i];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<uint8_t>& classes) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition weapon;weapon.id=kWeapon;weapon.name="Sword";weapon.inventoryType=13;c->items.push_back(weapon);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=0;def.armor=0;
        game.useContent(c);game.seedGameObjectRandom(357);
        uint64_t guid=1;
        for(const auto classId:classes) {
            auto m=rewardPlayer(guid);m.classId=classId;m.race=2;m.level=80;m.y=float(guid-1)*.5f;++guid;
            m.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
            const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=std::max<uint32_t>(pools.health,1000000);
            if(classId==1){m.maxMana=m.mana=1000;}else m.maxMana=m.mana=std::max<uint32_t>(pools.mana,100000);
            m.inventory.push_back({kWeapon,1});m.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=kWeapon;
            for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
            party.push_back(m);
        }
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=3;n.orientation=float(M_PI);
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    bool cast(size_t who,uint32_t id,uint64_t target=0) {
        auto& m=p(who);m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();m.mana=m.maxMana;m.castRemainingMs=0;
        return game.execute(m,{LocalAction::CastSpell,target?target:npc().guid,id},all(),message);
    }
    void mustCast(size_t who,uint32_t id,uint64_t target=0){if(!cast(who,id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
    bool periodicOn(uint32_t spell){for(const auto& a:npc().damageAuras)if(a.spellId==spell)return true;return false;}
    // Casts until the aura is on the creature (a melee-class spell can be
    // dodged or parried, a magic one resisted).
    void land(size_t who,uint32_t id) {
        for(unsigned tries=0;tries<60;++tries){mustCast(who,id);if(periodicOn(id))return;}
        std::cerr<<"never landed "<<id<<"\n";std::abort();
    }
    std::vector<uint32_t> ticks(uint32_t spell,float seconds) {
        std::vector<uint32_t> out;fresh();
        for(float t=0;t<seconds-1e-4f;t+=.1f){game.tick(.1f,all());
            for(const auto& e:fresh())if(e.spell==spell&&e.kind==LocalCombatEventKind::PeriodicDamage)out.push_back(e.attempted);}
        return out;
    }
};
}

int main(int argc,char** argv) {
    assert(argc==2);gDbc=argv[1];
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
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    // --- the bindings and the trainer class ---------------------------------------------------------
    {
        for(const auto id:{980u,1014u,6217u,11711u,11712u,11713u,27218u,47863u,47864u})assert(localSpellScript(admitted(id))==LocalSpellScript::CurseOfAgony);
        for(const auto id:{772u,6546u,6547u,6548u,11572u,11573u,11574u,25208u,46845u,47465u})assert(localSpellScript(admitted(id))==LocalSpellScript::Rend);
        for(const auto id:{1064u,10622u,10623u,25422u,25423u,55458u,55459u})assert(localSpellScript(admitted(id))==LocalSpellScript::ChainHeal);
        for(const auto id:{29707u,30324u,47449u,47450u})assert(localSpellScript(admitted(id))==LocalSpellScript::HeroicStrike);
        for(const auto id:{78u,25286u,1715u,61301u})assert(localSpellScript(admitted(id))==LocalSpellScript::None);
        // SkillLineAbility rows without a class mask, taught by one class's trainers.
        assert(admitted(1014).allowableClasses==256&&admitted(51505).allowableClasses==64&&admitted(56222).allowableClasses==32&&
               admitted(61301).allowableClasses==64&&admitted(1042).allowableClasses==2);
        assert(localHeroicStrikeDazedBy(admitted(29703))&&!localHeroicStrikeDazedBy(admitted(1715)));
        unsigned snares=0,dazing=0;std::vector<uint32_t> dazes;
        for(const auto& d:imported.spells)if(d.unsupportedReason.empty()&&!d.npcOnly&&d.snarePercent){++snares;if(localHeroicStrikeDazedBy(d)){++dazing;dazes.push_back(d.id);}}
        std::cout<<std::unitbuf<<"PASS bindings: Curse of Agony 1-9, Rend 1-10, Chain Heal 1-7, Heroic Strike 10-13 (1-9 unscripted); trainer class for"
                   " Curse of Agony 2, Lava Burst, Dark Command, Riptide 4, Holy Light 5; "<<dazing<<" of "<<snares<<" snares daze (";
        for(size_t i=0;i<dazes.size();++i)std::cout<<(i?" ":"")<<dazes[i];
        std::cout<<")\n";
        assert(dazing>=1);
    }
    // --- Curse of Agony: 1/2, 1, 3/2 of the applied amount; a refresh starts over ----------------------
    {
        Fixture f({admitted(47864)},{9});
        f.land(0,47864);
        const auto ticks=f.ticks(47864,24.5f);
        assert(ticks.size()==12);
        const uint32_t a=ticks[4];
        for(unsigned k=0;k<12;++k)assert(ticks[k]==localCurseOfAgonyTickAmount(a,k+1));
        assert(ticks[0]==a/2&&ticks[8]==(a+1)*3/2&&localCurseOfAgonyTickAmount(a,13)==a*2);
        f.land(0,47864);auto first=f.ticks(47864,4.5f);
        assert(first.size()>=2);f.land(0,47864);first=f.ticks(47864,2.05f);assert(first.size()==1&&first[0]==a/2);
        std::cout<<"PASS Curse of Agony (rank 9): ticks 1-4 "<<a/2<<", 5-8 "<<a<<", 9-12 "<<(a+1)*3/2<<" (glyphed 13-14 "<<a*2<<"); a refresh starts at "<<a/2<<"\n";
    }
    // --- Rend: 0.2 x ((MWB + mwb) / 2 + AP x MWS / 14000) per tick, with Improved Rend ------------------
    {
        const auto rendTick=[&](bool talent) {
            std::vector<LocalSpellDefinition> spells{admitted(47465),admitted(2457)};
            if(talent)spells.push_back(admitted(12658));
            Fixture f(spells,{1});
            if(talent)f.p().talents={{127,2}};
            f.mustCast(0,2457); // Battle Stance: Rend's stance requirement
            const float ap=localMeleeStats(f.p(),*f.c).attackPower;
            const float bonus=localRendWeaponBonus(f.p(),*f.c);
            assert(bonus==((63.f+95.f)/2+ap*float(3300)/14000)*.2f);
            f.land(0,47465);
            const auto ticks=f.ticks(47465,15.5f);
            assert(ticks.size()==5);
            for(const auto v:ticks)assert(v==ticks[0]);
            const auto& d=admitted(47465);
            const uint32_t base=localSpellEffectAmountAfterTalents(f.p(),*f.c,d,76,true);
            const uint32_t expected=base+uint32_t(int32_t(localSpellEffectModifiers(f.p(),*f.c,d,bonus,0)));
            if(ticks[0]!=expected){std::cerr<<"Rend "<<ticks[0]<<" != "<<expected<<" (base "<<base<<", bonus "<<bonus<<")\n";std::abort();}
            if(talent)assert(base==uint32_t(76*1.2f));else assert(base==76);
            return std::pair<uint32_t,float>{ticks[0],bonus};
        };
        const auto plain=rendTick(false),improved=rendTick(true);
        assert(improved.first>plain.first);
        std::cout<<"PASS Rend (rank 10, 63-95 sword at 3.3 s): a tick of 76 + "<<plain.second<<" = "<<plain.first
                 <<"; Improved Rend 2/2 (+20 % EFFECT1 on both parts) "<<improved.first<<"\n";
    }
    // --- Chain Heal consumes the first target's Riptide: +25 % on every heal -----------------------------
    {
        auto chain=admitted(55459);chain.healMax=chain.heal; // the die pinned, so two casts compare
        auto riptide=admitted(61301);
        Fixture f({chain,riptide},{7,1,1});installFactions(f.game);
        assert(f.game.setPartyMembership({LocalParty{1,{1,2,3}}}));
        const auto heals=[&]{std::map<uint64_t,LocalCombatEvent> out;
            for(const auto& e:f.fresh())if(e.spell==55459&&e.kind==LocalCombatEventKind::DirectHeal)out[e.target]=e;return out;};
        const auto wound=[&]{for(auto& m:f.party)m.health=m.maxHealth/2;};
        const auto hasRiptide=[&](size_t who){for(const auto& a:f.p(who).healingAuras)if(a.spellId==61301&&a.casterGuid==1)return true;return false;};
        std::map<uint64_t,uint32_t> plain,boosted;
        for(unsigned tries=0;tries<60&&plain.size()<3;++tries) {
            wound();f.fresh();f.mustCast(0,55459,2);f.run(3.f);
            for(const auto& [target,e]:heals())if(e.outcome==LocalMeleeOutcome::Hit)plain[target]=e.attempted;
        }
        if(plain.size()!=3||!plain.count(2)){
            for(const auto& [k,v]:plain)std::cerr<<"plain "<<k<<" "<<v<<"\n";
            wound();f.fresh();const bool ok=f.cast(0,55459,2);std::cerr<<"cast "<<ok<<" "<<f.message<<"\n";f.run(3.f);
            for(const auto& e:f.fresh())std::cerr<<"ev spell="<<e.spell<<" kind="<<int(e.kind)<<" target="<<e.target<<" amt="<<e.attempted<<" out="<<int(e.outcome)<<"\n";
            std::abort();}
        for(unsigned tries=0;tries<80&&boosted.size()<3;++tries) {
            wound();f.mustCast(0,61301,2);f.run(.1f);assert(hasRiptide(1));
            f.fresh();f.mustCast(0,55459,2);f.run(3.f);
            assert(!hasRiptide(1)); // consumed
            for(const auto& [target,e]:heals())if(e.outcome==LocalMeleeOutcome::Hit)boosted[target]=e.attempted;
        }
        assert(boosted.size()==3);
        for(const auto& [target,v]:plain)assert(boosted[target]==uint32_t(int32_t(float(int32_t(v))*1.25f)));
        std::cout<<"PASS Chain Heal (rank 7) after Riptide: "<<plain[2]<<" -> "<<boosted[2]<<" on the first target and x 1.25 on the jumps; the Riptide is consumed\n";
    }
    // --- Heroic Strike 10-13: +35 % against a dazed target, not against Hamstring ----------------------
    {
        const auto strike=[&](uint32_t snare,uint32_t heroic) {
            std::vector<LocalSpellDefinition> spells{admitted(heroic),admitted(29703),admitted(1715)}; // the snares' own definitions
            Fixture f(spells,{1});
            // In combat with the warrior (a creature out of combat drops its auras).
            {auto n=f.game.npcs();for(auto& e:n[0].threat)e={};n[0].threat[0]={1,100000};n[0].targetGuid=1;
             if(snare)n[0].snares.push_back({snare,60000,1,50,f.p().positionRevision});f.game.setRemoteNpcs(n);}
            f.p().attackTarget=f.npc().guid;
            std::vector<std::pair<LocalMeleeOutcome,uint32_t>> out;
            for(unsigned k=0;k<12;++k) {
                f.mustCast(0,heroic);f.fresh();
                for(unsigned s=0;s<60;++s){f.run(.1f);bool done=false;
                    for(const auto& e:f.fresh())if(e.spell==heroic&&e.kind==LocalCombatEventKind::SpellDamage){out.push_back({e.outcome,e.attempted});done=true;}
                    if(done)break;}
            }
            return out;
        };
        const auto plain=strike(0,47450),dazed=strike(29703,47450),hamstrung=strike(1715,47450),low=strike(29703,25286),lowPlain=strike(0,25286);
        assert(plain.size()==12&&dazed.size()==12&&hamstrung.size()==12&&low.size()==12&&lowPlain.size()==12);
        unsigned compared=0;
        for(size_t k=0;k<plain.size();++k) {
            assert(plain[k].first==dazed[k].first&&plain[k]==hamstrung[k]&&low[k]==lowPlain[k]);
            if(plain[k].first!=LocalMeleeOutcome::Hit)continue;
            const uint32_t v=plain[k].second;
            if(dazed[k].second!=v+uint32_t(int32_t(float(int32_t(v))*35.f/100.f))){
                for(size_t j=0;j<plain.size();++j)std::cerr<<int(plain[j].first)<<" "<<plain[j].second<<" "<<dazed[j].second<<" "<<hamstrung[j].second<<"\n";std::abort();}
            ++compared;
        }
        assert(compared>=4);
        std::cout<<"PASS Heroic Strike 13 against Dazed (29703): "<<plain[0].second<<" -> "<<dazed[0].second<<" (+35 %, "<<compared
                 <<" hits compared in lockstep); Hamstring and rank 9 unchanged\n";
    }
    std::cout<<"ALL SPELL SCRIPT TESTS PASSED\n";
}
