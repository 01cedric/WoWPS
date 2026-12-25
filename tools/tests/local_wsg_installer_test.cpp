#include "local_bg_authority_fixture.hpp"
#include "local_wsg_binary_fixture.hpp"
#include <iostream>
int main() {
    wsg_import_fixture::Fixture binary;const auto rows=binary.read();
    std::string error;assert(validLocalWsgSpellMetadata(rows,error));
    for(const auto& row:rows)assert(row.reviewed&&row.definition.triggeredOnly&&!row.definition.allowableClasses&&!row.definition.npcOnly&&!row.definition.itemSpell);
    // Actual application sequence: imported definitions -> installer ->
    // owned metadata -> real world/object admission. No useContent-only proof.
    Fixture f(489,false,true,true,&rows,0,true);
    const auto* before=f.game.battlegroundObjectives(1);assert(before);
    const auto stand=before->flags[1].object;
    auto definitions=f.game.content().spells;
    // A classless server-triggered row is admitted now (setStarterSpells: triggeredOnly needs no class); a classless
    // row a player could learn is not.
    auto unrelated=rows[0].definition;unrelated.id=999999;unrelated.triggeredOnly=false;definitions.push_back(unrelated);
    assert(!f.game.setStarterSpells(definitions,"synthetic invalid unrelated classless",error));
    assert(f.game.battlegroundObjectives(1)->flags[1].object.guid==stand.guid);
    definitions=f.game.content().spells;
    for(auto& d:definitions)if(d.id==23333)d.triggeredOnly=false;
    assert(!f.game.setStarterSpells(definitions,"synthetic invalid learnable objective",error));
    auto& p=f.owners[0];p.x=stand.x;p.y=stand.y;p.z=stand.z;
    assert(f.game.useBattlegroundFlag(p,stand.guid,f.players,f.result));
    p.knownSpells.push_back(23333);
    assert(!f.game.execute(p,{LocalAction::CastSpell,p.guid,23333},f.players,f.result));
    for(const auto id:kLocalWsgBuffSpellIds) {
        p.knownSpells.push_back(id);
        assert(!f.game.execute(p,{LocalAction::CastSpell,p.guid,id},f.players,f.result));
    }
    assert(f.game.battlegroundObjectives(1)->flags[1].carrier==p.guid);
    assert(f.game.wsgSpellMetadata()[0].definition.name=="Synthetic WSG");
    std::cout<<"PASS actual binary WSG metadata importer -> classless triggered installer -> owned objective authority; buff IDs remain direct-cast-refused; no Original/hardware proof\n";
}
