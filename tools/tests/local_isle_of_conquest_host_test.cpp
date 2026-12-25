#include "local_bg_authority_fixture.hpp"
#include "game/local_isle_of_conquest.hpp"

// 4.949 the Isle of Conquest host: BattlegroundIC::SetupBattleground's banners, gates, keep guides and keep
// creatures (the bosses hidden by TurnBosses(false)), the twenty-second door close, a banner's assault and its
// minute, the guides of a captured point and their removal half a second after an assault, the score columns,
// the reinforcements of a death and the release to BattlegroundIC's graveyard; 4.950 the vehicles, the Seaforium
// piles and charges and the gate damage.
int main() {
    Fixture ic(kLocalIsleOfConquestMap,false,true);
    assert(ic.game.prepareIsleOfConquestObjectives(1,ic.result));
    assert(ic.game.prepareIsleOfConquestObjectives(1,ic.result)); // idempotent
    assert(ic.game.prepareBattlegroundSpiritGuides(1,ic.result));
    assert(ic.game.configureBattlegroundRewards(1,80,ic.result));
    assert(!ic.game.configureBattlegroundRewards(1,70,ic.result));
    const auto* rules=ic.game.isleOfConquestObjectives(1);
    assert(rules&&rules->active()&&rules->reinforcements()[0]==300);
    std::vector<LocalTransientObjectView> views;
    const auto count=[&](uint32_t entry){views=ic.game.transientObjects();return std::count_if(views.begin(),views.end(),[&](const auto& v){return v.entry==entry;});};
    const auto find=[&](float x){views=ic.game.transientObjects();for(const auto& v:views)if(v.x==x)return v;return LocalTransientObjectView{};};
    for(const auto& node:kLocalIcNodes)assert(count(node.initialEntry)==1);
    for(const auto& gate:kLocalIcGates)assert(count(gate.entry)==1&&!find(gate.at.x).flags);
    // The keeps' banners stay closed while their gates stand.
    assert(find(kLocalIcNodes[size_t(LocalIcNodeId::GraveyardA)].at.x).flags==0x10u&&!find(kLocalIcNodes[0].at.x).flags);
    const auto creatures=[&](uint32_t entry){return std::count_if(ic.game.npcs().begin(),ic.game.npcs().end(),
        [&](const auto& n){return n.entry==entry&&n.mapId==kLocalIsleOfConquestMap&&!n.dead;});};
    const auto first=[&](uint32_t entry)->const LocalRealmNpc*{for(const auto& n:ic.game.npcs())
        if(n.entry==entry&&n.mapId==kLocalIsleOfConquestMap&&!n.dead)return &n;return nullptr;};
    assert(creatures(13116)==2&&creatures(13117)==2); // each keep and each last resort
    assert(creatures(kLocalIcAllianceBoss)==1&&creatures(kLocalIcHordeBoss)==1&&creatures(34918)==4&&creatures(34919)==4);
    assert((first(kLocalIcHordeBoss)->npcUnitFlags&0x02000000u)!=0); // TurnBosses(false)
    // The match runs; after 20 s every gate is DAMAGED.
    ic.frames(1);
    assert(rules->status()==LocalIcStatus::InProgress);
    ic.frames(4*20);
    assert(rules->doorsClosed()&&find(kLocalIcGates[0].at.x).flags==0x200u);
    // The Alliance assaults the refinery; after a minute it holds it.
    auto& alliance=ic.owners[0];auto& horde=ic.owners[2];
    const auto& refinery=kLocalIcNodes[size_t(LocalIcNodeId::Refinery)].at;
    const auto refineryGuid=find(refinery.x).guid;
    std::string text;
    alliance.x=refinery.x+40;alliance.y=refinery.y;alliance.z=refinery.z;
    assert(!ic.game.useIsleOfConquestBanner(alliance,refineryGuid,ic.players,text)); // too far
    alliance.x=refinery.x+1;
    assert(ic.game.useIsleOfConquestBanner(alliance,refineryGuid,ic.players,text));
    assert(find(refinery.x).entry==195340u&&rules->nodes()[0].state==LocalIcNodeState::ConflictA);
    const auto* world=&ic.game.pvpInstances().front();
    auto row=std::find_if(world->scores.begin(),world->scores.end(),[&](const auto& r){return r.guid==alliance.guid;});
    assert(row!=world->scores.end()&&row->flagCaptures==1);
    assert(!ic.game.useIsleOfConquestBanner(alliance,refineryGuid,ic.players,text)); // its own team's
    ic.frames(4*61);
    assert(rules->nodes()[0].state==LocalIcNodeState::ControlledA&&find(refinery.x).entry==195339u);
    // The Horde takes the docks: its guide comes with the point; the Alliance's assault removes it after 0.5 s.
    const auto& docks=kLocalIcNodes[size_t(LocalIcNodeId::Docks)].at;const auto docksGuid=find(docks.x).guid;
    horde.x=docks.x+1;horde.y=docks.y;horde.z=docks.z;
    assert(ic.game.useIsleOfConquestBanner(horde,docksGuid,ic.players,text));
    ic.frames(4*61);
    assert(rules->nodes()[2].state==LocalIcNodeState::ControlledH&&creatures(13117)==3);
    alliance.x=docks.x+1;alliance.y=docks.y;alliance.z=docks.z;
    assert(ic.game.useIsleOfConquestBanner(alliance,docksGuid,ic.players,text)&&text=="Assaulted");
    ic.frames(3);
    assert(creatures(13117)==2&&rules->nodes()[2].needChange);
    // A death by an enemy player costs a reinforcement; the ghost goes to the team's graveyard.
    const auto before=rules->reinforcements()[0];
    alliance.x=docks.x+20;alliance.y=docks.y;alliance.z=docks.z;horde.x=alliance.x+2;horde.y=alliance.y;horde.z=alliance.z;
    ic.kill(2,0);
    ic.frames(1);
    assert(rules->reinforcements()[0]==before-1);
    ic.frames(14);
    // A controlled player must explicitly release in an instance.
    assert(!alliance.ghost && ic.game.execute(alliance,{LocalAction::Respawn},ic.players,text));
    assert(alliance.ghost);
    const auto& sites=ic.game.graveyards();
    const auto grave=std::find_if(sites.begin(),sites.end(),[&](const auto& s){return s.mapId==kLocalIsleOfConquestMap&&s.x==alliance.x&&s.y==alliance.y;});
    assert(grave!=sites.end()&&(grave->id==1483u||grave->id==1485u));
    std::cout<<"PASS IC host banners, gates, keep guides and creatures, door close, assault and capture, point guides, score, reinforcements and release\n";
    // 4.950 the keep cannons in their keep's faction.
    assert(creatures(kLocalIcKeepCannonEntry)==25);
    for(const auto& n:ic.game.npcs())if(n.entry==kLocalIcKeepCannonEntry)
        assert(n.npcFactionOverride==(n.x<800?1732u:1735u));
    // The Horde takes the workshop: four demolishers, its siege engine and the two Seaforium piles in its faction.
    auto& ally=ic.owners[1];
    const auto& workshop=kLocalIcNodes[size_t(LocalIcNodeId::Workshop)].at;const auto workshopGuid=find(workshop.x).guid;
    horde.x=workshop.x+1;horde.y=workshop.y;horde.z=workshop.z;
    assert(ic.game.useIsleOfConquestBanner(horde,workshopGuid,ic.players,text));
    assert(creatures(kLocalIcDemolisherEntry)==0&&count(kLocalIcBombsEntry)==0);
    ic.frames(4*61);
    assert(rules->nodes()[size_t(LocalIcNodeId::Workshop)].state==LocalIcNodeState::ControlledH);
    assert(creatures(kLocalIcDemolisherEntry)==4&&creatures(kLocalIcSiegeEngineEntries[1])==1&&creatures(kLocalIcSiegeEngineEntries[0])==0);
    assert(first(kLocalIcDemolisherEntry)->npcFactionOverride==1735u&&count(kLocalIcBombsEntry)==2);
    // A pile gives Seaforium Bombs (MaxCount 1) to its owners alone and comes back after 10 s.
    const auto pile=find(kLocalIcWorkshopPiles[0].x);
    ally.x=pile.x+1;ally.y=pile.y;ally.z=pile.z;horde.x=pile.x+1;horde.y=pile.y;horde.z=pile.z;
    assert(!ic.game.useIsleOfConquestBanner(ally,pile.guid,ic.players,text));
    assert(ic.game.useIsleOfConquestBanner(horde,pile.guid,ic.players,text)&&count(kLocalIcBombsEntry)==1);
    const auto pile2=find(kLocalIcWorkshopPiles[1].x);horde.x=pile2.x+1;horde.y=pile2.y;
    assert(!ic.game.useIsleOfConquestBanner(horde,pile2.guid,ic.players,text)&&text=="You can't carry any more of those items");
    ic.frames(4*11);
    assert(count(kLocalIcBombsEntry)==2);
    // Placed 5 yd in front of the Horde at the Alliance's front gate, the bomb blows after 10 s: 250 fire at the
    // Alliance within 10 yd, 5000 at the gate.
    const auto& gate=kLocalIcGates[2].at; // the Alliance front gate
    horde.x=gate.x+5;horde.y=gate.y;horde.z=gate.z;horde.orientation=3.14159265f;
    ally.x=gate.x+3;ally.y=gate.y;ally.z=gate.z;ally.health=ally.maxHealth=1000;
    assert(ic.game.placeIsleOfConquestCharge(horde,kLocalIcBombItem,ic.players,text)&&count(kLocalIcChargeEntry)==1);
    assert(!ic.game.placeIsleOfConquestCharge(horde,kLocalIcBombItem,ic.players,text)); // spent
    const auto gateHealth=rules->gates()[2].health;
    ic.frames(4*9);
    assert(count(kLocalIcChargeEntry)==1&&ally.health==1000);
    ic.frames(4*2);
    assert(count(kLocalIcChargeEntry)==0&&ally.health<1000&&ally.health>=750);
    assert(rules->gates()[2].health==gateHealth-5000);
    // The huge piles: those of the Alliance keep serve the Horde.
    const auto huge=find(kLocalIcHugePiles[0].x);
    ally.x=huge.x+1;ally.y=huge.y;ally.z=huge.z;horde.x=huge.x+1;horde.y=huge.y;horde.z=huge.z;
    assert(huge.entry==kLocalIcHugeBombsAllianceKeep&&!ic.game.useIsleOfConquestBanner(ally,huge.guid,ic.players,text));
    assert(ic.game.useIsleOfConquestBanner(horde,huge.guid,ic.players,text));
    // A demolisher's Boulder at the gate (the projectile's building damage).
    assert(ic.game.damageIsleOfConquestGates(horde,67439,gate.x,gate.y,gate.z,ic.players)&&rules->gates()[2].health==gateHealth-6500);
    assert(!ic.game.damageIsleOfConquestGates(ally,67439,gate.x,gate.y,gate.z,ic.players)); // its own gate
    // The Alliance assaults the workshop: the Horde's unused vehicles and the piles leave.
    ally.x=workshop.x+1;ally.y=workshop.y;ally.z=workshop.z;
    assert(ic.game.useIsleOfConquestBanner(ally,workshopGuid,ic.players,text));
    assert(creatures(kLocalIcDemolisherEntry)==0&&creatures(kLocalIcSiegeEngineEntries[1])==0&&count(kLocalIcBombsEntry)==0);
    std::cout<<"PASS IC vehicles, Seaforium piles and charges, gate damage\n";
    return 0;
}
