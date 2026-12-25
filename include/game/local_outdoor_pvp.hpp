#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace wowee::game {

// OutdoorPvP of AzerothCore 4e80596 (game/OutdoorPvP/OutdoorPvP.cpp, scripts/OutdoorPvP/OutdoorPvPHP.cpp):
// the capture point's slider (OPvPCapturePoint::Update, run by OutdoorPvPMgr every 1000 ms with the elapsed time,
// CONFIG_OUTDOOR_PVP_CAPTURE_RATE 1) and Hellfire Peninsula's three towers.
enum class LocalOpvpState : uint8_t {
    Neutral, Alliance, Horde, NeutralAllianceChallenge, NeutralHordeChallenge, AllianceHordeChallenge, HordeAllianceChallenge,
};
inline constexpr uint32_t kLocalOpvpUpdateMs = 1000; // OUTDOORPVP_OBJECTIVE_UPDATE_INTERVAL
// GAMEOBJECT_TYPE_CAPTURE_POINT's data: radius, worldState1-3 (slider shown / position / neutral part),
// neutralPercent, minTime, maxTime.
struct LocalOpvpCapturePointTemplate {
    uint32_t entry; uint32_t mapId; float x, y, z;
    uint32_t radius, worldState1, worldState2, worldState3, neutralPercent, minTime, maxTime;
};
struct LocalOpvpCapturePoint {
    float maxValue = 0, minValue = 0, maxSpeed = 0, value = 0;
    uint32_t neutralPct = 0;
    uint8_t team = 2; // TEAM_ALLIANCE 0, TEAM_HORDE 1, TEAM_NEUTRAL 2
    LocalOpvpState state = LocalOpvpState::Neutral, oldState = LocalOpvpState::Neutral;
    // OPvPCapturePoint::SetCapturePointData.
    explicit LocalOpvpCapturePoint(const LocalOpvpCapturePointTemplate& t = {}) {
        maxValue = float(t.maxTime);
        maxSpeed = maxValue / float(t.minTime ? t.minTime : 60);
        neutralPct = t.neutralPercent;
        minValue = maxValue * float(neutralPct) / 100.f;
    }
    // The slider as worldstate2 shows it: 100 all Alliance, 0 all Horde.
    uint32_t sliderPct() const {
        return maxValue > 0 ? uint32_t(std::ceil((value + maxValue) / (2 * maxValue) * 100.0f)) : 50;
    }
    // OPvPCapturePoint::Update after the player sets: whether the state changed (ChangeState), with
    // `valueChanged` for SendChangePhase and `teamChanged` for ChangeTeam.
    bool update(uint32_t diffMs, size_t alliance, size_t horde, bool& valueChanged, bool& teamChanged) {
        valueChanged = teamChanged = false;
        float factDiff = (float(alliance) - float(horde)) * float(diffMs) / float(kLocalOpvpUpdateMs);
        if (factDiff == 0.f) return false;
        uint8_t challenger = 2;
        const float maxDiff = maxSpeed * float(diffMs);
        if (factDiff < 0.f) {
            if (state == LocalOpvpState::Horde && value <= -maxValue) return false;
            if (factDiff < -maxDiff) factDiff = -maxDiff;
            challenger = 1;
        } else {
            if (state == LocalOpvpState::Alliance && value >= maxValue) return false;
            if (factDiff > maxDiff) factDiff = maxDiff;
            challenger = 0;
        }
        const float oldValue = value; const uint8_t oldTeam = team;
        oldState = state;
        value += factDiff;
        if (value < -minValue) {
            if (value < -maxValue) value = -maxValue;
            state = LocalOpvpState::Horde; team = 1;
        } else if (value > minValue) {
            if (value > maxValue) value = maxValue;
            state = LocalOpvpState::Alliance; team = 0;
        } else if (oldValue * value <= 0) {
            if (challenger == 0) state = LocalOpvpState::NeutralAllianceChallenge;
            else if (challenger == 1) state = LocalOpvpState::NeutralHordeChallenge;
            team = 2;
        } else {
            if (challenger == 0 && (oldState == LocalOpvpState::Horde || oldState == LocalOpvpState::NeutralHordeChallenge))
                state = LocalOpvpState::HordeAllianceChallenge;
            else if (challenger == 1 && (oldState == LocalOpvpState::Alliance || oldState == LocalOpvpState::NeutralAllianceChallenge))
                state = LocalOpvpState::AllianceHordeChallenge;
            team = 2;
        }
        valueChanged = value != oldValue;
        if (oldState != state) { teamChanged = oldTeam != team; return true; }
        return false;
    }
};

// OutdoorPvPHP.h: the three banners (gameobject_template 182173-182175: radius 80, neutral 20 %, 240 / 600 s;
// worldstates 2473 / 2474 / 2475), the map icons, the kill-credit markers and the buff zones.
inline constexpr uint32_t kLocalHpZone = 3483, kLocalOutlandMap = 530;
inline constexpr std::array<uint32_t, 6> kLocalHpBuffZones = {3483, 3563, 3562, 3713, 3714, 3836};
inline constexpr std::array<LocalOpvpCapturePointTemplate, 3> kLocalHpCapturePoints = {{
    {182175, 530, -471.462f, 3451.09f, 34.6432f, 80, 2473, 2474, 2475, 20, 240, 600}, // Broken Hill
    {182174, 530, -184.889f, 3476.93f, 38.205f, 80, 2473, 2474, 2475, 20, 240, 600},  // Overlook
    {182173, 530, -290.016f, 3702.42f, 56.6729f, 80, 2473, 2474, 2475, 20, 240, 600}, // Stadium
}};
inline constexpr std::array<uint32_t, 3> kLocalHpCreditMarkers = {19032, 19028, 19029};
inline constexpr std::array<uint32_t, 3> kLocalHpMapN = {2485, 2482, 2472}, kLocalHpMapA = {2483, 2480, 2471},
    kLocalHpMapH = {2484, 2481, 2470};
