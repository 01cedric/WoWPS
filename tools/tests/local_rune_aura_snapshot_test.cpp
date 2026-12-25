// Share the authored importer/cast fixture, not the old test main.
#define main existingRuneAuraTestsMain
#include "local_rune_aura_test.cpp"
#undef main
#include "game/local_aura_presentation.hpp"
namespace {
void addModifiers(Fixture& f) {
    f.c->spells[0].spellFamilyFlags[0]=1;
    f.c->spells[0].runeConversions[1]={LocalRuneType::Unholy,1,true};
    LocalSpellDefinition t;t.id=900500;t.spellFamily=15;t.passive=true;t.allowableClasses=32;
    t.talentId=42;t.talentRank=1;
    t.passiveCastModifiers[0]={8,true,true,false,100,{1,0,0}};
    t.passiveCastModifiers[1]={3,false,true,false,1,{1,0,0}};
    t.passiveCastModifiers[2]={1,true,true,false,100,{1,0,0}};
    f.c->spells.push_back(t);f.p.talents={{42,1}};
}
void modifiedApplicationRefresh() {
    Fixture f;addModifiers(f);f.cast(900100);
    auto& a=f.p.statAuras[0];assert(a.hasRuneAuraSnapshot&&a.applicationDurationMs==40000&&a.remainingMs==40000);
    assert((a.runeAuraCounts==std::array<uint8_t,3>{3,2,0}));
    assert(localOwnerAuraAt(f.p,*f.c,0).durationMs==40000);
    for(unsigned i=0;i<4;++i)assert(f.p.runeTypes[i]==LocalRuneType::Death&&f.p.runeOwners[i].effectToken);
    // Move the elapsed clock beyond the unmodified twenty-second definition.
    a.remainingMs=19001;f.game.tick(.001f,{&f.p});
    assert(f.p.statAuras.size()==1&&f.p.statAuras[0].remainingMs==19000);
    assert(localOwnerAuraAt(f.p,*f.c,0).durationMs==40000&&localOwnerAuraAt(f.p,*f.c,0).remainingMs==19000);
    for(unsigned i=0;i<4;++i)assert(f.p.runeTypes[i]==LocalRuneType::Death&&f.p.runeOwners[i].effectToken);
    const auto tokens=a.runeEffectTokens;
    const auto owners=f.p.runeOwners;
    f.p.talents.clear();f.c->spells[0].runeConversions[0].count=0;f.c->spells[0].runeConversions[1].count=0;
    f.cast(900100);assert(f.p.statAuras[0].runeEffectTokens==tokens&&f.p.runeOwners==owners);
    assert((f.p.statAuras[0].runeAuraCounts==std::array<uint8_t,3>{}));
    assert(f.p.statAuras[0].applicationDurationMs==20000);
    assert(localOwnerAuraAt(f.p,*f.c,0).durationMs==20000);
    Writer zero;writeProgress(zero,f.p);auto restored=f.p;
    Reader zr(zero.bytes.data(),zero.bytes.size());assert(readProgress(zr,restored)&&zr.done());
    f.game.initializePlayer(restored,false);
    assert((restored.statAuras.size()==1&&restored.statAuras[0].hasRuneAuraSnapshot&&
           restored.statAuras[0].runeAuraCounts==std::array<uint8_t,3>{}&&restored.runeTypes==kLocalBaseRuneTypes));
    const auto restoredTokens=restored.statAuras[0].runeEffectTokens;
    assert(localOwnerAuraAt(restored,*f.c,0).durationMs==20000);
    assert(restoredTokens!=tokens&&restoredTokens[0]&&restoredTokens[1]);
    f.game.tick(0,{&restored});assert(restored.statAuras[0].runeEffectTokens==restoredTokens&&restored.runeTypes==kLocalBaseRuneTypes);
    assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900100},{&f.p},f.why));
    assert(f.p.runeTypes==kLocalBaseRuneTypes);
    Fixture expired;addModifiers(expired);expired.cast(900100);
    expired.p.statAuras[0].remainingMs=1;expired.game.tick(.001f,{&expired.p});
    assert(expired.p.runeTypes==kLocalBaseRuneTypes);
    std::cout<<"PASS rune snapshot application: ALL_EFFECTS then exact slot modifier, doubled real duration, zero-count refresh keeps owners/tokens until exact cancellation\n";
}
void saveRestoreLegacy() {
    Fixture f;addModifiers(f);f.cast(900100);f.p.runeCooldownMs[0]=4321;
    const auto before=f.p.statAuras[0];Writer w;writeProgress(w,f.p);
    auto restored=f.p;Reader r(w.bytes.data(),w.bytes.size());assert(readProgress(r,restored)&&r.done());
    restored.statAuras[0].remainingMs=30000;
    restored.talents.clear();f.game.initializePlayer(restored,false);
    assert(restored.statAuras.size()==1&&restored.statAuras[0].remainingMs==30000);
    const auto view=localOwnerAuraAt(restored,*f.c,0);
    assert(view.durationMs==40000&&view.remainingMs==30000&&view.casterGuid==restored.guid);
    assert(restored.statAuras[0].runeAuraCounts==before.runeAuraCounts&&restored.statAuras[0].applicationDurationMs==40000);
    assert(restored.statAuras[0].runeEffectTokens!=before.runeEffectTokens&&restored.runeCooldownMs[0]==4321);
    assert(restored.runeTypes[0]==LocalRuneType::Blood&&restored.runeTypes[1]==LocalRuneType::Death&&
           restored.runeTypes[2]==LocalRuneType::Death&&restored.runeTypes[3]==LocalRuneType::Death);
    Writer oldMasked;writeProgress(oldMasked,f.p,54);restored=f.p;
    Reader mr(oldMasked.bytes.data(),oldMasked.bytes.size());assert(readProgress(mr,restored,54)&&mr.done());
    assert(!restored.statAuras[0].hasRuneAuraSnapshot);
    f.game.initializePlayer(restored,false);assert(restored.statAuras.empty()&&restored.runeTypes==kLocalBaseRuneTypes);
    Fixture plain;plain.cast(900100);Writer legacy;writeProgress(legacy,plain.p,54);restored=plain.p;
    Reader lr(legacy.bytes.data(),legacy.bytes.size());assert(readProgress(lr,restored,54)&&lr.done());
    plain.game.initializePlayer(restored,false);assert(restored.statAuras.size()==1&&restored.statAuras[0].hasRuneAuraSnapshot);
    assert(restored.statAuras[0].runeAuraCounts[0]==1&&restored.statAuras[0].applicationDurationMs==20000);
    std::cout<<"PASS rune snapshot Save55/login: stored counts/duration survive removed talent without timer refill, fresh session tokens, mask-free Save54 hydration and unknown legacy modified aura refusal\n";
}
void invalidCastAndCodec() {
    for(unsigned condition=0;condition<3;++condition) {
        Fixture f;addModifiers(f);f.p.runeCooldownMs.fill(5000);f.p.runeGraceMs.fill(123);
        if(condition==0)f.c->spells.back().passiveCastModifiers[0].amount=1000;
        if(condition==1)f.c->spells[0].durationMs=600000;
        if(condition==2)f.c->spells.back().passiveCastModifiers[2].amount=-100;
        const auto cd=f.p.runeCooldownMs,grace=f.p.runeGraceMs;const auto mana=f.p.mana;
        f.p.globalCooldownMs=0;f.p.cooldowns.clear();
        assert(!f.game.execute(f.p,{LocalAction::CastSpell,f.p.guid,900100},{&f.p},f.why));
        assert(f.p.statAuras.empty()&&f.p.runeCooldownMs==cd&&f.p.runeGraceMs==grace&&f.p.mana==mana);
    }
    Fixture f;addModifiers(f);f.cast(900100);f.p.talents.clear();
    Writer current,old;writeProgress(current,f.p);writeProgress(old,f.p,54);
    Writer legacy56,save57;writeProgress(legacy56,f.p,56);writeProgress(save57,f.p,57);
    assert(save57.bytes.size()==legacy56.bytes.size()+4); // Save57 appends the four-byte honor field to Save56.
    // Save57/61 currencies; Save72/73 two more fields per stat aura; Save74 cold weather flying; Save75 played time.
    const size_t currencyBytes=(SaveVersion>=57?4:0)+(SaveVersion>=61?4:0)+
        f.p.statAuras.size()*((SaveVersion>=72?2:0)+(SaveVersion>=73?4:0))+(SaveVersion>=74?1:0)+(SaveVersion>=75?9:0);
    // Keep the old size guarantee at the last version the layout described.
    Writer save75;writeProgress(save75,f.p,75);
    assert(save75.bytes.size()==legacy56.bytes.size()+currencyBytes);
    assert(save75.bytes.size()==old.bytes.size()+8+currencyBytes);
    // Save89+ includes variable inventory and banking fields before the aura.
    // Locate its bit in a same-version pair instead of assuming those fields
    // never move. Check the entire remaining wire image for accidental drift.
    auto off=f.p;assert(off.statAuras.size()==1&&off.statAuras[0].hasRuneAuraSnapshot);
    off.statAuras[0].hasRuneAuraSnapshot=false;
    Writer plain;writeProgress(plain,off);
    assert(plain.bytes.size()==current.bytes.size());
    const size_t flag=std::mismatch(plain.bytes.begin(),plain.bytes.end(),current.bytes.begin()).second-current.bytes.begin();
    assert(flag+8<=current.bytes.size());
    assert(current.bytes[flag]==1&&plain.bytes[flag]==0&&current.bytes[flag+1]==3&&current.bytes[flag+2]==2);
    plain.bytes[flag]=1;assert(plain.bytes==current.bytes);
    for(unsigned condition=0;condition<5;++condition) {
        auto bytes=current.bytes;
        if(condition==0)bytes[flag]=2;
        if(condition==1)bytes[flag+1]=7;
        if(condition==2)bytes[flag]=0;
        if(condition>=3){Writer duration;duration.u32(condition==3?0:600001);
            std::copy(duration.bytes.begin(),duration.bytes.end(),bytes.begin()+flag+4);}
        auto q=f.p;Reader bad(bytes.data(),bytes.size());assert(!readProgress(bad,q));
    }
    for(size_t n=0;n<current.bytes.size();++n){auto q=f.p;Reader shortRead(current.bytes.data(),n);assert(!readProgress(shortRead,q));}
    std::cout<<"PASS rune snapshot bounds/codec: over-range count/duration and zero duration refused before costs; Save57 honor and later currencies append after Save56, Save54 omits the eight-byte rune-aura snapshot, invalid flags/counts/durations and all truncated payloads refused\n";
}
}
int main(){std::cout.setf(std::ios::unitbuf);static_assert(SaveVersion>=103&&Version==lan::GameplayVersion) /* 4.1669 */;modifiedApplicationRefresh();saveRestoreLegacy();invalidCastAndCodec();} // 4.1747 at least that save format (the version moves on)
