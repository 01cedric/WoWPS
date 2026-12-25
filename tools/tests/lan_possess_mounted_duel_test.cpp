// 4.1669 LAN257: the possessed creature's possessor on the NPC snapshot (UNIT_FIELD_CHARMEDBY) and the mounted duel
// (Mounted Duel 62875, DuelInfo::IsMounted) in the realm's duel flow and on the social state.
#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;

static LocalRealmNpc seatNpc() {
    auto n=rewardNpc(0xf130000000000000ULL|10);n.hostile=false;n.level=10;n.playerThreat.viewerGuid=2;
    n.vehicleId=349;n.vehicleSeatCount=1;n.npcPossessedBy=7;return n;
}

int main() {
    std::cout.setf(std::ios::unitbuf);
    static_assert(Version==lan::GameplayVersion&&lan::GameplayVersion>=257);
    auto content=rewardContent();
    // The possessor rides the NPC record of a seated hull.
    {
        const auto n=seatNpc();Writer w;writeNpc(w,n);assert(w.bytes.size()<=NpcWireBytes);
        Reader r(w.bytes.data(),w.bytes.size());const auto d=readNpc(r,*content);
        assert(r.valid&&r.done()&&d.npcPossessedBy==7&&d.vehicleId==349);
        auto plain=n;plain.vehicleId=0;plain.vehicleSeatCount=0;Writer p;writeNpc(p,plain);
        {Reader pr(p.bytes.data(),p.bytes.size());const auto pd=readNpc(pr,*content);assert(pr.valid&&pr.done()&&!pd.npcPossessedBy);}
        // a possessor without a seat is a malformed record
        p.bytes[p.bytes.size()-8]=7;
        {Reader fr(p.bytes.data(),p.bytes.size());(void)readNpc(fr,*content);assert(!fr.valid);}
        // truncated before the possessor
        {Reader tr(w.bytes.data(),w.bytes.size()-1);(void)readNpc(tr,*content);assert(!tr.valid||!tr.done());}
    }
    std::cout<<"PASS LAN"<<lan::GameplayVersion<<" possessor: seated hull round trip, none without a seat, forged and truncated records refused\n";
    // The realm's duel flow: a mounted request only between tournament riders; leaving the mount forfeits.
    {
        LocalRealm realm;auto& h=*realm.impl_;h.state=LocalRealmState::Hosting;h.gameplay.useContent(content);
        h.self=rewardPlayer(1);auto other=rewardPlayer(2);other.x=5;
        h.saved={{{1,11},h.self},{{2,22},other}};
        LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.loading=false;h.peers.push_back(peer);
        auto& b=h.findSaved(2)->player;std::string result;
        // on foot a mounted request is refused, and riders cannot duel on foot
        assert(!h.executeDuel(h.self,{LocalAction::DuelRequest,2},result,true));
        h.self.vehicleGuid=100;h.self.vehicleId=349;h.self.vehicleControl=true;b.vehicleGuid=101;b.vehicleId=349;b.vehicleControl=true;
        assert(!h.executeDuel(h.self,{LocalAction::DuelRequest,2},result));
        // another vehicle than the tournament mount (Player On Tournament Mount 63034) is refused too
        b.vehicleId=350;assert(!h.executeDuel(h.self,{LocalAction::DuelRequest,2},result,true));b.vehicleId=349;
        assert(h.executeDuel(h.self,{LocalAction::DuelRequest,2},result,true));
        assert(h.duels.size()==1&&h.duels[0].mounted&&h.duels[0].state==1);
        const uint32_t id=h.duels[0].id;
        LocalRealmCommand accept{LocalAction::DuelAccept};accept.id=id;assert(h.executeDuel(b,accept,result));
        h.now+=kLocalDuelCountdownSeconds+.1;h.maintainDuels();assert(h.duels[0].state==3);
        // the challenged rider leaves the mount: it flees, the challenger wins (Unit::_ExitVehicle -> DUEL_FLED)
        b.vehicleGuid=0;b.vehicleId=0;h.maintainDuels();assert(h.duels[0].state==5&&h.duels[0].winner==1);
        // before the start the request is withdrawn instead
        h.now+=11;h.maintainDuels();assert(h.duels.empty());
        b.vehicleGuid=101;b.vehicleId=349;assert(h.executeDuel(h.self,{LocalAction::DuelRequest,2},result,true));
        h.self.vehicleGuid=0;h.self.vehicleId=0;h.maintainDuels();assert(h.duels[0].state==6&&!h.duels[0].winner);
        h.state=LocalRealmState::Stopped;
    }
    std::cout<<"PASS mounted duel: tournament riders only, ground duels still refuse riders, countdown, leaving the mount forfeits or withdraws\n";
    // The social state carries the mounted flag.
    {
        LocalRealm guest;auto& g=*guest.impl_;g.state=LocalRealmState::Connected;g.gameplay.useContent(content);g.self=rewardPlayer(2);
        const auto body=[&](uint32_t tick,uint8_t mounted,uint8_t state=1,uint8_t out=0){
            Writer w;w.u32(tick);w.u8(0);w.u8(0);w.u8(state);w.u32(9);w.u64(1);w.name("Player1");w.u64(2);w.name("Player2");w.u64(0);w.u16(5000);w.u8(mounted);w.u8(out);return w;};
        auto bad=body(1,2);{Reader r(bad.bytes.data(),bad.bytes.size());g.receiveSocial(r);}assert(!g.localDuel.state);
        auto good=body(2,1);{Reader r(good.bytes.data(),good.bytes.size());g.receiveSocial(r);}assert(g.localDuel.state==1&&g.localDuel.mounted&&g.localDuel.id==9);
        auto ground=body(3,0);{Reader r(ground.bytes.data(),ground.bytes.size());g.receiveSocial(r);}assert(g.localDuel.state==1&&!g.localDuel.mounted);
        // P20 LAN267 the owner's out-of-bounds flag (Player::CheckDuelDistance): only in a running duel, kept while it holds.
        auto early=body(4,0,1,1);{Reader r(early.bytes.data(),early.bytes.size());g.receiveSocial(r);}assert(g.localDuel.state==1&&!g.localDuel.mounted);
        auto out=body(5,0,3,1);{Reader r(out.bytes.data(),out.bytes.size());g.receiveSocial(r);}assert(g.localDuel.state==3&&g.localDuel.outSince[1]>0&&!g.localDuel.outSince[0]);
        const auto since=g.localDuel.outSince[1];g.now+=1;
        auto still=body(6,0,3,1);{Reader r(still.bytes.data(),still.bytes.size());g.receiveSocial(r);}assert(g.localDuel.outSince[1]==since);
        auto in=body(7,0,3,0);{Reader r(in.bytes.data(),in.bytes.size());g.receiveSocial(r);}assert(g.localDuel.state==3&&!g.localDuel.outSince[1]);
        auto forged=body(8,0,3,2);{Reader r(forged.bytes.data(),forged.bytes.size());g.receiveSocial(r);}assert(g.socialReceived==7);
        g.state=LocalRealmState::Stopped;
    }
    std::cout<<"PASS LAN"<<lan::GameplayVersion<<" social state: the duel's mounted flag and out-of-bounds flag, malformed flags refused\n";
    return 0;
}
