// Authored admitted-shape profiles, not original-DBC or PS4 acceptance.
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_aura_identity.hpp"
#include <iostream>
namespace {
struct LinkedFixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string why;
    LinkedFixture() {
        LocalSpellDefinition parent;parent.id=900100;parent.clientSpell=true;
        parent.allowableClasses=4;parent.spellFamily=9;parent.spellFamilyFlags[0]=0x80000;
        parent.resourceType=0;parent.indefiniteDuration=true;parent.buffRangedAttackPower=230;
        parent.linkedAuraSpell=900200;
        LocalSpellDefinition child;child.id=900200;child.clientSpell=true;
        child.allowableClasses=4;child.indefiniteDuration=true;child.buffDodgePct=18;
        child.triggeredOnly=true;child.linkedAuraChild=true;
        c->spells={parent,child};p.classId=3;p.level=80;p.knownSpells={parent.id};
        p.mana=p.maxMana=100000;game.useContent(c);game.tick(0,{});
    }
    void cast(uint32_t id=900100){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();
        const bool ok=game.execute(p,{LocalAction::CastSpell,p.guid,id},{&p},why);
        if(!ok)std::cerr<<"Linked cast refused: "<<why<<'\n';assert(ok);}
};
void permanentActualLogin() {
    LinkedFixture f;f.cast();assert(f.p.statAuras.size()==2&&validLocalStatAuras(f.p));
    assert(localTimedBuffTotals(f.p,*f.c).dodgePct==18);
    for(const auto& a:f.p.statAuras)assert(a.remainingMs==kLocalIndefiniteStatAuraMs&&!a.applicationDurationMs);
    Writer save;writeProgress(save,f.p);auto restored=f.p;
    Reader r(save.bytes.data(),save.bytes.size());assert(readProgress(r,restored)&&r.done());
    assert(reloadedStatAurasMatch(restored.statAuras,f.p.statAuras));
    f.game.initializePlayer(restored,false);
    if(restored.statAuras.size()!=2)std::cerr<<"REPRO permanent linked child: actual cast/save had2 rows; authority login kept"
        <<restored.statAuras.size()<<", dodge="<<localTimedBuffTotals(restored,*f.c).dodgePct<<" (expected18)\n";
    assert(restored.statAuras.size()==2&&localTimedBuffTotals(restored,*f.c).dodgePct==18);
    for(size_t i=0;i<2;++i){const auto view=localOwnerAuraAt(restored,*f.c,i);
        assert(!view.durationMs&&!view.remainingMs&&view.casterGuid==restored.guid);}
    std::cout<<"PASS permanent linked actual cast/save/authority-login: both rows and dodge retained, indefinite owner presentation\n";
}
void malformedAndOrphans() {
    for(unsigned condition=0;condition<12;++condition) {
        LinkedFixture f;f.cast();auto restored=f.p;
        switch(condition) {
        case 0: restored.statAuras.erase(restored.statAuras.begin());break;
        case 1: restored.statAuras[0].remainingMs=0;break;
        case 2: restored.statAuras[0].remainingMs=5000;break;
        case 3: ++restored.statAuras[0].mapId;break;
        case 4: ++restored.statAuras[0].instanceId;break;
        case 5: restored.statAuras[1].casterGuid=2;break;
        case 6: f.c->spells[0].unsupportedReason="authored retired parent";break;
        case 7: f.c->spells[0].linkedAuraSpell=0;break;
        case 8: restored.dead=true;f.c->spells[1].deathPersistent=true;break;
        case 9: restored.classId=1;break;
        case 10: f.c->spells[0].passive=true;break;
        case 11: f.c->spells[0].maxAuraStacks=0;break;
        }
        f.game.initializePlayer(restored,false);
        assert(std::none_of(restored.statAuras.begin(),restored.statAuras.end(),[](const auto& a){return a.spellId==900200;}));
        assert(!localTimedBuffTotals(restored,*f.c).dodgePct);
    }
    LinkedFixture finite;finite.c->spells[0].indefiniteDuration=false;finite.c->spells[0].durationMs=20000;
    finite.c->spells[0].linkedAuraSpell=0;finite.cast();
    finite.p.statAuras[0].remainingMs=kLocalIndefiniteStatAuraMs;finite.p.statAuras[0].applicationDurationMs=0;
    finite.game.initializePlayer(finite.p,false);assert(finite.p.statAuras.empty());
    // Internal triggered finite definitions must not reinterpret UINT_MAX as
    // a freshly replenished full finite timer either.
    finite.p.statAuras={{900200,kLocalIndefiniteStatAuraMs,finite.p.mapId,finite.p.instanceId,finite.p.guid}};
    finite.c->spells[1].linkedAuraChild=false;finite.c->spells[1].indefiniteDuration=false;finite.c->spells[1].durationMs=20000;
    finite.game.initializePlayer(finite.p,false);assert(finite.p.statAuras.empty());
    std::cout<<"PASS permanent linked login guards: twelve orphan/parent/caster/map/instance/class/death cases, no orphan stats and malformed finite/indefinite marker refusal without refill\n";
}
void lifecycleAndLegacy() {
    LinkedFixture f;f.cast();const auto parent=f.p.statAuras[0].applicationGeneration;
    const auto child=f.p.statAuras[1].applicationGeneration;assert(parent&&child&&parent!=child);
    f.cast();assert(f.p.statAuras.size()==2&&f.p.statAuras[0].applicationGeneration==parent&&f.p.statAuras[1].applicationGeneration==child);
    for(unsigned frame=0;frame<16;++frame)f.game.tick(.25f,{&f.p});
    assert(f.p.statAuras.size()==2&&localTimedBuffTotals(f.p,*f.c).dodgePct==18);
    for(uint32_t version:{54u,55u,56u}) {
        Writer save;writeProgress(save,f.p,version);auto restored=f.p;Reader r(save.bytes.data(),save.bytes.size());
        assert(readProgress(r,restored,version)&&r.done()&&reloadedStatAurasMatch(restored.statAuras,f.p.statAuras));
        f.game.initializePlayer(restored,false);assert(restored.statAuras.size()==2);
        f.game.tick(0,{&restored});assert(restored.statAuras.size()==2&&restored.statAuras[1].applicationGeneration!=child);
    }
    auto persistent=f.p;f.c->spells[0].deathPersistent=f.c->spells[1].deathPersistent=true;
    persistent.dead=true;f.game.initializePlayer(persistent,false);assert(persistent.statAuras.size()==2);
    assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900100},{&f.p},f.why));assert(f.p.statAuras.empty());
    f.cast();assert(f.p.statAuras[1].applicationGeneration!=child);
    // Replacement is an authored second aspect, exercising production
    // SpellSpecific exclusivity, not claiming an original rank census.
    auto replacement=f.c->spells[0];replacement.id=900101;replacement.linkedAuraSpell=0;
    f.c->spells.insert(f.c->spells.begin()+1,replacement);f.p.knownSpells.push_back(replacement.id);f.cast(replacement.id);
    assert(f.p.statAuras.size()==1&&f.p.statAuras[0].spellId==replacement.id&&!localTimedBuffTotals(f.p,*f.c).dodgePct);
    f.cast();assert(f.p.statAuras.size()==2);
    f.c->spells[0].deathPersistent=f.c->spells.back().deathPersistent=false;
    f.p.dead=true;f.game.tick(0,{&f.p});assert(f.p.statAuras.empty());
    LinkedFixture classChange;classChange.cast();classChange.p.classId=1;classChange.game.tick(0,{&classChange.p});assert(classChange.p.statAuras.empty());
    std::cout<<"PASS permanent linked lifecycle: fresh/session-only child identity, exact refresh, tick, Save54/55/56 login, death-persistent pair, cancellation/recast, aspect replacement, death and class-change cleanup\n";
}
}
int main(){std::cout<<std::unitbuf;permanentActualLogin();malformedAndOrphans();lifecycleAndLegacy();return 0;}
