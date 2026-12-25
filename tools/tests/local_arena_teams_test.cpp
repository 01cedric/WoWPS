#include "game/local_arena_teams.hpp"

#include <cassert>
#include <iostream>
#include <vector>

using namespace wowee::game;

struct TestWriter {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v){bytes.push_back(v);}
    void u16(uint16_t v){u8(uint8_t(v>>8));u8(uint8_t(v));}
    void u32(uint32_t v){u16(uint16_t(v>>16));u16(uint16_t(v));}
    void u64(uint64_t v){u32(uint32_t(v>>32));u32(uint32_t(v));}
    void text(const std::string& s){u8(uint8_t(s.size()));for(unsigned char c:s)u8(c);}
};
struct TestReader {
    const uint8_t* data;size_t size=0,offset=0;bool valid=true;
    TestReader(const uint8_t* p,size_t n):data(p),size(n){}
    uint8_t u8(){if(offset>=size){valid=false;return 0;}return data[offset++];}
    uint16_t u16(){const uint16_t hi=u8();return uint16_t((hi<<8)|u8());}
    uint32_t u32(){const uint32_t hi=u16();return (hi<<16)|u16();}
    uint64_t u64(){const uint64_t hi=u32();return (hi<<32)|u32();}
    std::string text(){const auto n=u8();if(n>160)valid=false;std::string s;for(unsigned i=0;i<n;++i)s.push_back(char(u8()));return s;}
};