inline constexpr uint32_t kLocalHpTowerDisplayA = 2490, kLocalHpTowerDisplayH = 2489,
    kLocalHpTowerCountA = 2476, kLocalHpTowerCountH = 2478;
inline constexpr uint32_t kLocalHpAllianceBuff = 32071, kLocalHpHordeBuff = 32049; // Hellfire Superiority
inline constexpr uint32_t kLocalHpAllianceKillReward = 32155, kLocalHpHordeKillReward = 32158;

// OutdoorPvPHP: the towers' states and the counts kept by OPvPCapturePointHP::ChangeState.
struct LocalOutdoorPvpHp {
    std::array<LocalOpvpCapturePoint, 3> towers{LocalOpvpCapturePoint(kLocalHpCapturePoints[0]),
        LocalOpvpCapturePoint(kLocalHpCapturePoints[1]), LocalOpvpCapturePoint(kLocalHpCapturePoints[2])};
    uint32_t allianceTowers = 0, hordeTowers = 0;
    // OPvPCapturePointHP::ChangeState's tower counts (the lost tower first, then the taken one).
    void changeState(size_t tower) {
        const auto& t = towers[tower];
        if (t.oldState == LocalOpvpState::Alliance && allianceTowers) --allianceTowers;
        if (t.oldState == LocalOpvpState::Horde && hordeTowers) --hordeTowers;
        if (t.state == LocalOpvpState::Alliance && allianceTowers < 3) ++allianceTowers;
        if (t.state == LocalOpvpState::Horde && hordeTowers < 3) ++hordeTowers;
    }
    // FillInitialWorldStates of the zone and its towers, and the slider of the tower a player stands in.
    std::vector<std::pair<uint32_t, uint32_t>> worldStates(int insideTower) const {
        std::vector<std::pair<uint32_t, uint32_t>> out{{kLocalHpTowerDisplayA, 1}, {kLocalHpTowerDisplayH, 1},
            {kLocalHpTowerCountA, allianceTowers}, {kLocalHpTowerCountH, hordeTowers}};
        for (size_t i = 0; i < towers.size(); ++i) {
            const auto s = towers[i].state;
            const bool a = s == LocalOpvpState::Alliance || s == LocalOpvpState::AllianceHordeChallenge;
            const bool h = s == LocalOpvpState::Horde || s == LocalOpvpState::HordeAllianceChallenge;
            out.push_back({kLocalHpMapN[i], !a && !h ? 1u : 0u});
            out.push_back({kLocalHpMapA[i], a ? 1u : 0u});
            out.push_back({kLocalHpMapH[i], h ? 1u : 0u});
        }
        const auto& slider = kLocalHpCapturePoints[0];
        if (insideTower >= 0 && size_t(insideTower) < towers.size()) {
            out.push_back({slider.worldState1, 1});
            out.push_back({slider.worldState2, towers[size_t(insideTower)].sliderPct()});
            out.push_back({slider.worldState3, towers[size_t(insideTower)].neutralPct});
        } else out.push_back({slider.worldState1, 0});
        return out;
    }
};

// OutdoorPvPTF.h: the five Terokkar banners (gameobject_template 183104, 183411-183414: radius 75, neutral 80 %,
// 60 / 120 s; worldstates 2623 / 2625 / 2624), the tower icons, Blessing of Auchindoun and the six-hour lock.
inline constexpr uint32_t kLocalTfZone = 3519;
inline constexpr std::array<uint32_t, 5> kLocalTfBuffZones = {3519, 3791, 3789, 3792, 3790};
inline constexpr std::array<LocalOpvpCapturePointTemplate, 5> kLocalTfCapturePoints = {{
    {183104, 530, -3081.65f, 5335.03f, 17.1853f, 75, 2623, 2625, 2624, 80, 60, 120},  // NW
    {183411, 530, -2939.9f, 4788.73f, 18.987f, 75, 2623, 2625, 2624, 80, 60, 120},    // N
    {183412, 530, -3174.94f, 4440.97f, 16.2281f, 75, 2623, 2625, 2624, 80, 60, 120},  // NE
    {183413, 530, -3603.31f, 4529.15f, 20.9077f, 75, 2623, 2625, 2624, 80, 60, 120},  // SE
    {183414, 530, -3812.37f, 4899.3f, 17.7249f, 75, 2623, 2625, 2624, 80, 60, 120},   // S
}};
struct LocalTfTowerWorldStates { uint32_t n, h, a; };
inline constexpr std::array<LocalTfTowerWorldStates, 5> kLocalTfTowerWorldStates = {{
    {2681, 2682, 2683}, {2686, 2685, 2684}, {2690, 2689, 2688}, {2696, 2695, 2694}, {2693, 2692, 2691},
}};
inline constexpr uint32_t kLocalTfCaptureBuff = 33377, kLocalTfAllianceQuest = 11505, kLocalTfHordeQuest = 11506;
inline constexpr uint32_t kLocalTfLockMs = 6u * 3600u * 1000u, kLocalTfLockUpdateMs = 15000;
inline constexpr uint32_t kLocalTfLockedNeutral = 2508, kLocalTfLockedHours = 2509, kLocalTfLockedSecondDigit = 2510,
    kLocalTfLockedFirstDigit = 2512, kLocalTfTowersDisplay = 2620, kLocalTfCountA = 2621, kLocalTfCountH = 2622,
    kLocalTfLockedAlliance = 2767, kLocalTfLockedHorde = 2768;

