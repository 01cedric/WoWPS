#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "game/local_chat_client.hpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
namespace net=wowee::net;
static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
static void discard(socket_t socket){std::array<uint8_t,MaxPacket+1> b;while(::recvfrom(socket,reinterpret_cast<char*>(b.data()),b.size(),net::datagramFlags(),nullptr,nullptr)>=0){};assert(net::isWouldBlock(net::lastError()));}
struct Fixture {
 LocalRealm host,guest,other;std::string directory;
 Fixture(){
  char temp[]="/tmp/wowps-chat-0181-XXXXXX";directory=mkdtemp(temp);
  auto& h=*host.impl_;h.gameplay.useContent(rewardContent());h.state=LocalRealmState::Hosting;h.realmId=123;h.directory=directory;h.now=5;
  h.self=rewardPlayer(1);h.self.name="Host";h.self.race=1;h.self.mapId=h.self.instanceId=0;h.self.x=h.self.y=h.self.z=0;
  assert(h.openSocket(0));
  for(auto* realm:{&guest,&other}){
   auto& g=*realm->impl_;g.gameplay.useContent(rewardContent());g.self=h.self;g.self.guid=realm==&guest?2:3;g.self.name=realm==&guest?"Guest":"Other";
   g.state=LocalRealmState::Connected;g.now=5;g.session=900+g.self.guid;assert(g.openSocket(0));g.host=loopback(h.port);
   h.saved.push_back({{g.self.guid,g.self.guid+10},g.self});
   LocalRealm::Impl::Peer peer;peer.guid=g.self.guid;peer.identity={peer.guid,peer.guid+10};peer.session=g.session;peer.address=loopback(g.port);peer.loading=false;peer.lastSeen=5;h.peers.push_back(peer);
  }
 }
 ~Fixture(){guest.stop();other.stop();host.stop();std::filesystem::remove_all(directory);}
 void pump(){auto& h=*host.impl_;auto& g=*guest.impl_;auto& o=*other.impl_;g.pumpChat();o.pumpChat();h.receive();h.pumpChat();g.receive();o.receive();h.receive();h.now+=.6;g.now+=.6;o.now+=.6;}
};
static void rules(){
 std::vector<LocalChatActor> a={{1,"Host",0,0,10,1,0,0,0,false,false},{2,"Guest",0,0,10,1,25,0,0,false,false},{3,"Other",0,1,0,1,0,0,0,false,false},{4,"Far",1,0,10,1,0,0,0,false,false},{5,"Enemy",0,0,0,2,0,0,0,false,false}};
 auto route=[&](LocalChatChannel c){return routeLocalChat(a,1,c,"Hello","");};
 assert(route(LocalChatChannel::Say).recipients==std::vector<uint64_t>({1,2}));a[1].x=25.01f;assert(route(LocalChatChannel::Say).recipients.size()==1);
 a[1].x=300;assert(route(LocalChatChannel::Yell).recipients.size()==2);a[1].x=300.01f;assert(route(LocalChatChannel::Yell).recipients.size()==1);
 assert(route(LocalChatChannel::Party).recipients==std::vector<uint64_t>({1,2,4}));
 assert(routeLocalChat(a,1,LocalChatChannel::Whisper,"Hello","fAr").recipients==std::vector<uint64_t>({1,4}));
 assert(!routeLocalChat(a,1,LocalChatChannel::Whisper,"Hello","Enemy").error.empty());
 a[1].x=0;a[1].dead=true;assert(route(LocalChatChannel::Say).recipients.size()==1);a[1].dead=false;a[1].loading=true;assert(route(LocalChatChannel::Say).recipients.size()==1);
 a[1].loading=false;a[1].x=std::numeric_limits<float>::quiet_NaN();assert(route(LocalChatChannel::Say).recipients.size()==1);
 a[0].party=0;assert(!route(LocalChatChannel::Party).error.empty());assert(!route(LocalChatChannel::WhisperInform).error.empty());
 assert(!routeLocalChat(a,999,LocalChatChannel::Say,"Hello","").error.empty());
 a.push_back(a[3]);assert(!routeLocalChat(a,1,LocalChatChannel::Whisper,"Hello","Far").error.empty());
 // 2.41 text emotes: everyone else within say range of either faction, dead
 // or alive; nobody near is no error; a target name is refused.
 a[1].x=0;a[4].x=10;assert(route(LocalChatChannel::TextEmote).recipients==std::vector<uint64_t>({2,5}));
 a[1].dead=true;assert(route(LocalChatChannel::TextEmote).recipients==std::vector<uint64_t>({2,5}));a[1].dead=false;
 a[1].x=25.01f;a[4].x=26;assert(route(LocalChatChannel::TextEmote).recipients.empty()&&route(LocalChatChannel::TextEmote).error.empty());
 assert(!routeLocalChat(a,1,LocalChatChannel::TextEmote,"waves","Guest").error.empty());
 a[1].x=0;a[4].x=0;
 std::cout<<"PASS chat routing: range boundaries, map/instance/faction/life/loading, party across maps, ambiguous/missing names, unsupported channels, emote relay\n";
 for(const auto& s:std::vector<std::string>{"hello",std::string(160,'a'),"Grüße 😀"})assert(validLocalChatText(s));
 for(const auto& s:std::vector<std::string>{"","   ",std::string(161,'a'),"a\nb",std::string("a\0b",3),"\xc0\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xc3"})assert(!validLocalChatText(s));
 LocalChatRate rate;for(int i=0;i<4;++i)assert(rate.consume(10));assert(!rate.consume(10));assert(!rate.consume(10.99));assert(rate.consume(11));assert(!rate.consume(9));
 const LocalChatLine line{LocalChatChannel::WhisperInform,1,"Host","Guest","|Hitem:1|hHi|h"};const auto message=localChatClientMessage(line);
 assert(message.type==ChatType::WHISPER_INFORM && message.senderGuid==1 && message.receiverName=="Guest" && message.message=="||Hitem:1||hHi||h");
 const LocalChatLine emote{LocalChatChannel::TextEmote,1,"Host","","Host waves at Guest."};assert(localChatClientMessage(emote).type==ChatType::TEXT_EMOTE);
 std::cout<<"PASS UTF-8/length/control validation, bounded token bucket and plain-text chat presentation\n";
}
static void reliability(){
 Fixture f;auto& h=*f.host.impl_;auto& g=*f.guest.impl_;auto& o=*f.other.impl_;
 assert(f.guest.sendChat(LocalChatChannel::Say,"Hello"));assert(f.guest.takeChatMessages().empty());
 g.pumpChat();h.receive();assert(h.chatInbox.size()==1 && h.peers[0].chatOut.size()==1 && h.peers[1].chatOut.size()==1);
 discard(g.socket); // Lose request acceptance; sender must retry the same ID.
 g.now+=.6;g.pumpChat();h.receive();assert(h.chatInbox.size()==1 && h.peers[0].chatOut.size()==1);
 h.pumpChat();g.receive();o.receive();assert(g.chatInbox.size()==1 && o.chatInbox.size()==1 && g.chatPending.empty());
 discard(h.socket); // Lose delivery acknowledgments.
 h.now+=.6;h.pumpChat();g.receive();o.receive();assert(g.chatInbox.size()==1 && o.chatInbox.size()==1);h.receive();assert(h.peers[0].chatOut.empty() && h.peers[1].chatOut.empty());
 Writer repeat;repeat.u32(1);repeat.u8(uint8_t(LocalChatChannel::Yell));repeat.name("");repeat.text("Changed replay");g.send(Message::ChatRequest,g.session,repeat,g.host);h.receive();assert(h.chatInbox.size()==1);
 Writer forged;forged.u32(2);forged.u8(uint8_t(LocalChatChannel::Say));forged.name("");forged.text("Forged session");g.send(Message::ChatRequest,g.session+1,forged,g.host);h.receive();assert(h.peers[0].lastChat==1 && h.chatInbox.size()==1);
 forged.bytes.push_back(0);g.send(Message::ChatRequest,g.session,forged,g.host);h.receive();assert(h.peers[0].lastChat==1);
 std::cout<<"PASS UDP lost request/delivery ACKs, duplicate/replayed mutation suppression, session identity and trailing-byte rejection\n";
}
static void privacy(){
 Fixture f;auto& h=*f.host.impl_;auto& g=*f.guest.impl_;
 assert(f.guest.sendChat(LocalChatChannel::Whisper,"Private","hOsT"));f.pump();
 auto host=f.host.takeChatMessages(),guest=f.guest.takeChatMessages();assert(host.size()==1 && guest.size()==1 && f.other.takeChatMessages().empty());
 assert(host[0].sender==2 && host[0].senderName=="Guest" && host[0].receiverName=="Host" && guest[0].channel==LocalChatChannel::WhisperInform);
 std::string result;assert(h.partyDirector.execute(LocalPartyAction::Invite,1,2,0,h.now,h.partyActors(),result));
 assert(h.partyDirector.execute(LocalPartyAction::Accept,2,0,h.partyDirector.invitation(2)->id,h.now,h.partyActors(),result));h.syncParty(true);
 h.findSaved(2)->player.mapId=1;assert(f.host.sendChat(LocalChatChannel::Party,"Group"));f.pump();
 assert(f.host.takeChatMessages().size()==1 && f.guest.takeChatMessages().size()==1 && f.other.takeChatMessages().empty());
 assert(h.partyDirector.execute(LocalPartyAction::Leave,2,0,0,h.now,h.partyActors(),result));h.syncParty(true);
 assert(f.guest.sendChat(LocalChatChannel::Party,"No group"));f.pump();assert(g.chatPending.empty() && !h.peers[0].lastChatSuccess && f.host.takeChatMessages().empty());
 assert(!f.host.sendChat(static_cast<LocalChatChannel>(4),"No guild"));
 std::cout<<"PASS private whisper/party delivery, canonical names, membership removal, rejection without false local echo\n";
}
static void bounds(){
 Fixture f;auto& h=*f.host.impl_;auto& g=*f.guest.impl_;
 h.peers[1].chatOut.resize(32);assert(!f.host.sendChat(LocalChatChannel::Say,"Blocked"));assert(h.chatInbox.empty() && h.peers[0].chatOut.empty() && h.peers[0].chatSerial==0);
 h.peers[1].chatOut.clear();assert(f.host.sendChat(LocalChatChannel::Say,"Accepted"));assert(h.peers[0].chatSerial==1);
 for(unsigned i=0;i<8;++i)assert(f.guest.sendChat(LocalChatChannel::Say,"Queued"));assert(!f.guest.sendChat(LocalChatChannel::Say,"Overflow"));
 // Out-of-order and malformed deliveries cannot consume an ID or acknowledge it.
 Writer delivery;delivery.u32(2);delivery.u8(1);delivery.u64(1);delivery.name("Host");delivery.name("");delivery.text("Late");
 Reader input(delivery.bytes.data(),delivery.bytes.size());g.receiveChatDelivery(input);assert(g.chatReceived==0 && g.chatInbox.empty());
 g.fail("Session ended");assert(g.chatInbox.empty() && g.chatPending.empty() && g.chatReceived==0);
 f.host.stop();assert(h.chatInbox.empty() && h.chatPending.empty() && h.peers.empty());
 std::cout<<"PASS all-recipient queue backpressure, eight-request limit, ordered input and session cleanup\n";
}
// 4.1887 Channel.cpp's rights: the first member owns a custom channel, moderators set the password, mute, kick, ban and
// unban, the owner hands ownership on and it passes to a remaining member when the owner leaves; built-in channels have
// no owner. Every refusal leaves the channel as it was.
static size_t notices(const std::vector<LocalChatLine>& lines,LocalChannelNotice type){
 return size_t(std::count_if(lines.begin(),lines.end(),[&](const auto& l){return l.channel==LocalChatChannel::ChannelNotice&&l.text.rfind(std::to_string(unsigned(type)),0)==0&&
  (l.text.size()==std::to_string(unsigned(type)).size()||l.text[std::to_string(unsigned(type)).size()]==' ');}));
}
static void channels(){
 {
  LocalChannelRoom room;room.join(1);room.join(2);assert(room.owner==1&&room.isModerator(1)&&!room.isModerator(2));
  uint8_t before=0xFF;assert(room.leave(1,&before)==2&&before==0&&room.owner==2&&(room.member(2)->flags&kLocalChannelMemberOwner));
  assert(room.leave(2)==0&&room.owner==0&&room.members.empty());room.join(3);assert(room.owner==3);
  room.ban(4,10);assert(room.isBanned(4,10)&&!room.isBanned(4,10+kLocalChannelBanSeconds));
  LocalChannelRoom general;general.constant=true;general.join(1);assert(general.owner==0&&!general.isModerator(1));
  assert(validLocalChannelPassword("")&&validLocalChannelPassword("pw")&&!validLocalChannelPassword("a b")&&!validLocalChannelPassword(std::string(32,'a')));
 }
 Fixture f;auto& h=*f.host.impl_;auto& g=*f.guest.impl_;auto& o=*f.other.impl_;(void)g;(void)o;
 auto drain=[&]{f.host.takeChatMessages();f.guest.takeChatMessages();f.other.takeChatMessages();};
 auto calm=[&]{h.localChatRate=LocalChatRate{};for(auto& p:h.peers)p.chatRate=LocalChatRate{};};
 assert(f.host.sendChat(LocalChatChannel::ChannelJoin,"","Club"));drain();
 auto R=[&]{return h.channelRoom(1,"Club",0,false);};assert(R()&&R()->owner==1&&R()->isModerator(1));
 assert(f.guest.sendChat(LocalChatChannel::ChannelJoin,"","club"));f.pump();
 auto host=f.host.takeChatMessages();assert(notices(host,LocalChannelNotice::PlayerJoined)==1);f.guest.takeChatMessages();
 calm();
 // Channel::Password: a moderator's; a wrong password refuses the join, the right one admits.
 assert(f.guest.sendChat(LocalChatChannel::ChannelPassword,"psecret","Club"));f.pump();assert(!h.peers[0].lastChatSuccess&&R()->password.empty());
 assert(f.host.sendChat(LocalChatChannel::ChannelPassword,"psecret","Club"));
 assert(notices(f.host.takeChatMessages(),LocalChannelNotice::PasswordChanged)==1);f.pump();assert(notices(f.guest.takeChatMessages(),LocalChannelNotice::PasswordChanged)==1);
 assert(f.other.sendChat(LocalChatChannel::ChannelJoin,"","Club"));f.pump();assert(!h.peers[1].lastChatSuccess&&!R()->isOn(3));
 assert(f.other.sendChat(LocalChatChannel::ChannelJoin,"wrong","Club"));f.pump();assert(!h.peers[1].lastChatSuccess&&!R()->isOn(3));
 assert(f.other.sendChat(LocalChatChannel::ChannelJoin,"secret","Club"));f.pump();assert(h.peers[1].lastChatSuccess&&R()->isOn(3));f.pump();drain();
 calm();
 // Channel::SetMode: a muted member's lines are refused; a non-moderator cannot kick.
 assert(f.host.sendChat(LocalChatChannel::ChannelMute,"guest","Club"));assert(R()->isMuted(2));f.pump();
 assert(notices(f.guest.takeChatMessages(),LocalChannelNotice::ModeChange)==1);
 assert(f.guest.sendChat(LocalChatChannel::Channel,"Muted line","Club"));f.pump();assert(!h.peers[0].lastChatSuccess);
 assert(f.host.sendChat(LocalChatChannel::ChannelUnmute,"Guest","Club"));assert(!R()->isMuted(2));
 assert(f.guest.sendChat(LocalChatChannel::ChannelKick,"Other","Club"));f.pump();assert(!h.peers[0].lastChatSuccess&&R()->isOn(3));
 assert(f.host.sendChat(LocalChatChannel::ChannelModerator,"Guest","Club"));assert(R()->isModerator(2));
 calm();
 // A moderator cannot moderate the owner (MakeNotOwner).
 assert(f.guest.sendChat(LocalChatChannel::ChannelKick,"Host","Club"));f.pump();assert(!h.peers[0].lastChatSuccess&&R()->isOn(1));
 f.pump();drain();
 calm();
 // Channel::KickOrBan: the victim hears it and leaves; a banned player cannot join again until unbanned.
 assert(f.guest.sendChat(LocalChatChannel::ChannelBan,"Other","Club"));f.pump();assert(h.peers[0].lastChatSuccess&&!R()->isOn(3)&&R()->isBanned(3,h.now));f.pump();f.pump();f.pump();
 auto other=f.other.takeChatMessages();assert(notices(other,LocalChannelNotice::PlayerBanned)==1);
 assert(std::any_of(other.begin(),other.end(),[](const auto& l){return l.channel==LocalChatChannel::ChannelLeave&&l.receiverName=="Club";}));
 assert(o.ownChannels.empty());
 assert(f.other.sendChat(LocalChatChannel::ChannelJoin,"secret","Club"));f.pump();assert(!h.peers[1].lastChatSuccess);
 assert(f.host.sendChat(LocalChatChannel::ChannelUnban,"Other","Club"));assert(!R()->isBanned(3,h.now));
 assert(f.other.sendChat(LocalChatChannel::ChannelJoin,"secret","Club"));f.pump();assert(h.peers[1].lastChatSuccess&&R()->isOn(3));f.pump();drain();
 // Channel::SetOwner: only the owner's; the owner's leave passes ownership on.
 calm();assert(f.guest.sendChat(LocalChatChannel::ChannelSetOwner,"Guest","Club"));f.pump();assert(!h.peers[0].lastChatSuccess&&R()->owner==1);
 assert(f.host.sendChat(LocalChatChannel::ChannelLeave,"","Club"));assert(R()->owner==2&&!R()->isOn(1));for(int i=0;i<4;++i)f.pump();
 assert(notices(f.guest.takeChatMessages(),LocalChannelNotice::OwnerChanged)==1);f.other.takeChatMessages();f.host.takeChatMessages();
 calm();
 // Channel::Invite and Channel::Announce.
 assert(f.guest.sendChat(LocalChatChannel::ChannelInvite,"Host","Club"));f.pump();assert(h.peers[0].lastChatSuccess);
 assert(notices(f.host.takeChatMessages(),LocalChannelNotice::Invite)==1);
 assert(f.guest.sendChat(LocalChatChannel::ChannelAnnounce,"announce","Club"));f.pump();assert(h.peers[0].lastChatSuccess&&!R()->announce);
 calm();
 // A built-in channel: no owner, nobody moderates it.
 assert(f.host.sendChat(LocalChatChannel::ChannelJoin,"","Trade"));drain();
 auto* trade=h.channelRoom(1,"Trade",0,false);assert(trade&&trade->constant&&trade->owner==0);
 assert(!f.host.sendChat(LocalChatChannel::ChannelPassword,"px","Trade"));trade=h.channelRoom(1,"Trade",0,false);assert(trade&&trade->password.empty());
 assert(f.host.sendChat(LocalChatChannel::ChannelOwnerQuery,"owner","Trade"));
 const auto owner=f.host.takeChatMessages();assert(owner.size()==1&&owner[0].text==std::to_string(unsigned(LocalChannelNotice::ChannelOwner))+" Nobody");
 std::cout<<"PASS channel rights: owner succession, password, mute, moderator, kick/ban/unban, owner protection, invite, announcements, built-in channels\n";
}
// 4.1898 LFGMgr's raid browser: a CMSG_LFG_JOIN of raids lists the character (JOIN_RAIDBROWSER), a locked raid names its
// lock, CMSG_SEARCH_LFG_JOIN answers with the cached list and UpdateRaidBrowser sends a changed list to the searchers
// of that raid; LeaveLfg in that state leaves the browser (LEAVE_RAIDBROWSER).
static const LocalLfgPacketRecordView* lfgRecord(const std::vector<LocalLfgPacketRecordView>& records,LocalLfgPacket kind){
 for(const auto& r:records)if(r.kind==uint8_t(kind))return &r;return nullptr;
}
static void raidBrowser(){
 Fixture f;auto& h=*f.host.impl_;
 h.self.level=80;
 uint32_t raid=0;
 for(const auto& d:kLocalLfgDungeons)if(d.type==kLocalLfgTypeRaid&&!h.lfgLock(h.self,d.id,true)){raid=d.id;break;}
 assert(raid);
 // A level-1 character is locked out: the join result names the lock and nothing is listed.
 auto low=h.self;low.level=1;assert(h.lfgLock(low,raid,true));
 std::string result;
 assert(!h.raidBrowserJoin(low,nullptr,0,kLocalLfgRoleHealer,{raid},"",result)&&!h.inRaidBrowser(low.guid));
 h.lfgOutbox.clear();
 assert(f.host.lfgAction(LocalAction::LfgJoin,0,kLocalLfgRoleHealer,std::to_string(raid)));
 assert(h.inRaidBrowser(1)&&h.raidBrowserStore[0][raid].at(1).roles==kLocalLfgRoleHealer&&h.raidBrowserStore[1].empty());
 auto records=f.host.lfgPackets();
 const auto* joined=lfgRecord(records,LocalLfgPacket::JoinResult);assert(joined&&joined->bytes[0]==kLocalLfgJoinOk);
 const auto* update=lfgRecord(records,LocalLfgPacket::UpdatePlayer);assert(update&&update->bytes[0]==kLocalLfgUpdateJoinRaidBrowser);
 // A raid mixed with a dungeon stays the finder's MIXED_RAID_DUNGEON.
 uint32_t dungeon=0;for(const auto& d:kLocalLfgDungeons)if(d.type==kLocalLfgTypeDungeon){dungeon=d.id;break;}
 h.lfgOutbox.clear();f.host.lfgAction(LocalAction::LfgJoin,0,kLocalLfgRoleHealer,std::to_string(raid)+","+std::to_string(dungeon));
 records=f.host.lfgPackets();joined=lfgRecord(records,LocalLfgPacket::JoinResult);assert(joined&&joined->bytes[0]==kLocalLfgJoinMixedRaidDungeon);
 // A guest searches: the empty cached list, then the rebuilt one with the host in it.
 LocalRealmCommand search{LocalAction::LfrSearchJoin,0,raid};
 auto* gp=h.lfgPlayer(2);assert(gp);
 assert(h.executeLfg(*gp,search,result));
 auto box=h.lfgOutbox[2];assert(box.size()==1&&box[0].kind==uint8_t(LocalLfgPacket::UpdateLfgList));
 auto u32=[](const std::vector<uint8_t>& b,size_t at){return uint32_t(b[at])|uint32_t(b[at+1])<<8|uint32_t(b[at+2])<<16|uint32_t(b[at+3])<<24;};
 assert(u32(box[0].bytes,4)==raid&&u32(box[0].bytes,17)==0);
 h.raidBrowserUpdateAtMs=0;h.updateRaidBrowser();
 box=h.lfgOutbox[2];assert(box.size()==1&&u32(box[0].bytes,17)==1&&box[0].bytes[25]==1&&box[0].bytes[26]==0);
 // An unchanged list is not sent again.
 const auto serial=box[0].serial;h.raidBrowserUpdateAtMs=0;h.updateRaidBrowser();assert(h.lfgOutbox[2][0].serial==serial);
 // LeaveLfg in the raid browser: LEAVE_RAIDBROWSER, and the searcher's list empties at the next update.
 h.lfgOutbox[1].clear();assert(f.host.lfgAction(LocalAction::LfgLeave,0,0));assert(!h.inRaidBrowser(1));
 records=f.host.lfgPackets();update=lfgRecord(records,LocalLfgPacket::UpdatePlayer);assert(update&&update->bytes[0]==kLocalLfgUpdateLeaveRaidBrowser);
 h.raidBrowserUpdateAtMs=0;h.updateRaidBrowser();assert(u32(h.lfgOutbox[2][0].bytes,17)==0);
 assert(h.executeLfg(*gp,LocalRealmCommand{LocalAction::LfrSearchLeave,0,0},result)&&h.raidBrowserSearchers[0].empty());
 std::cout<<"PASS raid browser: raid-only joins listed per team, locks and mixed joins refused, cached and rebuilt lists to searchers, leave"<<std::endl;
}
int main(){rules();reliability();privacy();bounds();channels();raidBrowser();}
