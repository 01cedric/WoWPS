// Actual gameplay/codec integration. Authored profiles are not an original-DBC census.
#define main existingRuneAuraTestsMain
#include "local_rune_aura_test.cpp"
#undef main
#include "game/local_aura_presentation.hpp"
#include "game/local_arcane.hpp"
namespace {
void normalDurationProfile(Fixture& f) {
    auto& d=f.c->spells[0];d.runeConversions={};d.resourceType=6;d.mana=0;
    d.buffArmor=20;d.spellFamilyFlags[0]=1;
    LocalSpellDefinition talent;talent.id=900500;talent.spellFamily=15;
    talent.passive=true;talent.allowableClasses=32;talent.talentId=42;talent.talentRank=1;
    talent.passiveCastModifiers[0]={1,true,true,false,100,{1,0,0}};
    f.c->spells.push_back(talent);f.p.talents={{42,1}};
}
void actualCastAndRefresh() {
    Fixture f;normalDurationProfile(f);f.cast(900100);
    assert(f.p.statAuras.size()==1&&f.p.statAuras[0].remainingMs==40000);
    assert(!f.p.statAuras[0].hasRuneAuraSnapshot);
    const auto initial=localOwnerAuraAt(f.p,*f.c,0);
    if(initial.durationMs!=40000)std::cerr<<"REPRO ordinary modified aura: real remaining="<<initial.remainingMs
        <<" but presented maximum="<<initial.durationMs<<" (expected40000)\n";
    assert(initial.durationMs==40000);
    f.p.talents.clear();f.p.statAuras[0].remainingMs=19001;
    f.game.tick(.001f,{&f.p});
    assert(f.p.statAuras.size()==1&&f.p.statAuras[0].remainingMs==19000);
    assert(localOwnerAuraAt(f.p,*f.c,0).durationMs==40000);
    f.cast(900100);
    assert(f.p.statAuras.size()==1&&f.p.statAuras[0].remainingMs==20000);
    assert(localOwnerAuraAt(f.p,*f.c,0).durationMs==20000);
    assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900100},{&f.p},f.why));
    assert(f.p.statAuras.empty());
    std::cout<<"PASS ordinary aura actual cast: modified application maximum survives talent removal and tick past raw definition; refresh uses new duration; confirmed cancellation\n";
}
void actualSaveAndLogin() {
    Fixture f;normalDurationProfile(f);f.cast(900100);f.p.statAuras[0].remainingMs=30000;
    Writer save;writeProgress(save,f.p);auto restored=f.p;
    Reader reader(save.bytes.data(),save.bytes.size());assert(readProgress(reader,restored)&&reader.done());
    restored.talents.clear();f.game.initializePlayer(restored,false);
    assert(restored.statAuras.size()==1&&restored.statAuras[0].remainingMs==30000);
    const auto view=localOwnerAuraAt(restored,*f.c,0);
    assert(view.durationMs==40000&&view.remainingMs==30000&&view.casterGuid==restored.guid);
    std::cout<<"PASS ordinary aura actual progress/save/login: original modified maximum and remaining time survive removed talent without invented refill\n";
}
void durationBoundsAndLegacy() {
    Fixture f;normalDurationProfile(f);f.cast(900100);
    Writer now,old,version56,save57;writeProgress(now,f.p);writeProgress(old,f.p,55);
    writeProgress(version56,f.p,56);writeProgress(save57,f.p,57);
    assert(save57.bytes.size()==version56.bytes.size()+4); // Save57 adds honor to Save56.
    // Save57/61 currencies; Save72/73 two more fields per stat aura; Save74 cold weather flying; Save75 played time.
    // Later saves (76..current) add fields unrelated to the stat auras, so the sizes are compared at Save75.
    Writer save75;writeProgress(save75,f.p,75);
    const size_t currencyBytes=4+4+f.p.statAuras.size()*(2+4)+1+9;
    assert(save75.bytes.size()==old.bytes.size()+currencyBytes&&
           save75.bytes.size()==version56.bytes.size()+currencyBytes);
    // The application maximum's place in the current layout: the first byte a save without it (0, unknown) differs in.
    auto unknownMaximum=f.p;unknownMaximum.statAuras[0].applicationDurationMs=0;
    Writer withoutMaximum;writeProgress(withoutMaximum,unknownMaximum);
    assert(withoutMaximum.bytes.size()==now.bytes.size());
    const auto firstDifference=std::mismatch(now.bytes.begin(),now.bytes.end(),withoutMaximum.bytes.begin()).first-now.bytes.begin();
    // Writer.u32 is network order. 40000 has two leading zero bytes, so the
    // first differing byte is inside the field, not the beginning of it.
    assert(firstDifference>=2);const size_t offset=size_t(firstDifference)-2;
    assert(offset+4<=now.bytes.size());Reader encodedMaximum(now.bytes.data()+offset,4);
    assert(encodedMaximum.u32()==40000&&encodedMaximum.done());
    auto restored=f.p;Reader lr(old.bytes.data(),old.bytes.size());
    assert(readProgress(lr,restored,55)&&lr.done()&&!restored.statAuras[0].applicationDurationMs);
    restored.talents.clear();f.game.initializePlayer(restored,false);
    assert(restored.statAuras.size()==1&&restored.statAuras[0].remainingMs==40000);
    assert(localOwnerAuraAt(restored,*f.c,0).durationMs==20000); // Legacy unknown, not reconstructed.
    Reader oldReject(now.bytes.data(),now.bytes.size());assert(!readProgress(oldReject,restored,55));
    for(const uint32_t maximum:{0u,39999u,7200000u,7200001u,UINT32_MAX}) { // 4.229 up to 2 h
        auto bytes=now.bytes;Writer encoded;encoded.u32(maximum);
        std::copy(encoded.bytes.begin(),encoded.bytes.end(),bytes.begin()+offset);
        Reader r(bytes.data(),bytes.size());auto q=f.p;
        const bool admitted=readProgress(r,q);
        if(admitted!=(maximum==0||maximum==7200000))std::cerr<<"Codec maximum="<<maximum<<" offset="<<offset
            <<" admitted="<<admitted<<" rows="<<q.statAuras.size()<<" remaining="
            <<(q.statAuras.empty()?0:q.statAuras[0].remainingMs)<<" actualMaximum="
            <<(q.statAuras.empty()?0:q.statAuras[0].applicationDurationMs)<<'\n';
        assert(admitted==(maximum==0||maximum==7200000));
        if(admitted)assert(r.done());
    }
    for(size_t n=0;n<now.bytes.size();++n){auto q=f.p;Reader shortRead(now.bytes.data(),n);assert(!readProgress(shortRead,q));}
    for(const int modifier:{-100}) {
        Fixture bad;normalDurationProfile(bad);
        bad.c->spells.back().passiveCastModifiers[0].amount=modifier;
        const auto mana=bad.p.mana;bad.p.globalCooldownMs=0;bad.p.cooldowns.clear();
        assert(!bad.game.execute(bad.p,{LocalAction::CastSpell,bad.p.guid,900100},{&bad.p},bad.why));
        assert(bad.p.statAuras.empty()&&bad.p.mana==mana);
    }
    Fixture capped;normalDurationProfile(capped);capped.c->spells[0].durationMs=3600000;
    capped.cast(900100);assert(capped.p.statAuras[0].remainingMs==3600000&&
        capped.p.statAuras[0].applicationDurationMs==3600000); // Existing CalcMaxDuration cap.
    Fixture indefinite;normalDurationProfile(indefinite);
    indefinite.c->spells[0].durationMs=0;indefinite.c->spells[0].indefiniteDuration=true;
    // The shipping permanent-aura profile is a stat-system effect, not the
    // finite armor-only fixture. Do not broaden production admission for a test.
    indefinite.c->spells[0].buffStats[0]=1;
    indefinite.cast(900100);assert(indefinite.p.statAuras[0].remainingMs==kLocalIndefiniteStatAuraMs);
    assert(!indefinite.p.statAuras[0].applicationDurationMs&&validLocalStatAuras(indefinite.p));
    indefinite.game.tick(.001f,{&indefinite.p});assert(localOwnerAuraAt(indefinite.p,*indefinite.c,0).durationMs==0);
    indefinite.p.statAuras[0].applicationDurationMs=1;assert(!validLocalStatAuras(indefinite.p));
    std::cout<<"PASS stat duration Save57: Save55/56 legacy layouts omit four honor bytes; strict zero maximum, explicit unknown legacy fallback, finite/indefinite/overflow/pre-cost bounds and every truncated payload\n";
}
void periodicAndShortened() {
    for(const int modifier:{100,-50}) {
        Fixture f;normalDurationProfile(f);auto& d=f.c->spells[0];
        d.buffHealthPctPerTick=1;d.buffHealthPctIntervalMs=1000;
        f.c->spells.back().passiveCastModifiers[0].amount=modifier;f.cast(900100);
        const uint32_t maximum=modifier==100?40000:10000;
        assert(f.p.statAuras[0].applicationDurationMs==maximum);
        f.p.health=1;
        auto count=[&]{const auto events=f.game.combatEvents();return std::count_if(events.begin(),events.end(),
            [](const auto& e){return e.kind==LocalCombatEventKind::PeriodicHeal;});};
        // The authority bounds frames to250ms and retains fractional millis.
        // 0.249f is BELOW249ms as float; use999.5ms followed by0.5ms instead.
        const auto before=count();f.game.tick(.2495f,{&f.p});
        for(unsigned frame=0;frame<3;++frame)f.game.tick(.25f,{&f.p});
        assert(f.p.statAuras[0].remainingMs==maximum-999&&count()==before);
        f.game.tick(.0005f,{&f.p});assert(count()==before+1);
        f.p.talents.clear();f.p.statAuras[0].remainingMs=1;
        f.game.tick(.001f,{&f.p});assert(f.p.statAuras.empty()&&count()==before+2);
    }
    std::cout<<"PASS stat duration actual periodic clock: extended and shortened applications tick first at1000ms, expire with final periodic tick and preserve maximum after talent removal\n";
}
void internalFixedAndMismatches() {
    auto c=std::make_shared<LocalWorldContent>();LocalSpellDefinition child;
    child.id=36032;child.arcaneBlastProfile=2;child.triggeredOnly=child.clientSpell=true;
    child.allowableClasses=128;child.durationMs=6000;child.maxAuraStacks=4;c->spells.push_back(child);
    LocalRealmPlayer p;p.classId=8;p.guid=1;p.health=p.maxHealth=100;
    p.level=80;p.gameplayInitialized=true; // Exercise saved authority login, not new-character seeding.
    LocalSpellDefinition cast;cast.arcaneBlastProfile=1;
    assert(applyLocalArcaneBlast(p,*c,cast)&&p.statAuras[0].applicationDurationMs==6000);
    p.statAuras[0].remainingMs=1;assert(applyLocalArcaneBlast(p,*c,cast));
    assert(p.statAuras[0].remainingMs==6000&&p.statAuras[0].applicationDurationMs==6000);
    LocalGameplay game;game.useContent(c);game.tick(0,{});
    p.statAuras[0].applicationDurationMs=7000;game.initializePlayer(p,false);assert(p.statAuras.empty());
    Fixture mismatch;normalDurationProfile(mismatch);mismatch.cast(900100);
    mismatch.p.statAuras[0].hasRuneAuraSnapshot=true; // Canonical counts, wrong profile.
    mismatch.game.initializePlayer(mismatch.p,false);assert(mismatch.p.statAuras.empty());
    Fixture noHydration;noHydration.cast(900100);noHydration.p.statAuras[0].hasRuneAuraSnapshot=false;
    noHydration.p.statAuras[0].runeAuraCounts={};
    noHydration.game.initializePlayer(noHydration.p,false);assert(noHydration.p.statAuras.empty());
    std::cout<<"PASS stat duration internal boundaries: ArcaneBlast fixed6s refresh, tampered maximum refused, Rune/normal profile mismatch and nonlegacy Rune hydration refused\n";
}
}
int main(){std::cout.setf(std::ios::unitbuf);static_assert(SaveVersion>=103&&Version==lan::GameplayVersion) /* 4.1669 */; // 4.1747 at least that save format (the version moves on)
    actualCastAndRefresh();actualSaveAndLogin();durationBoundsAndLegacy();periodicAndShortened();internalFixedAndMismatches();}