struct LocalOutdoorPvpTf {
    std::array<LocalOpvpCapturePoint, 5> towers{LocalOpvpCapturePoint(kLocalTfCapturePoints[0]),
        LocalOpvpCapturePoint(kLocalTfCapturePoints[1]), LocalOpvpCapturePoint(kLocalTfCapturePoints[2]),
        LocalOpvpCapturePoint(kLocalTfCapturePoints[3]), LocalOpvpCapturePoint(kLocalTfCapturePoints[4])};
    uint32_t allianceTowers = 0, hordeTowers = 0;
    bool locked = false;
    uint32_t lockMs = kLocalTfLockMs, lockUpdateMs = 0, hoursLeft = 6, firstDigit = 0, secondDigit = 0;
    // OPvPCapturePointTF::Update: while locked only the controlling team, gathering in the majority, moves a slider.
    bool canUpdate(size_t alliance, size_t horde) const {
        return (allianceTowers > 0 && alliance > horde) || (hordeTowers > 0 && alliance < horde) || !locked;
    }
    // OPvPCapturePointTF::ChangeState's counts.
    void changeState(size_t tower) {
        const auto& t = towers[tower];
        if (t.oldState == LocalOpvpState::Alliance) { if (allianceTowers) --allianceTowers; }
        else if (t.oldState == LocalOpvpState::Horde) { if (hordeTowers) --hordeTowers; }
        if (t.state == LocalOpvpState::Alliance && allianceTowers < towers.size()) ++allianceTowers;
        if (t.state == LocalOpvpState::Horde && hordeTowers < towers.size()) ++hordeTowers;
    }
    void recalculateLockTime() { // RecalculateClientUILockTime
        uint32_t minutes = lockMs / 60000; hoursLeft = minutes / 60; minutes -= hoursLeft * 60;
        secondDigit = minutes % 10; firstDigit = minutes / 10;
    }
    // ResetZoneToTeamControlled(TEAM_NEUTRAL) after the lock: every tower neutral, its slider at the middle.
    void resetNeutral() {
        allianceTowers = hordeTowers = 0;
        for (auto& t : towers) { t.state = t.oldState = LocalOpvpState::Neutral; t.team = 2; t.value = 0; }
    }
    // OutdoorPvPTF::Update's lock part after the towers moved; true when the lock released.
    bool tickLock(uint32_t diff) {
        if (!locked) return false;
        if (lockMs < diff) { lockMs = kLocalTfLockMs; lockUpdateMs = 0; locked = false; resetNeutral(); return true; }
        if (lockUpdateMs < diff) { lockUpdateMs = kLocalTfLockUpdateMs; recalculateLockTime(); }
        else lockUpdateMs -= diff;
        lockMs -= diff;
        return false;
    }
    std::vector<std::pair<uint32_t, uint32_t>> worldStates(int insideTower) const {
        std::vector<std::pair<uint32_t, uint32_t>> out{{kLocalTfCountH, hordeTowers}, {kLocalTfCountA, allianceTowers},
            {kLocalTfTowersDisplay, locked ? 0u : 1u}, {kLocalTfLockedFirstDigit, firstDigit},
            {kLocalTfLockedSecondDigit, secondDigit}, {kLocalTfLockedHours, hoursLeft},
            {kLocalTfLockedNeutral, locked && !hordeTowers && !allianceTowers ? 1u : 0u},
            {kLocalTfLockedHorde, locked && hordeTowers > allianceTowers ? 1u : 0u},
            {kLocalTfLockedAlliance, locked && hordeTowers < allianceTowers ? 1u : 0u}};
        for (size_t i = 0; i < towers.size(); ++i) {
            const auto s = towers[i].state;
            out.push_back({kLocalTfTowerWorldStates[i].n, s != LocalOpvpState::Alliance && s != LocalOpvpState::Horde ? 1u : 0u});
            out.push_back({kLocalTfTowerWorldStates[i].h, s == LocalOpvpState::Horde ? 1u : 0u});
            out.push_back({kLocalTfTowerWorldStates[i].a, s == LocalOpvpState::Alliance ? 1u : 0u});
        }
        const auto& slider = kLocalTfCapturePoints[0];
        if (insideTower >= 0 && size_t(insideTower) < towers.size()) {
            out.push_back({slider.worldState1, 1});
            out.push_back({slider.worldState2, towers[size_t(insideTower)].sliderPct()});
            out.push_back({slider.worldState3, towers[size_t(insideTower)].neutralPct});
        } else { out.push_back({slider.worldState1, 0}); out.push_back({slider.worldState2, 50}); out.push_back({slider.worldState3, 100}); }
        return out;
    }
};

// OutdoorPvPZM.h: the two Zangarmarsh beacons (182523 east, 182522 west: radius 60, neutral 80 %, 300 / 600 s),
// each with its own slider and icons; the Twin Spire graveyard banner, the field scouts and their battle standard.
inline constexpr uint32_t kLocalZmZone = 3521;
inline constexpr std::array<uint32_t, 5> kLocalZmBuffZones = {3521, 3607, 3717, 3715, 3716};
inline constexpr std::array<LocalOpvpCapturePointTemplate, 2> kLocalZmCapturePoints = {{
    {182523, 530, 303.243f, 6841.36f, 40.1245f, 60, 2533, 2534, 2535, 80, 300, 600}, // east
    {182522, 530, 336.466f, 7340.26f, 41.4984f, 60, 2527, 2528, 2529, 80, 300, 600}, // west
}};
struct LocalZmBeaconWorldStates { uint32_t uiN, uiH, uiA, mapN, mapH, mapA; };
inline constexpr std::array<LocalZmBeaconWorldStates, 2> kLocalZmBeaconWorldStates = {{
    {2560, 2559, 2558, 2652, 2651, 2650}, {2557, 2556, 2555, 2646, 2645, 2644},
}};
inline constexpr uint32_t kLocalZmCaptureBuff = 33779, kLocalZmStandardAlliance = 32430, kLocalZmStandardHorde = 32431;
inline constexpr uint32_t kLocalZmBannerAlliance = 182527, kLocalZmBannerHorde = 182528, kLocalZmBannerNeutral = 182529;
inline constexpr float kLocalZmBannerX = 253.54f, kLocalZmBannerY = 7083.81f, kLocalZmBannerZ = 36.7728f, kLocalZmBannerO = -0.017453f;
struct LocalOpvpCreatureSpawn { uint32_t entry; float x, y, z, o; };
inline constexpr LocalOpvpCreatureSpawn kLocalZmAllianceScout{18581, 374.395f, 6230.08f, 22.8351f, 0.593412f};
inline constexpr LocalOpvpCreatureSpawn kLocalZmHordeScout{18564, 296.625f, 7818.4f, 42.6294f, 5.18363f};
inline constexpr uint32_t kLocalZmGraveyardN = 2647, kLocalZmGraveyardA = 2648, kLocalZmGraveyardH = 2649, kLocalZmUnk = 2653,
    kLocalZmAllianceFlagReady = 2655, kLocalZmAllianceFlagNotReady = 2656, kLocalZmHordeFlagNotReady = 2657, kLocalZmHordeFlagReady = 2658;
