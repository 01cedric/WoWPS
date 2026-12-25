// 3.35 ReputationMgr / Player::CalculateReputationGain rules (local_reputation.hpp).
#include "game/local_reputation.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace wowee::game;

namespace {
LocalFactionReputationBase faction(uint32_t id, uint32_t parent = 0, float in = 1.f, float out = 0.f, uint8_t maxRankIn = 7,
                                   bool subFactions = false, uint32_t flags = 0) {
    LocalFactionReputationBase row;row.factionId = id;row.parent = parent;row.spilloverRateIn = in;row.spilloverRateOut = out;
    row.spilloverMaxRankIn = maxRankIn;row.hasSubFactions = subFactions;row.raceMasks[0] = 0x7ff;row.flags[0] = flags;
    return row;
}
std::vector<LocalFactionReputationBase> sorted(std::vector<LocalFactionReputationBase> rows) {
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.factionId < b.factionId; });
    return rows;
}
LocalRealmPlayer character(uint8_t race) { LocalRealmPlayer p;p.guid = 1;p.race = race;p.classId = 1;return p; }
}

int main() {
    // ReputationToRank / ReputationRankToStanding.
    assert(localReputationToRank(42000) == 7 && localReputationToRank(41999) == 6 && localReputationToRank(0) == 3);
    assert(localReputationToRank(-1) == 2 && localReputationToRank(-42000) == 0 && localReputationToRank(2999) == 3);
    assert(localReputationRankToStanding(7) == 42999 && localReputationRankToStanding(6) == 41999 && localReputationRankToStanding(3) == 2999);
    std::cout << "PASS reputation ranks: ReputationToRank and ReputationRankToStanding\n";

    // CalculateReputationGain: Diplomacy (+10 %, humans) both ways; the reward
    // rate table (Kirin Tor 1090: 1.3 for quests).
    const auto human = character(1), orc = character(2);
    assert(localRacialReputationGain(human) == 10 && localRacialReputationGain(orc) == 0);
    assert(std::fabs(localCalculateReputationGain(human, LocalReputationSource::Quest, 250.f, 72) - 275.f) < 1e-3f);
    assert(std::fabs(localCalculateReputationGain(human, LocalReputationSource::Quest, -250.f, 72) + 225.f) < 1e-3f);
    assert(std::fabs(localCalculateReputationGain(orc, LocalReputationSource::Quest, 250.f, 72) - 250.f) < 1e-3f);
    assert(std::fabs(localCalculateReputationGain(orc, LocalReputationSource::Quest, 250.f, 1090) - 325.f) < 1e-3f);
    assert(std::fabs(localCalculateReputationGain(human, LocalReputationSource::Quest, 250.f, 1090) - 357.5f) < 1e-3f);
    std::cout << "PASS CalculateReputationGain: Diplomacy both ways, the faction reward rates\n";

    {
        // reputation_spillover_template: Ironforge (47) spills a quarter to
        // Stormwind, Gnomeregan, Darnassus and the Exodar (72, 54, 69, 930).
        const auto factions = sorted({faction(47, 469), faction(72, 469), faction(54, 469), faction(69, 469), faction(930, 469)});
        auto p = orc;
        assert(localSetReputation(p, factions, 47, 100.f, true, false));
        for (uint32_t id : {72u, 54u, 69u, 930u}) assert(localReputationStanding(p, id) == 25);
        assert(localReputationStanding(p, 47) == 100);
        auto q = orc;assert(localSetReputation(q, factions, 47, 100.f, true, true));  // NO_REP_SPILLOVER
        for (uint32_t id : {72u, 54u, 69u, 930u}) assert(localReputationStanding(q, id) == 0);
        std::cout << "PASS spillover template: Ironforge's quarter to its four sister cities; none with NO_REP_SPILLOVER\n";
    }
    {
        // Faction.dbc: a faction with a parent (no state) and a spillover rate
        // out gives its sisters rate out x rate in, below their highest rank.
        const auto factions = sorted({faction(5000, 4900, 1.f, 0.5f), faction(5001, 4900, 1.f), faction(5002, 4900, 0.5f, 0.f, 4)});
        auto p = orc;
        localSetReputation(p, factions, 5000, 100.f, true, false);
        assert(localReputationStanding(p, 5000) == 100 && localReputationStanding(p, 5001) == 50 && localReputationStanding(p, 5002) == 25);
        auto high = orc;high.reputations = {{5002, 21000}};  // revered, above its friendly limit
        localSetReputation(high, factions, 5000, 100.f, true, false);
        assert(localReputationStanding(high, 5002) == 21000 && localReputationStanding(high, 5001) == 50);
        // A parent with FACTION_FLAG_SPECIAL takes the spillover itself.
        const auto special = sorted({faction(4800, 0, 1.f, 0.f, 7, true, kLocalFactionFlagSpecial), faction(5100, 4800, 1.f, 0.5f), faction(5101, 4800)});
        auto s = orc;localSetReputation(s, special, 5100, 100.f, true, false);
        assert(localReputationStanding(s, 4800) == 50 && localReputationStanding(s, 5101) == 0 && localReputationStanding(s, 5100) == 100);
        // A faction with sub-factions spills to them at their rate in.
        const auto team = sorted({faction(4700, 0, 1.f, 0.f, 7, true), faction(4701, 4700, 0.5f)});
        auto t = orc;localSetReputation(t, team, 4700, 100.f, true, false);
        assert(localReputationStanding(t, 4700) == 100 && localReputationStanding(t, 4701) == 50);
        // A rival's negative rate in (the Aldor 932 and the Scryers 934 under
        // Shattrath City 936, rate in -1.1): a gain for one is a loss for the other.
        const auto shattrath = sorted({faction(932, 936, -1.1f, 1.f), faction(934, 936, -1.1f, 1.f)});
        auto aldor = orc;localSetReputation(aldor, shattrath, 932, 250.f, true, false);
        assert(localReputationStanding(aldor, 932) == 250 && localReputationStanding(aldor, 934) == -275);
        std::cout << "PASS Faction.dbc spillover: sisters by rate out x rate in under their rank limit, a special parent, sub-factions, rivals\n";
    }
    {
        // SetOneFactionReputation rounds the fraction down, then up, in turn;
        // the standing stays within [-42000, 42999]; a cap stops at its rank.
        const auto factions = sorted({faction(5200)});
        auto p = orc;
        localSetReputation(p, factions, 5200, 2.5f, true, false);assert(localReputationStanding(p, 5200) == 2);
        localSetReputation(p, factions, 5200, 2.5f, true, false);assert(localReputationStanding(p, 5200) == 5);
        localSetReputation(p, factions, 5200, 2.5f, true, false);assert(localReputationStanding(p, 5200) == 7);
        localSetReputation(p, factions, 5200, 99999.f, true, false);assert(localReputationStanding(p, 5200) == 42999);
        auto c = orc;c.reputations = {{5200, 20990}};
        localSetReputation(c, factions, 5200, 100.f, true, false, 5);assert(localReputationStanding(c, 5200) == 20999);  // honored cap
        auto over = orc;over.reputations = {{5200, 21000}};
        localSetReputation(over, factions, 5200, 100.f, true, false, 5);assert(localReputationStanding(over, 5200) == 21000);  // spillover only
        std::cout << "PASS SetOneFactionReputation: alternate rounding, the reputation bounds, a rank cap and spillover only\n";
    }
    {
        // 3.36 creature_onkill_reputation: the Venture Co. Strip Miner (674)
        // gives Booty Bay 5 up to honored; the Shattered Hand Sentry of the
        // Hellfire Ramparts (16507) is team dependent - Honor Hold (946) for
        // the Alliance, Thrallmar (947) for the Horde, 12 each.
        const auto* miner = localReputationOnKill(674);
        assert(miner && miner->faction1 == 21 && miner->maxStanding1 == 5 && miner->value1 == 5.f && !miner->teamDependent);
        const auto* dependent = localReputationOnKill(16507);
        assert(dependent && dependent->faction1 == 946 && dependent->faction2 == 947 && dependent->teamDependent);
        assert(!localReputationOnKill(1));
        const auto factions = sorted({faction(946), faction(947)});
        auto human2 = character(1), orc2 = character(2);
        localRewardKillReputation(human2, factions, 16507);localRewardKillReputation(orc2, factions, 16507);
        assert(localReputationStanding(human2, 946) == 13 && localReputationStanding(human2, 947) == 0);  // 12 x 1.1 = 13.2
        assert(localReputationStanding(orc2, 947) == 12 && localReputationStanding(orc2, 946) == 0);
        std::cout << "PASS kill reputation: creature_onkill_reputation rows, team dependence, Diplomacy on a kill\n";
    }
    {
        // Player::RewardReputation(Quest): no gain from a faction whose first
        // template is hostile to the character's team.
        std::vector<LocalFactionTemplate> templates{{1, 72, 0, 0, 0, 4}, {2, 72, 0, 0, 0, 2}};
        assert(!localFactionHostileToTeam(templates, 72, true) && localFactionHostileToTeam(templates, 72, false));
        std::cout << "PASS quest reputation: the first faction template's hostility to the team\n";
    }
    return 0;
}
