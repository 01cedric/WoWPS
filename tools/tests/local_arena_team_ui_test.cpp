#include "game/local_arena_team_ui.hpp"

#include <cassert>
#include <iostream>

using namespace wowee::game;

int main() {
    LocalArenaTeamState two;two.id=7;two.type=2;two.name="Two Team";two.captain=101;
    two.rating=1675;two.weekGames=18;two.weekWins=11;two.seasonGames=42;two.seasonWins=25;
    two.members={{101,1300,1512,1512,12,8,29,17},{202,1350,1411,1440,18,11,42,25}};
    LocalArenaTeamState three;three.id=8;three.type=3;three.name="Three Team";three.captain=101;
    three.rating=1420;three.members={{101,0,1498,1498,0,0,0,0}};
    LocalArenaTeamView view;view.owner=101;
    view.teams={two,three};
    assert(validLocalArenaTeamView(view,101));
    const auto rows=localArenaTeamStatsFromView(view);
    assert(rows.size()==2);
    assert(rows[0].teamId==7&&rows[0].teamName=="Two Team"&&rows[0].teamType==2);
    assert(rows[0].rating==1675&&rows[0].weekGames==18&&rows[0].weekWins==11);
    assert(rows[0].seasonGames==42&&rows[0].seasonWins==25&&rows[0].rank==0);
    assert(rows[1].teamId==8&&rows[1].teamType==3&&rows[1].rating==1420);

    assert(localArenaTeamCaptain(view,101,7));
    assert(!localArenaTeamCaptain(view,202,7));
    assert(!localArenaTeamCaptain(view,101,999));
    auto wrongOwner=view;wrongOwner.owner=303;
    assert(localArenaTeamStatsFromView(wrongOwner).empty());
    assert(!localArenaTeamCaptain(wrongOwner,101,7));
    LocalArenaTeamRosterView roster;roster.owner=101;roster.teamId=7;
    roster.members={{101,"Alice",true,true,80,8,12,8,29,17,1300},
                    {202,"Bob",false,false,72,3,18,11,42,25,1350}};
    const auto projected=localArenaTeamRosterFromView(roster,101);
    assert(projected.teamId==7&&projected.members.size()==2);
    assert(projected.members[0].guid==101&&projected.members[0].isCaptain&&projected.members[0].online);
    assert(projected.members[0].level==80&&projected.members[0].classId==8&&projected.members[0].weekGames==12);
    assert(projected.members[0].weekWins==8&&projected.members[0].seasonGames==29&&projected.members[0].seasonWins==17&&projected.members[0].personalRating==1300);
    assert(projected.members[1].name=="Bob"&&!projected.members[1].online&&!projected.members[1].isCaptain);
    assert(projected.members[1].level==72&&projected.members[1].classId==3&&projected.members[1].personalRating==1350);
    const auto rejected=localArenaTeamRosterFromView(roster,303);
    assert(!rejected.teamId&&rejected.members.empty());
    std::cout<<"PASS local Arena team UI projection: owner-bound summary/captain plus complete roster fields and offline fail-closed mapping\n";
}
