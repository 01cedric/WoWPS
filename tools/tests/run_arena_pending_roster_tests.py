#!/usr/bin/env python3
"""Execute production team-activity guard across expired/pending result leases."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/game/local_realm.cpp').read_text()
start = source.index('    bool arenaTeamHasUnsettledResult(')
body = source[start:source.index('    bool executeArenaTeam(', start)]
begin = source.index('            constexpr std::array<uint8_t, 3> arenaSizes')
projection = source[begin:source.index('            for (const auto& aura : p.statAuras)', begin)]
fixture = r'''
#include <cassert>
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <algorithm>
struct Queue{struct{bool rated=false;}key;uint32_t arenaTeam=0;};
struct Match{struct{bool rated=false;}key;std::vector<Queue> groups;};
struct Director{
 std::vector<Queue> q;std::vector<Match> m;
 const auto& queues()const{return q;}const auto& matches()const{return m;}
};
struct Result{bool rated=false,settled=false;std::array<uint32_t,2> teamIds{};};
struct Member{uint64_t guid;uint32_t matchmakerRating;};
struct Team{uint32_t id;uint8_t size;std::vector<Member> members;};
struct LocalArenaTeamStore{
 std::vector<Team> rows;
 const Team* teamFor(uint64_t guid,uint8_t size)const{
  for(const auto& t:rows)if(t.size==size&&member(t,guid))return &t;
  return nullptr;
 }
 static const Member* member(const Team& t,uint64_t guid){for(const auto& m:t.members)if(m.guid==guid)return &m;return nullptr;}
};
struct Player{uint64_t guid;};
struct Actor{struct Authority{uint32_t team=0,mmr=0;};std::array<Authority,3> arenaAuthority{};};
struct Host{Director battlegroundDirector;std::vector<Result> arenaResultJournal;LocalArenaTeamStore arenaTeams;
''' + body + r'''
 Actor project(const Player& p)const{Actor a;
''' + projection + r'''
 return a;}
};
int main(){
 Host h;assert(!h.arenaTeamHasRatedActivity(0)&&!h.arenaTeamHasRatedActivity(7));
 h.battlegroundDirector.q.push_back({{true},7});assert(h.arenaTeamHasRatedActivity(7));
 h.battlegroundDirector.q.clear();h.battlegroundDirector.m.push_back({{true},{{{true},7}}});
 assert(h.arenaTeamHasRatedActivity(7));h.battlegroundDirector.m.clear();
 h.arenaResultJournal.push_back({true,false,{7,9}});
 assert(h.arenaTeamHasRatedActivity(7)&&h.arenaTeamHasRatedActivity(9));
 assert(!h.arenaTeamHasRatedActivity(8)&&!h.arenaTeamHasRatedActivity(0));
 h.arenaResultJournal[0].settled=true;
 assert(!h.arenaTeamHasRatedActivity(7)&&!h.arenaTeamHasRatedActivity(9));
 h.arenaResultJournal[0]={false,false,{7,9}};assert(!h.arenaTeamHasRatedActivity(7));
 h.arenaResultJournal.push_back({true,false,{7,11}});assert(h.arenaTeamHasRatedActivity(7));
 h.arenaTeams.rows={{7,2,{{1,1500},{2,2100}}},{9,3,{{1,1500}}},{12,5,{{1,1500}}}};
 auto a=h.project({1});assert(a.arenaAuthority[0].team==0&&a.arenaAuthority[1].team==9&&a.arenaAuthority[2].team==12);
 h.arenaResultJournal.back().settled=true;a=h.project({1});assert(a.arenaAuthority[0].team==7&&a.arenaAuthority[0].mmr==1500);
 assert(h.project({2}).arenaAuthority[0].mmr==2100);
 h.arenaResultJournal.push_back({true,false,{9,12}});a=h.project({1});
 assert(a.arenaAuthority[0].team==7&&a.arenaAuthority[1].team==0&&a.arenaAuthority[2].team==0);
 puts("PASS production arena roster guard and authority projection: both pending-result sides locked after match expiry, bracket-isolated admission suppression, recovery after settlement; settled/unrated/unrelated/zero do not lock");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-arena-pending-roster-') as temporary:
    directory = Path(temporary)
    cpp, executable = directory / 'test.cpp', directory / 'test'
    cpp.write_text(fixture)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra',
                    '-fsanitize=address,undefined', '-g1', str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
