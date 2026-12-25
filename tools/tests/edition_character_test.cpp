#include "core/game_versions.hpp"
#include "game/character.hpp"
#include "game/edition_characters.hpp"
#include <cassert>
#include <cstdio>
#include <string_view>

int main(){
    using namespace wowee::game;
    using namespace wowee::core;
    // Independently list the original character choices, rather than derive
    // the expected combinations from the production masks.
    constexpr std::string_view choices[]={
        "", "124589", "13479", "12345", "1345B", "14589", "137B", "1489", "134578",
        "", "234589", "123578"};
    int era=0,tbc=0,wrath=0;
    for(unsigned r=0;r<=255;++r) for(unsigned k=0;k<=255;++k) {
        const bool playable=r>=1 && r<=11 && r!=9;
        const bool outland=playable && k<=11 && choices[r].find("0123456789AB"[k])!=std::string_view::npos;
        const bool original=outland && r<=8;
        const bool northrend=outland || (playable && k==6);
        assert(acceptsCharacter(rosterFor("vanilla"),r,k)==original);
        assert(acceptsCharacter(rosterFor("classic"),r,k)==original);
        assert(acceptsCharacter(rosterFor("tbc"),r,k)==outland);
        assert(acceptsCharacter(rosterFor("tbc_anniversary"),r,k)==outland);
        assert(acceptsCharacter(rosterFor("wotlk"),r,k)==northrend);
        assert(isValidRaceClassCombo(Race(r),Class(k))==northrend);
        for(auto id:{"forever","retail","missing"}) assert(!acceptsCharacter(rosterFor(id),r,k));
        era+=original;tbc+=outland;wrath+=northrend;
    }
    assert(era==40 && tbc==52 && wrath==62);
    for(const auto& v:kGameVersions) {
        setChosenGameVersion(v.id);
        assert(chosenGameVersion()=="wotlk");
    }
    puts("PASS 65536 ID pairs per roster, Era 40, Outland 52, Northrend 62, no implicit Forever/Retail roster");
}