inline constexpr uint8_t kLocalZmGraveyardStateN = 1, kLocalZmGraveyardStateA = 2, kLocalZmGraveyardStateH = 4;

struct LocalOutdoorPvpZm {
    std::array<LocalOpvpCapturePoint, 2> beacons{LocalOpvpCapturePoint(kLocalZmCapturePoints[0]), LocalOpvpCapturePoint(kLocalZmCapturePoints[1])};
    uint32_t allianceTowers = 0, hordeTowers = 0;
    uint8_t graveyard = kLocalZmGraveyardStateN, bothControlling = 2; // m_GraveyardState, m_BothControllingFactionId
    uint64_t flagCarrier = 0;
    void changeState(size_t beacon) { // OPvPCapturePointZM_Beacon::ChangeState's counts
        const auto& b = beacons[beacon];
        if (b.oldState == LocalOpvpState::Alliance) { if (allianceTowers) --allianceTowers; }
        else if (b.oldState == LocalOpvpState::Horde) { if (hordeTowers) --hordeTowers; }
        if (b.state == LocalOpvpState::Alliance && allianceTowers < beacons.size()) ++allianceTowers;
        if (b.state == LocalOpvpState::Horde && hordeTowers < beacons.size()) ++hordeTowers;
    }
    // OPvPCapturePointZM_Graveyard::SetBeaconState: returns the carrier whose standard falls (0 none).
    uint64_t setBeaconState(uint8_t team) {
        if (bothControlling == team) return 0;
        bothControlling = team;
        if (team != 2 || !(graveyard & kLocalZmGraveyardStateN)) return 0;
        return std::exchange(flagCarrier, 0);
    }
    // OPvPCapturePointZM_Graveyard::CanTalkTo for a field scout of `scoutTeam`.
    bool canTalk(uint8_t scoutTeam, uint8_t playerTeam) const {
        const uint8_t owned = scoutTeam == 0 ? kLocalZmGraveyardStateA : kLocalZmGraveyardStateH;
        return scoutTeam == playerTeam && bothControlling == scoutTeam && !flagCarrier && graveyard != owned;
    }
    uint32_t bannerEntry() const {
        return graveyard == kLocalZmGraveyardStateA ? kLocalZmBannerAlliance : graveyard == kLocalZmGraveyardStateH ? kLocalZmBannerHorde : kLocalZmBannerNeutral;
    }
    std::vector<std::pair<uint32_t, uint32_t>> worldStates(int insideBeacon) const {
        std::vector<std::pair<uint32_t, uint32_t>> out{{kLocalZmUnk, 1}};
        for (size_t i = 0; i < beacons.size(); ++i) {
            const auto s = beacons[i].state;const auto& w = kLocalZmBeaconWorldStates[i];
            const uint32_t a = s == LocalOpvpState::Alliance, h = s == LocalOpvpState::Horde, n = !a && !h;
            out.insert(out.end(), {{w.uiN, n}, {w.mapN, n}, {w.uiA, a}, {w.mapA, a}, {w.uiH, h}, {w.mapH, h}});
            const auto& t = kLocalZmCapturePoints[i];
            if (int(i) == insideBeacon) out.insert(out.end(), {{t.worldState1, 1}, {t.worldState2, beacons[i].sliderPct()}, {t.worldState3, beacons[i].neutralPct}});
            else out.push_back({t.worldState1, 0});
        }
        out.insert(out.end(), {{kLocalZmGraveyardN, uint32_t((graveyard & kLocalZmGraveyardStateN) != 0)},
            {kLocalZmGraveyardH, uint32_t((graveyard & kLocalZmGraveyardStateH) != 0)},
            {kLocalZmGraveyardA, uint32_t((graveyard & kLocalZmGraveyardStateA) != 0)},
            {kLocalZmAllianceFlagReady, uint32_t(bothControlling == 0)}, {kLocalZmAllianceFlagNotReady, uint32_t(bothControlling != 0)},
            {kLocalZmHordeFlagReady, uint32_t(bothControlling == 1)}, {kLocalZmHordeFlagNotReady, uint32_t(bothControlling != 1)}});
        return out;
    }
};