int main() {
    LocalArenaTeamStore store;
    uint32_t two = 0, three = 0;
    assert(store.create(101, 2, "Northwind", 0, 1500, two));
    assert(store.create(101, 3, "Northwind III", 0, 1500, three));
    assert(two == 1 && three == 2 && store.nextId() == 3 && store.valid());
    assert(store.teamFor(101, 2)->id == two && store.teamFor(101, 3)->id == three);

    // Each character may hold one team of each bracket, but cannot be on two
    // teams of the same bracket; names are realm-wide case-insensitive.
    uint32_t duplicateName = 99;
    assert(!store.create(202, 2, "northwind", 0, 1500, duplicateName));
    assert(duplicateName == 99 && store.nextId() == 3);
    assert(!store.create(202, 2, "Bad  Name", 0, 1500, duplicateName));
    assert(!store.create(202, 4, "Invalid Size", 0, 1500, duplicateName));
    assert(store.add(101, two, 202, 0, 1500));
    assert(!store.add(101, two, 202, 0, 1500));
    assert(!store.add(202, two, 203, 0, 1500)); // non-captain cannot recruit
    assert(!store.add(101, two, 101, 0, 1500));
    assert(store.add(101, three, 202, 0, 1500)); // different bracket allowed
    assert(!store.add(101, two, 0, 0, 1500));
    assert(store.valid());

    assert(!store.remove(202, two, 203));
    assert(!store.remove(101, two, 101)); // captain must transfer or disband
    assert(store.setCaptain(101, two, 202));
    assert(store.team(two)->captain == 202);
    assert(!store.setCaptain(101, two, 202)); // stale captain denied
    assert(store.remove(202, two, 101)); // new captain can remove old captain
    assert(!store.teamFor(101, 2));
    assert(store.teamFor(101, 3)->id == three);

    // Restoration is validate-then-commit, sorted by ID, rejects duplicate
    // same-bracket membership and leaves the live directory untouched.
    const auto before = store.teams();
    auto bad = before;
    bad.front().members.push_back({303, 0, 1500, 1500, 0, 0, 0, 0});
    auto other = bad.front(); other.id = 3; other.name = "Second 2s"; other.captain = 303;
    other.members = {{303, 0, 1500, 1500, 0, 0, 0, 0}}; bad.push_back(other);
    assert(!store.restore(4, std::move(bad)));
    assert(store.teams() == before && store.nextId() == 3);
    auto unsorted = before;
    std::reverse(unsorted.begin(), unsorted.end());
    assert(store.restore(3, std::move(unsorted)) && store.valid());
    assert(store.teams().front().id == 1 && store.teams().back().id == 2);

    TestWriter encoded;assert(writeLocalArenaTeamStore(encoded,store));
    LocalArenaTeamStore decoded;TestReader input(encoded.bytes.data(),encoded.bytes.size());
    assert(readLocalArenaTeamStore(input,decoded)&&input.valid&&input.offset==input.size);
    assert(decoded.nextId()==store.nextId()&&decoded.teams()==store.teams());
    const auto preserved=decoded.teams();
    TestReader truncated(encoded.bytes.data(),encoded.bytes.size()-1);
    assert(!readLocalArenaTeamStore(truncated,decoded));
    assert(decoded.teams()==preserved&&decoded.nextId()==store.nextId());

    LocalArenaTeamStore maxRosterStore;LocalArenaTeamView maxRosterView;maxRosterView.owner=101;
    for(const uint8_t type:{uint8_t(2),uint8_t(3),uint8_t(5)}) {
        uint32_t id=0;const auto name=std::string("Team-")+char('0'+type)+std::string(18,'a');
        assert(name.size()==24&&maxRosterStore.create(101,type,name,5000,5000,id));
        for(uint64_t member=200;member<209;++member)assert(maxRosterStore.add(101,id,member,5000,5000));
        maxRosterView.teams.push_back(*maxRosterStore.team(id));
    }
    TestWriter maxRosterWire;assert(writeLocalArenaTeamView(maxRosterWire,maxRosterView,101));
    constexpr size_t DatagramHeaderBytes=20;
    assert(maxRosterWire.bytes.size()<=kLocalArenaTeamViewMaxBytes&&DatagramHeaderBytes+4+maxRosterWire.bytes.size()<=1400);

    // The realm director requires connected identities and explicit invite
    // acceptance, with captain-only management and bounded invitation lifetime.
    LocalArenaTeamStore managed;
    LocalArenaTeamDirector director;
    const std::vector<LocalArenaTeamActor> online{{101},{202},{303}};
    LocalArenaTeamRequest request;request.action=LocalArenaTeamAction::Create;request.type=2;request.name="Team Alpha";
    std::string result;
    assert(director.execute(managed,request,101,10,online,result));
    assert(managed.teamFor(101,2)&&managed.teamFor(101,2)->captain==101);
    const auto initialManaged=managed.teams();
    request={};request.action=LocalArenaTeamAction::Invite;request.teamId=1;request.target=202;
    assert(!director.execute(managed,request,202,11,online,result)); // not the captain
    assert(managed.teams()==initialManaged&&director.invitations().empty());
    assert(director.execute(managed,request,101,11,online,result));
    const auto invite=*director.invitation(202,2);
    assert(invite.from==101&&invite.teamId==1&&invite.expires==11+LocalArenaTeamDirector::InviteSeconds);
    LocalArenaTeamView captainView;captainView.owner=101;captainView.teams.push_back(*managed.team(1));
    TestWriter teamDeckBytes;assert(writeLocalArenaTeamView(teamDeckBytes,captainView,101));
    LocalArenaTeamView decodedTeamDeck;TestReader teamDeckInput(teamDeckBytes.bytes.data(),teamDeckBytes.bytes.size());
    assert(readLocalArenaTeamView(teamDeckInput,decodedTeamDeck,101)&&teamDeckInput.offset==teamDeckInput.size);
    assert(decodedTeamDeck==captainView);
    LocalArenaTeamView inviteView;inviteView.owner=202;inviteView.invitations.push_back({invite.id,invite.teamId,invite.from,invite.type,"Captain"});
    TestWriter inviteDeckBytes;assert(writeLocalArenaTeamView(inviteDeckBytes,inviteView,202));
    LocalArenaTeamView decodedInviteDeck;TestReader inviteDeckInput(inviteDeckBytes.bytes.data(),inviteDeckBytes.bytes.size());
    assert(readLocalArenaTeamView(inviteDeckInput,decodedInviteDeck,202)&&decodedInviteDeck==inviteView);
    auto priorInviteDeck=decodedInviteDeck;
    TestReader wrongOwnerInput(inviteDeckBytes.bytes.data(),inviteDeckBytes.bytes.size());
    assert(!readLocalArenaTeamView(wrongOwnerInput,decodedInviteDeck,303)&&decodedInviteDeck==priorInviteDeck);

    LocalArenaTeamRosterView roster;roster.owner=101;roster.teamId=two;
    for(uint64_t guid=101;guid<111;++guid) {
        LocalArenaTeamRosterMemberView member;member.guid=guid;member.name=guid==101?"CaptainName":"MemberName123456";
        member.online=guid==101;member.captain=guid==101;member.level=80;member.classId=guid==101?1:11;
        member.weekGames=12;member.weekWins=8;member.seasonGames=40;member.seasonWins=25;member.personalRating=2300;
        roster.members.push_back(std::move(member));
    }
    assert(validLocalArenaTeamRosterView(roster,101));
    TestWriter rosterWire;assert(writeLocalArenaTeamRosterView(rosterWire,roster,101));
    assert(rosterWire.bytes.size()<=kLocalArenaTeamRosterViewMaxBytes);
    assert(DatagramHeaderBytes+4+rosterWire.bytes.size()<=1400);
    LocalArenaTeamRosterView decodedRoster;TestReader rosterInput(rosterWire.bytes.data(),rosterWire.bytes.size());
    assert(readLocalArenaTeamRosterView(rosterInput,decodedRoster,101)&&rosterInput.offset==rosterInput.size);
    assert(decodedRoster==roster);
    auto preservedRoster=decodedRoster;
    TestReader wrongRosterOwner(rosterWire.bytes.data(),rosterWire.bytes.size());
    assert(!readLocalArenaTeamRosterView(wrongRosterOwner,decodedRoster,202)&&decodedRoster==preservedRoster);
    TestReader truncatedRoster(rosterWire.bytes.data(),rosterWire.bytes.size()-1);
    assert(!readLocalArenaTeamRosterView(truncatedRoster,decodedRoster,101)&&decodedRoster==preservedRoster);
    for(size_t cut=0;cut<rosterWire.bytes.size();++cut) {
        auto retained=preservedRoster;TestReader shortRoster(rosterWire.bytes.data(),cut);
        assert(!readLocalArenaTeamRosterView(shortRoster,retained,101)&&retained==preservedRoster);
    }
    auto invalidRoster=roster;invalidRoster.members[1].classId=0;
    TestWriter invalidRosterWire;assert(!writeLocalArenaTeamRosterView(invalidRosterWire,invalidRoster,101));
    invalidRoster=roster;invalidRoster.members[1].classId=10;
    assert(!validLocalArenaTeamRosterView(invalidRoster,101));
    invalidRoster=roster;invalidRoster.members[1].guid=invalidRoster.members[0].guid;
    assert(!validLocalArenaTeamRosterView(invalidRoster,101));
    invalidRoster=roster;invalidRoster.members[0].captain=false;
    assert(!validLocalArenaTeamRosterView(invalidRoster,101));
    LocalArenaTeamRosterView cleared{101,0,{}};
    TestWriter clearWire;assert(writeLocalArenaTeamRosterView(clearWire,cleared,101));
    LocalArenaTeamRosterView decodedClear;TestReader clearInput(clearWire.bytes.data(),clearWire.bytes.size());
    assert(readLocalArenaTeamRosterView(clearInput,decodedClear,101)&&decodedClear==cleared);

    request={};request.action=LocalArenaTeamAction::Accept;request.inviteId=invite.id;
    assert(!director.execute(managed,request,303,12,online,result));
    assert(director.invitation(202,2)&&managed.teams()==initialManaged);
    assert(director.execute(managed,request,202,12,online,result));
    assert(managed.teamFor(202,2)&&managed.team(1)->members.size()==2&&!director.invitation(202,2));
    request={};request.action=LocalArenaTeamAction::Invite;request.teamId=1;request.target=303;
    assert(director.execute(managed,request,101,13,online,result));
    director.prune(managed,13+LocalArenaTeamDirector::InviteSeconds,online);
    assert(!director.invitation(303,2));
    request={};request.action=LocalArenaTeamAction::Invite;request.teamId=1;request.target=303;
    assert(director.execute(managed,request,101,50,online,result));
    const auto liveInvite=*director.invitation(303,2);
    request={};request.action=LocalArenaTeamAction::Accept;request.inviteId=liveInvite.id;
    assert(director.execute(managed,request,303,51,online,result));
    request={};request.action=LocalArenaTeamAction::Promote;request.teamId=1;request.target=202;
    assert(director.execute(managed,request,101,52,online,result));
    request={};request.action=LocalArenaTeamAction::Remove;request.teamId=1;request.target=303;
    assert(!director.execute(managed,request,101,53,online,result));
    assert(director.execute(managed,request,202,53,online,result));
    request={};request.action=LocalArenaTeamAction::Leave;request.teamId=1;
    assert(director.execute(managed,request,101,54,online,result));
    request={};request.action=LocalArenaTeamAction::Disband;request.teamId=1;
    assert(director.execute(managed,request,202,55,online,result));
    assert(!managed.team(1)&&managed.valid());
    const auto beforeOfflineCreate=managed.teams();
    request={};request.action=LocalArenaTeamAction::Create;request.type=5;request.name="Offline denied";
    assert(!director.execute(managed,request,404,56,online,result));
    assert(managed.teams()==beforeOfflineCreate&&managed.nextId()==2);

    assert(store.disband(101, three));
    assert(!store.team(three) && store.nextId() == 3);
    uint32_t afterDisband = 0;
    assert(store.create(404, 5, "Last Call", 1200, 1500, afterDisband));
    assert(afterDisband == 3 && store.valid());
    std::cout << "PASS local Arena team directory: per-bracket membership, captain authority, naming, bounded rosters, atomic restore and monotonic IDs\n";
}
