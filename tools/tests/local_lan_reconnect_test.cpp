// 4.969 a guest whose host goes silent in the world reconnects with the same character (PS4 acceptance 6.8:
// pull the guest's cable for 30 s) instead of failing; the host takes the identity back once ReconnectSilence
// has passed, and a host that stays away for ReconnectWindow ends the attempt.
#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include <cassert>
#include <iostream>
#include "local_group_rewards_fixture.hpp"
using namespace wowee::game;
static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
int main() {
    char temp[]="/tmp/wowps-lan-reconnect-XXXXXX";auto* directory=mkdtemp(temp);assert(directory);
    LocalRealm hostRealm,guestRealm;auto& h=*hostRealm.impl_;auto& g=*guestRealm.impl_;
    auto content=rewardContent();
    h.gameplay.useContent(content);g.gameplay.useContent(content);
    h.state=LocalRealmState::Hosting;g.state=LocalRealmState::Connected;h.realmId=g.realmId=123;h.directory=directory;
    h.identity={1,11};h.self=rewardPlayer(1);g.identity={2,22};g.self=rewardPlayer(2);g.self.name="Guest";
    g.requestedRace=g.self.race;g.requestedClass=g.self.classId;g.requestedGender=g.self.gender;
    h.saved={{{1,11},h.self},{{2,22},g.self}};
    assert(h.openSocket(0) && g.openSocket(0));g.host=loopback(h.port);g.session=987;
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);peer.session=g.session;peer.loading=false;
    peer.lastSeen=h.now;h.peers.push_back(peer);
    h.refreshPlayers();g.players=h.players;g.lastSeen=g.now;
    g.pendingCommands.push_back({});

    // The host goes silent past PeerTimeout: the guest keeps its character and knocks again.
    g.lastSeen=g.now-(PeerTimeout+.5);guestRealm.update(.01f);
    assert(g.state==LocalRealmState::Connecting && g.reconnectUntil>g.now && g.pendingCommands.empty() && !g.session);
    assert(g.self.guid==2 && g.selectedGuid==2 && g.expectedRealmId==123 && g.actionStatus.find("reconnecting")!=std::string::npos);
    // The host still holds the old session (inside ReconnectSilence): its "already connected" is not fatal.
    h.peers[0].lastSeen=h.now;guestRealm.update(.01f);h.receive();guestRealm.update(.01f);
    assert(g.state==LocalRealmState::Connecting && g.error.empty());
    // JoinTimeout passes inside the window: the guest keeps trying.
    g.now+=JoinTimeout+.1;guestRealm.update(.01f);assert(g.state==LocalRealmState::Connecting);
    // Once the old session is silent the host welcomes the same identity back.
    h.now+=ReconnectSilence+1;h.peers[0].lastSeen=h.now-ReconnectSilence-.5;
    guestRealm.update(.6f);h.receive();guestRealm.update(.01f);
    assert(g.state==LocalRealmState::Connected && !g.reconnectUntil && g.session && g.self.guid==2);
    assert(g.actionStatus=="Reconnected to the host");
    // 4.1490 the new session's ids start again at 1 on both sides: the host's new peer accepts the guest's first
    // command after the reconnect and answers it (before, the guest kept counting and the host ignored it).
    assert(g.nextCommand==0 && g.chatRequestSerial==0 && g.chatReceived==0);
    {
        LocalRealmCommand ready; ready.action=LocalAction::ReadyStart;
        g.pendingCommands.push_back({++g.nextCommand,ready,-1,g.now});
        guestRealm.update(.3f);h.receive();
        assert(h.peers.size()==1 && h.peers[0].lastCommand==1);
        guestRealm.update(.01f);
        assert(g.pendingCommands.empty() && g.state==LocalRealmState::Connected);
    }
    // 4.1490 an action the host never acknowledges while it keeps talking re-synchronizes instead of failing.
    {
        LocalRealmCommand ready; ready.action=LocalAction::ReadyStart;
        g.pendingCommands.push_back({++g.nextCommand,ready,g.now,g.now-11});
        g.lastSeen=g.now;guestRealm.update(.01f);
        assert(g.state==LocalRealmState::Connecting && g.reconnectUntil>g.now && g.error.empty());
        assert(g.pendingCommands.empty() && g.nextCommand==0 && g.actionStatus.find("re-synchronizing")!=std::string::npos);
        assert(g.actionStatus.find("1 action not done")!=std::string::npos);
        h.now+=ReconnectSilence+1;h.peers[0].lastSeen=h.now-ReconnectSilence-.5;
        guestRealm.update(.6f);h.receive();guestRealm.update(.01f);
        assert(g.state==LocalRealmState::Connected && !g.reconnectUntil);
    }

    // 4.1512 a guest built from another catalog (another release's content packs) knocks on the running host: its Hello
    // carries a different content fingerprint, the host answers reject 5 and the guest stops with the content notice
    // instead of joining a world it would decode differently. The same catalog gives the same fingerprint.
    {
        auto otherContent=std::make_shared<LocalWorldContent>(*content);otherContent->fingerprint^=0x5a5a5a5aU;
        LocalRealm sameRealm;sameRealm.impl_->gameplay.useContent(content);
        assert(sameRealm.impl_->networkContentFingerprint()==h.networkContentFingerprint());
        LocalRealm otherRealm;auto& o=*otherRealm.impl_;o.gameplay.useContent(otherContent);
        assert(o.networkContentFingerprint()!=h.networkContentFingerprint());
        o.identity={3,33};o.self=rewardPlayer(3);o.self.name="Other";
        o.requestedRace=o.self.race;o.requestedClass=o.self.classId;o.requestedGender=o.self.gender;
        assert(o.openSocket(0));o.host=loopback(h.port);o.state=LocalRealmState::Connecting;
        o.joinNonce=uniqueId();o.legacyProbeNonce=uniqueId();o.joinStarted=o.now;o.lastHello=-1;
        const auto peersBefore=h.peers.size();
        otherRealm.update(.01f);h.receive();otherRealm.update(.01f);
        assert(o.state==LocalRealmState::Error && o.error.find("content differs")!=std::string::npos);
        assert(h.peers.size()==peersBefore);
        otherRealm.stop();
    }

    // A host that never comes back ends the attempt after ReconnectWindow.
    g.lastSeen=g.now-(PeerTimeout+.5);guestRealm.update(.01f);assert(g.state==LocalRealmState::Connecting);
    hostRealm.stop();
    for(int i=0;i<7;++i){g.now+=JoinTimeout+.1;guestRealm.update(.01f);}
    assert(g.state==LocalRealmState::Error && g.error.find("did not come back")!=std::string::npos);
    // A world still loading keeps its long LoadingTimeout and fails as before.
    LocalRealm loadingRealm;auto& l=*loadingRealm.impl_;l.state=LocalRealmState::Connected;l.worldLoading=true;
    assert(l.openSocket(0));l.host=loopback(1);l.lastSeen=l.now-(LoadingTimeout+1);loadingRealm.update(.01f);
    assert(l.state==LocalRealmState::Error && !l.reconnectUntil);
    guestRealm.stop();loadingRealm.stop();std::filesystem::remove_all(directory);
    std::cout<<"PASS LAN reconnect: silent host keeps the guest's character, retries through the old session's silence and JoinTimeout, host welcomes the identity back, commands resume with fresh ids, an unacknowledged action re-synchronizes, gives up after 60 s, loading keeps its timeout\n";
}