// OutdoorPvPEP.h: the four Eastern Plaguelands towers (gameobject_template 182097 Eastwall, 181899 Northpass,
// 182098 Plaguewood, 182096 Crown Guard: radius 80, neutral 20 %, 480 / 1200 s; one slider 2426 / 2427 / 2428),
// Echoes of Lordaeron by the number of towers and each tower's own reward.
inline constexpr uint32_t kLocalEpZone = 139, kLocalEasternKingdomsMap = 0;
inline constexpr std::array<uint32_t, 3> kLocalEpBuffZones = {139, 2017, 2057};
enum : size_t { kLocalEpEastwall = 0, kLocalEpNorthpass = 1, kLocalEpPlaguewood = 2, kLocalEpCrownGuard = 3 };
inline constexpr std::array<LocalOpvpCapturePointTemplate, 4> kLocalEpCapturePoints = {{
    {182097, 0, 2574.51f, -4794.89f, 144.704f, 80, 2426, 2427, 2428, 20, 480, 1200},
    {181899, 0, 3181.08f, -4379.36f, 174.123f, 80, 2426, 2427, 2428, 20, 480, 1200},
    {182098, 0, 2962.71f, -3042.31f, 154.789f, 80, 2426, 2427, 2428, 20, 480, 1200},
    {182096, 0, 1860.85f, -3731.23f, 196.716f, 80, 2426, 2427, 2428, 20, 480, 1200},
}};
struct LocalEpTowerWorldStates { uint32_t a, h, nA, nH, n; }; // FillInitialWorldStates' order (N last wins Plaguewood's N_H)
inline constexpr std::array<LocalEpTowerWorldStates, 4> kLocalEpTowerWorldStates = {{
    {2354, 2356, 2359, 2360, 2361}, {2372, 2373, 2362, 2363, 2352}, {2370, 2371, 2366, 2353, 2353}, {2378, 2379, 2374, 2375, 2355},
}};
inline constexpr std::array<uint32_t, 4> kLocalEpCreditMarkers = {17690, 17696, 17698, 17689};
inline constexpr std::array<uint32_t, 4> kLocalEpAllianceBuffs = {11413, 11414, 11415, 1386}, kLocalEpHordeBuffs = {30880, 30683, 30682, 29520};
inline constexpr uint32_t kLocalEpCountA = 2327, kLocalEpCountH = 2328;
// Eastwall's support units at Northpass (AddCreature with a 1000000 s respawn), Plaguewood's flight master and
// Northpass's Lordaeron Shrine.
inline constexpr std::array<LocalOpvpCreatureSpawn, 5> kLocalEpEastwallAlliance = {{
    {17635, 3167.61f, -4352.09f, 138.20f, 4.5811f}, {17647, 3172.74f, -4352.99f, 139.14f, 4.9873f}, {17647, 3165.89f, -4354.46f, 138.67f, 3.7244f},
    {17647, 3164.65f, -4350.26f, 138.22f, 2.4794f}, {17647, 3169.91f, -4349.68f, 138.37f, 0.7444f}}};
inline constexpr std::array<LocalOpvpCreatureSpawn, 5> kLocalEpEastwallHorde = {{
    {17995, 3167.61f, -4352.09f, 138.20f, 4.5811f}, {17996, 3172.74f, -4352.99f, 139.14f, 4.9873f}, {17996, 3165.89f, -4354.46f, 138.67f, 3.7244f},
    {17996, 3164.65f, -4350.26f, 138.22f, 2.4794f}, {17996, 3169.91f, -4349.68f, 138.37f, 0.7444f}}};
inline constexpr LocalOpvpCreatureSpawn kLocalEpFlightMaster{17209, 2987.5f, -3049.11f, 120.126f, 5.75959f};
inline constexpr uint32_t kLocalEpShrineEntry = 181682;
inline constexpr float kLocalEpShrineX = 3167.72f, kLocalEpShrineY = -4355.91f, kLocalEpShrineZ = 138.785f, kLocalEpShrineO = 1.69297f;

struct LocalOutdoorPvpEp {
    std::array<LocalOpvpCapturePoint, 4> towers{LocalOpvpCapturePoint(kLocalEpCapturePoints[0]), LocalOpvpCapturePoint(kLocalEpCapturePoints[1]),
        LocalOpvpCapturePoint(kLocalEpCapturePoints[2]), LocalOpvpCapturePoint(kLocalEpCapturePoints[3])};
    std::array<uint8_t, 4> controls{2, 2, 2, 2}; // EP_ControlsId
    uint32_t allianceTowers = 0, hordeTowers = 0;
    // The ChangeState common to the four: SetControlledState to neutral on a loss, to the team on a take.
    void changeState(size_t tower) {
        const auto& t = towers[tower];
        if ((t.oldState == LocalOpvpState::Alliance || t.oldState == LocalOpvpState::Horde) && t.oldState != t.state) controls[tower] = 2;
        if (t.state == LocalOpvpState::Alliance) controls[tower] = 0;
        if (t.state == LocalOpvpState::Horde) controls[tower] = 1;
    }
    void recount() { // OutdoorPvPEP::Update
        allianceTowers = hordeTowers = 0;
        for (const auto c : controls) { if (c == 0) ++allianceTowers; else if (c == 1) ++hordeTowers; }
    }
    // Echoes of Lordaeron for a team: the rank of its tower count (none at 0).
    uint32_t buffFor(uint8_t team) const {
        const auto count = team == 0 ? allianceTowers : hordeTowers;
        return count && count < 5 ? (team == 0 ? kLocalEpAllianceBuffs : kLocalEpHordeBuffs)[count - 1] : 0;
    }
    std::vector<std::pair<uint32_t, uint32_t>> worldStates(int insideTower) const {
        std::vector<std::pair<uint32_t, uint32_t>> out{{kLocalEpCountA, allianceTowers}, {kLocalEpCountH, hordeTowers}};
        const auto& slider = kLocalEpCapturePoints[0];
        if (insideTower >= 0 && size_t(insideTower) < towers.size())
            out.insert(out.end(), {{slider.worldState1, 1}, {slider.worldState2, towers[size_t(insideTower)].sliderPct()}, {slider.worldState3, towers[size_t(insideTower)].neutralPct}});
        else out.insert(out.end(), {{slider.worldState1, 0}, {slider.worldState2, 50}, {slider.worldState3, 100}});
        for (size_t i = 0; i < towers.size(); ++i) {
            const auto s = towers[i].state;const auto& w = kLocalEpTowerWorldStates[i];
            const uint32_t a = s == LocalOpvpState::Alliance, h = s == LocalOpvpState::Horde;
            const uint32_t nA = s == LocalOpvpState::NeutralAllianceChallenge || s == LocalOpvpState::HordeAllianceChallenge;
            const uint32_t nH = s == LocalOpvpState::NeutralHordeChallenge || s == LocalOpvpState::AllianceHordeChallenge;
            const uint32_t n = s == LocalOpvpState::Neutral;
            out.insert(out.end(), {{w.a, a}, {w.h, h}, {w.nA, nA}, {w.nH, nH}, {w.n, n}});
        }
        return out;
    }
};

