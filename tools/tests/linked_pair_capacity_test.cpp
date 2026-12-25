// Authored admitted-shape actual casts, not original-DBC acceptance.
#define main priorPermanentLinkedMain
#include "permanent_linked_aura_login_test.cpp"
#undef main
namespace {
void ordinaryCasts(LinkedFixture& f,unsigned count) {
    for(unsigned i=0;i<count;++i) {
        LocalSpellDefinition d;d.id=901000+i;d.clientSpell=true;d.allowableClasses=4;
        d.durationMs=60000;d.buffArmor=1;d.resourceType=0;
        f.c->spells.push_back(d);f.p.knownSpells.push_back(d.id);f.cast(d.id);
        assert(f.p.statAuras.size()==i+1);
    }
}
LocalStatAura* held(LinkedFixture& f,uint32_t id) {
    const auto it=std::find_if(f.p.statAuras.begin(),f.p.statAuras.end(),[&](const auto& a){return a.spellId==id;});
    return it==f.p.statAuras.end()?nullptr:&*it;
}
void refuseUnchanged(LinkedFixture& f) {
    f.p.globalCooldownMs=0;f.p.cooldowns.clear();f.p.categoryCooldowns.clear();
    f.c->spells[0].mana=5;f.c->spells[0].globalCooldownMs=1500;f.c->spells[0].cooldownMs=30000;
    const auto before=f.p.statAuras;const auto mana=f.p.mana;
    const auto generation=localAuraApplicationCounter.load();
    assert(!f.game.execute(f.p,{LocalAction::CastSpell,f.p.guid,900100},{&f.p},f.why));
    assert(f.p.statAuras==before&&f.p.mana==mana&&!f.p.globalCooldownMs&&f.p.cooldowns.empty()&&f.p.categoryCooldowns.empty());
    assert(localAuraApplicationCounter.load()==generation);
}
void capacityBoundaries() {
    for(unsigned count:{14u,15u,16u}) {
        LinkedFixture f;ordinaryCasts(f,count);
        if(count<15){f.cast();assert(f.p.statAuras.size()==16&&held(f,900100)&&held(f,900200));}
        else refuseUnchanged(f);
    }
    LinkedFixture expired;ordinaryCasts(expired,16);
    expired.p.statAuras[3].remainingMs=expired.p.statAuras[9].remainingMs=0;
    expired.cast();assert(expired.p.statAuras.size()==16&&held(expired,900100)&&held(expired,900200));
    assert(validLocalStatAuras(expired.p)&&localTimedBuffTotals(expired.p,*expired.c).dodgePct==18);
    std::cout<<"PASS linked-pair capacity:14/15/16 actual ordinary casts, complete pair or unchanged pre-cost refusal, two expired slots reclaimed\n";
}
void fullRefreshAndReplacement() {
    for(bool differentChild:{false,true}) {
        LinkedFixture f;ordinaryCasts(f,14);f.cast();
        const auto parent=held(f,900100)->applicationGeneration,child=held(f,900200)->applicationGeneration;
        f.cast();assert(f.p.statAuras.size()==16&&held(f,900100)->applicationGeneration==parent&&held(f,900200)->applicationGeneration==child);
        auto replacement=f.c->spells[0];replacement.id=900101;
        if(differentChild) {
            auto newChild=*f.c->spell(900200);newChild.id=900201;newChild.buffDodgePct=19;
            replacement.linkedAuraSpell=newChild.id;f.c->spells.insert(f.c->spells.begin()+2,newChild);
        }
        f.c->spells.insert(f.c->spells.begin()+1,replacement);f.p.knownSpells.push_back(replacement.id);
        f.cast(replacement.id);assert(f.p.statAuras.size()==16&&!held(f,900100)&&held(f,900101));
        assert(held(f,differentChild?900201:900200));
        if(differentChild)assert(!held(f,900200)&&held(f,900201)->applicationGeneration!=child);
        else assert(held(f,900200)->applicationGeneration==child);
        f.cast();assert(f.p.statAuras.size()==16&&held(f,900100)&&held(f,900200));
        assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900100},{&f.p},f.why));
        assert(f.p.statAuras.size()==14);f.cast();assert(f.p.statAuras.size()==16&&held(f,900200)->applicationGeneration!=child);
        for(uint32_t version:{54u,55u,56u}) {
            Writer w;writeProgress(w,f.p,version);auto restored=f.p;Reader r(w.bytes.data(),w.bytes.size());
            assert(readProgress(r,restored,version)&&r.done());f.game.initializePlayer(restored,false);
            assert(restored.statAuras.size()==16&&localTimedBuffTotals(restored,*f.c).dodgePct==18);
        }
    }
    std::cout<<"PASS linked-pair full deck: exact refresh, same/different child aspect replacement, cancellation/recast and Save54/55/56 authority login\n";
}
void invalidProfilesAndHeldChildren() {
    for(unsigned condition=0;condition<12;++condition) {
        LinkedFixture f;ordinaryCasts(f,14);auto* child=&f.c->spells[1];
        switch(condition) {
        case 0:f.c->spells.erase(f.c->spells.begin()+1);break;
        case 1:child->unsupportedReason="retired authored child";break;
        case 2:child->linkedAuraChild=false;break;
        case 3:child->indefiniteDuration=false;child->durationMs=10000;break;
        case 4:child->passive=true;break;
        case 5:child->npcOnly=true;break;
        case 6:child->allowableClasses=128;break;
        case 7:child->triggeredOnly=false;break;
        case 8:child->buffDodgePct=0;break;
        case 9:f.c->spells[0].indefiniteDuration=false;f.c->spells[0].durationMs=10000;break;
        case 10:child->proc.flags=1;break;
        case 11:child->durationMs=1;break;
        }
        refuseUnchanged(f);
    }
    for(unsigned mismatch=0;mismatch<3;++mismatch) {
        LinkedFixture f;ordinaryCasts(f,14);f.cast();auto* child=held(f,900200);
        const auto old=child->applicationGeneration;
        if(mismatch==0)child->casterGuid=2;
        if(mismatch==1)++child->mapId;
        if(mismatch==2)++child->instanceId;
        f.cast();assert(f.p.statAuras.size()==16&&held(f,900200)->casterGuid==f.p.guid);
        assert(held(f,900200)->mapId==f.p.mapId&&held(f,900200)->instanceId==f.p.instanceId);
        assert(held(f,900200)->applicationGeneration!=old);
    }
    std::cout<<"PASS linked-pair profile guards: twelve missing/invalid child-parent refusals before costs, foreign caster/map/instance orphan replacement at full deck\n";
}
void actualProcReservation() {
    // Capability composition only: an authored positive linked buff with a
    // heal component, and the strictly admitted Druid Omen/charge contracts.
    // No importer relaxation or claim that an original linked parent heals.
    for(unsigned count:{13u,14u}) {
        LinkedFixture f;ordinaryCasts(f,count);f.p.classId=11;f.p.talents={{827,1}};
        for(auto& d:f.c->spells)d.allowableClasses=1024;
        auto& cast=f.c->spells[0];cast.spellFamily=7;cast.spellFamilyFlags={};cast.heal=1;
        cast.sourceDamageClass=1;cast.omenProcEligible=true;cast.sourceRawCastTimeMs=20000;
        LocalSpellDefinition talent;talent.id=16864;talent.passive=true;talent.allowableClasses=1024;
        talent.talentId=827;talent.talentRank=1;talent.clearcastingProfile=2;talent.buffSelfOnly=true;
        auto& pp=talent.proc;pp.effect=LocalProcEffect::ApplyOwnerAura;pp.spellId=16870;
        pp.amount=1;pp.schoolMask=8;pp.spellFamily=7;pp.spellFamilyFlags={0,2097152,0};
        pp.flags=81924;pp.chance=100;pp.ppm=3.5f;pp.allowTriggered=true;
        pp.hitMask=LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb;
        LocalSpellDefinition charge;charge.id=16870;charge.allowableClasses=1024;charge.triggeredOnly=true;
        charge.durationMs=15000;charge.procParentTalentId=827;charge.clearcastingProfile=4;
        charge.buffSelfOnly=true;charge.schoolMask=8;charge.spellFamily=7;charge.spellFamilyFlags={0,2097152,0};
        charge.chargedCostPct=-100;charge.chargedCostMask={14924799,126879699,263168};
        auto& cp=charge.proc;cp.effect=LocalProcEffect::ConsumeSpellCostCharge;cp.spellId=16870;cp.amount=1;
        cp.schoolMask=8;cp.spellFamily=7;cp.spellFamilyFlags={0,2097152,0};cp.flags=87376;
        cp.chance=100;cp.charges=1;cp.attributesMask=LocalProcRequireManaCost|LocalProcRequireSpellMod;
        cp.phaseMask=LocalProcPhaseCast;cp.hitMask=LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb;
        cp.triggerSpellFamily=7;cp.triggerSpellFamilyFlags=charge.chargedCostMask;
        assert(validLocalProc(talent)&&validLocalProc(charge));
        f.c->spells.insert(f.c->spells.end(),{talent,charge});
        std::sort(f.c->spells.begin(),f.c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        f.cast();assert(f.p.statAuras.size()==16&&held(f,900100)&&held(f,900200));
        bool heal=false,proc=false;
        for(const auto& e:f.game.combatEvents()) {
            if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==900100)heal=true;
            if(e.kind==LocalCombatEventKind::ProcAura&&e.spell==16870&&e.auraApplied)proc=true;
        }
        assert(heal&&proc==(count==13)&&bool(held(f,16870))==(count==13));
        // Removing the pair must release reservations for the next ordinary
        // heal's real callback, rather than suppressing all future procs.
        assert(f.game.execute(f.p,{LocalAction::CancelStatAura,0,900100},{&f.p},f.why));
        LocalSpellDefinition healOnly;healOnly.id=902000;healOnly.allowableClasses=1024;
        healOnly.clientSpell=true;healOnly.heal=1;healOnly.resourceType=0;healOnly.sourceDamageClass=1;
        healOnly.omenProcEligible=true;healOnly.sourceRawCastTimeMs=20000;
        f.c->spells.push_back(healOnly);f.p.knownSpells.push_back(healOnly.id);f.cast(healOnly.id);
        assert(held(f,16870)&&validLocalStatAuras(f.p));
        // A real following mana cast consumes the exact prepared charge and
        // can acquire a new one only after the actual healing callback.
        auto& paidHeal=f.c->spells.back();paidHeal.mana=5;paidHeal.spellFamily=7;paidHeal.spellFamilyFlags[0]=1;
        const auto costGeneration=held(f,16870)->costModGeneration;
        assert(costGeneration);const auto lastSequence=f.game.combatEvents().back().sequence;
        f.p.mana=0;f.cast(paidHeal.id);assert(!f.p.mana&&!f.p.castCostPrepared&&held(f,16870));
        bool prepared=false;unsigned consumed=0;
        for(const auto& e:f.game.combatEvents())if(e.sequence>lastSequence) {
            if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==paidHeal.id)
                prepared=e.appliedCostAuraGeneration==costGeneration;
            if(e.kind==LocalCombatEventKind::ProcAura&&e.spell==16870&&!e.auraApplied)++consumed;
        }
        assert(prepared&&consumed==1&&held(f,16870)->costModGeneration!=costGeneration);
    }
    std::cout<<"PASS linked-pair actual nested proc capacity: real heal dispatch/Omen charge uses spare slot at13, cannot steal either reserved pair slot at14, guard releases, following mana cast consumes exact prepared cost identity before reacquisition\n";
}
}
int main(){std::cout<<std::unitbuf;capacityBoundaries();fullRefreshAndReplacement();invalidProfilesAndHeldChildren();actualProcReservation();return 0;}
