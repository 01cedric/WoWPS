// 4.926 the open world's PvP state (AzerothCore 4e80596 Player::UpdatePvPState, UpdatePvP, UpdatePvPFlag,
// WorldSession::HandleTogglePvP, Unit::_IsValidAttackTarget): an unflagged character of the other team cannot be
// attacked, a flagged one can and the attack flags the attacker for five minutes, a sanctuary forbids it, the
// other team's capital flags at once, and the wish (PLAYER_FLAGS_IN_PVP) keeps the flag up.
#include "local_group_rewards_fixture.hpp"
#include "game/local_outdoor_pvp.hpp"
#include <cmath>
#include <iostream>
using namespace wowee;
using namespace wowee::game;

namespace {
struct World {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;
    LocalRealmPlayer alliance=rewardPlayer(1),horde=rewardPlayer(2);
    std::string message;
    World() {
        // A direct magic spell (SPELL_DAMAGE_CLASS_MAGIC, fire), as the character-target spell path admits.
        auto& bolt=c->spells.front();bolt.clientSpell=true;bolt.sourceDamageClass=1;bolt.schoolMask=4;bolt.chainTargets=1;
        game.useContent(c);game.setRemoteNpcs({});
        alliance.race=1;horde.race=2;horde.x=5;
        game.setPlayerArea(1,12,9);game.setPlayerArea(2,12,9); // Elwynn Forest, Northshire
    }
    std::vector<LocalRealmPlayer*> players(){return {&alliance,&horde};}
    // A spell can miss (the level-based magic hit roll): a target is a target when one of twenty casts lands.
    bool hit(LocalRealmPlayer& from,LocalRealmPlayer& to) {
        for(int i=0;i<20;++i) {
            from.globalCooldownMs=0;from.cooldowns.clear();to.health=to.maxHealth;
            if(!game.execute(from,{LocalAction::CastSpell,to.guid,1},players(),message))return false;
            if(to.health<to.maxHealth)return true;
        }
        return false;
    }
    bool toggle(LocalRealmPlayer& p,uint32_t mode){return game.execute(p,{LocalAction::TogglePvp,0,mode},players(),message);}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,players());ms-=step;}}
};
}