// OutdoorPvPSI.h: Silithus - Silithyst from the geysers (gameobject 181598, the Silithyst Mound 181597 when dropped;
// both cast 29518 -> the carried 29519), turned in at AreaTrigger 4162 (Alliance) / 4168 (Horde); 200 turn-ins
// give Cenarion Favor.
inline constexpr uint32_t kLocalSiZone = 1377, kLocalKalimdorMap = 1;
inline constexpr std::array<uint32_t, 3> kLocalSiBuffZones = {1377, 3428, 3429};
inline constexpr uint32_t kLocalSiGeyserEntry = 181598, kLocalSiMoundEntry = 181597;
inline constexpr uint32_t kLocalSiFlag = 29519, kLocalSiTraces = 29534, kLocalSiCenarionFavor = 30754;
inline constexpr uint32_t kLocalSiMaxResources = 200, kLocalSiCreditAlliance = 17090, kLocalSiCreditHorde = 18199;
inline constexpr uint32_t kLocalSiCenarionCircle = 609, kLocalSiTurnInHonor = 19;
inline constexpr float kLocalSiTurnInReputation = 20.f;
struct LocalSiTurnIn { float x, y, z, radius; };
inline constexpr LocalSiTurnIn kLocalSiTurnInAlliance{-7142.04f, 1397.92f, 4.327f, 4.f}, kLocalSiTurnInHorde{-7588.48f, 756.806f, -16.425f, 4.f};
inline constexpr uint32_t kLocalSiGatheredA = 2313, kLocalSiGatheredH = 2314, kLocalSiMax = 2317;
struct LocalOutdoorPvpSi {
    uint32_t gatheredA = 0, gatheredH = 0;
    uint8_t lastController = 2;
    // One turn-in (HandleAreaTrigger): true when it reached the maximum and the team now controls.
    bool turnIn(uint8_t team) {
        auto& gathered = team == 0 ? gatheredA : gatheredH;
        if (++gathered < kLocalSiMaxResources) return false;
        lastController = team; gatheredA = gatheredH = 0; return true;
    }
    std::vector<std::pair<uint32_t, uint32_t>> worldStates() const {
        return {{kLocalSiGatheredA, gatheredA}, {kLocalSiGatheredH, gatheredH}, {kLocalSiMax, kLocalSiMaxResources}};
    }
};

// OutdoorPvPGH: Grizzly Hills' Venture Bay Lighthouse (189310: radius 80, neutral 20 %, 300 / 600 s; worldstates
// 3466 / 3467 / 3468); its owner runs the defense event (game_event 65 Alliance, 66 Horde).
inline constexpr uint32_t kLocalGhZone = 394, kLocalNorthrendMap = 571;
inline constexpr std::array<uint32_t, 1> kLocalGhBuffZones = {394};
inline constexpr std::array<LocalOpvpCapturePointTemplate, 1> kLocalGhCapturePoints = {{
    {189310, 571, 2483.68f, -1873.6f, 10.6877f, 80, 3466, 3467, 3468, 20, 300, 600},
}};
inline constexpr uint32_t kLocalGhAllianceEvent = 65, kLocalGhHordeEvent = 66;
inline constexpr uint32_t kLocalGhHordeQuest = 12284, kLocalGhAllianceQuest = 12289, kLocalGhQuestBunny = 27453;
// HandleKillImpl of Hellfire and Zangarmarsh: the Hellfire Tower Token spells' items (Mark of Honor Hold, of Thrallmar).
inline constexpr uint32_t kLocalHellfireMarkAlliance = 24579, kLocalHellfireMarkHorde = 24581;
struct LocalOutdoorPvpGh {
    LocalOpvpCapturePoint point{kLocalGhCapturePoints[0]};
    std::vector<std::pair<uint32_t, uint32_t>> worldStates(bool inside) const {
        const auto& t = kLocalGhCapturePoints[0];
        if (inside) return {{t.worldState1, 1}, {t.worldState2, point.sliderPct()}, {t.worldState3, point.neutralPct}};
        return {{t.worldState1, 0}, {t.worldState2, 50}, {t.worldState3, 20}};
    }
};

