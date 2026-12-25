#include "local_bg_authority_fixture.hpp"
#include "game/local_wsg_objectives.hpp"
#include <iostream>
int main() {
    Fixture f(489,false,true,true);auto& p=f.owners[0];
    const auto stand=f.game.battlegroundObjectives(1)->flags[1].object;
    p.x=stand.x;p.y=stand.y;p.z=stand.z;
    const auto use=[&](LocalRealmPlayer& owner,uint64_t guid) {
        return f.game.execute(owner,{LocalAction::UseBattlegroundFlag,guid,0},f.players,f.result);
    };
    const auto revision=f.game.transientObjectsRevision();
    p.phaseMask=2;assert(!use(p,stand.guid));
    assert(f.game.battlegroundObjectives(1)->flags[1].phase==LocalWsgFlagPhase::Base);
    assert(f.game.transientObjectsRevision()==revision);
    p.phaseMask=3;assert(use(p,stand.guid)); // Overlap, not equality.
    // A dropped object inherits its caster's current phase, not stand phase1.
    p.phaseMask=2;f.frames(1);
    p.phaseMask=1;++p.positionRevision;f.frames(1); // New life/phase never contaminates old drop.
    const auto* state=f.game.battlegroundObjectives(1);
    const auto drop=state->flags[1].object;
    assert(state->flags[1].phase==LocalWsgFlagPhase::Ground&&state->flags[1].objectPhaseMask==2);
    auto& returning=f.owners[2];returning.x=drop.x;returning.y=drop.y;returning.z=drop.z;
    returning.phaseMask=1;assert(!use(returning,drop.guid));
    returning.phaseMask=2;assert(use(returning,drop.guid));
    state=f.game.battlegroundObjectives(1);
    assert(state->flags[1].phase==LocalWsgFlagPhase::Base&&state->flags[1].objectPhaseMask==1);
    p.x=state->flags[1].object.x;p.y=state->flags[1].object.y;p.z=state->flags[1].object.z;
    f.frames(12);p.phaseMask=2;assert(!use(p,state->flags[1].object.guid));
    p.phaseMask=3;assert(use(p,state->flags[1].object.guid));
    std::cout<<"PASS actual WSG phase-overlap admission: phase2 cannot use phase1 stand, phase3 can; drop inherits phase2 and fresh stand resets phase1\n";
}
