// Authored profiles exercise actual importer/casts/codec; no original-DBC census.
#include "../../src/game/local_realm.cpp"
#include "game/local_rune_aura.hpp"
#include "game/local_spell_import.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace wowee::game;
using wowee::pipeline::DBCFile;
namespace {
DBCFile table(const std::vector<uint32_t>& row) {
    std::vector<uint8_t> bytes{'W','D','B','C'};
    const auto put=[&](uint32_t x){for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(x>>(8*i)));};
    put(1);put(uint32_t(row.size()));put(uint32_t(row.size()*4));put(1);
    for(const auto x:row)put(x);bytes.push_back(0);DBCFile out;assert(out.load(bytes));return out;
}
std::vector<uint32_t> row() {
    std::vector<uint32_t> r(234);r[0]=900100;r[28]=1;r[39]=1;r[40]=1;r[41]=5;r[46]=1;r[68]=UINT32_MAX;
    r[71]=6;r[74]=1;r[80]=0;r[86]=1;r[95]=249;r[110]=0;r[113]=3;r[208]=15;r[225]=32;return r;
}
LocalSpellDefinition decoded(const std::vector<uint32_t>& r) {
    std::vector<uint32_t> range(40);range[0]=1;
    auto spells=table(r),ranges=table(range),casts=table({1,0,0,0}),durations=table({1,20000,0,20000});
    wowee::game::detail::ClientSpellTables source;
    source.spells=&spells;source.ranges=&ranges;source.casts=&casts;source.durations=&durations;
    source.castIndex={{1,0}};source.durationIndex={{1,0}};source.rangeIndex={{1,0}};
    LocalSpellDefinition d;d.id=r[0];d.clientSpell=true;
    const bool admitted=detail::decodeClientSpell(source,0,d);
    assert(admitted==d.unsupportedReason.empty());return d;
}
void importCases() {
    const auto base=row();const auto good=decoded(base);
    assert(good.unsupportedReason.empty()&&validLocalRuneAuraDefinition(good)&&good.allowableClasses==32);
    auto runic=base;runic[41]=6;assert(validLocalRuneAuraDefinition(decoded(runic)));
    for(unsigned column:{209u,210u,211u}){auto masked=base;masked[column]=1;assert(validLocalRuneAuraDefinition(decoded(masked)));}
    const std::pair<unsigned,uint32_t> changes[]={{4,64},{41,0},{41,255},{208,0},{86,6},{89,1},{74,2},{77,1},{119,1},{98,1000},
        {116,900200},{110,3},{113,1},{80,7},{80,UINT32_MAX-1},{34,1},{36,1},{40,0},{72,146}};
    for(const auto [column,value]:changes){auto bad=base;bad[column]=value;assert(!decoded(bad).unsupportedReason.empty());}
    auto two=base;two[72]=6;two[75]=1;two[87]=1;two[96]=249;two[111]=1;two[114]=3;
    assert(decoded(two).unsupportedReason.empty()&&decoded(two).runeConversions[1].active);
    std::cout<<"PASS rune aura import: timed constant self DK conversion, per-effect profiles and malformed/unknown/passive/proc rejection\n";
}
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=std::make_shared<LocalWorldContent>();LocalGameplay game;LocalRealmPlayer p;
    std::string why;
    Fixture() {
        c->spells.push_back(decoded(row()));auto second=c->spells[0];second.id=900101;second.runeConversions[0].count=2;c->spells.push_back(second);
        auto strike=second;strike.id=900102;strike.runeConversions={};strike.durationMs=0;strike.heal=1;strike.runeCost={1,0,0};c->spells.push_back(strike);
        p.guid=1;p.name="RuneOwner";p.classId=6;p.level=80;p.health=p.maxHealth=100;p.resourceType=LocalResourceType::RunicPower;
        p.knownSpells={900100,900101,900102};p.gameplayInitialized=true;game.useContent(c);game.tick(0,{});
    }
    void cast(uint32_t spell){p.globalCooldownMs=0;p.cooldowns.clear();
        const bool ok=game.execute(p,{LocalAction::CastSpell,p.guid,spell},{&p},why);
        if(!ok)std::cerr<<"Cast refused spell="<<spell<<" reason="<<why<<'\n';assert(ok);}
};
void lifecycle() {
    Fixture f;f.cast(900100);assert(f.p.runeTypes[0]==LocalRuneType::Death&&f.p.runeOwners[0].effectToken);
    const auto token=f.p.runeOwners[0].effectToken;f.cast(900100);
    assert(f.p.runeOwners[0].effectToken==token&&f.p.runeTypes[1]==LocalRuneType::Blood); // refresh != REAL
    f.p.runeCooldownMs[1]=5000;f.cast(900102);
    assert(f.p.runeTypes[0]==LocalRuneType::Death&&f.p.runeCooldownMs[0]==10000); // active owner survives hit
    assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900100},{&f.p},f.why));
    assert(f.p.runeTypes[0]==LocalRuneType::Blood&&!f.p.runeOwners[0].effectToken&&f.p.runeCooldownMs[0]==10000);
    f.p.runeCooldownMs={};f.cast(900100);f.p.statAuras[0].remainingMs=1;
    f.game.tick(.25f,{&f.p});assert(f.p.runeTypes==kLocalBaseRuneTypes);
    f.p.runeCooldownMs.fill(1000);f.cast(900100);assert(f.p.runeTypes==kLocalBaseRuneTypes);
    f.p.runeCooldownMs={};f.cast(900100);assert(f.p.runeTypes==kLocalBaseRuneTypes); // initial zero ready still remembers REAL
    f.p.statAuras.clear();f.cast(900100);assert(f.p.runeTypes[0]==LocalRuneType::Death);
    f.p.dead=true;f.game.tick(0,{&f.p});assert(f.p.runeTypes==kLocalBaseRuneTypes);
    std::cout<<"PASS rune aura lifecycle: actual casts, no refresh reconversion, active-hit retention, cancel/expiry/death and zero-ready application\n";
}
void identitiesAndSave() {
    Fixture f;auto& d=f.c->spells[0];d.runeConversions[1]={LocalRuneType::Unholy,1,true};
    f.cast(900100);const auto old=f.p.statAuras[0];assert(old.runeEffectTokens[0]!=old.runeEffectTokens[1]);
    f.p.runeCooldownMs[0]=4321;const auto cd=f.p.runeCooldownMs;f.p.runeGraceMs.fill(1234);
    Writer saved;writeProgress(saved,f.p);auto changed=f.p;changed.runeTypes=kLocalBaseRuneTypes;changed.runeOwners={};
    changed.statAuras[0].runeEffectTokens={};Writer identical;writeProgress(identical,changed);assert(saved.bytes==identical.bytes);
    LocalRealmPlayer restored=f.p;Reader reader(saved.bytes.data(),saved.bytes.size());assert(readProgress(reader,restored)&&reader.done());
    assert((restored.runeTypes==kLocalBaseRuneTypes&&restored.runeOwners==std::array<LocalRuneConversionOwner,6>{}));
    assert((restored.statAuras[0].runeEffectTokens==std::array<uint64_t,3>{}));
    f.game.initializePlayer(restored,false);assert(restored.runeTypes[0]==LocalRuneType::Blood&&restored.runeTypes[1]==LocalRuneType::Death&&restored.runeTypes[2]==LocalRuneType::Death);
    assert(restored.runeCooldownMs==cd&&restored.runeGraceMs==LocalRuneGrace{}&&restored.runeOwners[1].effectToken!=old.runeEffectTokens[0]);
    f.p.statAuras.clear();f.cast(900101);const auto current=f.p.runeOwners;
    auto state=localPlayerRuneState(f.p);assert(!removeLocalRuneConversion(state,old.runeEffectTokens[0]));
    assert(state.owners==current);
    std::cout<<"PASS rune aura identity/save: distinct effect tokens, stale removal isolation, Save55 tokens omitted, fresh login ownership with retained recharge\n";
}
void orphanBoundaries() {
    // The public execute boundary must clean up even when the requested cast
    // is refused. None of these removals may refill recharge or grace.
    for(unsigned condition=0;condition<9;++condition) {
        Fixture f;f.cast(900100);f.p.runeCooldownMs[0]=6789;f.p.runeGraceMs[0]=2345;
        const auto cd=f.p.runeCooldownMs,grace=f.p.runeGraceMs;
        switch(condition) {
        case 0: ++f.p.mapId;break;
        case 1: ++f.p.instanceId;break;
        case 2: f.p.statAuras[0].casterGuid=2;break;
        case 3: f.p.statAuras[0].remainingMs=0;break;
        case 4: f.c->spells.erase(f.c->spells.begin());break;
        case 5: f.c->spells[0].unsupportedReason="fixture rejected profile";break;
        case 6: f.p.classId=1;break;
        case 7: f.p.health=0;break;
        case 8: f.c->spells[0].runeConversions[0].count=7;break;
        }
        assert(!f.game.execute(f.p,{LocalAction::CastSpell,f.p.guid,900999},{&f.p},f.why));
        assert(f.p.runeTypes==kLocalBaseRuneTypes&&!f.p.runeOwners[0].effectToken);
        assert(f.p.runeCooldownMs==cd&&f.p.runeGraceMs==grace);
    }
    Fixture f;f.cast(900100);f.p.runeCooldownMs[0]=10001;
    const auto invalid=f.p.runeCooldownMs;const auto state=localPlayerRuneState(f.p);
    assert(!consumeLocalAuraRunes(f.p,*f.c,1,true));
    assert(f.p.runeCooldownMs==invalid&&localPlayerRuneState(f.p)==state);
    std::cout<<"PASS rune aura boundaries: refused-cast cleanup of nine orphan conditions without recharge/grace, invalid consumption atomic\n";
}
void concurrentOwners() {
    Fixture f;f.cast(900100);const auto first=f.p.runeOwners[0].effectToken;
    f.cast(900101);const auto second=f.p.runeOwners[1].effectToken;
    assert(first&&second&&first!=second&&f.p.runeOwners[0].effectToken==first);
    assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900100},{&f.p},f.why));
    assert(f.p.runeTypes[0]==LocalRuneType::Blood&&f.p.runeTypes[1]==LocalRuneType::Death);
    assert(!f.p.runeOwners[0].effectToken&&f.p.runeOwners[1].effectToken==second);
    f.cast(900102); // restored native Blood takes priority over the other aura's Death
    assert(f.p.runeCooldownMs[0]==10000&&!f.p.runeCooldownMs[1]&&f.p.runeOwners[1].effectToken==second);
    assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900101},{&f.p},f.why));
    assert(f.p.runeTypes==kLocalBaseRuneTypes&&f.p.runeCooldownMs[0]==10000);
    std::cout<<"PASS rune aura concurrency: independent live owners, exact cancellation and native-before-Death actual cast selection\n";
}
}
int main(){std::cout.setf(std::ios::unitbuf);static_assert(SaveVersion>=103&&Version==lan::GameplayVersion) /* 4.1669 */;importCases();lifecycle();identitiesAndSave();orphanBoundaries();concurrentOwners();return 0;} // 4.1747 at least that save format (the version moves on)