// OutdoorPvPNA: Nagrand's Halaa (banner 182210: radius 100, neutral 10 %, 300 / 600 s; worldstates 2495 / 2494 / 2497).
// Its banner moves only while no Halaani guard of the owner lives (an hour after the last falls, then the owner's
// town comes back); the owner's twenty town creatures stand, the other side's are gone.
inline constexpr uint32_t kLocalNaZone = 3518;
inline constexpr std::array<uint32_t, 1> kLocalNaBuffZones = {3518};
inline constexpr LocalOpvpCapturePointTemplate kLocalNaCapturePoint{182210, 530, -1572.57f, 7945.3f, -22.475f, 100, 2495, 2494, 2497, 10, 300, 600};
inline constexpr std::array<uint32_t, 6> kLocalNaHordeCreatures = {18192, 18816, 18821, 21474, 21484, 21483};
inline constexpr std::array<uint32_t, 6> kLocalNaAllianceCreatures = {18256, 18817, 18822, 21485, 21487, 21488};
inline constexpr uint32_t kLocalNaGuardHorde = 18192, kLocalNaGuardAlliance = 18256, kLocalNaGuardsMax = 15;
inline constexpr uint32_t kLocalNaCaptureBuff = 33795, kLocalNaCreditMarker = 24867, kLocalNaBattleToken = 26045; // 33005 / 33004's item
inline constexpr uint32_t kLocalNaRespawnMs = 3600000, kLocalNaGuardCheckMs = 500;
inline constexpr uint32_t kLocalNaGuardsLeft = 2491, kLocalNaGuardsMaxState = 2493, kLocalNaAllianceGuardsShow = 2502, kLocalNaHordeGuardsShow = 2503;
inline constexpr uint32_t kLocalNaHalaaNeutral = 2671, kLocalNaHalaaHorde = 2672, kLocalNaHalaaAlliance = 2673, kLocalNaHalaaNeuA = 2676, kLocalNaHalaaNeuH = 2677;
inline constexpr uint8_t kLocalHalaaN = 1, kLocalHalaaNA = 2, kLocalHalaaA = 4, kLocalHalaaNH = 8, kLocalHalaaH = 16;

// the wyvern roosts (OPvPCapturePointNA AddObject 0-3), bomb wagons (4-7) and destroyed roosts (8-11) of
// AllianceControlGOs / HordeControlGOs, all goobers; the faction template (83 Horde, 84 Alliance) decides who may
// use one. A roost flies its user from FlightPathStartNodes to FlightPathEndNodes with ten Halaa Bombs (24538).
struct LocalNaControlObject { uint32_t entry; uint16_t faction; float x, y, z, o; };
inline constexpr std::array<LocalNaControlObject, 12> kLocalNaAllianceControlObjects{{
    {182267, 84, -1815.8f, 8036.51f, -26.2354f, -2.89725f}, {182280, 84, -1507.95f, 8132.1f, -19.5585f, -1.3439f},
    {182281, 84, -1384.52f, 7779.33f, -11.1663f, -0.575959f}, {182282, 84, -1650.11f, 7732.56f, -15.4505f, -2.80998f},
    {182222, 83, -1825.4022f, 8039.2602f, -26.08f, -2.89725f}, {182272, 83, -1517.44f, 8140.24f, -20.17f, -2.8099f},
    {182273, 83, -1389.53f, 7782.50f, -11.62f, -1.5184f}, {182274, 83, -1662.28f, 7735.00f, -15.96f, 1.8845f},
    {182266, 84, -1815.8f, 8036.51f, -26.2354f, -2.89725f}, {182275, 84, -1507.95f, 8132.1f, -19.5585f, -1.3439f},
    {182276, 84, -1384.52f, 7779.33f, -11.1663f, -0.575959f}, {182277, 84, -1650.11f, 7732.56f, -15.4505f, -2.80998f}}};
inline constexpr std::array<LocalNaControlObject, 12> kLocalNaHordeControlObjects{{
    {182301, 83, -1815.8f, 8036.51f, -26.2354f, -2.89725f}, {182302, 83, -1507.95f, 8132.1f, -19.5585f, -1.3439f},
    {182303, 83, -1384.52f, 7779.33f, -11.1663f, -0.575959f}, {182304, 83, -1650.11f, 7732.56f, -15.4505f, -2.80998f},
    {182305, 84, -1825.4022f, 8039.2602f, -26.08f, -2.89725f}, {182306, 84, -1517.44f, 8140.24f, -20.17f, -2.8099f},
    {182307, 84, -1389.53f, 7782.50f, -11.62f, -1.5184f}, {182308, 84, -1662.28f, 7735.00f, -15.96f, 1.8845f},
    {182297, 83, -1815.8f, 8036.51f, -26.2354f, -2.89725f}, {182298, 83, -1507.95f, 8132.1f, -19.5585f, -1.3439f},
    {182299, 83, -1384.52f, 7779.33f, -11.1663f, -0.575959f}, {182300, 83, -1650.11f, 7732.56f, -15.4505f, -2.80998f}}};
inline constexpr std::array<uint32_t, 4> kLocalNaFlightStartNodes = {103, 105, 107, 109}, kLocalNaFlightEndNodes = {104, 106, 108, 110};
inline constexpr uint32_t kLocalNaHalaaBomb = 24538, kLocalNaHalaaBombCount = 10;
inline constexpr uint32_t kLocalNaHalaaArea = 3628, kLocalNaBombSpell = 31961, kLocalNaBombDamage = 900, kLocalNaBombDamageSpread = 200; // 31961: 899 + 1d201
inline constexpr float kLocalNaBombRadius = 10.f; // SpellRadius 13
inline constexpr uint8_t kLocalNaWyvernNeuHorde = 1, kLocalNaWyvernNeuAlliance = 2, kLocalNaWyvernHorde = 4, kLocalNaWyvernAlliance = 8;
// The map's roost states by NA_ROOST_S/W/N/E: NEU_H, NEU_A, H, A.
inline constexpr std::array<std::array<uint32_t, 4>, 4> kLocalNaWyvernStates{{{2760, 2670, 2668, 2669}, {2761, 2667, 2665, 2666},
    {2762, 2662, 2663, 2664}, {2763, 2659, 2660, 2661}}};
// The graveyards a script links to its zone for a team (GraveyardMgr::AddGraveyardLink, not in graveyard_zone).
inline constexpr uint32_t kLocalNaGraveyard = 993, kLocalZmGraveyard = 969, kLocalEpGraveyard = 927;

