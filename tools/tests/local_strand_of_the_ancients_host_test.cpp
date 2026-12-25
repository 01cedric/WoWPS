#include "local_bg_authority_fixture.hpp"
#include "game/local_strand_of_the_ancients.hpp"

// 4.942 the Strand of the Ancients host: the objects of BattlegroundSA's ResetObjs, the five spirit guides, gate
// damage by the building-damage spells (the attackers only, the ring chain, the destroyer's score and honor), a
// graveyard flag, a defenders' portal, the Titan Relic ending round one, the round change (the attackers switch,
// everyone at the new entrance) and the release to BattlegroundSA's graveyard.
int main() {
    Fixture sa(kLocalStrandOfTheAncientsMap,false,true);
    assert(sa.game.prepareStrandOfTheAncientsObjectives(1,sa.result,0)); // the Alliance attacks first
    assert(sa.game.prepareStrandOfTheAncientsObjectives(1,sa.result)); // idempotent
    assert(sa.game.prepareBattlegroundSpiritGuides(1,sa.result));
    assert(sa.game.configureBattlegroundRewards(1,80,sa.result));
    assert(!sa.game.configureBattlegroundRewards(1,70,sa.result));
    const auto* rules=sa.game.strandOfTheAncientsObjectives(1);
    assert(rules&&rules->active()&&rules->attackers()==LocalSaTeam::Alliance);
    auto views=sa.game.transientObjects();
    const auto count=[&](uint32_t entry){views=sa.game.transientObjects();return std::count_if(views.begin(),views.end(),[&](const auto& v){return v.entry==entry;});};
    const auto find=[&](uint32_t entry,float x){views=sa.game.transientObjects();
        for(const auto& v:views)if(v.entry==entry&&v.x==x)return v;return LocalTransientObjectView{};};
    for(const auto& gate:kLocalSaGates)assert(count(gate.entry)==1&&!find(gate.entry,gate.at.x).flags);
    for(const auto entry:kLocalSaSigilEntries)assert(count(entry)==1);
    assert(count(kLocalSaTitanRelicEntry)==1&&find(kLocalSaTitanRelicEntry,kLocalSaTitanRelic.x).flags==0x10u);
    assert(count(kLocalSaFlagpoleEntry)==3&&count(kLocalSaDefenderPortalEntry)==5);
    // The defenders (Horde) own the flags: the Horde banners, not selectable while the gates stand.
    assert(count(191309u)==1&&count(191305u)==1&&count(191307u)==1&&count(191310u)==0);
    assert(find(191305u,kLocalSaFlags[1].at.x).flags==0x10u);
    const auto guides=[&](uint32_t entry){return std::count_if(sa.game.npcs().begin(),sa.game.npcs().end(),
        [&](const auto& n){return n.entry==entry&&n.mapId==kLocalStrandOfTheAncientsMap&&n.bgSpiritChannel&&!n.dead;});};
    assert(guides(13116)==1&&guides(13117)==4); // the beach for the attackers, the rest the defenders'
    // 4.943 ten cannons for the defenders (1735, the Horde's), four beach demolishers for the attackers (1732),
    // the demolishers not selectable in the warm-up.
    const auto creatures=[&](uint32_t entry){return std::count_if(sa.game.npcs().begin(),sa.game.npcs().end(),
        [&](const auto& n){return n.entry==entry&&n.mapId==kLocalStrandOfTheAncientsMap&&!n.dead;});};
    const auto first=[&](uint32_t entry)->const LocalRealmNpc*{for(const auto& n:sa.game.npcs())
        if(n.entry==entry&&n.mapId==kLocalStrandOfTheAncientsMap&&!n.dead)return &n;return nullptr;};
    const auto byGuid=[&](uint64_t guid)->const LocalRealmNpc*{for(const auto& n:sa.game.npcs())if(n.guid==guid)return &n;return nullptr;};
    assert(creatures(kLocalSaCannonEntry)==10&&creatures(kLocalSaDemolisherEntry)==4);
    assert(first(kLocalSaCannonEntry)->npcFactionOverride==1735u&&first(kLocalSaCannonEntry)->vehicleId==160u);
    const auto* demolisher=first(kLocalSaDemolisherEntry);
    assert(demolisher->npcFactionOverride==1732u&&demolisher->vehicleId==158u&&(demolisher->npcUnitFlags&0x02000000u));
    {
        auto& rider=sa.owners[1];rider.x=demolisher->x+1;rider.y=demolisher->y;rider.z=demolisher->z;
        assert(!sa.game.execute(rider,{LocalAction::EnterVehicle,demolisher->guid,0},sa.players,sa.result));
    }

    // The warm-up: no gate takes damage; then round one.
    auto& attacker=sa.owners[0];auto& defender=sa.owners[2];
    const auto& green=kLocalSaGates[size_t(LocalSaGateId::Green)].at;
    assert(!sa.game.damageStrandOfTheAncientsGates(attacker,52339,green.x,green.y,green.z));
    sa.frames(4*121);
    assert(rules->status()==LocalSaStatus::RoundOne&&rules->inProgress());
    // The round frees the demolishers: an attacker drives one; a defender destroys another (SCORE_DESTROYED_DEMOLISHER),
    // which returns 30 s later.
    demolisher=first(kLocalSaDemolisherEntry);assert(!(demolisher->npcUnitFlags&0x02000000u));
    const auto driven=demolisher->guid;
    {
        auto& rider=sa.owners[1];rider.x=demolisher->x+1;rider.y=demolisher->y;rider.z=demolisher->z;
        // 4.946 Gear Scaling: a driver at average item level 200 lifts the hull's maximum health by 30% (the
        // health kept at its percent) while driving; leaving drops it again.
        const auto baseHealth=demolisher->maxHealth;
        const auto worn=rider.equipment;
        for(size_t slot=0;slot<rider.equipment.size();++slot)if(slot!=3&&slot<16)rider.equipment[slot]=990001;
        assert(sa.game.execute(rider,{LocalAction::EnterVehicle,driven,0},sa.players,sa.result));
        assert(rider.vehicleGuid==driven&&rider.vehicleControl);
        sa.frames(1);
        assert(byGuid(driven)->maxHealth==uint32_t(double(baseHealth)*1.3)&&byGuid(driven)->health==byGuid(driven)->maxHealth);
        assert(sa.game.execute(rider,{LocalAction::ExitVehicle},sa.players,sa.result));
        sa.frames(1);
        assert(byGuid(driven)->maxHealth==baseHealth&&byGuid(driven)->health==baseHealth);
        rider.equipment=worn;
    }
    {
        const LocalRealmNpc* target=nullptr;
        for(const auto& n:sa.game.npcs())if(n.entry==kLocalSaDemolisherEntry&&n.mapId==kLocalStrandOfTheAncientsMap&&!n.dead&&n.guid!=driven){target=&n;break;}
        assert(target);const auto guid=target->guid;
        auto& gunner=sa.owners[3];gunner.x=target->x+2;gunner.y=target->y;gunner.z=target->z;gunner.globalCooldownMs=0;
        assert(sa.game.execute(gunner,{LocalAction::CastSpell,guid,1},sa.players,sa.result));
        assert(byGuid(guid)->dead&&!rules->notEvenAScratch(LocalSaTeam::Alliance));
        const auto* w=&sa.game.pvpInstances().front();
        const auto r=std::find_if(w->scores.begin(),w->scores.end(),[&](const auto& s){return s.guid==gunner.guid;});
        assert(r!=w->scores.end()&&r->flagCaptures==1);
        sa.frames(4*32);
        assert(creatures(kLocalSaDemolisherEntry)==4);
        gunner.x=gunner.y=gunner.z=0;
    }
    // A defender's blow changes nothing; Boulder (1000 within 10 yd) from an attacker does.
    assert(!sa.game.damageStrandOfTheAncientsGates(defender,52339,green.x,green.y,green.z));
    assert(!sa.game.damageStrandOfTheAncientsGates(attacker,52339,green.x+40,green.y,green.z)); // out of the area
    assert(!sa.game.damageStrandOfTheAncientsGates(attacker,1,green.x,green.y,green.z));          // no building damage
    const auto honor=attacker.honorPoints;
    for(int i=0;i<2;++i)assert(sa.game.damageStrandOfTheAncientsGates(attacker,52339,green.x,green.y,green.z));
    assert(find(190722u,green.x).flags==0x200u); // GO_FLAG_DAMAGED at 9000
    for(int i=0;i<9;++i)assert(sa.game.damageStrandOfTheAncientsGates(attacker,52339,green.x,green.y,green.z));
    assert(rules->gateState(LocalSaGateId::Green)==LocalSaGateState::Destroyed&&find(190722u,green.x).flags==0x400u);
    assert(count(kLocalSaSigilEntries[0])==0&&attacker.honorPoints>honor);
    const auto* world=&sa.game.pvpInstances().front();
    const auto row=std::find_if(world->scores.begin(),world->scores.end(),[&](const auto& r){return r.guid==attacker.guid;});
    assert(row!=world->scores.end()&&row->flagReturns==1); // SCORE_DESTROYED_WALL
    // The left and right flags open; the attackers take the right (east) graveyard and its guide.
    assert(find(191305u,kLocalSaFlags[1].at.x).flags==0);
    std::string text;
    const auto& right=kLocalSaFlags[1].at;
    attacker.x=right.x+1;attacker.y=right.y;attacker.z=right.z;
    assert(!sa.game.useStrandOfTheAncientsObject(defender,find(191305u,right.x).guid,sa.players,text)); // far away
    defender.x=right.x+1;defender.y=right.y;defender.z=right.z;
    assert(!sa.game.useStrandOfTheAncientsObject(defender,find(191305u,right.x).guid,sa.players,text)); // a defender
    assert(sa.game.useStrandOfTheAncientsObject(attacker,find(191305u,right.x).guid,sa.players,text));
    assert(rules->graveyards()[size_t(LocalSaGraveyardId::Right)]==LocalSaTeam::Alliance&&count(191306u)==1);
    sa.frames(3); // the old guide retires after half a second
    assert(guides(13116)==2&&guides(13117)==3);
    // 4.943 the east workshop: Sparklight and demolishers 5-6 for the attackers.
    assert(creatures(kLocalSaSparklightEntry)==1&&creatures(kLocalSaDemolisherEntry)==6);
    // A defender at a portal goes to its destination; an attacker cannot use it.
    const auto& portal=kLocalSaDefenderPortals[1]; // X 1394 -> SOTADefPortalDest[0]
    defender.x=portal.x;defender.y=portal.y;defender.z=portal.z;attacker.x=portal.x;attacker.y=portal.y;attacker.z=portal.z;
    assert(!sa.game.useStrandOfTheAncientsObject(attacker,find(kLocalSaDefenderPortalEntry,portal.x).guid,sa.players,text));
    assert(sa.game.useStrandOfTheAncientsObject(defender,find(kLocalSaDefenderPortalEntry,portal.x).guid,sa.players,text));
    assert(defender.x==kLocalSaDefenderPortalDestinations[0].x&&defender.y==kLocalSaDefenderPortalDestinations[0].y);
    // The red, yellow and chamber gates fall; the relic opens and the attackers take it.
    for(const auto gate:{LocalSaGateId::Red,LocalSaGateId::Yellow,LocalSaGateId::Ancient}) {
        const auto& at=kLocalSaGates[size_t(gate)].at;
        for(int i=0;i<15&&rules->gateState(gate)!=LocalSaGateState::Destroyed;++i)
            (void)sa.game.damageStrandOfTheAncientsGates(attacker,52339,at.x,at.y,at.z);
        assert(rules->gateState(gate)==LocalSaGateState::Destroyed);
    }
    assert(find(kLocalSaTitanRelicEntry,kLocalSaTitanRelic.x).flags==0);
    attacker.x=kLocalSaTitanRelic.x+1;attacker.y=kLocalSaTitanRelic.y;attacker.z=kLocalSaTitanRelic.z;
    defender.x=attacker.x;defender.y=attacker.y;defender.z=attacker.z;
    assert(!sa.game.useStrandOfTheAncientsObject(defender,find(kLocalSaTitanRelicEntry,kLocalSaTitanRelic.x).guid,sa.players,text));
    assert(sa.game.useStrandOfTheAncientsObject(attacker,find(kLocalSaTitanRelicEntry,kLocalSaTitanRelic.x).guid,sa.players,text));
    // The next update ends round one: the Horde attacks, every gate and graveyard is reset, everyone at the entrances.
    sa.owners[3].x=sa.owners[1].x+2;sa.owners[3].y=sa.owners[1].y;sa.owners[3].z=sa.owners[1].z;
    sa.kill(3,1); // a dead attacker is resurrected by the round change
    sa.frames(1);
    assert(rules->status()==LocalSaStatus::SecondWarmup&&rules->attackers()==LocalSaTeam::Horde);
    assert(rules->rounds()[0].winner==LocalSaTeam::Alliance);
    for(const auto& gate:kLocalSaGates)assert(!find(gate.entry,gate.at.x).flags);
    assert(count(191310u)==1&&count(191306u)==1&&count(191308u)==1); // the Alliance defends
    sa.frames(3);
    assert(guides(13117)==1&&guides(13116)==4);
    // ResetObjs: the creatures again, the cannons now the Alliance's (1732), the workshop demolishers gone.
    assert(creatures(kLocalSaCannonEntry)==10&&creatures(kLocalSaDemolisherEntry)==4&&creatures(kLocalSaSparklightEntry)==0);
    assert(first(kLocalSaCannonEntry)->npcFactionOverride==1732u&&first(kLocalSaDemolisherEntry)->npcFactionOverride==1735u);
    assert(!sa.owners[1].dead&&sa.owners[1].health==sa.owners[1].maxHealth);
    assert(attacker.x==kLocalSaDefenderEntrance.x&&sa.owners[2].x==kLocalSaBeachEntrance.x);
    // Released in round two near the courtyard, a defender goes to the graveyard the Alliance holds nearest.
    sa.frames(4*66);
    assert(rules->status()==LocalSaStatus::RoundTwo);
    sa.owners[1].x=1250;sa.owners[1].y=-60;sa.owners[1].z=70;
    sa.owners[2].x=1255;sa.owners[2].y=-60;sa.owners[2].z=70;
    sa.kill(2,1);
    sa.frames(14); // the spirit's three seconds
    // Release is available after three seconds. Only bots release automatically.
    assert(!sa.owners[1].ghost && sa.game.execute(sa.owners[1],{LocalAction::Respawn},sa.players,text));
    assert(sa.owners[1].ghost);
    const auto& sites=sa.game.graveyards();
    const auto grave=std::find_if(sites.begin(),sites.end(),[&](const auto& s){return s.mapId==kLocalStrandOfTheAncientsMap&&
        s.x==sa.owners[1].x&&s.y==sa.owners[1].y;});
    assert(grave!=sites.end()&&grave->id!=1350u);
    // 4.945 the Seaforium bombs, anew for round two's attackers (the Horde): a pile gives one Massive Seaforium
    // Charge (MaxCount 1), the defenders cannot take it; the charge placed at the blue gate blows after 10 s,
    // 1250 to the gate and to the defender beside it; a dying carrier drops a pile that can be taken again.
    assert(count(kLocalSaBombEntry)==68&&count(kLocalSaChargeEntry)==0);
    auto& bomber=sa.owners[2];auto& carrier=sa.owners[3];auto& guard=sa.owners[0];
    const auto& pile0=kLocalSaBombs[0];const auto& pile1=kLocalSaBombs[1];
    const auto items=[](const LocalRealmPlayer& p){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==kLocalSaChargeItem)n+=s.count;return n;};
    guard.x=pile0.x;guard.y=pile0.y;guard.z=pile0.z;
    assert(!sa.game.useStrandOfTheAncientsObject(guard,find(kLocalSaBombEntry,pile0.x).guid,sa.players,text)); // a defender
    bomber.x=pile0.x+30;bomber.y=pile0.y;bomber.z=pile0.z;
    assert(!sa.game.useStrandOfTheAncientsObject(bomber,find(kLocalSaBombEntry,pile0.x).guid,sa.players,text)); // far away
    bomber.x=pile0.x;
    assert(sa.game.useStrandOfTheAncientsObject(bomber,find(kLocalSaBombEntry,pile0.x).guid,sa.players,text)&&items(bomber)==1);
    assert(count(kLocalSaBombEntry)==67);
    bomber.x=pile1.x;bomber.y=pile1.y;bomber.z=pile1.z;
    assert(!sa.game.useStrandOfTheAncientsObject(bomber,find(kLocalSaBombEntry,pile1.x).guid,sa.players,text)&&items(bomber)==1); // MaxCount
    const auto blueGate=size_t(LocalSaGateId::Blue);const auto& blue=kLocalSaGates[blueGate].at;
    bomber.x=blue.x;bomber.y=blue.y;bomber.z=blue.z;
    guard.x=blue.x+3;guard.y=blue.y;guard.z=blue.z;guard.maxHealth=guard.health=5000;
    const auto gateBefore=rules->gates()[blueGate].health;
    assert(sa.game.execute(bomber,{LocalAction::UseItem,0,kLocalSaChargeItem},sa.players,sa.result)&&items(bomber)==0);
    assert(count(kLocalSaChargeEntry)==1);
    sa.frames(4*9);
    assert(count(kLocalSaChargeEntry)==1&&rules->gates()[blueGate].health==gateBefore); // still arming
    sa.frames(5);
    assert(count(kLocalSaChargeEntry)==0&&rules->gates()[blueGate].health==gateBefore-kLocalSaBlastDamage);
    assert(!guard.dead&&guard.health<5000&&guard.health>=5000-kLocalSaBlastDamage);
    carrier.x=pile1.x;carrier.y=pile1.y;carrier.z=pile1.z;
    assert(sa.game.useStrandOfTheAncientsObject(carrier,find(kLocalSaBombEntry,pile1.x).guid,sa.players,text)&&items(carrier)==1);
    guard.x=carrier.x+2;guard.y=carrier.y;guard.z=carrier.z;
    sa.kill(0,3);sa.frames(1);
    assert(count(kLocalSaBombEntry)==67); // 66 piles and the dropped one
    const auto dropped=find(kLocalSaBombEntry,carrier.x);assert(dropped.guid);
    bomber.x=carrier.x;bomber.y=carrier.y;bomber.z=carrier.z;
    assert(sa.game.useStrandOfTheAncientsObject(bomber,dropped.guid,sa.players,text)&&items(bomber)==1&&count(kLocalSaBombEntry)==66);
    std::cout<<"PASS SA host objects, guides, cannons and demolishers (factions, warm-up lock, driving, destruction score, 30 s return, workshops), gate damage and the ring chain, flag, portal, relic, round change, release, Gear Scaling and Seaforium bombs (piles, MaxCount, 10 s charge, blast at gate and defender, carrier drop)\n";
    return 0;
}
