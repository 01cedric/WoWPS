#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_wsg_static_spawns.hpp"
#include <array>
#include <map>
#include <limits>

namespace wowee::game {
// Pinned 3.3.5 WSG objective IDs/rules; session-only authority, no Save56 or
// client winner. The active 25-minute limit is total27 minutes minus the
// two-minute preparation period in BattlegroundWS::StartingEventOpenDoors.
inline constexpr uint32_t kLocalWsgMap=489,kLocalWsgMaxCaptures=3;
// Authored offline safety limit, not present in the pinned BattlegroundWS.cpp.
inline constexpr uint32_t kLocalWsgActiveLimitMs=25*60*1000,kLocalWsgDropReturnMs=10000,kLocalWsgCaptureRespawnMs=23000;
inline constexpr std::array<uint32_t,2> kLocalWsgBaseEntries={179830,179831};
inline constexpr std::array<uint32_t,2> kLocalWsgDropEntries={179785,179786};
inline constexpr std::array<uint32_t,2> kLocalWsgCaptureTriggerIds={3646,3647};
inline constexpr std::array<uint32_t,2> kLocalWsgCarrierSpellIds={23335,23333};
inline constexpr uint32_t kLocalWsgRecentlyDroppedSpell=42792; // Battleground.h, not Horde carrier23333.
inline constexpr uint32_t kLocalWsgFocusedAssaultSpell=46392,kLocalWsgBrutalAssaultSpell=46393;
inline constexpr uint32_t kLocalWsgFocusedAssaultMs=600000,kLocalWsgBrutalAssaultMs=900000;
// Source state numbers: base1, carrier2, ground3. Waiting4 is Native-only internal.
enum class LocalWsgFlagPhase:uint8_t { Base=1,Carrier=2,Ground=3,Waiting=4 };
struct LocalWsgFlagRuntime {
    LocalWsgFlagPhase phase=LocalWsgFlagPhase::Base;
    LocalTransientObjectView object;
    // Pinned AC AddObject uses phase1; EffectSummonObjectWild inherits caster phase.
    // Session-only authority; no owner wire/save claim.
    uint32_t objectPhaseMask=1,lastCarrierPhaseMask=1;
    uint64_t carrier=0,carrierApplication=0;
    uint32_t carrierPositionRevision=0;
    double remainingMs=0;
    LocalPvpLocation lastCarrierPosition;
};
struct LocalWsgGateRuntime {
    LocalTransientObjectView object;
    uint32_t phaseMask=1;
    bool visible=true;
    double despawnMs=0;
};
struct LocalWsgBuffRuntime {
    LocalTransientObjectView object;
    uint32_t spell=0,respawnMs=0;
    uint32_t phaseMask=1;
    double remainingMs=0;
    bool visible=false;
};
struct LocalWsgRuntime {
    uint64_t match=0;
    uint32_t world=0,maxCaptures=kLocalWsgMaxCaptures;
    double elapsedMs=0;
    double assaultElapsedMs=0;
    uint32_t assaultSpell=0;
    bool assaultClockActive=false;
    std::array<LocalWsgFlagRuntime,2> flags;
    std::array<LocalWsgGateRuntime,kLocalWsgGateSpawns.size()> gates;
    std::array<LocalWsgBuffRuntime,kLocalWsgBuffSpawns.size()> buffs;
    std::array<uint32_t,2> captures{};
    // BattlegroundWS::_lastFlagCaptureTeam: the last capture decides a tied
    // score at the 25-minute active match timeout; no capture means neutral.
    uint8_t lastCapture=2,winner=2;
    uint8_t rewardMaxLevel=0; // Explicit host bracket policy; absent policy grants nothing.
    bool finished=false,activated=false;
    std::map<uint64_t,double> recentlyDropped;
    std::map<uint64_t,uint64_t> recentApplications;
    std::map<uint64_t,uint32_t> cancelledAssault;
};
}
