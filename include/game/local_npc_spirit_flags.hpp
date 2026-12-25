#pragma once
#include "game/local_services.hpp"
namespace wowee::game {
// Same actual template/SmartAI override source as gameplay service authority.
// Entry-ID resemblance is not a service flag or permission to revive.
inline uint32_t localNpcSpiritFlags(const LocalRealmNpc& npc,const LocalNpcDefinition* definition) {
    const uint32_t flags=npc.npcFlagsOverridden?npc.npcFlagsOverride:
        npc.npcSpiritServicesKnown?((npc.npcSpiritHealer?0x4000u:0u)|(npc.npcSpiritGuide?0x8000u:0u)):
        definition?localEffectiveNpcFlags(*definition):0u;
    return flags&0xc000u; // ordinary spirit healer plus battleground spirit guide.
}
inline uint32_t localNpcServicePresentationFlags(const LocalRealmNpc& npc,const LocalNpcDefinition* definition) {
    const uint32_t gossip=(npc.npcFlagsOverridden?(npc.npcFlagsOverride&1u):
        (npc.npcGossipFlag?1u:0u));
    return gossip|(npc.questGiver?3u:0u)|(npc.auctioneer?kLocalNpcFlagAuctioneer:0u)|
        (npc.battlemaster?kLocalNpcFlagBattlemaster:0u)|(npc.vendor?kLocalNpcFlagVendor:0u)|
        (npc.repairer?kLocalNpcFlagRepair:0u)|
        (npc.classTrainer?kLocalNpcFlagTrainer|kLocalNpcFlagTrainerClass:0u)|
        (npc.professionTrainer?kLocalNpcFlagTrainer|kLocalNpcFlagTrainerProfession:0u)|
        (npc.banker?kLocalNpcFlagBanker:0u)|(npc.innkeeper?kLocalNpcFlagInnkeeper:0u)|
        (npc.flightMaster?0x2000u:0u)|(npc.petitioner?0x40000u:0u)|(npc.tabardDesigner?0x80000u:0u)|localNpcSpiritFlags(npc,definition);
}
}
