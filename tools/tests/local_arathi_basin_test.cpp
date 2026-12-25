#include "game/local_arathi_basin.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace wowee::game;

int main() {
    static_assert(static_cast<size_t>(LocalAbNodeId::Stables) == 0);
    static_assert(static_cast<size_t>(LocalAbNodeId::GoldMine) == 4);
    assert((kLocalAbNodeGraveyards == std::array<uint32_t, 5>{895, 894, 893, 897, 896}));
    assert((kLocalAbStartingGraveyards == std::array<uint32_t, 2>{898, 899}));
    for (size_t i = 0; i < kLocalAbNodePositions.size(); ++i) {
        const auto& position = kLocalAbNodePositions[i];
        assert(localAbNodeWithinUseRadius(position.x, position.y, i));
        assert(localAbNodeWithinUseRadius(position.x + kLocalAbNodeUseRadius, position.y, i));
        assert(!localAbNodeWithinUseRadius(position.x + kLocalAbNodeUseRadius+1.5f, position.y, i));
        assert(localAbBannerEntry(i, LocalAbNodePhase::Neutral) == kLocalAbNodeBannerEntries[i]);
        assert(localAbBannerEntry(i, LocalAbNodePhase::AllianceOccupied) == kLocalAbAllianceBannerEntry);
        assert(localAbBannerEntry(i, LocalAbNodePhase::HordeOccupied) == kLocalAbHordeBannerEntry);
        assert(localAbBannerEntry(i, LocalAbNodePhase::AllianceContested) == kLocalAbAllianceContestedBannerEntry);
        assert(localAbBannerEntry(i, LocalAbNodePhase::HordeContested) == kLocalAbHordeContestedBannerEntry);
    }
    assert(localAbBannerEntry(5, LocalAbNodePhase::Neutral) == 0);
    assert(localAbAuraEntry(LocalAbNodePhase::Neutral) == kLocalAbNeutralAuraEntry);
    assert(localAbAuraEntry(LocalAbNodePhase::AllianceContested) == kLocalAbNeutralAuraEntry);
    assert(localAbAuraEntry(LocalAbNodePhase::HordeContested) == kLocalAbNeutralAuraEntry);
    assert(localAbAuraEntry(LocalAbNodePhase::AllianceOccupied) == kLocalAbAllianceAuraEntry);
    assert(localAbAuraEntry(LocalAbNodePhase::HordeOccupied) == kLocalAbHordeAuraEntry);
    assert(!localAbNodeWithinUseRadius(kLocalAbNodePositions[0].x, kLocalAbNodePositions[0].y, 5));
    assert(!localAbNodeWithinUseRadius(std::numeric_limits<float>::infinity(), 0, 0));
    assert(!localAbNodeWithinUseRadius(0,0,0,std::numeric_limits<float>::quiet_NaN()));
    const LocalAbPosition origin{0,0,0,0};const float sphere=10.f+1.5f+0.388999998569489f;
    assert(localAbBannerWithinUseRadius(0,0,sphere-.001f,origin,1));
    assert(!localAbBannerWithinUseRadius(0,0,sphere,origin,1));
    assert(!localAbBannerWithinUseRadius(0,0,sphere+.001f,origin,1));
    assert(localAbBannerWithinUseRadius(0,0,12,origin,2));
    assert(!localAbBannerWithinUseRadius(0,0,12,origin,1));
    assert(!localAbBannerWithinUseRadius(0,0,std::numeric_limits<float>::quiet_NaN(),origin,1));
    assert(!localAbBannerWithinUseRadius(0,0,0,origin,0));
    assert(!localAbBannerWithinUseRadius(0,0,0,origin,std::numeric_limits<float>::infinity()));

    LocalArathiBasin ab;
    assert(!ab.start(0));
    assert(ab.start(41));
    assert(!ab.start(42) && ab.match() == 41);
    assert(ab.active() && !ab.finished() && ab.match() == 41);
    assert(ab.click(5, LocalAbTeam::Alliance) == LocalAbClick::Invalid);
    assert(ab.click(0, LocalAbTeam::Neutral) == LocalAbClick::Invalid);
    assert(!ab.advance(-1) && !ab.advance(std::numeric_limits<double>::infinity()));
    assert(ab.advance(0));

    // A neutral node is claimed, not instantly owned; the opposing claim can
    // reverse a still-neutral contest and restarts its complete 60s timer.
    assert(ab.click(0, LocalAbTeam::Alliance) == LocalAbClick::Claimed);
    assert(ab.click(0, LocalAbTeam::Alliance) == LocalAbClick::Invalid);
    assert(ab.advance(30000));
    assert(ab.click(0, LocalAbTeam::Horde) == LocalAbClick::ContestSwitched);
    assert(ab.nodes()[0].phase == LocalAbNodePhase::HordeContested);
    assert(ab.advance(59999));
    assert(ab.controlled(LocalAbTeam::Horde) == 0);
    assert(ab.advance(1));
    assert(ab.nodes()[0].phase == LocalAbNodePhase::HordeOccupied);
    assert(ab.nodes()[0].captured && ab.controlled(LocalAbTeam::Horde) == 1);
    assert(ab.score(LocalAbTeam::Horde) == 10); // delayed first score tick at 60s
    assert(ab.advance(11999));
    assert(ab.score(LocalAbTeam::Horde) == 10);
    assert(ab.advance(1));
    assert(ab.score(LocalAbTeam::Horde) == 20); // one-base tick interval is 12s

    // An occupied base is deoccupied on assault. Its former owner can defend
    // during the 60s window; the original capture remains attributable.
    assert(ab.click(0, LocalAbTeam::Alliance) == LocalAbClick::Assaulted);
    assert(ab.controlled(LocalAbTeam::Horde) == 0);
    assert(ab.nodes()[0].phase == LocalAbNodePhase::AllianceContested && ab.nodes()[0].captured);
    assert(ab.click(0, LocalAbTeam::Horde) == LocalAbClick::Defended);
    assert(ab.nodes()[0].phase == LocalAbNodePhase::HordeOccupied);
    assert(ab.controlled(LocalAbTeam::Horde) == 1 && ab.controlled(LocalAbTeam::Alliance) == 0);
    assert(ab.advance(60000));
    assert(ab.nodes()[0].phase == LocalAbNodePhase::HordeOccupied); // cancelled assault timer

    // Verify the complete pinned tick cadence, including both sides of each
    // interval boundary for every possible controlled-base count.
    for (uint8_t bases = 1; bases <= LocalArathiBasin::NodeCount; ++bases) {
        LocalArathiBasin cadence;
        assert(cadence.start(50 + bases));
        for (uint8_t node = 0; node < bases; ++node)
            assert(cadence.click(node, LocalAbTeam::Alliance) == LocalAbClick::Claimed);
        assert(cadence.advance(60000));
        const uint32_t points = LocalArathiBasin::TickPoints[bases];
        assert(cadence.controlled(LocalAbTeam::Alliance) == bases);
        assert(cadence.score(LocalAbTeam::Alliance) == points);
        const uint32_t delay = LocalArathiBasin::TickDelayMs[bases];
        assert(cadence.advance(delay - 1));
        assert(cadence.score(LocalAbTeam::Alliance) == points);
        assert(cadence.advance(1));
        assert(cadence.score(LocalAbTeam::Alliance) == points * 2);
    }

    // Five controlled bases award 30 resources per 1s tick; the source ends at
    // the resource cap (not merely because all five bases are occupied).
    LocalArathiBasin cap;
    assert(cap.start(42));
    for (size_t i = 0; i < LocalArathiBasin::NodeCount; ++i)
        assert(cap.click(i, LocalAbTeam::Alliance) == LocalAbClick::Claimed);
    assert(cap.advance(60000));
    assert(cap.controlled(LocalAbTeam::Alliance) == 5 && cap.score(LocalAbTeam::Alliance) == 30);
    assert(cap.active() && !cap.finished());
    assert(cap.advance(52000));
    assert(cap.score(LocalAbTeam::Alliance) == 1590 && cap.active());
    assert(cap.advance(1000));
    assert(cap.score(LocalAbTeam::Alliance) == kLocalAbMaxTeamScore);
    assert(cap.finished() && !cap.active() && cap.winner() == LocalAbTeam::Alliance);
    assert(cap.click(0, LocalAbTeam::Horde) == LocalAbClick::Invalid);
    assert(!cap.advance(1));
    assert(cap.start(44)); // A new match may reuse the kernel after terminal cleanup.
    assert(cap.active() && !cap.finished() && cap.winner() == LocalAbTeam::Neutral);
    assert(cap.score(LocalAbTeam::Alliance) == 0 && cap.controlled(LocalAbTeam::Alliance) == 0);
    for (const auto& node : cap.nodes())
        assert(node.phase == LocalAbNodePhase::Neutral && node.owner == LocalAbTeam::Neutral && !node.captured);

    // With four bases, tick is every 3 seconds at +10; cap crossing clamps,
    // and a huge/invalid caller delta never mutates the active match.
    LocalArathiBasin bounded;
    assert(bounded.start(43));
    for (size_t i = 0; i < 4; ++i)
        assert(bounded.click(i, LocalAbTeam::Horde) == LocalAbClick::Claimed);
    assert(bounded.advance(60000));
    assert(bounded.controlled(LocalAbTeam::Horde) == 4);
    assert(bounded.score(LocalAbTeam::Horde) == 10); // first tick shares 60s timestamp
    assert(!bounded.advance(86400001));
    assert(bounded.advance(0) && bounded.score(LocalAbTeam::Horde) == 10);

    std::puts("PASS AB neutral-claim reversal, exact capture timers, ownership/defense, base counts, resource cadence, cap victory and invalid-time bounds");
    return 0;
}
