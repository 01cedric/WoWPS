// 4.1881 SocialMgr::GetFriendInfo: a connected friend of the viewer's team shows online with zone, level and class;
// an offline friend or one of the other team shows offline with zeros.
#include "game/local_social.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main(){
    LocalRealmPlayer human;human.race=1;human.level=42;human.classId=8;human.zoneId=1519;
    LocalRealmPlayer orc=human;orc.race=2;
    assert(localFriendInfo(3,nullptr)==LocalFriendInfo{});                       // offline
    const auto seen=localFriendInfo(3,&human);                                   // dwarf viewer, human friend
    assert(seen.status==kLocalFriendStatusOnline && seen.area==1519 && seen.level==42 && seen.classId==8);
    assert(localFriendInfo(3,&orc)==LocalFriendInfo{});                          // the other team: offline
    assert(localFriendInfo(5,&orc).status==kLocalFriendStatusOnline);            // undead viewer sees the orc
    std::cout<<"PASS friend info: online with zone/level/class for the viewer's team, offline otherwise\n";
}