struct LocalOutdoorPvpNa {
    LocalOpvpCapturePoint point{kLocalNaCapturePoint};
    std::array<uint8_t, 4> wyvern{}; // m_WyvernStateSouth / West / North / East
    uint8_t controlling = 2, halaaState = kLocalHalaaN;
    bool capturable = true, canRecap = true;
    uint32_t guardsAlive = 0, respawnMs = kLocalNaRespawnMs, guardCheckMs = kLocalNaGuardCheckMs;
    // OPvPCapturePointNA::ChangeState's map state.
    void changeState() {
        switch (point.state) {
            case LocalOpvpState::Neutral: halaaState = kLocalHalaaN; break;
            case LocalOpvpState::Alliance: halaaState = kLocalHalaaA; break;
            case LocalOpvpState::Horde: halaaState = kLocalHalaaH; break;
            case LocalOpvpState::NeutralAllianceChallenge: case LocalOpvpState::AllianceHordeChallenge: halaaState = kLocalHalaaNA; break;
            case LocalOpvpState::NeutralHordeChallenge: case LocalOpvpState::HordeAllianceChallenge: halaaState = kLocalHalaaNH; break;
        }
    }
    // FactionTakeOver: the town turns to `team` with its guards up and the banner locked.
    void takeOver(uint8_t team) {
        controlling = team; guardsAlive = kLocalNaGuardsMax; capturable = false; canRecap = false;
        wyvern.fill(team == 0 ? kLocalNaWyvernNeuHorde : kLocalNaWyvernNeuAlliance);
    }
    enum class Event : uint8_t { None, TakeOver, Reset, LoseTown };
    // OPvPCapturePointNA::Update after the player sets and the guard check: the event to apply.
    Event update(uint32_t diff, size_t alliance, size_t horde, bool& valueChanged) {
        valueChanged = false;
        if (!capturable) return Event::None;
        if (respawnMs < diff) { // the challenger failed within the hour: the owner's town returns
            if (controlling == 0) { point.state = LocalOpvpState::Alliance; point.value = point.maxValue; }
            else { point.state = LocalOpvpState::Horde; point.value = -point.maxValue; }
            changeState(); return Event::Reset;
        } else if (controlling != 2) respawnMs -= diff;
        float factDiff = (float(alliance) - float(horde)) * float(diff) / float(kLocalOpvpUpdateMs);
        if (factDiff == 0.f) return Event::None;
        const float maxDiff = point.maxSpeed * float(diff);
        if (factDiff < 0) { if (point.state == LocalOpvpState::Horde && point.value <= -point.maxValue) return Event::None; factDiff = std::max(factDiff, -maxDiff); }
        else { if (point.state == LocalOpvpState::Alliance && point.value >= point.maxValue) return Event::None; factDiff = std::min(factDiff, maxDiff); }
        const float oldValue = point.value;
        point.oldState = point.state; point.value += factDiff;
        Event event = Event::None;
        const auto neutralOld = point.oldState == LocalOpvpState::Neutral || point.oldState == LocalOpvpState::NeutralHordeChallenge || point.oldState == LocalOpvpState::NeutralAllianceChallenge;
        if (point.value < -point.minValue) {
            if (point.value < -point.maxValue) { point.value = -point.maxValue; point.state = LocalOpvpState::Horde; point.team = 1; }
            else point.state = neutralOld ? LocalOpvpState::NeutralHordeChallenge : LocalOpvpState::HordeAllianceChallenge;
            if (controlling == 0 && !canRecap) { canRecap = true; event = Event::LoseTown; }
        } else {
            if (point.value > point.maxValue) { point.value = point.maxValue; point.state = LocalOpvpState::Alliance; point.team = 0; }
            else point.state = neutralOld ? LocalOpvpState::NeutralAllianceChallenge : LocalOpvpState::AllianceHordeChallenge;
            if (controlling == 1 && !canRecap) { canRecap = true; event = Event::LoseTown; }
        }
        valueChanged = point.value != oldValue;
        if (point.oldState != point.state) {
            changeState();
            if ((point.state == LocalOpvpState::Alliance || point.state == LocalOpvpState::Horde) && canRecap) return Event::TakeOver;
        }
        return event;
    }
    std::vector<std::pair<uint32_t, uint32_t>> worldStates(bool inside) const {
        std::vector<std::pair<uint32_t, uint32_t>> out{{kLocalNaHordeGuardsShow, controlling == 1}, {kLocalNaAllianceGuardsShow, controlling == 0},
            {kLocalNaGuardsMaxState, kLocalNaGuardsMax}, {kLocalNaGuardsLeft, guardsAlive},
            {kLocalNaHalaaNeutral, (halaaState & kLocalHalaaN) != 0}, {kLocalNaHalaaNeuA, (halaaState & kLocalHalaaNA) != 0},
            {kLocalNaHalaaNeuH, (halaaState & kLocalHalaaNH) != 0}, {kLocalNaHalaaHorde, (halaaState & kLocalHalaaH) != 0},
            {kLocalNaHalaaAlliance, (halaaState & kLocalHalaaA) != 0}};
        for (size_t i = 0; i < wyvern.size(); ++i)
            out.insert(out.end(), {{kLocalNaWyvernStates[i][0], (wyvern[i] & kLocalNaWyvernNeuHorde) != 0}, {kLocalNaWyvernStates[i][1], (wyvern[i] & kLocalNaWyvernNeuAlliance) != 0},
                {kLocalNaWyvernStates[i][2], (wyvern[i] & kLocalNaWyvernHorde) != 0}, {kLocalNaWyvernStates[i][3], (wyvern[i] & kLocalNaWyvernAlliance) != 0}});
        const auto& t = kLocalNaCapturePoint;
        if (inside && capturable) out.insert(out.end(), {{t.worldState1, 1}, {t.worldState2, point.sliderPct()}, {t.worldState3, point.neutralPct}});
        else out.push_back({t.worldState1, 0});
        return out;
    }
};

} // namespace wowee::game
