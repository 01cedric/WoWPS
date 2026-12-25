#pragma once
#include "game/local_gameplay.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace wowee::game {
// the guild bank (Guild::BankTab, Guild::HandleBuyBankTab / HandleMemberDepositMoney /
// HandleMemberWithdrawMoney / HandleSetBankTabInfo) against the host's guild registry.
struct LocalGuildVaultSite { uint32_t spawn=0, entry=0, displayId=0, mapId=0; float x=0, y=0, z=0, orientation=0; };
inline constexpr LocalGuildVaultSite kLocalGuildVaults[]={
#include "game/local_guild_vaults_generated.inc"
};
inline constexpr uint64_t kLocalGuildVaultGuidBase=0x0A1E000000000000ULL;
inline constexpr uint64_t localGuildVaultGuid(const LocalGuildVaultSite& v){return kLocalGuildVaultGuidBase|v.spawn;}
// GUILD_BANK_MAX_TABS, GUILD_BANK_MAX_SLOTS; Guild::_GetGuildBankTabPrice (gold).
inline constexpr uint8_t kLocalGuildBankMaxTabs=6;
inline constexpr uint8_t kLocalGuildBankTabSlots=98;
inline constexpr std::array<uint32_t,kLocalGuildBankMaxTabs> kLocalGuildBankTabPriceGold{100,250,500,1000,2500,5000};
// GR_RIGHT_WITHDRAW_GOLD (4.996 0x80000, not the repair right 0x40000); the rank sets the gold a day.
inline constexpr uint32_t kLocalGuildRightWithdrawGold=0x00080000u;
inline constexpr uint64_t kLocalGuildBankMoneyMax=0x7FFFFFFFFFFFFFFFULL;
inline constexpr size_t kLocalGuildBankTabNameBytes=16,kLocalGuildBankTabIconBytes=64;
struct LocalGuildBankTab {
    std::string name,icon;
    std::string text; // 4.999 Guild::BankTab::m_text (CMSG_SET_GUILD_BANK_TEXT)
    std::array<LocalItemStack,kLocalGuildBankTabSlots> slots{};
    bool operator==(const LocalGuildBankTab&)const=default;
};
inline bool validLocalGuildBankTabText(const std::string& s,size_t limit){
    if(s.size()>limit)return false;
    for(unsigned char c:s)if(c<32||c==127)return false;
    return true;
}
// The vault the player stands at: GetGameObjectIfCanInteractWith(guid, GAMEOBJECT_TYPE_GUILD_BANK).
inline const LocalGuildVaultSite* localGuildVaultNear(const LocalRealmPlayer& p,uint64_t guid=0) {
    if(p.dead||p.instanceId||p.flight.active)return nullptr;
    const LocalGuildVaultSite* best=nullptr;float limit=kLocalObjectInteractionDistance*kLocalObjectInteractionDistance;
    for(const auto& v:kLocalGuildVaults) {
        if(v.mapId!=p.mapId||(guid&&localGuildVaultGuid(v)!=guid))continue;
        const float dx=p.x-v.x,dy=p.y-v.y,dz=p.z-v.z,d=dx*dx+dy*dy+dz*dz;
        if(d<=limit){limit=d;best=&v;}
    }
    return best;
}
}
