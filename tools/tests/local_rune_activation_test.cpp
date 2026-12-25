// Authored closed-table importer/cast checks, not original-DBC coverage.
#include "../../src/game/local_realm.cpp"
#include "game/local_rune_activation.hpp"
#include "game/local_rune_aura.hpp"
#include "game/local_spell_import.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
using wowee::pipeline::DBCFile;
namespace {
DBCFile table(const std::vector<std::vector<uint32_t>>& rows) {
    assert(!rows.empty());std::vector<uint8_t> bytes{'W','D','B','C'};
    const auto put=[&](uint32_t x){for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(x>>(8*i)));};
    put(uint32_t(rows.size()));put(uint32_t(rows[0].size()));put(uint32_t(rows[0].size()*4));put(1);
    for(const auto& row:rows){assert(row.size()==rows[0].size());for(auto x:row)put(x);}
    bytes.push_back(0);DBCFile out;assert(out.load(bytes));return out;
}
std::vector<uint32_t> row() {
    std::vector<uint32_t> r(234);r[0]=900200;r[28]=1;r[39]=1;r[40]=1;r[41]=5;r[46]=1;r[68]=UINT32_MAX;
    r[71]=146;r[74]=1;r[80]=0;r[86]=1;r[208]=15;r[225]=32;return r;
}
LocalSpellDefinition decoded(const std::vector<uint32_t>& r,bool childPresent=false) {
    std::vector<std::vector<uint32_t>> rows{r};auto child=r;child[0]=47804;child[71]=999;
    if(childPresent)rows.push_back(child);
    std::vector<uint32_t> range(40);range[0]=1;
    auto spells=table(rows),ranges=table({range}),casts=table({{1,0,0,0}}),durations=table({{1,20000,0,20000}});
    detail::ClientSpellTables t;t.spells=&spells;t.ranges=&ranges;t.casts=&casts;t.durations=&durations;
    t.castIndex={{1,0}};t.rangeIndex={{1,0}};t.durationIndex={{1,0}};t.spellIndex={{r[0],0}};
    if(childPresent)t.spellIndex.push_back({47804,1});std::sort(t.spellIndex.begin(),t.spellIndex.end());
    LocalSpellDefinition d;d.id=r[0];d.clientSpell=true;
    const auto ok=detail::decodeClientSpell(t,0,d);assert(ok==d.unsupportedReason.empty());return d;
}
void importCases() {
    const auto base=row();
    for(uint32_t type=0;type<4;++type)for(uint32_t count=0;count<=6;++count) {
        auto r=base;r[110]=type;r[80]=count;r[74]=0;const auto d=decoded(r);
        assert(validLocalRuneActivationDefinition(d)&&d.runeActivations[0].count==count&&
            d.runeActivations[0].type==LocalRuneType(type));
    }
    auto runic=base;runic[41]=6;assert(validLocalRuneActivationDefinition(decoded(runic)));
    const std::pair<unsigned,uint32_t> changes[]={{0,45529},{0,47568},{4,64},{41,0},{41,255},{208,0},
        {209,1},{210,1},{211,1},{86,6},{89,1},{74,2},{77,1},{119,1},{98,1},{116,900201},
        {110,4},{113,1},{80,7},{80,UINT32_MAX-1},{34,1},{36,1},{72,999}};
    for(const auto [column,value]:changes){auto bad=base;bad[column]=value;assert(!decoded(bad).unsupportedReason.empty());}
    assert(decoded(base,true).unsupportedReason.empty()); // 4.103 a present 47804 is inert
    auto mixed=base;mixed[71]=6;mixed[95]=249;mixed[113]=3;
    mixed[72]=146;mixed[75]=1;mixed[87]=1;
    const auto d=decoded(mixed);assert(validLocalRuneActivationDefinition(d)&&validLocalRuneAuraDefinition(d));
    std::cout<<"PASS rune activation import: types 0..3, counts 0..6, mixed lower-index aura/higher-index launch and conservative unknown/BloodTap-shape/Empower-shape rejection, inert 47804\n";
}
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=std::make_shared<LocalWorldContent>();LocalGameplay game;LocalRealmPlayer p;std::string why;
    Fixture() {
        c->spells.push_back(decoded(row()));auto mixed=row();mixed[0]=900201;
        mixed[71]=6;mixed[95]=249;mixed[113]=3;mixed[72]=146;mixed[75]=1;mixed[87]=1;
        c->spells.push_back(decoded(mixed));p.guid=1;p.name="RuneLaunch";p.classId=6;p.level=80;
        p.health=p.maxHealth=100;p.resourceType=LocalResourceType::RunicPower;p.knownSpells={900200,900201};
        p.gameplayInitialized=true;game.useContent(c);game.tick(0,{});
    }
    bool cast(uint32_t id) {p.globalCooldownMs=0;p.cooldowns.clear();return game.execute(p,{LocalAction::CastSpell,p.guid,id},{&p},why);}
};
void castsAndOrder() {
    Fixture f;f.p.runeCooldownMs.fill(5000);assert(f.cast(900201));
    assert(!f.p.runeCooldownMs[0]&&f.p.runeTypes[0]==LocalRuneType::Death&&f.p.runeOwners[0].effectToken);
    assert(f.p.runeCooldownMs[1]==5000&&f.p.runeTypes[1]==LocalRuneType::Blood);
    const auto token=f.p.runeOwners[0].effectToken;assert(f.cast(900201));
    assert(!f.p.runeCooldownMs[1]&&f.p.runeTypes[1]==LocalRuneType::Blood&&f.p.runeOwners[0].effectToken==token);
    assert(f.p.runeTypes[0]==LocalRuneType::Death); // refresh does not REAL-convert the newly ready slot
    assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900201},{&f.p},f.why));
    assert(f.p.runeTypes==kLocalBaseRuneTypes&&!f.p.runeCooldownMs[0]&&!f.p.runeCooldownMs[1]);
    assert(f.p.statAuras.empty());assert(f.cast(900200)&&f.p.statAuras.empty());
    // Generic launch uses CURRENT Death type, not the base Blood type.
    f.c->spells[0].runeActivations[0].type=LocalRuneType::Death;
    f.p.runeTypes[1]=LocalRuneType::Death;f.p.runeCooldownMs[1]=3210;f.p.runeCooldownMs[0]=4321;
    assert(f.cast(900200)&&!f.p.runeCooldownMs[1]&&f.p.runeCooldownMs[0]==4321);
    std::cout<<"PASS rune activation actual casts: launch before lower-index REAL aura, current types, refresh without reconversion, exact cancellation and no dummy aura\n";
}
void atomicAndGrace() {
    Fixture f;auto d=f.c->spells[0];d.runeActivations[0].count=0;
    f.p.runeCooldownMs={5000,0,5000,0,5000,0};f.p.runeGraceMs={99,88,77,66,55,44};
    d.runeActivations[1]={LocalRuneType::Unholy,1,true};d.runeActivations[2]={LocalRuneType::Frost,6,true};
    auto p=f.p;assert(activateLocalRuneEffects(p,d,true)==uint8_t(0x15));
    assert((p.runeCooldownMs==LocalRuneCooldowns{}&&p.runeGraceMs==LocalRuneGrace{1,88,1,66,1,44}));
    p=f.p;assert(activateLocalRuneEffects(p,d,false)==uint8_t(0x15));
    assert((p.runeGraceMs==LocalRuneGrace{0,88,0,66,0,44}));
    for(unsigned condition=0;condition<5;++condition) {
        p=f.p;auto bad=d;
        if(condition==0)bad.runeActivations[2].count=7;
        if(condition==1)bad.runeActivations[2].type=LocalRuneType(4);
        if(condition==2)p.classId=1;if(condition==3)p.dead=true;if(condition==4)p.runeCooldownMs[5]=10001;
        const auto cd=p.runeCooldownMs,grace=p.runeGraceMs;assert(!activateLocalRuneEffects(p,bad,true));
        assert(cd==p.runeCooldownMs&&grace==p.runeGraceMs);
    }
    std::cout<<"PASS rune activation atomic bounds: three effect indices, zero means one, ready grace preserved, combat grace reset and invalid late effect/player state has no partial mutation\n";
}
void refusalAndHash() {
    for(unsigned condition=0;condition<4;++condition) {
        Fixture f;f.p.runeCooldownMs.fill(5000);f.p.runeGraceMs.fill(234);
        if(condition==0)f.p.classId=1;
        if(condition==1)f.c->spells[0].runeActivations[0].count=7;
        if(condition==2)continue; // 4.103 a present 47804 (a client rune resync) is inert, not a refusal
        if(condition==3){f.c->spells[0].resourceType=6;f.c->spells[0].mana=1;f.p.mana=0;}
        const auto cd=f.p.runeCooldownMs,grace=f.p.runeGraceMs;const auto mana=f.p.mana;
        assert(!f.cast(900200)&&cd==f.p.runeCooldownMs&&grace==f.p.runeGraceMs&&mana==f.p.mana&&f.p.statAuras.empty());
    }
    // setStarterSpells composes its hash: compare independent identical baselines.
    std::string why;
    for(unsigned mutation=0;mutation<3;++mutation) {
        Fixture a,b;const auto baseline=a.c->spells;auto other=baseline;
        if(mutation==0)other[0].runeActivations[0].count=2;
        if(mutation==1)other[0].runeActivations[0].type=LocalRuneType::Unholy;
        if(mutation==2)std::swap(other[0].runeActivations[0],other[0].runeActivations[1]);
        assert(a.game.setStarterSpells(baseline,"authored baseline",why)&&
               b.game.setStarterSpells(other,"authored variant",why));
        assert(a.c->fingerprint!=b.c->fingerprint);
    }
    Fixture f;f.p.runeCooldownMs={4321,1234,0,0,2222,0};
    Writer saved;writeProgress(saved,f.p);auto copy=f.p;Reader r(saved.bytes.data(),saved.bytes.size());
    assert(readProgress(r,copy)&&r.done()&&copy.runeCooldownMs==f.p.runeCooldownMs);
    std::cout<<"PASS rune activation boundaries/hash/save: refused casts and late-present implicit child mutate no timers/grace/power/aura; descriptors affect content hash and Save55 recharge round-trip preserved\n";
}
void empowerChildBoundary() {
    auto r=row();r[0]=47568;r[209]=0x4000;r[72]=146;r[75]=1;r[87]=1;r[111]=1;
    r[73]=64;r[88]=1;r[118]=53258;
    const auto d=decoded(r);assert(d.unsupportedReason.empty()&&d.activateBloodRunes==1&&d.activateUnholyRunes==1);
    assert(decoded(r,true).unsupportedReason.empty());auto impostor=r;impostor[0]=900205;
    assert(!decoded(impostor).unsupportedReason.empty());
    Fixture f;f.c->spells.push_back(d);std::sort(f.c->spells.begin(),f.c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    f.p.knownSpells.push_back(47568);f.p.runeCooldownMs.fill(5000);assert(f.cast(47568));
    // One Blood and Unholy plus both current Frost are readied; not all six.
    assert((f.p.runeCooldownMs==LocalRuneCooldowns{0,5000,0,5000,0,0}));
    auto child=d;child.id=47804;f.c->spells.push_back(child);
    std::sort(f.c->spells.begin(),f.c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    // 4.103 the implicit 47804 changes nothing: the cast proceeds as without it.
    f.p.runeCooldownMs.fill(5000);f.p.runeGraceMs.fill(123);
    assert(f.cast(47568));
    assert((f.p.runeCooldownMs==LocalRuneCooldowns{0,5000,0,5000,0,0}));
    std::cout<<"PASS Empower child contract: exact 47568 profile retained with reviewed counts/Frost activation, impostor refused, present implicit child 47804 inert\n";
}
}
// Keep the translation-unit entry point outside the anonymous test-helper namespace.
int main(){std::cout.setf(std::ios::unitbuf);static_assert(SaveVersion>=103&&Version==lan::GameplayVersion) /* 4.1669 */;importCases();castsAndOrder();atomicAndGrace();refusalAndHash();empowerChildBoundary();} // 4.1747 at least that save format (the version moves on)
