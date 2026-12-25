#include "local_bg_authority_fixture.hpp"
#include "game/local_wsg_aura.hpp"
#include <cassert>
// Authored scoped metadata, NOT Original DBC acceptance. Separate importer
// tests exercise the actual binary loader. These exercise actual authority.
static auto metadata() {
    auto rows=localEmptyWsgSpellMetadata();
    for(size_t i=0;i<rows.size();++i) {
        auto& row=rows[i];auto& d=row.definition;
        row.reviewed=true;row.positive=i<3;row.auraEffectMask=d.effectMask=1;
        d.name="Authored WSG aura";d.iconId=1;d.iconPath="Interface\\Icons\\Synthetic";
        d.indefiniteDuration=i!=2;d.durationMs=i==2?3000:0;
        row.effects[0]={4,0,0};
        if(i>=3) {
            row.attributes=0x04000000u;row.damageTakenSchoolMask=127;
            row.damageTakenPct=i==3?50:100;
            row.effects[0]={87,127,row.damageTakenPct};
        }
    }
    return rows;
}
static void pickup(Fixture& f,size_t owner,size_t side) {
    auto& p=f.owners[owner];const auto object=f.game.battlegroundObjectives(1)->flags[side].object;
    p.x=object.x;p.y=object.y;p.z=object.z;
    assert(f.game.useBattlegroundFlag(p,object.guid,f.players,f.result));
}
static bool cancel(Fixture& f,size_t owner,uint32_t spell,uint64_t application,uint32_t revision=0) {
    auto& p=f.owners[owner];LocalRealmCommand cmd{LocalAction::CancelBattlegroundAura,application,spell};
    cmd.bid=revision?revision:p.positionRevision;cmd.serviceNpcGuid=1;
    return f.game.execute(p,cmd,f.players,f.result);
}
int main() {
    auto rows=metadata();std::string error;assert(validLocalWsgSpellMetadata(rows,error));
    {
        auto protectedRows=rows;protectedRows[0].noAuraCancel=true;protectedRows[0].attributes|=0x80000000u;
        protectedRows[0].effects[0]={77,12,0};
        assert(validLocalWsgSpellMetadata(protectedRows,error));
        Fixture shield(489,false,true,true,&protectedRows,12);pickup(shield,0,1);
        auto& attacker=shield.owners[3];auto& owner=shield.owners[0];
        attacker.x=owner.x;attacker.y=owner.y;attacker.z=owner.z;
        const auto health=owner.health;
        assert(shield.game.execute(attacker,{LocalAction::CastSpell,owner.guid,1},shield.players,shield.result));
        assert(owner.health==health); // Actual incoming mechanic12 immunity, correct bit indexing.
        const auto nonce=shield.game.battlegroundObjectives(1)->flags[1].carrierApplication;
        assert(!cancel(shield,0,23333,nonce));
        assert(!cancel(shield,0,23333,nonce,owner.positionRevision+1));
    }
    Fixture f(489,false,true,true,&rows);pickup(f,0,1);pickup(f,2,0);
    const auto* state=f.game.battlegroundObjectives(1);
    const auto original=state->flags[1].carrierApplication;assert(original&&state->assaultClockActive);
    f.frames(2399);assert(!state->assaultSpell);f.frames(1);assert(state->assaultSpell==46392);
    auto& caster=f.owners[3];auto& target=f.owners[0];caster.x=target.x;caster.y=target.y;caster.z=target.z;
    caster.globalCooldownMs=0;caster.cooldowns.clear();const auto health=target.health;
    assert(f.game.execute(caster,{LocalAction::CastSpell,target.guid,1},f.players,f.result));
    assert(health-target.health==150);
    assert(!cancel(f,0,46392,original)); // negative assault cannot be removed
    assert(!cancel(f,0,23333,original+1)); // stale application
    assert(cancel(f,0,23333,original));assert(state->flags[1].phase==LocalWsgFlagPhase::Ground);
    const auto recent=state->recentApplications.at(target.guid);
    assert(recent!=original&&state->recentlyDropped.count(target.guid));
    assert(!cancel(f,0,42792,original));assert(cancel(f,0,42792,recent));
    pickup(f,0,1);const auto next=state->flags[1].carrierApplication;
    assert(next!=original&&!cancel(f,0,23333,original));
    assert(state->assaultSpell==46392);f.frames(1200);assert(state->assaultSpell==46393);
    assert(f.game.setPvpMatchActive(1,false));const auto elapsed=state->assaultElapsedMs;f.frames(8);
    assert(state->assaultElapsedMs==elapsed);assert(f.game.setPvpMatchActive(1,true));
    assert(f.game.finishBattlegroundObjectives(1,2));assert(state->recentApplications.empty()&&!state->assaultSpell);
    std::cout<<"PASS actual WSG assault thresholds, damage, authenticated positive cancellation, stale application, drop/repick, pause and finish (authored metadata)\n";
}