int main() {
    std::cout.setf(std::ios::unitbuf);
    {
        World w;w.advance(1000);
        assert(!w.alliance.pvpActive&&!w.horde.pvpActive);
        assert(!w.hit(w.alliance,w.horde)&&w.horde.health==100);
        std::cout<<"PASS an unflagged character of the other team is no target\n";
        assert(w.toggle(w.horde,0)&&w.horde.pvpDesired&&w.horde.pvpActive&&!w.horde.pvpEndMs);
        assert(w.hit(w.alliance,w.horde)&&w.horde.health<100);
        assert(w.alliance.pvpActive&&!w.alliance.pvpDesired&&w.alliance.pvpEndMs);
        assert(w.hit(w.horde,w.alliance)); // the attacker is flagged now: open to the answer
        std::cout<<"PASS a flagged target can be attacked and the attack flags the attacker with the timer\n";
        w.advance(299000);assert(w.alliance.pvpActive);
        w.advance(10000);assert(!w.alliance.pvpActive&&!w.alliance.pvpEndMs);
        // The answer's Player::UpdatePvP(true) restarted the target's timer too, and UpdatePvPFlag drops the flag
        // without asking for the wish - as the reference does; the wish stays.
        assert(!w.horde.pvpActive&&w.horde.pvpDesired);
        std::cout<<"PASS an attack flags for 300 s (+5), the wish included (UpdatePvPFlag)\n";
        assert(w.toggle(w.horde,2)&&w.horde.pvpActive&&!w.horde.pvpEndMs);
        assert(w.toggle(w.horde,1)&&!w.horde.pvpDesired&&w.horde.pvpActive&&w.horde.pvpEndMs);
        w.advance(306000);assert(!w.horde.pvpActive);
        std::cout<<"PASS clearing the wish outside a hostile area starts the five minutes\n";
    }
    {
        World w;assert(w.toggle(w.horde,2)&&w.horde.pvpActive);
        w.game.setPlayerArea(2,3703,3703); // Shattrath City: AREA_FLAG_SANCTUARY
        assert(!w.hit(w.alliance,w.horde)&&!w.alliance.pvpActive);
        w.game.setPlayerArea(2,12,9);w.game.setPlayerArea(1,3703,3703);
        assert(!w.hit(w.alliance,w.horde));
        std::cout<<"PASS a sanctuary on either side forbids the attack\n";
    }
    {
        World w;w.game.setPlayerArea(2,1519,1519); // Stormwind City: the Alliance's capital, hostile to the Horde
        w.advance(1000);assert(w.horde.pvpActive&&!w.horde.pvpEndMs&&!w.horde.pvpDesired);
        w.game.setPlayerArea(1,1519,1519);w.advance(1000);assert(!w.alliance.pvpActive);
        assert(w.hit(w.alliance,w.horde));
        w.game.setPlayerArea(2,12,9);w.advance(1000);assert(w.horde.pvpActive&&w.horde.pvpEndMs);
        w.advance(306000);assert(!w.horde.pvpActive);
        std::cout<<"PASS the other team's capital flags at once and its exit starts the timer\n";
    }
    {
        World w;w.toggle(w.horde,2);w.advance(1000);
        w.horde.mapId=1;w.advance(1000);assert(w.horde.pvpActive); // the wish survives a worldport
        w.toggle(w.horde,1);assert(w.horde.pvpEndMs);
        w.horde.mapId=0;w.advance(1000);assert(!w.horde.pvpActive); // a worldport into a friendly area clears it
        std::cout<<"PASS a worldport into a friendly area clears the flag without the wish\n";
    }
    {
        World w;
        assert(!w.toggle(w.horde,3));
        assert(!w.game.execute(w.horde,{LocalAction::ReportArea,200000,12},w.players(),w.message));
        assert(w.game.execute(w.horde,{LocalAction::ReportArea,3703,3703},w.players(),w.message));
        w.toggle(w.horde,2);assert(!w.hit(w.alliance,w.horde));
        std::cout<<"PASS the commands are bounded; a guest's reported area decides its sanctuary\n";
    }
    {
        // 4.927 Hellfire Peninsula's Broken Hill: one flagged Alliance character in the banner's 80 yards moves the
        // slider one point a second; past the neutral 20 % (120 of 600) the tower is the Alliance's.
        World w;const auto at=kLocalHpCapturePoints[0];
        for(auto* p:{&w.alliance,&w.horde}){p->mapId=530;p->x=at.x;p->y=at.y;p->z=at.z;}
        w.horde.x+=500;
        w.game.setPlayerArea(1,kLocalHpZone,kLocalHpZone);w.game.setPlayerArea(2,kLocalHpZone,kLocalHpZone);
        w.advance(30000);
        const auto state=[&](uint64_t guid,uint32_t key)->int64_t{for(auto [k,v]:w.game.outdoorWorldStates(guid))if(k==key)return v;return -1;};
        assert(state(1,2473)==0&&state(1,2485)==1&&state(1,2476)==0); // unflagged: no slider, neutral
        w.toggle(w.alliance,2);w.advance(60000);
        assert(state(1,2473)==1&&state(1,2474)>50&&state(1,2474)<=61&&state(1,2475)==20&&state(1,2485)==1);
        assert(state(2,2473)==0&&state(2,2476)==0);
        w.advance(70000);
        assert(state(1,2483)==1&&state(1,2485)==0&&state(1,2476)==1&&state(2,2476)==1&&state(2,2483)==1);
        std::cout<<"PASS Hellfire's Broken Hill: a flagged character moves the slider 1/s and takes the tower past 20 %\n";
        w.game.setPlayerArea(1,12,9);w.advance(2000);assert(w.game.outdoorWorldStates(1).empty());
        std::cout<<"PASS leaving the zone removes its world states\n";
    }
    {
        // 4.928 Terokkar's NW banner: neutral 80 % of 120, so 97 s of one flagged character take it; all five lock
        // the zone for six hours.
        World w;const auto at=kLocalTfCapturePoints[0];
        w.alliance.mapId=530;w.alliance.x=at.x;w.alliance.y=at.y;w.alliance.z=at.z;
        w.game.setPlayerArea(1,kLocalTfZone,kLocalTfZone);w.toggle(w.alliance,2);
        const auto state=[&](uint32_t key)->int64_t{for(auto [k,v]:w.game.outdoorWorldStates(1))if(k==key)return v;return -1;};
        w.advance(90000);assert(state(2681)==1&&state(2621)==0&&state(2623)==1);
        w.advance(10000);assert(state(2683)==1&&state(2681)==0&&state(2621)==1&&state(2620)==1);
        std::cout<<"PASS Terokkar's NW banner: 80 % neutral of 120 points, taken after 97 s\n";
    }
    {
        // 4.929 Zangarmarsh: a flagged Alliance character at each beacon (neutral 80 % of 600: 481 s) - both beacons
        // make the Alliance field scout's standard ready.
        World w;
        const auto put=[](LocalRealmPlayer& p,const LocalOpvpCapturePointTemplate& at){p.mapId=530;p.x=at.x;p.y=at.y;p.z=at.z;};
        put(w.alliance,kLocalZmCapturePoints[0]);put(w.horde,kLocalZmCapturePoints[1]);w.horde.race=1;
        w.game.setPlayerArea(1,kLocalZmZone,kLocalZmZone);w.game.setPlayerArea(2,kLocalZmZone,kLocalZmZone);
        w.toggle(w.alliance,2);w.toggle(w.horde,2);
        const auto state=[&](uint32_t key)->int64_t{for(auto [k,v]:w.game.outdoorWorldStates(1))if(k==key)return v;return -1;};
        w.advance(2000);assert(state(2653)==1&&state(2647)==1&&state(2656)==1&&state(2533)==1&&state(2527)==0);
        w.advance(490000);
        assert(state(2558)==1&&state(2650)==1&&state(2555)==1&&state(2655)==1&&state(2656)==0&&state(2647)==1);
        std::cout<<"PASS Zangarmarsh: both beacons taken make the Alliance standard ready\n";
    }
    {
        // 4.930 Eastern Plaguelands' Crown Guard Tower: neutral 20 % of 1200, so 241 s of one flagged character.
        World w;const auto at=kLocalEpCapturePoints[kLocalEpCrownGuard];
        w.alliance.mapId=0;w.alliance.x=at.x;w.alliance.y=at.y;w.alliance.z=at.z;
        w.game.setPlayerArea(1,kLocalEpZone,kLocalEpZone);w.toggle(w.alliance,2);
        const auto state=[&](uint32_t key)->int64_t{for(auto [k,v]:w.game.outdoorWorldStates(1))if(k==key)return v;return -1;};
        w.advance(2000);assert(state(2374)==1&&state(2355)==0&&state(2426)==1&&state(2327)==0); // neutral, the Alliance challenging
        w.advance(250000);assert(state(2378)==1&&state(2327)==1&&state(2374)==0);
        std::cout<<"PASS Eastern Plaguelands' Crown Guard: taken after 241 s, the Alliance's count is 1\n";
    }
    {
        // 4.931 Silithus: the zone shows both teams' gathered Silithyst against the 200 maximum.
        World w;w.alliance.mapId=1;w.game.setPlayerArea(1,kLocalSiZone,kLocalSiZone);w.advance(1000);
        const auto state=[&](uint32_t key)->int64_t{for(auto [k,v]:w.game.outdoorWorldStates(1))if(k==key)return v;return -1;};
        assert(state(2313)==0&&state(2314)==0&&state(2317)==200);
        std::cout<<"PASS Silithus: the gathered Silithyst against the maximum of 200\n";
    }
    {
        // 4.932 Grizzly Hills' Venture Bay Lighthouse: taken after 121 s, the Alliance's defense event (65) runs.
        World w;const auto at=kLocalGhCapturePoints[0];
        w.alliance.mapId=571;w.alliance.x=at.x;w.alliance.y=at.y;w.alliance.z=at.z;
        w.game.setPlayerArea(1,kLocalGhZone,kLocalGhZone);w.toggle(w.alliance,2);
        w.advance(60000);assert(!w.game.worldEventActive(kLocalGhAllianceEvent));
        w.advance(70000);assert(w.game.worldEventActive(kLocalGhAllianceEvent)&&!w.game.worldEventActive(kLocalGhHordeEvent));
        w.game.setActiveWorldEvents({});assert(w.game.worldEventActive(kLocalGhAllianceEvent)); // the schedule keeps a script's event
        std::cout<<"PASS Grizzly Hills: Venture Bay taken after 121 s starts the Alliance defense event\n";
    }
    {
        // 4.933 Halaa: neutral and without guards the banner moves (neutral 10 % of 600: 61 s to a challenge
        // past the middle, 601 s to the top); the Alliance takes the town, its 15 guards' count shows.
        World w;const auto at=kLocalNaCapturePoint;
        w.alliance.mapId=530;w.alliance.x=at.x;w.alliance.y=at.y;w.alliance.z=at.z;
        w.game.setPlayerArea(1,kLocalNaZone,kLocalNaZone);w.toggle(w.alliance,2);
        const auto state=[&](uint32_t key)->int64_t{for(auto [k,v]:w.game.outdoorWorldStates(1))if(k==key)return v;return -1;};
        w.advance(2000);assert(state(2495)==1&&state(2676)==1&&state(2502)==0&&state(2493)==15);
        w.advance(610000);assert(state(2673)==1&&state(2502)==1&&state(2503)==0);
        // This content has no Halaani guards: the next guard check counts none and the banner is open again.
        assert(state(2491)==0&&state(2495)==1);
        std::cout<<"PASS Halaa: an unguarded banner taken by the Alliance turns the town; no guards keep it open\n";
        // 4.934 the roosts: four destroyed Alliance roosts stand (all NEU_H), the Horde may not touch them.
        const auto object=[&](uint32_t entry)->uint64_t{for(const auto& o:w.game.transientObjects())if(o.entry==entry)return o.guid;return 0;};
        assert(state(2760)==1&&state(2761)==1&&state(2762)==1&&state(2763)==1&&state(2668)==0);
        const auto destroyed=object(182266);assert(destroyed&&object(182277)&&!object(182267)&&!object(182222));
        const auto use=[&](LocalRealmPlayer& p,uint64_t guid,float x,float y,float z){p.mapId=530;p.x=x;p.y=y;p.z=z;return w.game.execute(p,{LocalAction::UseGameObject,guid,0},w.players(),w.message);};
        assert(!use(w.horde,destroyed,-1815.8f,8036.51f,-26.2354f));
        assert(use(w.alliance,destroyed,-1815.8f,8036.51f,-26.2354f)&&state(2668)==1&&state(2760)==0);
        const auto roost=object(182267),wagon=object(182222);assert(roost&&wagon&&!object(182266));
        // This content has no taxi paths: the roost refuses the flight and gives no bombs.
        assert(!use(w.alliance,roost,-1815.8f,8036.51f,-26.2354f));
        assert(use(w.horde,wagon,-1825.4f,8039.26f,-26.08f)&&state(2760)==1&&state(2668)==0&&object(182266)&&!object(182267)&&!object(182222));
        assert(w.horde.pvpActive);
        std::cout<<"PASS Halaa: a destroyed roost rebuilt by its side brings roost and wagon, the wagon destroys it again\n";
        // Halaa's graveyard (993) is linked to Nagrand for the owner only.
        w.alliance.dead=true;w.alliance.health=0;w.alliance.deadTimer=5;w.alliance.zoneId=kLocalNaZone;
        assert(w.game.execute(w.alliance,{LocalAction::Respawn,0,0},w.players(),w.message));
        assert(w.alliance.ghost&&std::abs(w.alliance.x+1654.37f)<0.1f&&std::abs(w.alliance.y-7938.99f)<0.1f);
        w.horde.dead=true;w.horde.health=0;w.horde.deadTimer=5;w.horde.zoneId=kLocalNaZone;w.horde.x=-1600;
        w.game.execute(w.horde,{LocalAction::Respawn,0,0},w.players(),w.message);
        assert(std::abs(w.horde.x+1654.37f)>1.f);
        std::cout<<"PASS Halaa: its graveyard serves the owning team only\n";
        // 4.938 item_only_for_flight: a Halaa Fire Bomb only in flight over Halaa, one used per drop.
        LocalRealmPlayer bomber=rewardPlayer(3);bomber.race=1;bomber.mapId=530;bomber.x=-1572;bomber.y=7945;bomber.z=40;
        {LocalItemStack bombs;bombs.itemId=kLocalNaHalaaBomb;bombs.count=10;bomber.inventory.push_back(bombs);}
        std::vector<LocalRealmPlayer*> crew{&bomber};
        w.game.setPlayerArea(3,kLocalNaZone,kLocalNaHalaaArea);
        assert(!w.game.execute(bomber,{LocalAction::UseItem,0,kLocalNaHalaaBomb},crew,w.message));
        bomber.flight.active=true;
        assert(w.game.execute(bomber,{LocalAction::UseItem,0,kLocalNaHalaaBomb},crew,w.message)&&bomber.inventory.front().count==9);
        std::cout<<"PASS Halaa: a Fire Bomb drops only in flight over Halaa\n";
    }
    return 0;
}
