#include "local_bg_authority_fixture.hpp"
#include "local_wsg_metadata_fixture.hpp"
#include <cassert>
static LocalSpellDefinition ability(bool mount,bool bypass=false) {
    LocalSpellDefinition d;d.id=mount?900101:900102;d.name="Authored committed WSG interrupt";
    d.clientSpell=true;d.allowableClasses=1u<<7;d.resourceType=255;d.effectMask=1;
    d.buffSelfOnly=true;d.sourceNoImmunities=bypass;d.mechanic=mount?21:12;
    if(mount){d.mountDisplayId=2404;d.mountSpeedPercent=60;}
    else{d.stealthAmount=10;d.durationMs=10000;}
    return d;
}
static void verify(bool mount,uint32_t sourceFlags,bool noCancel,bool expectDrop,
                   bool immune=false,bool bypass=false,unsigned invalidContext=0) {
    auto rows=authoredWsgMetadata();auto& row=rows[0];
    row.auraInterruptFlags=row.definition.auraInterruptFlags=sourceFlags;
    if(noCancel){row.attributes|=0x80000000u;row.noAuraCancel=true;}
    if(immune){row.effects[0]={77,mount?21u:12u,0};row.positive=!mount;}
    const std::vector<LocalSpellDefinition> spells={ability(mount,bypass)};
    Fixture f(489,false,true,true,&rows,0,true,&spells);auto& p=f.owners[0];
    const auto stand=f.game.battlegroundObjectives(1)->flags[1].object;
    p.x=stand.x;p.y=stand.y;p.z=stand.z;p.phaseMask=3;p.ridingSkill=150;
    assert(f.game.useBattlegroundFlag(p,stand.guid,f.players,f.result));
    const auto* state=f.game.battlegroundObjectives(1);
    const auto nonce=state->flags[1].carrierApplication;
    p.knownSpells.push_back(spells[0].id);
    if(invalidContext==1)assert(f.game.setPvpMatchActive(1,false));
    if(invalidContext==2){p.mapId=0;p.instanceId=0;}
    if(invalidContext==3)++p.positionRevision;
    if(invalidContext==4)p.ridingSkill=0;
    if(invalidContext==5)f.game.setPvpResurrectionReadyProvider([](uint64_t){return false;});
    const bool result=f.game.execute(p,{LocalAction::CastSpell,p.guid,spells[0].id},f.players,f.result);
    assert(result==(invalidContext!=4));
    if(expectDrop) {
        assert(state->flags[1].phase==LocalWsgFlagPhase::Ground&&!state->flags[1].carrier);
        assert(state->flags[1].objectPhaseMask==3&&state->flags[1].object.x==p.x);
        assert(state->recentlyDropped.at(p.guid)==3000);
        assert(state->recentApplications.at(p.guid)!=nonce);
        if(mount)assert(p.mountSpellId==spells[0].id);
        else assert(std::any_of(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==spells[0].id&&a.remainingMs;}));
    } else {
        assert(state->flags[1].phase==LocalWsgFlagPhase::Carrier&&state->flags[1].carrier==p.guid);
        assert(state->flags[1].carrierApplication==nonce&&!state->recentlyDropped.count(p.guid));
        if(immune&&!bypass) {
            if(mount)assert(!p.mountSpellId);
            else assert(std::none_of(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==spells[0].id&&a.remainingMs;}));
        }
    }
}
int main() {
    constexpr uint32_t mount=0x00020000u,stealth=0x00100000u;
    verify(true,mount,true,true);verify(false,stealth,true,true);
    verify(true,stealth,false,false);verify(false,mount,false,false);
    verify(true,mount,false,false,true);verify(false,stealth,false,false,true);
    verify(false,stealth,false,true,true,true);
    verify(true,mount,false,false,false,false,4);
    for(unsigned context:{1u,2u,3u,5u})verify(false,stealth,false,false,false,false,context);
    std::cout<<"PASS actual committed mount/stealth WSG drop with source masks, NoCancel-independent automatic removal, immunity/bypass, failed cast and admission/world/revision refusal; phase/position/Recent/fresh nonce; authored not Original/hardware\n";
}
