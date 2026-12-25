#pragma once
#include "game/local_npc_spirit_flags.hpp"

namespace wowee::game {
inline bool localBgSpiritChannelActive(const LocalRealmNpc& npc) {
    return npc.bgSpiritChannel && npc.npcSpiritServicesKnown && !npc.dead && npc.health &&
        (npc.mapId==489 || npc.mapId==529 || npc.mapId==566 || npc.mapId==30 || npc.mapId==607 || npc.mapId==628) && npc.instanceId && npc.instanceId<=65535 &&
        (npc.guid>>48)==0xf130u && uint32_t((npc.guid>>32)&65535)==npc.instanceId &&
        (npc.entry==13116 || npc.entry==13117) && (localNpcSpiritFlags(npc,nullptr)&0x8000u);
}
}
